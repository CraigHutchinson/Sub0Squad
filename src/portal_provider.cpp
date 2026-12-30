#include "portal_provider.hpp"

#include "json_util.hpp"
#include "sub0canvas/claims.hpp"
#include "sub0canvas/event.hpp"
#include "sub0canvas/presence.hpp"
#include "sub0canvas/query.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/machine_paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/portal.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/triage.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <expected>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>
#include <random>
#include <sstream>

namespace sub0squad::portal {

namespace {

constexpr std::size_t kMaxPageBytes = 64u * 1024u;

struct FeedEntry
{
    std::filesystem::path storeDir;
    std::string workflowId;
    std::string key, label, subject, phase;
    std::string thinkingFile, answerFile;
    std::int64_t thinkingStart = 0, answerStart = 0;
    long used = 0, limit = 0;
    bool hasRecord = false;
    std::string recordDoc, recordLayer, recordKey;
};

struct RpcRequest
{
    std::string schema, op, idRaw, idStr, source;
    std::string document, sequence, frontier, cursor, layerVersion;
    std::string name, selectorRaw, key;
    std::string command, requestId, confirmation, requestRaw;
    std::string session, actor, path, text, layer, workflow, node;
    std::int64_t from = 0, to = 0, ttl = sub0canvas::PresenceTable::kMaxTtl;
    std::optional<std::int64_t> nowOverride;
    std::optional<std::size_t> limit;
    std::size_t thinkingOffset = 0, answerOffset = 0;
    bool hasOffsets = false;
    bool idIsString = false;
};

std::string rpcError(const RpcRequest& req, std::string_view code, std::string_view field, std::string_view message)
{
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", false);
    if (!req.op.empty()) w.kv("op", req.op);
    if (!req.idRaw.empty()) w.kvRaw("id", req.idRaw);
    w.key("error").beginObject().kv("code", code).kv("field", field).kv("message", message).endObject().endObject();
    return w.take();
}

void writeIdField(json::Writer& w, const RpcRequest& req)
{
    if (!req.idRaw.empty()) w.kvRaw("id", req.idRaw);
    else w.kv("id", "");
}

std::string hexDigest64(std::uint64_t v)
{
    static constexpr char kHex[] = "0123456789abcdef";
    std::string s(16, '0');
    for (int i = 15; i >= 0; --i) {
        s[static_cast<std::size_t>(i)] = kHex[v & 0xFu];
        v >>= 4;
    }
    return s;
}

std::uint64_t fnv1a(std::uint64_t h, std::string_view data)
{
    for (unsigned char c : data) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

void collectProjectFiles(const fs::path& sandbox, std::vector<std::pair<std::string, std::string>>& filesOut, std::string& seqOut)
{
    filesOut.clear();
    seqOut.clear();
    std::error_code ec;
    std::uint64_t hash = 14695981039346656037ULL;
    const auto addEntry = [&](const std::string& rel, std::string body) {
        hash = fnv1a(hash, rel);
        hash = fnv1a(hash, body);
        filesOut.emplace_back(rel, std::move(body));
    };

    // Include workflow planning artefacts so they are viewable in the portal even before product/ exists.
    const RunArtefacts record = RunArtefacts::load(sandbox, {});
    for (const ArtefactKind& kind : artefact::all)
        if (kind.scope == ArtefactScope::workflow)
            if (const auto held = record.latest(kind, {})) addEntry("planning/" + std::string{kind.file}, withoutMachinePaths(held->text, sandbox));

    const fs::path projRoot = WorkflowLayout{sandbox}.productDir();
    if (fs::is_directory(projRoot, ec)) {
        std::vector<std::string> rels;
        for (const auto& entry : fs::recursive_directory_iterator(projRoot, fs::directory_options::skip_permission_denied, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const fs::path rel = fs::relative(entry.path(), projRoot, ec);
            if (ec || rel.empty()) continue;
            fs::path verified;
            if (insideSandbox(projRoot, rel.generic_string(), verified)) rels.push_back(rel.generic_string());
        }
        std::sort(rels.begin(), rels.end());

        for (const auto& rel : rels) {
            fs::path verified;
            if (!insideSandbox(projRoot, rel, verified)) continue;
            addEntry(rel, slurp(verified));
            if (filesOut.size() >= 128) break;
        }
    }
    if (!filesOut.empty()) seqOut = "s-" + hexDigest64(hash);
}

/// The id of the one document the viewer is given: the store's items as the layers of a `layered-doc-1` turn. The viewer draws extension views (the work graph,
/// runs, workers) only inside a document, so this is served whether or not any run has written a product file.
constexpr std::string_view kOverviewDocument = "squad-overview";

bool isTerminalStateStr(std::string_view s)
{
    return s == "succeeded" || s == "done" || s == "failed" || s == "cancelled" || s == "canceled" || s == "completed" || s == "lost";
}

struct LiveStageInfo
{
    std::string name, kind, state, waitingOn;
};

struct LiveNodeInfo
{
    std::string id, parent, work, stage, state, outcome, waitingOn;
    std::int64_t pass = 0, passBudget = 0, rev = 0, voidedAttempts = 0;
    bool stale = false;
    std::vector<std::string> deficiencies;
};

struct LiveRungInfo
{
    bool present = false;
    std::int64_t level = 0;
    std::string name, engineId;
};

struct LiveItemInfo
{
    std::string id, title, status, tier;
    std::int64_t attempts = 0;
    LiveRungInfo rung;
    std::vector<SetAside> gaps;
};

struct LiveWorkflowInfo
{
    std::string id, state, task, taskText, process, note, firstCause;
    std::int64_t jobsActive = 0, openRequests = 0;
    std::optional<double> tokensIn, tokensOut;
    bool ownerControls = false;
    std::string engineHealthRaw, offMachineBudgetRaw, requestsRaw;
    std::vector<LiveStageInfo> stages;
    std::vector<LiveNodeInfo> nodes;
    std::vector<LiveItemInfo> items;
    std::vector<std::pair<std::string, std::string>> settings;   ///< what the run was told to do: process, the levers of each step, limits, engines
};

struct LiveJobInfo
{
    std::string id, state, workflow, item, role, tool, tier, lastNote, phase;
    std::int64_t attempt = 0, run = 1, done = 0, total = 0, elapsedSec = 0;
    bool hasProgress = false;
};

struct LiveStateSummary
{
    std::string source, parseError;
    double asOf = 0;
    std::vector<LiveWorkflowInfo> workflows;
    std::vector<LiveJobInfo> jobs;
    std::vector<std::string> workRowsSig;
};

LiveStateSummary parseLiveStateSummary(std::string_view stateJson)
{
    LiveStateSummary out;
    if (stateJson.empty()) return out;
    try {
        json::withObject(stateJson, [&](simdjson::ondemand::object& root) {
            for (auto f : root) {
                const std::string_view k = json::keyOf(f);
                auto v = f.value();
                if (k == "workflows") {
                    for (auto wfGroup : v.get_object()) {
                        const auto groupKey = json::keyOf(wfGroup);
                        if (groupKey == "source") { out.source = json::toString(wfGroup.value()); continue; }
                        if (groupKey == "asOf") {
                            auto sampleTime = wfGroup.value().get_double();
                            if (!sampleTime.error()) out.asOf = sampleTime.value();
                            continue;
                        }
                        if (groupKey != "workflows") continue;
                        for (auto wfVal : wfGroup.value().get_array()) {
                            LiveWorkflowInfo wf;
                            for (auto field : wfVal.get_object()) {
                                const std::string_view fk = json::keyOf(field);
                                auto fv = field.value();
                                if (fk == "id") wf.id = json::toString(fv);
                                else if (fk == "state") wf.state = json::toString(fv);
                                else if (fk == "task") wf.task = json::toString(fv);
                                else if (fk == "taskText") wf.taskText = json::toString(fv);
                                else if (fk == "process") wf.process = json::toString(fv);
                                else if (fk == "settings") {
                                    for (auto entry : fv.get_array()) {
                                        std::string name, value;
                                        for (auto part : entry.get_object()) {
                                            const std::string_view key = json::keyOf(part);
                                            if (key == "name") name = json::toString(part.value());
                                            else if (key == "value") value = json::toString(part.value());
                                        }
                                        wf.settings.emplace_back(std::move(name), std::move(value));
                                    }
                                }
                                else if (fk == "note") wf.note = json::toString(fv);
                                else if (fk == "firstCause") wf.firstCause = json::toString(fv);
                                else if (fk == "jobsActive") wf.jobsActive = fv.get_int64();
                                else if (fk == "tokensIn") { auto value = fv.get_double(); if (!value.error()) wf.tokensIn = value.value(); }
                                else if (fk == "tokensOut") { auto value = fv.get_double(); if (!value.error()) wf.tokensOut = value.value(); }
                                else if (fk == "ownerControls") wf.ownerControls = fv.get_bool();
                                else if (fk == "engineHealth") wf.engineHealthRaw = std::string{std::string_view{fv.raw_json()}};
                                else if (fk == "offMachineBudget") wf.offMachineBudgetRaw = std::string{std::string_view{fv.raw_json()}};
                                else if (fk == "requests") {
                                    wf.requestsRaw = std::string{std::string_view{fv.raw_json()}};
                                    // raw_json consumes an on-demand value. Parse the saved array for its count
                                    // instead of visiting the original field a second time.
                                    json::PooledParser requestParser;
                                    simdjson::padded_string requestText{wf.requestsRaw};
                                    auto requestList = (*requestParser).iterate(requestText);
                                    for (auto reqVal : requestList.get_array()) {
                                        for (auto rf : reqVal.get_object()) {
                                            if (json::keyOf(rf) == "status") {
                                                const std::string st = json::toString(rf.value());
                                                if (st == "open" || st == "raised" || st == "pending") ++wf.openRequests;
                                            }
                                        }
                                    }
                                } else if (fk == "stages") {
                                    for (auto stVal : fv.get_array()) {
                                        LiveStageInfo st;
                                        for (auto sf : stVal.get_object()) {
                                            const std::string_view sk = json::keyOf(sf);
                                            if (sk == "name") st.name = json::toString(sf.value());
                                            else if (sk == "kind") st.kind = json::toString(sf.value());
                                            else if (sk == "state") st.state = json::toString(sf.value());
                                            else if (sk == "waitingOn") st.waitingOn = json::toString(sf.value());
                                        }
                                        if (!st.name.empty()) wf.stages.push_back(std::move(st));
                                    }
                                } else if (fk == "nodes") {
                                    for (auto ndVal : fv.get_array()) {
                                        LiveNodeInfo nd;
                                        for (auto nf : ndVal.get_object()) {
                                            const std::string_view nk = json::keyOf(nf);
                                            auto nv = nf.value();
                                            if (nk == "id") nd.id = json::toString(nv);
                                            else if (nk == "parent") nd.parent = json::toString(nv);
                                            else if (nk == "work") nd.work = json::toString(nv);
                                            else if (nk == "stage") nd.stage = json::toString(nv);
                                            else if (nk == "state") nd.state = json::toString(nv);
                                            else if (nk == "outcome") nd.outcome = json::toString(nv);
                                            else if (nk == "waitingOn") nd.waitingOn = json::toString(nv);
                                            else if (nk == "pass") nd.pass = nv.get_int64();
                                            else if (nk == "passBudget") nd.passBudget = nv.get_int64();
                                            else if (nk == "voidedAttempts") nd.voidedAttempts = nv.get_int64();
                                            else if (nk == "rev") nd.rev = nv.get_int64();
                                            else if (nk == "stale") nd.stale = nv.get_bool();
                                            else if (nk == "deficiencies") {
                                                for (auto dv : nv.get_array()) nd.deficiencies.push_back(json::toString(dv.value()));
                                            }
                                        }
                                        wf.nodes.push_back(std::move(nd));
                                    }
                                } else if (fk == "items") {
                                    for (auto itVal : fv.get_array()) {
                                        LiveItemInfo it;
                                        for (auto itf : itVal.get_object()) {
                                            const std::string_view ik = json::keyOf(itf);
                                            auto iv = itf.value();
                                            if (ik == "id") it.id = json::toString(iv);
                                            else if (ik == "title") it.title = json::toString(iv);
                                            else if (ik == "status") it.status = json::toString(iv);
                                            else if (ik == "tier") it.tier = json::toString(iv);
                                            else if (ik == "attempts") it.attempts = iv.get_int64();
                                            else if (ik == "checkedBy" && iv.type().value() == simdjson::ondemand::json_type::object)
                                                it.gaps = setAsideIn(std::string_view{iv.raw_json()});
                                            else if (ik == "activeLadderRung" && iv.type().value() == simdjson::ondemand::json_type::object) {
                                                it.rung.present = true;
                                                for (auto rf : iv.get_object()) {
                                                    const std::string_view rk = json::keyOf(rf);
                                                    if (rk == "level") it.rung.level = rf.value().get_int64();
                                                    else if (rk == "name") it.rung.name = json::toString(rf.value());
                                                    else if (rk == "engineId") it.rung.engineId = json::toString(rf.value());
                                                }
                                            }
                                        }
                                        if (!it.id.empty()) wf.items.push_back(std::move(it));
                                    }
                                }
                            }
                            if (!wf.id.empty()) out.workflows.push_back(std::move(wf));
                        }
                    }
                } else if (k == "jobs") {
                    for (auto jbGroup : v.get_object()) {
                        if (json::keyOf(jbGroup) != "jobs") continue;
                        for (auto jbVal : jbGroup.value().get_array()) {
                            LiveJobInfo jb;
                            for (auto jf : jbVal.get_object()) {
                                const std::string_view jk = json::keyOf(jf);
                                auto jv = jf.value();
                                if (jk == "id") jb.id = json::toString(jv);
                                else if (jk == "state") jb.state = json::toString(jv);
                                else if (jk == "workflow") jb.workflow = json::toString(jv);
                                else if (jk == "item") jb.item = json::toString(jv);
                                else if (jk == "role") jb.role = json::toString(jv);
                                else if (jk == "tool") jb.tool = json::toString(jv);
                                else if (jk == "tier") jb.tier = json::toString(jv);
                                else if (jk == "lastNote") jb.lastNote = json::toString(jv);
                                else if (jk == "attempt") jb.attempt = jv.get_int64();
                                else if (jk == "run") jb.run = jv.get_int64();
                                else if (jk == "elapsedSec") jb.elapsedSec = static_cast<std::int64_t>(jv.get_double());
                                else if (jk == "progress" && jv.type().value() == simdjson::ondemand::json_type::object) {
                                    jb.hasProgress = true;
                                    for (auto pf : jv.get_object()) {
                                        const std::string_view pk = json::keyOf(pf);
                                        if (pk == "done") jb.done = pf.value().get_int64();
                                        else if (pk == "total") jb.total = pf.value().get_int64();
                                        else if (pk == "phase") jb.phase = json::toString(pf.value());
                                    }
                                }
                            }
                            if (!jb.id.empty()) out.jobs.push_back(std::move(jb));
                        }
                    }
                } else if (k == "workOverview") {
                    for (auto wg : v.get_object()) {
                        if (json::keyOf(wg) != "rows") continue;
                        for (auto rowVal : wg.value().get_array()) {
                            json::Writer rw;
                            rw.beginObject();
                            for (auto rf : rowVal.get_object()) {
                                const std::string_view rk = json::keyOf(rf);
                                if (rk == "asOf") continue;
                                rw.kvRaw(rk, rf.value().raw_json());
                            }
                            rw.endObject();
                            out.workRowsSig.push_back(rw.take());
                        }
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& error) { out.parseError = error.what(); }
    return out;
}

/// The control dock and inspector routing consume a compact subset of the status sampler.
/// Historical job specifications, decisions and gate bodies remain in their evidence views.
std::expected<std::string, std::string> runControlsJson(std::string_view stateJson)
{
    const auto live = parseLiveStateSummary(stateJson);
    if (!live.parseError.empty()) return std::unexpected(live.parseError);
    json::Writer w;
    w.beginObject().key("workflows").beginObject();
    if (!live.source.empty()) w.kv("source", live.source);
    if (live.asOf > 0) w.kv("asOf", live.asOf);
    w.key("workflows").beginArray();
    for (const auto& wf : live.workflows) {
        w.beginObject().kv("id", wf.id).kv("state", wf.state).kv("task", wf.task).kv("taskText", wf.taskText)
            .kv("note", wf.note).kv("firstCause", wf.firstCause).kvBool("ownerControls", wf.ownerControls)
            .kvRaw("requests", wf.requestsRaw.empty() ? "[]" : wf.requestsRaw)
            .kvRaw("engineHealth", wf.engineHealthRaw.empty() ? "{}" : wf.engineHealthRaw);
        if (wf.tokensIn) w.kv("tokensIn", *wf.tokensIn);
        if (wf.tokensOut) w.kv("tokensOut", *wf.tokensOut);
        w.kv("acceptedWithGaps", static_cast<std::int64_t>(std::ranges::count_if(wf.items, [](const LiveItemInfo& item) { return item.status == "accepted" && !item.gaps.empty(); })));
        if (!wf.offMachineBudgetRaw.empty()) w.kvRaw("offMachineBudget", wf.offMachineBudgetRaw);
        w.key("stages").beginArray();
        for (const auto& stage : wf.stages)
            w.beginObject().kv("name", stage.name).kv("kind", stage.kind).kv("state", stage.state).kv("waitingOn", stage.waitingOn).endObject();
        w.endArray().key("nodes").beginArray();
        for (const auto& node : wf.nodes) {
            w.beginObject().kv("id", node.id).kv("stage", node.stage).kv("state", node.state).kv("pass", node.pass)
                .kv("passBudget", node.passBudget).kvBool("stale", node.stale).kv("waitingOn", node.waitingOn);
            if (node.voidedAttempts) w.kv("voidedAttempts", node.voidedAttempts);
            w.endObject();
        }
        w.endArray().key("items").beginArray();
        for (const auto& item : wf.items) {
            w.beginObject().kv("id", item.id).kv("status", item.status).kv("attempts", item.attempts).kv("tier", item.tier);
            if (item.rung.present)
                w.key("activeLadderRung").beginObject().kv("level", item.rung.level).kv("name", item.rung.name).kv("engineId", item.rung.engineId).endObject();
            w.endObject();
        }
        w.endArray().endObject();
    }
    w.endArray().endObject().key("jobs").beginObject().key("jobs").beginArray();
    for (const auto& job : live.jobs) {
        if (isTerminalStateStr(job.state)) continue;
        w.beginObject().kv("id", job.id).kv("workflow", job.workflow).kv("item", job.item).kv("state", job.state)
            .kv("role", job.role).kv("tool", job.tool).kv("attempt", job.attempt).kv("elapsedSec", job.elapsedSec).kv("lastNote", job.lastNote);
        if (job.hasProgress)
            w.key("progress").beginObject().kv("done", job.done).kv("total", job.total).kv("phase", job.phase).endObject();
        w.endObject();
    }
    w.endArray().endObject().endObject();
    return w.take();
}

struct OverviewItem
{
    std::string id, kind, title, detail, state, data;
    std::vector<std::pair<std::string, std::string>> links;
};

/// An item key is unique only within its run (`call/planner/a1/t0`, a node id), so what leaves the portal names both: `<run>/<key>`. The run's own item is keyed by
/// the run's id and stays that.
std::string qualifiedKey(std::string_view run, std::string_view key)
{
    return key == run ? std::string{run} : std::string{run} + "/" + std::string{key};
}

/// One run's store, by the run's id.
using RunStores = std::map<std::string, std::unique_ptr<sub0canvas::Store>, std::less<>>;

std::string activeStageSummary(const LiveWorkflowInfo& wf)
{
    for (const auto& st : wf.stages)
        if (st.state == "failed") return st.name + " (failed)";
    for (const auto& st : wf.stages)
        if (st.state == "active" || st.state == "running") return st.name;
    for (const auto& st : wf.stages) {
        if (st.state == "waiting") {
            return st.name + (st.waitingOn.empty() ? std::string{} : " (waiting: " + st.waitingOn + ")");
        }
    }
    if (!wf.stages.empty()) return wf.stages.back().name + " (" + wf.stages.back().state + ")";
    return {};
}

std::string formatLiveNodeDetail(const LiveNodeInfo& nd, const std::string& baseDetail)
{
    std::string out = baseDetail;
    auto add = [&](std::string_view part) {
        if (part.empty()) return;
        if (!out.empty()) out += "; ";
        out += part;
    };
    if (!nd.stage.empty() && out.find("stage ") == std::string::npos) add("stage " + nd.stage);
    if (nd.pass > 0 || nd.passBudget > 0) add("pass " + std::to_string(nd.pass) + "/" + std::to_string(nd.passBudget));
    if (nd.rev > 0) add("rev " + std::to_string(nd.rev));
    if (nd.stale) add("stale");
    if (!nd.waitingOn.empty()) add("waiting " + nd.waitingOn);
    if (!nd.outcome.empty()) add("outcome " + nd.outcome);
    if (!nd.deficiencies.empty()) add(std::to_string(nd.deficiencies.size()) + " deficiency(ies)");
    return out;
}

std::string overviewTurn(const RunStores& runStores, std::string_view stateJson)
{
    std::map<std::string, std::vector<OverviewItem>> layers;
    for (const auto& [run, store] : runStores) for (const auto* item : store->items()) {
        OverviewItem oi;
        oi.id = qualifiedKey(run, item->item.key);
        oi.kind = item->item.kind;
        oi.title = item->item.title;
        oi.detail = item->item.detail;
        oi.state = std::string{sub0canvas::stateName(item->state)};
        if (item->data.starts_with('{')) oi.data = item->data;
        for (const auto& link : item->links) oi.links.emplace_back(link.kind, qualifiedKey(run, link.key));
        layers[item->item.layer].push_back(std::move(oi));
    }

    const LiveStateSummary live = parseLiveStateSummary(stateJson);
    auto& runs = layers["runs"];
    auto& orch = layers["orchestration"];
    for (const auto& wf : live.workflows) {
        const std::string stageText = activeStageSummary(wf);
        const std::string taskDisplay = !wf.task.empty() ? wf.task : wf.taskText.substr(0, 60);
        const std::size_t itemCount = !wf.items.empty() ? wf.items.size()
                                    : wf.nodes.size() > 1 ? wf.nodes.size() - 1 : 0;
        const auto accepted = std::ranges::count_if(wf.items, [](const LiveItemInfo& it) { return it.status == "accepted"; });
        const auto acceptedWithGaps = std::ranges::count_if(wf.items, [](const LiveItemInfo& it) { return it.status == "accepted" && !it.gaps.empty(); });
        const auto failed = std::ranges::count_if(wf.items, [](const LiveItemInfo& it) { return it.status == "failed"; });
        const auto active = std::ranges::count_if(live.jobs, [&](const LiveJobInfo& job) {
            return job.workflow == wf.id && (job.state == "running" || job.state == "cancelling");
        });
        const auto queued = std::ranges::count_if(live.jobs, [&](const LiveJobInfo& job) { return job.workflow == wf.id && job.state == "queued"; });

        auto runIt = std::find_if(runs.begin(), runs.end(), [&](const OverviewItem& oi) { return oi.id == wf.id; });
        if (!wf.state.empty() || runIt == runs.end()) {
            OverviewItem* target = nullptr;
            if (runIt != runs.end()) {
                target = &*runIt;
            } else {
                runs.push_back({});
                target = &runs.back();
                target->id = wf.id;
                target->title = wf.id + (taskDisplay.empty() ? std::string{} : ": " + taskDisplay);
            }
            if (!wf.state.empty()) {
                target->kind = wf.state;
                target->state = isTerminalStateStr(wf.state) ? "done" : "open";
                std::string detail = "state " + wf.state;
                if (!wf.process.empty()) detail += "; process " + wf.process;
                if (!stageText.empty()) detail += "; stage " + stageText;
                if (active > 0 || queued > 0) detail += "; " + std::to_string(active) + " active, " + std::to_string(queued) + " queued job(s)";
                if (wf.openRequests > 0) detail += "; " + std::to_string(wf.openRequests) + " request(s)";
                const std::string& note = wf.firstCause.empty() ? wf.note : wf.firstCause;
                if (!note.empty()) detail += "; " + note;
                target->detail = std::move(detail);
            } else if (target->kind.empty()) {
                target->kind = "unknown";
                target->state = "open";
            }
            if (target->data.empty() || !wf.state.empty()) {
                json::Writer dw;
                dw.beginObject().kv("workflow", wf.id).kv("state", target->kind).kv("task", taskDisplay)
                    .kv("process", wf.process).kv("itemCount", static_cast<std::int64_t>(itemCount))
                    .kv("acceptedCount", static_cast<std::int64_t>(accepted)).kv("failedCount", static_cast<std::int64_t>(failed))
                    .kv("acceptedWithGaps", static_cast<std::int64_t>(acceptedWithGaps))
                    .kv("progress", std::to_string(accepted) + " / " + std::to_string(itemCount))
                    .kv("jobsRunning", static_cast<std::int64_t>(active)).kv("jobsQueued", static_cast<std::int64_t>(queued))
                    .kv("jobsActive", wf.jobsActive).kv("activeStage", stageText)
                    .kv("openRequests", wf.openRequests).endObject();
                target->data = dw.take();
            }
        }

        // Enrich orchestration items from live loop-core nodes and ladder rungs.
        for (const auto& nd : wf.nodes) {
            const std::string canonicalId = (nd.id.empty() || nd.id == "root") ? "root" : nd.id;
            const auto it = std::ranges::find(orch, qualifiedKey(wf.id, canonicalId), &OverviewItem::id);
            if (it != orch.end()) {
                if (!nd.stage.empty() && !nd.state.empty()) it->kind = nd.stage + " · " + nd.state;
                else if (!nd.state.empty()) it->kind = nd.state;
                it->detail = formatLiveNodeDetail(nd, it->detail);
                if (!nd.state.empty()) it->state = isTerminalStateStr(nd.state) || nd.state == "accepted" ? "done" : "open";
            } else {
                OverviewItem added;
                added.id = qualifiedKey(wf.id, canonicalId);
                added.title = canonicalId == "root" ? (wf.id + " root")
                            : (canonicalId + (nd.work.empty() ? std::string{} : " (" + nd.work + ")"));
                added.kind = !nd.stage.empty() && !nd.state.empty() ? (nd.stage + " · " + nd.state)
                           : (!nd.state.empty() ? nd.state : "pending");
                added.detail = formatLiveNodeDetail(nd, nd.work.empty() ? std::string{} : "work " + nd.work);
                added.state = isTerminalStateStr(nd.state) || nd.state == "accepted" ? "done" : "open";
                added.links.emplace_back("partOf", wf.id);
                json::Writer dw;
                dw.beginObject().kv("workflow", wf.id).kv("node", canonicalId).kv("work", nd.work)
                    .kv("stage", nd.stage).kv("state", nd.state).kv("pass", nd.pass).kv("passBudget", nd.passBudget)
                    .kv("rev", nd.rev).kvBool("stale", nd.stale).kv("waitingOn", nd.waitingOn).endObject();
                added.data = dw.take();
                orch.push_back(std::move(added));
            }
        }
        for (const auto& li : wf.items) {
            if (!li.rung.present && li.gaps.empty() && li.status != "failed") continue;
            const auto it = std::ranges::find(orch, qualifiedKey(wf.id, li.id), &OverviewItem::id);
            if (it != orch.end()) {
                if (li.rung.present) it->detail += "; rung L" + std::to_string(li.rung.level) + " " + li.rung.engineId;
                if (li.status == "failed") {
                    OverviewItem failure;
                    failure.id = wf.id + "/failed/" + li.id;
                    failure.kind = "failure";
                    failure.title = li.id + ": failed";
                    failure.detail = std::to_string(li.attempts) + " attempt(s)";
                    if (wf.firstCause == li.id) failure.detail += "; first cause of workflow failure";
                    failure.state = "open";
                    failure.links.emplace_back("about", it->id);
                    json::Writer data;
                    data.beginObject().kv("item", li.id).kv("raisedBy", "workflow").endObject();
                    failure.data = data.take();
                    layers["concerns"].push_back(std::move(failure));
                }
                if (!li.gaps.empty() && li.status == "accepted") {
                    it->kind = "accepted-with-gaps";
                    it->detail += "; " + std::to_string(li.gaps.size()) + " set-aside test(s)";
                    for (std::size_t index = 0; index < li.gaps.size(); ++index) {
                        const SetAside& aside = li.gaps[index];
                        OverviewItem gap;
                        gap.id = wf.id + "/gap/" + li.id + "/" + std::to_string(index);
                        gap.kind = "deficiency";
                        gap.title = li.id + ": accepted with gap";
                        gap.detail = aside.file + ": " + aside.name + (aside.why.empty() ? "" : " (" + aside.why + ")");
                        gap.state = "open";
                        gap.links.emplace_back("about", it->id);
                        json::Writer data;
                        data.beginObject().kv("item", li.id).kv("raisedBy", "acceptance policy").endObject();
                        gap.data = data.take();
                        layers["concerns"].push_back(std::move(gap));
                    }
                }
            }
        }

        // Settings layer: what this run was told to do, one row per setting.
        for (const auto& [name, value] : wf.settings) {
            OverviewItem row;
            row.id = wf.id + "/setting/" + name;
            row.kind = "setting";
            row.title = name;
            row.detail = value;
            row.state = "done";
            row.links.emplace_back("partOf", wf.id);
            json::Writer dw;
            dw.beginObject().kv("workflow", wf.id).kv("value", value).endObject();
            row.data = dw.take();
            layers["settings"].push_back(std::move(row));
        }

        // Stages layer: live workflow-level stage progression.
        for (const auto& st : wf.stages) {
            OverviewItem si;
            si.id = wf.id + "/stage/" + st.name;
            si.kind = st.state.empty() ? "pending" : st.state;
            si.title = wf.id + ": " + st.name;
            si.detail = st.waitingOn.empty() ? st.kind : "waiting on " + st.waitingOn;
            si.state = st.state == "done" ? "done" : "open";
            si.links.emplace_back("partOf", wf.id);
            json::Writer dw;
            dw.beginObject().kv("workflow", wf.id).kv("stage", st.name).kv("kind", st.kind)
                .kv("state", si.kind).kv("waitingOn", st.waitingOn).endObject();
            si.data = dw.take();
            layers["stages"].push_back(std::move(si));
        }
    }

    // Jobs layer: live queued, running, and completed jobs.
    for (const auto& jb : live.jobs) {
        OverviewItem ji;
        ji.id = jb.id;
        ji.kind = jb.state.empty() ? "queued" : jb.state;
        const std::string who = !jb.role.empty() ? jb.role : jb.tool;
        ji.title = jb.id + (who.empty() ? std::string{} : ": " + who) + (jb.item.empty() ? std::string{} : " " + jb.item);
        std::string detail;
        auto add = [&](std::string_view part) {
            if (part.empty()) return;
            if (!detail.empty()) detail += "; ";
            detail += part;
        };
        if (jb.attempt > 0) add("attempt " + std::to_string(jb.attempt));
        if (!jb.tier.empty()) add("tier " + jb.tier);
        if (jb.hasProgress) {
            std::string prog = std::to_string(jb.done) + "/" + std::to_string(jb.total);
            if (!jb.phase.empty()) prog += " " + jb.phase;
            add(prog);
        }
        if (jb.elapsedSec > 0) add(std::to_string(jb.elapsedSec) + "s");
        if (!jb.lastNote.empty()) add(jb.lastNote);
        ji.detail = std::move(detail);
        ji.state = isTerminalStateStr(jb.state) ? "done" : "open";
        if (!jb.workflow.empty()) ji.links.emplace_back("partOf", jb.workflow);
        json::Writer dw;
        dw.beginObject().kv("workflow", jb.workflow).kv("item", jb.item).kv("role", jb.role)
            .kv("attempt", jb.attempt).kv("tier", jb.tier).kv("state", ji.kind)
            .kv("elapsedSec", jb.elapsedSec).endObject();
        ji.data = dw.take();
        layers["jobs"].push_back(std::move(ji));
    }

    json::Writer w;
    w.beginObject().kv("schema", "layered-doc-1").kv("turn", 1).kv("eventsFrom", 0).key("files").beginObject().endObject().key("blocks").beginArray().endArray();
    w.key("layers").beginObject();
    for (const auto& [layer, items] : layers) {
        if (items.empty()) continue;
        w.key(layer).beginArray();
        for (const auto& it : items) {
            w.beginObject().kv("id", it.id).kv("kind", it.kind).kv("title", it.title).kv("detail", it.detail)
                .kv("state", it.state);
            if (it.data.starts_with('{')) w.key("data").raw(it.data);
            w.key("anchors").beginArray().endArray().key("links").beginArray();
            for (const auto& [lkKind, lkKey] : it.links) w.beginObject().kv("kind", lkKind).kv("key", lkKey).endObject();
            w.endArray().endObject();
        }
        w.endArray();
    }
    w.endObject().endObject();
    return w.take();
}

std::string overviewSequence(const std::string& turn) { return "s-" + hexDigest64(fnv1a(14695981039346656037ULL, turn)); }

std::vector<FeedEntry> readWorkflowFeeds(const WorkflowSource& src)
{
    std::vector<FeedEntry> out;
    const fs::path storeDir = src.sandbox / "store";
    const fs::path indexFile = storeDir / "feeds" / "feeds.json";
    std::error_code ec;
    if (!fs::is_regular_file(indexFile, ec)) return out;
    const std::string text = slurp(indexFile);
    if (text.empty()) return out;
    try {
        json::PooledParser parser;
        simdjson::padded_string padded{text};
        auto doc = (*parser).iterate(padded);
        for (auto el : doc.get_array()) {
            FeedEntry e;
            e.storeDir = storeDir;
            e.workflowId = src.id;
            for (auto f : el.get_object()) {
                const std::string_view k = json::keyOf(f);
                auto v = f.value();
                if (k == "key") e.key = json::toString(v);
                else if (k == "label") e.label = json::toString(v);
                else if (k == "subject") e.subject = json::toString(v);
                else if (k == "phase") e.phase = json::toString(v);
                else if (k == "thinking") {
                    for (auto cf : v.get_object()) {
                        const std::string_view ck = json::keyOf(cf);
                        if (ck == "file") e.thinkingFile = json::toString(cf.value());
                        else if (ck == "start") e.thinkingStart = cf.value().get_int64();
                    }
                } else if (k == "answer") {
                    for (auto cf : v.get_object()) {
                        const std::string_view ck = json::keyOf(cf);
                        if (ck == "file") e.answerFile = json::toString(cf.value());
                        else if (ck == "start") e.answerStart = cf.value().get_int64();
                    }
                } else if (k == "usage") {
                    for (auto cf : v.get_object()) {
                        const std::string_view ck = json::keyOf(cf);
                        if (ck == "used") e.used = static_cast<long>(cf.value().get_int64());
                        else if (ck == "limit") e.limit = static_cast<long>(cf.value().get_int64());
                    }
                } else if (k == "record") {
                    e.hasRecord = true;
                    for (auto cf : v.get_object()) {
                        const std::string_view ck = json::keyOf(cf);
                        if (ck == "document") e.recordDoc = json::toString(cf.value());
                        else if (ck == "layer") e.recordLayer = json::toString(cf.value());
                        else if (ck == "key") e.recordKey = json::toString(cf.value());
                    }
                }
            }
            if (!e.key.empty()) out.push_back(std::move(e));
        }
    } catch (const simdjson::simdjson_error&) {
        out.clear();
    }
    return out;
}

/// Completed feeds are accessible through their saved transcript and need no eager live-stream read.
bool needsLiveFeed(const FeedEntry& feed)
{
    return feed.phase != "ended" || !feed.hasRecord;
}

struct SlicedChunk
{
    bool present = false;
    std::size_t offset = 0;
    std::string text;
    bool more = false;
};

SlicedChunk sliceUtf8Page(const std::string& full, std::size_t offset)
{
    if (full.empty() && offset == 0) return {};
    if (offset > full.size()) offset = full.size();
    while (offset < full.size() && (static_cast<unsigned char>(full[offset]) & 0xC0u) == 0x80u) ++offset;
    std::size_t end = std::min(full.size(), offset + kMaxPageBytes);
    while (end > offset && end < full.size() && (static_cast<unsigned char>(full[end]) & 0xC0u) == 0x80u) --end;
    return {true, offset, full.substr(offset, end - offset), end < full.size()};
}

void writeSlicedChannel(json::Writer& w, std::string_view name, const SlicedChunk& ch)
{
    if (!ch.present) return;
    w.key(name).beginObject().kv("offset", static_cast<std::int64_t>(ch.offset)).kv("text", ch.text).endObject();
}

void extractTextIds(std::string_view dataJson, std::string& thinkingTextId, std::string& answerTextId)
{
    if (dataJson.empty()) return;
    try {
        json::withObject(dataJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                if (k == "thinkingTextId") thinkingTextId = json::toString(f.value());
                else if (k == "answerTextId") answerTextId = json::toString(f.value());
            }
        });
    } catch (const simdjson::simdjson_error&) {}
}

void collectWorkflowsArray(simdjson::ondemand::value wfObjVal, std::vector<WorkflowSource>& out)
{
    try {
        for (auto f : wfObjVal.get_object()) {
            if (json::keyOf(f) != "workflows") continue;
            for (auto el : f.value().get_array()) {
                WorkflowSource ws;
                for (auto wfF : el.get_object()) {
                    const std::string_view k = json::keyOf(wfF);
                    if (k == "id") ws.id = json::toString(wfF.value());
                    else if (k == "sandbox") ws.sandbox = json::toString(wfF.value());
                }
                if (!ws.id.empty() && !ws.sandbox.empty()) {
                    const bool dup = std::any_of(out.begin(), out.end(), [&](const WorkflowSource& x) { return x.id == ws.id; });
                    if (!dup) out.push_back(std::move(ws));
                }
            }
        }
    } catch (const simdjson::simdjson_error&) {}
}

// ---- Controls (Front Door F3 / SQ5): the `commands` / `prepare` / `run` ops of the provider seam (Sub0Canvas docs/clean/provider-seam, S29/S30). ----
// A command is prepared (validated, summarised for the reader, given a one-use confirmation), then run only with that confirmation. A request name that
// was already run answers with the stored reply, so an answer lost on the way is asked again without doing it twice. Nothing here runs a shell: a command
// is forwarded to the daemon's control socket by `act`. A mock engine proposal still requires independent daemon authorization.

struct CommandInfo { std::string_view id, label; };
constexpr CommandInfo kCommands[] = {
    {"run.start", "Start a run"},
    {"run.cancel", "Cancel a run"},
    {"inbox.answer", "Answer an inbox request"},
};
constexpr CommandInfo kMockEngineCommands[] = {
    {"engine.arm", "Propose mock authorization for synthetic data"},
    {"engine.disarm", "Propose disarming mock authorization"},
    {"engine.disable", "Propose disabling a mock engine"},
    {"engine.reset", "Propose resetting mock engine health"},
};

const CommandInfo* mockEngineCommand(std::string_view id)
{
    const auto* command = std::ranges::find(kMockEngineCommands, id, &CommandInfo::id);
    return command == std::end(kMockEngineCommands) ? nullptr : command;
}

bool mockOwnerControls(std::string_view state, std::string_view workflow = {})
{
    bool offered = false;
    try {
        json::withObject(state, [&](simdjson::ondemand::object& obj) {
            for (auto group : obj) {
                if (json::keyOf(group) != "workflows") continue;
                for (auto entries : group.value().get_object()) {
                    if (json::keyOf(entries) != "workflows") continue;
                    for (auto entry : entries.value().get_array()) {
                        std::string id;
                        bool enabled = false;
                        for (auto field : entry.get_object()) {
                            const std::string_view key = json::keyOf(field);
                            if (key == "id") id = json::toString(field.value());
                            else if (key == "ownerControls") enabled = field.value().get_bool();
                        }
                        if (enabled && !id.empty() && (workflow.empty() || id == workflow)) offered = true;
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return false; }
    return offered;
}

struct Pending
{
    std::string command, request, token, reply;
    bool done = false, executing = false;
    std::chrono::steady_clock::time_point at;
};
std::mutex gPendingMutex;
std::map<std::string, Pending> gPending;

bool knownCommand(std::string_view id)
{
    return mockEngineCommand(id) || std::ranges::any_of(kCommands, [&](const CommandInfo& c) { return c.id == id; });
}

bool safeName(std::string_view s)
{
    if (s.empty() || s.size() > 64) return false;
    return std::ranges::all_of(s, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.'; });
}

std::string randomToken()
{
    std::random_device rd;
    std::uint64_t a = (static_cast<std::uint64_t>(rd()) << 32) ^ rd(), b = (static_cast<std::uint64_t>(rd()) << 32) ^ rd();
    return hexDigest64(a) + hexDigest64(b);
}

/// The fields of one control request, as the UI sends them (all optional here; each command checks what it needs).
struct ControlFields
{
    std::string workflow, rid, answer, resolution, text, agent, engine;
    std::int64_t maxCalls = 0;
};

std::optional<ControlFields> parseControlFields(std::string_view raw)
{
    ControlFields out;
    try {
        json::withObject(raw, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                if (k == "workflow") out.workflow = json::toString(f.value());
                else if (k == "rid") out.rid = json::toString(f.value());
                else if (k == "answer") out.answer = json::toString(f.value());
                else if (k == "resolution") out.resolution = json::toString(f.value());
                else if (k == "text") out.text = json::toString(f.value());
                else if (k == "agent") out.agent = json::toString(f.value());
                else if (k == "engine") out.engine = json::toString(f.value());
                else if (k == "maxCalls") out.maxCalls = f.value().get_int64();
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return out;
}

/// Why `f` is not a valid request for `command`, or "" when it is.
std::string controlProblem(std::string_view command, const ControlFields& f)
{
    constexpr std::size_t kMaxText = 4000;
    if (command == "run.cancel") return safeName(f.workflow) ? "" : "workflow: name the run to cancel";
    if (command == "inbox.answer") {
        if (!safeName(f.workflow)) return "workflow: name the run";
        if (!safeName(f.rid)) return "rid: name the request to answer";
        if (f.answer.empty() || f.answer.size() > kMaxText) return "answer: 1 to 4000 characters";
        if (f.resolution.size() > kMaxText) return "resolution: at most 4000 characters";
        return "";
    }
    if (command == "run.start") {
        if (f.text.empty() || f.text.size() > kMaxText) return "text: 1 to 4000 characters";
        if (!f.agent.empty() && f.agent != "mock" && f.agent != "llm") return "agent: mock or llm";
        return "";
    }
    if (mockEngineCommand(command)) {
        if (!safeName(f.workflow)) return "workflow: name the run";
        if (command != "engine.disarm" && !safeName(f.engine)) return "engine: name the mock engine";
        if (command == "engine.arm" && (f.maxCalls <= 0 || f.maxCalls > std::numeric_limits<int>::max()))
            return "maxCalls: provide a positive integer within the call limit range";
        return "";
    }
    return "unknown command";
}

std::string commandsReply(const RpcRequest& req, bool offered, bool offerMockEngine)
{
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "commands");
    writeIdField(w, req);
    w.kvRaw("at", "{\"frontier\":{}}").key("commands").beginArray();
    for (const auto& c : kCommands) w.beginObject().kv("id", c.id).kv("class", "steer").kv("label", c.label).kvBool("available", offered).endObject();
    if (offerMockEngine) for (const auto& c : kMockEngineCommands)
        w.beginObject().kv("id", c.id).kv("class", "steer").kv("label", c.label).kvBool("available", true).endObject();
    w.endArray().endObject();
    return w.take();
}

std::string prepareReply(const RpcRequest& req, const PortalAct* act, std::string_view state)
{
    if (!act || !*act) return rpcError(req, "not-offered", "command", "this portal has no daemon to control");
    if (!knownCommand(req.command)) return rpcError(req, "not-found", "command", "unknown command");
    if (!safeName(req.requestId)) return rpcError(req, "bad-request", "requestId", "a request name of 1 to 64 letters, digits, - _ .");
    const auto fields = parseControlFields(req.requestRaw);
    if (!fields) return rpcError(req, "bad-request", "request", "expected a request object");
    if (const std::string why = controlProblem(req.command, *fields); !why.empty()) return rpcError(req, "bad-request", "request", why);
    const auto* mock = mockEngineCommand(req.command);
    if (mock && !mockOwnerControls(state, fields->workflow))
        return rpcError(req, "not-offered", "workflow", "mock owner controls are unavailable for this run");

    std::string token;
    {
        std::lock_guard lock(gPendingMutex);
        const auto now = std::chrono::steady_clock::now();
        std::erase_if(gPending, [&](const auto& kv) { return !kv.second.executing && now - kv.second.at > std::chrono::minutes(10); });
        if (gPending.size() >= 64 && !gPending.contains(req.requestId)) return rpcError(req, "busy", "requestId", "too many commands waiting; try again shortly");
        auto& p = gPending[req.requestId];
        if (p.executing) return rpcError(req, "busy", "requestId", "that request is in progress");
        if (p.done) return rpcError(req, "conflict", "requestId", "that request name was already used");
        token = randomToken();
        p = Pending{.command = std::string{req.command}, .request = req.requestRaw, .token = token, .reply = {}, .done = false, .at = now};
    }
    json::Writer show;
    show.beginObject();
    if (req.command == "run.start") show.kv("request", fields->text).kv("agent", fields->agent.empty() ? "mock" : fields->agent);
    else if (mock) {
        show.kv("run", fields->workflow).kv("authorization", "Separate mock daemon approval required");
        if (req.command != "engine.disarm") show.kv("engine", fields->engine);
        if (req.command == "engine.arm") show.kv("data class", "synthetic").kv("maximum calls", fields->maxCalls);
    } else if (req.command == "run.cancel") show.kv("run", fields->workflow);
    else {
        show.kv("run", fields->workflow).kv("request", fields->rid).kv("answer", fields->answer);
        if (!fields->resolution.empty()) show.kv("resolution", fields->resolution);   // what the answer decides is confirmed with it (an uphold charges attempts)
    }
    show.endObject();
    const std::string title = mock ? std::string{mock->label} + "?" : req.command == "run.start" ? (fields->agent == "llm" ? "Start a run on the local model?" : "Start a run?")
                        : req.command == "run.cancel" ? "Cancel this run?" : "Send this answer?";
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "prepare");
    writeIdField(w, req);
    w.kvRaw("at", "{\"frontier\":{}}").kv("confirmation", token).key("summary").beginObject().kv("title", title).kvRaw("show", show.view()).endObject().endObject();
    return w.take();
}

std::string runReply(const RpcRequest& req, const PortalAct* act, std::string_view state)
{
    if (!act || !*act) return rpcError(req, "not-offered", "command", "this portal has no daemon to control");
    Pending job;
    std::optional<ControlFields> fields;
    {
        std::lock_guard lock(gPendingMutex);
        const auto it = gPending.find(req.requestId);
        if (it == gPending.end()) return rpcError(req, "not-found", "requestId", "nothing prepared under that name");
        if (it->second.token != req.confirmation) return rpcError(req, "bad-confirmation", "confirmation", "not the confirmation given for this request");
        if (it->second.done) return it->second.reply;   // asked again after a lost answer: the same answer, nothing done twice
        if (it->second.executing) return rpcError(req, "busy", "requestId", "that request is in progress");
        if (std::chrono::steady_clock::now() - it->second.at > std::chrono::minutes(10)) {
            gPending.erase(it);
            return rpcError(req, "expired", "requestId", "prepare the command again");
        }
        job = it->second;
        fields = parseControlFields(job.request);
        if (!fields) return rpcError(req, "bad-request", "request", "expected a request object");
        if (mockEngineCommand(job.command) && !mockOwnerControls(state, fields->workflow))
            return rpcError(req, "not-offered", "workflow", "mock owner controls are unavailable for this run");
        it->second.executing = true;
    }
    std::string daemon;
    if (job.command == "run.cancel") daemon = (*act)("workflowCancel", fields->workflow, "{}");
    else if (job.command == "inbox.answer") {
        json::Writer spec;
        spec.beginObject().kv("rid", fields->rid).kv("answer", fields->answer).kv("resolution", fields->resolution).kv("by", "user").endObject();
        daemon = (*act)("requestAnswer", fields->workflow, spec.take());
    } else if (mockEngineCommand(job.command)) {
        json::Writer spec;
        spec.beginObject();
        if (job.command != "engine.disarm") spec.kv("engine", fields->engine);
        if (job.command == "engine.arm") spec.kv("maxCalls", fields->maxCalls);
        spec.endObject();
        daemon = (*act)(job.command, fields->workflow, spec.take());
    } else {
        json::Writer spec;
        spec.beginObject().kv("text", fields->text).kv("agent", fields->agent.empty() ? "mock" : fields->agent).endObject();
        daemon = (*act)("start", "", spec.take());
    }
    bool ok = false;
    std::string why = "the daemon did not answer";
    try {
        json::withObject(daemon, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                if (k == "ok") ok = f.value().get_bool();
                else if (k == "error") why = json::toString(f.value());
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    std::string reply;
    if (!ok) reply = rpcError(req, "refused", "command", why);   // a refusal is not kept: the reader may correct and ask again under a new name
    else {
        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "run");
        writeIdField(w, req);
        w.kvRaw("at", "{\"frontier\":{}}").kvRaw("result", daemon).endObject();
        reply = w.take();
    }
    std::lock_guard lock(gPendingMutex);
    if (const auto it = gPending.find(req.requestId); it != gPending.end()) {
        if (ok) { it->second.executing = false; it->second.done = true; it->second.reply = reply; }
        else gPending.erase(it);
    }
    return reply;
}

// ---- Ephemeral local presence (`presence@1`, Front Door F4 / SQ6): never written to any durable store (R-PIN-13). ----
std::mutex gPresenceMutex;
std::map<std::string, sub0canvas::PresenceTable> gPresence;

std::int64_t epochSeconds(const RpcRequest& req)
{
    if (req.nowOverride) return *req.nowOverride;
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string scopeReply(const RpcRequest& req)
{
    constexpr std::size_t kMaxText = 4000;
    if (req.text.empty() || req.text.size() > kMaxText) return rpcError(req, "bad-request", "text", "text: 1 to 4000 characters");
    const TriageResult t = triage(req.text);
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "scope");
    writeIdField(w, req);
    w.kvRaw("at", "{\"frontier\":{}}").kvRaw("triage", t.toJson()).endObject();
    return w.take();
}

std::string presenceReply(const RpcRequest& req)
{
    if (req.source == "archive") return rpcError(req, "not-offered", "source", "presence is disabled in archive mode");
    if (!safeName(req.session)) return rpcError(req, "bad-request", "session", "session: 1 to 64 safe characters");
    const std::string actor = req.actor.empty() ? "person/local" : req.actor;
    const std::string doc = req.document.empty() ? "_global" : req.document;
    constexpr std::int64_t kMaxLine = 1 << 30;
    if (req.from < 0 || req.from > kMaxLine || req.to < 0 || req.to > kMaxLine || (req.to != 0 && (req.from == 0 || req.to < req.from))) {
        return rpcError(req, "bad-request", "from", "lines from 1, or neither for the whole file");
    }
    const std::int64_t nowSec = epochSeconds(req);
    std::int64_t expires = 0;
    {
        std::lock_guard lock(gPresenceMutex);
        auto& table = gPresence[doc];
        if (req.path.empty()) table.withdraw(req.session);
        else expires = table.put(req.session, {{"squad", actor}, req.path, static_cast<int>(req.from), static_cast<int>(req.to)}, req.ttl, nowSec);
    }
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "presence");
    writeIdField(w, req);
    w.kvRaw("at", "{\"frontier\":{}}").kv("kind", sub0canvas::kPresenceKind).kv("document", doc);
    if (!req.path.empty()) w.kv("expires", expires);
    else w.kvBool("withdrawn", true);
    w.endObject();
    return w.take();
}

std::string pageForLayer(std::string_view layer)
{
    if (layer == "runs" || layer == "settings") return "sub0squad/runs";
    if (layer == "orchestration") return "sub0squad/work";
    if (layer == "concerns" || layer == "findings" || layer == "issues" || layer == "review" || layer == "harness") return "sub0squad/attention";   // harness: the developer option's reports
    return "sub0squad/workers";
}

/// What a request's key names: the run it is of, and the key within that run.
struct RunItem
{
    std::string run;
    const sub0canvas::Store* store = nullptr;
    std::string key;
    const sub0canvas::StoredItem* item = nullptr;
};

/// The run a request names: its `workflow`, or its `document` when that is a run's id; empty when it names none.
std::string runOfRequest(const RpcRequest& req, const RunStores& runs)
{
    if (!req.workflow.empty()) return req.workflow;
    return runs.contains(req.document) ? req.document : std::string{};
}

/// Splits a request's key into its run and the key there. A key says its run (`<run>/<key>`) or the request does; one that says neither is answered only
/// when there is a single run, because the same key in another run is another item.
std::expected<RunItem, std::string> runItemOf(const RpcRequest& req, const RunStores& runs)
{
    RunItem out{.run = runOfRequest(req, runs), .key = req.key};
    if (out.run.empty()) {
        const std::string head = req.key.substr(0, req.key.find('/'));
        if (runs.contains(head)) out.run = head;
        else if (runs.size() == 1) out.run = runs.begin()->first;
        else return std::unexpected("name the run: <run>/<key>, or the workflow member");
    }
    if (out.key.starts_with(out.run + "/")) out.key.erase(0, out.run.size() + 1);
    if (const auto it = runs.find(out.run); it != runs.end()) {
        out.store = it->second.get();
        out.item = out.store->state().find(out.key);
    }
    return out;
}

std::string resolveReply(const RpcRequest& req, const RunStores& runs, std::string_view atRaw)
{
    if (req.key.empty()) return rpcError(req, "bad-request", "key", "resolve requires a key");
    const auto named = runItemOf(req, runs);
    if (!named) return rpcError(req, "bad-request", "workflow", named.error());
    const sub0canvas::StoredItem* item = named->item;
    if (!item || (!req.layer.empty() && item->item.layer != req.layer)) {
        return rpcError(req, "not-found", "key", "item not found in store");
    }
    const std::string key = qualifiedKey(named->run, named->key);
    const std::string page = pageForLayer(item->item.layer);
    std::string route = "?doc=" + named->run + "&page=" + page + "&layer=" + item->item.layer + "&key=" + key;
    if (req.source == "archive") route += "&archive=1";

    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "resolve");
    writeIdField(w, req);
    w.kvRaw("at", atRaw).kv("key", key).kv("layer", item->item.layer).kv("kind", item->item.kind)
        .kv("title", item->item.title).kv("document", named->run).kv("page", page).kv("route", route);
    w.key("anchors").beginArray();
    for (const auto& a : item->item.anchors) {
        w.beginObject().kv("path", a.path).kv("line", a.line).kv("blockId", a.blockId).endObject();
    }
    w.endArray().key("links").beginArray();
    for (const auto& lk : item->links) {
        const sub0canvas::StoredItem* target = named->store->state().find(lk.key);
        w.beginObject().kv("kind", lk.kind).kv("key", qualifiedKey(named->run, lk.key));
        if (target) {
            w.kv("layer", target->item.layer).kv("title", target->item.title).kv("page", pageForLayer(target->item.layer));
        }
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

bool isSafeNodeId(std::string_view s)
{
    if (s.empty() || s.size() > 128) return false;
    if (s.find("..") != std::string_view::npos) return false;
    return std::ranges::all_of(s, [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.';
    });
}

bool isValidJson(std::string_view text)
{
    if (text.empty()) return false;
    try {
        simdjson::dom::parser parser;
        simdjson::padded_string padded{text};
        simdjson::dom::element el;
        return parser.parse(padded).get(el) == simdjson::SUCCESS;
    } catch (const simdjson::simdjson_error&) {
        return false;
    }
}

std::string excerptUtf8(const std::string& full, std::size_t maxBytes)
{
    if (full.size() <= maxBytes) return full;
    std::size_t end = maxBytes;
    while (end > 0 && (static_cast<unsigned char>(full[end]) & 0xC0u) == 0x80u) --end;
    return full.substr(0, end) + "\n... (truncated)";
}

std::string readSandboxFile(const fs::path& root, const std::string& rel)
{
    std::error_code ec;
    fs::path verified;
    if (!insideSandbox(root, rel, verified) || !fs::is_regular_file(verified, ec)) return {};
    return slurp(verified);
}

struct PlanNodeMeta
{
    std::string title, kit, goal, context, contract;
    std::vector<std::string> files, deps, acceptance;
    bool found = false;
};

PlanNodeMeta readPlanNodeMeta(const fs::path& sandbox, std::string_view nodeId)
{
    PlanNodeMeta meta;
    const std::string planText = readArtefact(sandbox, artefact::plan, {});
    if (planText.empty()) return meta;
    std::string rootKit, rootTask, rootProject;
    std::vector<std::string> rootAcceptance;
    try {
        json::withObject(planText, [&](simdjson::ondemand::object& root) {
            for (auto f : root) {
                const std::string_view k = json::keyOf(f);
                auto v = f.value();
                if (v.type().value() == simdjson::ondemand::json_type::null) continue;
                if (k == "kit") rootKit = json::toString(v);
                else if (k == "task") rootTask = json::toString(v);
                else if (k == "project") rootProject = json::toString(v);
                else if (k == "acceptance") {
                    for (auto el : v.get_array()) rootAcceptance.push_back(json::toString(el.value()));
                } else if (k == "items") {
                    for (auto itemVal : v.get_array()) {
                        std::string id, title, goal, itemKit, ctx, contract, cardGoal;
                        std::vector<std::string> files, deps, acc;
                        for (auto itf : itemVal.get_object()) {
                            const std::string_view ik = json::keyOf(itf);
                            auto iv = itf.value();
                            if (iv.type().value() == simdjson::ondemand::json_type::null) continue;
                            if (ik == "id") id = json::toString(iv);
                            else if (ik == "title") title = json::toString(iv);
                            else if (ik == "goal") goal = json::toString(iv);
                            else if (ik == "kit") itemKit = json::toString(iv);
                            else if (ik == "files") {
                                for (auto el : iv.get_array()) files.push_back(json::toString(el.value()));
                            } else if (ik == "deps") {
                                for (auto el : iv.get_array()) deps.push_back(json::toString(el.value()));
                            } else if (ik == "card" && iv.type().value() == simdjson::ondemand::json_type::object) {
                                for (auto cf : iv.get_object()) {
                                    const std::string_view ck = json::keyOf(cf);
                                    auto cv = cf.value();
                                    if (cv.type().value() == simdjson::ondemand::json_type::null) continue;
                                    if (ck == "goal") cardGoal = json::toString(cv);
                                    else if (ck == "context") ctx = json::toString(cv);
                                    else if (ck == "contract") contract = json::toString(cv);
                                    else if (ck == "acceptance") {
                                        for (auto el : cv.get_array()) acc.push_back(json::toString(el.value()));
                                    }
                                }
                            }
                        }
                        if (id == nodeId) {
                            meta.found = true;
                            meta.title = std::move(title);
                            meta.kit = std::move(itemKit);
                            meta.goal = goal.empty() ? std::move(cardGoal) : std::move(goal);
                            meta.context = std::move(ctx);
                            meta.contract = std::move(contract);
                            meta.files = std::move(files);
                            meta.deps = std::move(deps);
                            meta.acceptance = std::move(acc);
                        }
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    if (nodeId == "root" && !meta.found) {
        meta.found = true;
        meta.title = rootProject.empty() ? "root" : rootProject;
        meta.goal = rootTask;
        meta.acceptance = std::move(rootAcceptance);
    }
    if (meta.kit.empty()) meta.kit = rootKit;
    return meta;
}

std::string resolveNodeStatus(const WorkflowSource& ws, std::string_view nodeId, std::string_view stateJson, const RunStores& runs)
{
    const LiveStateSummary live = parseLiveStateSummary(stateJson);
    for (const auto& wf : live.workflows) {
        if (wf.id != ws.id) continue;
        for (const auto& it : wf.items)
            if (it.id == nodeId && it.status == "accepted" && !it.gaps.empty()) return "accepted-with-gaps";
        for (const auto& nd : wf.nodes) {
            const std::string canonical = (nd.id.empty() || nd.id == "root") ? "root" : nd.id;
            if (canonical == nodeId && !nd.state.empty()) return nd.state;
        }
        for (const auto& it : wf.items) {
            if (it.id == nodeId && !it.status.empty()) return it.status;
        }
    }
    if (const auto run = runs.find(ws.id); run != runs.end())
        if (const auto* item = run->second->state().find(nodeId))
            return !item->item.kind.empty() ? item->item.kind : std::string{sub0canvas::stateName(item->state)};
    const std::string_view nodeArg = (nodeId == "root") ? std::string_view{} : nodeId;
    if (hasAccepted(ws.sandbox, nodeArg)) return "accepted";
    return "pending";
}

/// The run a request is about: the one it names, or the only one there is. Null when it names none of several: a node id is unique only within its run.
const WorkflowSource* findWorkflowForRequest(const RpcRequest& req, const std::vector<WorkflowSource>& sources)
{
    if (req.workflow.empty()) return sources.size() == 1 ? &sources.front() : nullptr;
    const auto it = std::ranges::find(sources, req.workflow, &WorkflowSource::id);
    return it == sources.end() ? nullptr : &*it;
}

std::string nodeDetailReply(const RpcRequest& req, const std::vector<WorkflowSource>& sources, std::string_view stateJson,
                            const RunStores& runs, std::string_view atRaw)
{
    if (req.node.empty()) return rpcError(req, "bad-request", "node", "squad.nodeDetail requires a node id");
    if (!isSafeNodeId(req.node)) return rpcError(req, "bad-request", "node", "invalid node id");
    const WorkflowSource* ws = findWorkflowForRequest(req, sources);
    if (!ws) {
        if (req.workflow.empty()) return rpcError(req, "bad-request", "workflow", "squad.nodeDetail requires a workflow id");
        return rpcError(req, "not-found", "workflow", "unknown workflow");
    }

    const PlanNodeMeta meta = readPlanNodeMeta(ws->sandbox, req.node);
    const std::string status = resolveNodeStatus(*ws, req.node, stateJson, runs);

    const WorkflowLayout layout{ws->sandbox};
    const std::string_view nodeArg = (req.node == "root") ? std::string_view{} : std::string_view{req.node};
    const fs::path nDir = layout.nodeDir(nodeArg);
    std::vector<std::pair<int, fs::path>> passDirs;
    std::error_code ec;
    if (fs::is_directory(nDir, ec)) {
        for (const auto& entry : fs::directory_iterator(nDir, fs::directory_options::skip_permission_denied, ec)) {
            if (!entry.is_directory(ec)) continue;
            const int attempt = WorkflowLayout::passOfDirName(entry.path().filename().string());
            if (attempt > 0) passDirs.emplace_back(attempt, entry.path());
        }
        std::sort(passDirs.begin(), passDirs.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    }

    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "squad.nodeDetail");
    writeIdField(w, req);
    w.kvRaw("at", atRaw).kv("workflow", ws->id).kv("node", req.node).kv("title", meta.title)
        .kv("kit", meta.kit).kv("status", status);
    w.key("files").beginArray();
    for (const auto& f : meta.files) w.str(f);
    w.endArray().key("deps").beginArray();
    for (const auto& d : meta.deps) w.str(d);
    w.endArray().key("card").beginObject()
        .kv("goal", meta.goal).kv("context", meta.context).kv("contract", meta.contract)
        .key("acceptance").beginArray();
    for (const auto& a : meta.acceptance) w.str(a);
    w.endArray().endObject().key("passes").beginArray();
    const RunArtefacts record = RunArtefacts::load(ws->sandbox, nodeArg);
    for (const auto& [attempt, pDir] : passDirs) {
        const ArtefactPlace at{std::string{nodeArg}, attempt};
        const std::string gateText = excerptUtf8(withoutMachinePaths(record.text(artefact::gateText, at), ws->sandbox), 4096);
        const std::string failureText = readSandboxFile(pDir, "failure.json");
        const std::string verdictText = record.text(artefact::verdict, at);
        const std::string gapText = record.text(artefact::gaps, at);
        w.beginObject().kv("attempt", attempt).kv("gate", gateText);
        if (isValidJson(failureText)) w.kvRaw("failure", failureText);
        else w.key("failure").null();
        if (isValidJson(verdictText)) w.kvRaw("verdict", verdictText);
        else w.key("verdict").null();
        if (isValidJson(gapText)) w.kvRaw("gaps", gapText);
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

std::string artifactsReply(const RpcRequest& req, const std::vector<WorkflowSource>& sources, std::string_view atRaw)
{
    if (req.workflow.empty()) return rpcError(req, "bad-request", "workflow", "squad.artifacts requires a workflow id");
    const auto it = std::find_if(sources.begin(), sources.end(), [&](const WorkflowSource& ws) { return ws.id == req.workflow; });
    if (it == sources.end()) return rpcError(req, "not-found", "workflow", "unknown workflow");

    const WorkflowLayout layout{it->sandbox};
    const fs::path prodDir = layout.productDir();

    // From the run's record; the product holds only what was built, and its copy of the checks is the runner's working copy, never read here.
    const RunArtefacts record = RunArtefacts::load(it->sandbox, {});
    const auto shown = [&](const ArtefactKind& kind) { return withoutMachinePaths(record.text(kind, {}), it->sandbox); };
    const std::string driveText = excerptUtf8(shown(artefact::drive), 16384);
    const std::string validationReport = excerptUtf8(shown(artefact::validationReport), 8192);
    const std::string projectChecks = shown(artefact::projectChecks);

    std::vector<std::string> screenshots;
    std::error_code ec;
    if (fs::is_directory(prodDir, ec)) {
        for (const auto& entry : fs::directory_iterator(prodDir, fs::directory_options::skip_permission_denied, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string name = entry.path().filename().string();
            if (name == "drive.png" || (name.starts_with("drive-") && name.ends_with(".png"))) {
                screenshots.push_back(name);
            }
        }
        std::sort(screenshots.begin(), screenshots.end(), [](const std::string& a, const std::string& b) {
            if (a == "drive.png") return b != "drive.png";
            if (b == "drive.png") return false;
            return a < b;
        });
    }

    fs::path standalonePath;
    const bool hasStandalone = insideSandbox(prodDir, "standalone.html", standalonePath) && fs::is_regular_file(standalonePath, ec);

    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "squad.artifacts");
    writeIdField(w, req);
    w.kvRaw("at", atRaw).kv("workflow", it->id).kv("driveText", driveText).kv("validationReport", validationReport);
    if (isValidJson(projectChecks)) w.kvRaw("projectChecks", projectChecks);
    else w.key("projectChecks").null();
    w.key("screenshots").beginArray();
    for (const auto& shot : screenshots) w.str(shot);
    w.endArray().kvBool("hasStandalone", hasStandalone).endObject();
    return w.take();
}

}  // namespace

/// Holds one Canvas projection per run, the log of all runs' events, and the committed byte cursor of each append-only segment. Items are looked up in their own
/// run's projection, because their keys are unique only there; the log keeps no items and serves the reads that cross runs (frontier, changes, activity).
/// A replaced/truncated segment invalidates everything held; partial trailing lines wait for their newline.
struct PortalStoreCache
{
    struct Stamp
    {
        std::uintmax_t size = 0;
        fs::file_time_type modified{};
        bool operator==(const Stamp&) const = default;
    };
    struct Cursor
    {
        std::optional<Stamp> stamp;
        std::uintmax_t consumed = 0;
        std::string boundary;
    };
    using Segment = std::pair<std::string, fs::path>;

    RunStores runs;
    std::unique_ptr<sub0canvas::Store> log;
    std::map<Segment, Cursor> cursors;

    [[nodiscard]] static std::unique_ptr<sub0canvas::Store> makeStore(sub0canvas::ReducerRegistry registry)
    {
        sub0canvas::StoreOptions options;
        options.registry = std::move(registry);
        return std::make_unique<sub0canvas::Store>(std::move(options));
    }

    /// Detects a rewrite at the end of the already-consumed region, including recovery of torn writes.
    [[nodiscard]] static bool boundaryMatches(const fs::path& path, const Cursor& cursor)
    {
        if (cursor.boundary.empty()) return true;
        std::ifstream in(path, std::ios::binary);
        in.seekg(static_cast<std::streamoff>(cursor.consumed - cursor.boundary.size()));
        std::string boundary(cursor.boundary.size(), '\0');
        in.read(boundary.data(), static_cast<std::streamsize>(boundary.size()));
        return in && boundary == cursor.boundary;
    }

    /// Reads just the committed suffix, preserving the namespace used by the existing provider.
    static void appendEvents(const Segment& segment, const Stamp& stamp, Cursor& cursor, std::vector<sub0canvas::Event>& events)
    {
        std::ifstream in(segment.second, std::ios::binary);
        in.seekg(static_cast<std::streamoff>(cursor.consumed));
        if (!in) return;
        std::string line;
        while (cursor.consumed < stamp.size && std::getline(in, line)) {
            if (in.eof() || cursor.consumed + line.size() + 1 > stamp.size) break;
            cursor.consumed += line.size() + 1;
            cursor.boundary = line + '\n';
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (auto ev = sub0canvas::parseEvent(line)) {
                const auto& id = segment.first;
                if (ev->writer.ns.empty()) ev->writer.ns = id;
                else if (!ev->writer.ns.starts_with(id + "/")) ev->writer.ns = id + "/" + ev->writer.ns;
                events.push_back(std::move(*ev));
            }
        }
        if (!in.bad()) cursor.stamp = stamp;
    }

    void refresh(const std::vector<WorkflowSource>& sources)
    {
        std::map<Segment, Stamp> files;
        for (const auto& source : sources) {
            for (const auto& path : runStoreEventFiles(source.sandbox / "store")) {
                std::error_code ec;
                const auto size = fs::file_size(path, ec);
                if (ec) continue;
                const auto modified = fs::last_write_time(path, ec);
                if (!ec) files.emplace(Segment{source.id, path}, Stamp{size, modified});
            }
        }
        const bool replaced = std::ranges::any_of(cursors, [&](const auto& entry) {
            const auto& [segment, cursor] = entry;
            const auto it = files.find(segment);
            if (it == files.end()) return true;
            if (!cursor.stamp || *cursor.stamp == it->second) return false;
            return it->second.size <= cursor.stamp->size || !boundaryMatches(segment.second, cursor);
        });
        if (!log || replaced) {
            cursors.clear();
            runs.clear();
            log = makeStore({});
        }
        std::erase_if(runs, [&](const auto& run) { return !std::ranges::contains(sources, run.first, &WorkflowSource::id); });
        for (const auto& source : sources)
            if (auto& store = runs[source.id]; !store) store = makeStore(fullReducerRegistry());
        std::map<std::string, std::vector<sub0canvas::Event>> deltas;
        for (const auto& [segment, stamp] : files) {
            auto& cursor = cursors[segment];
            if (!cursor.stamp || *cursor.stamp != stamp) appendEvents(segment, stamp, cursor, deltas[segment.first]);
        }
        std::vector<sub0canvas::Event> all;
        for (auto& [run, delta] : deltas) {
            all.insert(all.end(), delta.begin(), delta.end());
            runs.find(run)->second->merge(std::move(delta));
        }
        if (!all.empty()) log->merge(std::move(all));
    }
};

std::uint64_t stateSnapshotHash(std::string_view stateJson)
{
    const LiveStateSummary live = parseLiveStateSummary(stateJson);
    std::uint64_t h = 14695981039346656037ULL;
    auto addStr = [&](std::string_view s) {
        h = fnv1a(h, s);
        h = fnv1a(h, std::string_view{"\0", 1});
    };
    auto addNum = [&](std::int64_t v) {
        addStr(std::to_string(v));
    };
    addStr(live.source);
    addStr(live.parseError);
    for (const auto& wf : live.workflows) {
        addStr(wf.id);
        addStr(wf.state);
        addStr(wf.task);
        addStr(wf.taskText);
        addStr(wf.process);
        addStr(wf.note);
        addStr(wf.firstCause);
        addNum(wf.jobsActive);
        addNum(wf.openRequests);
        addNum(wf.ownerControls ? 1 : 0);
        addStr(wf.engineHealthRaw);
        addStr(wf.offMachineBudgetRaw);
        addStr(wf.requestsRaw);
        for (const auto& st : wf.stages) {
            addStr(st.name);
            addStr(st.kind);
            addStr(st.state);
            addStr(st.waitingOn);
        }
        for (const auto& nd : wf.nodes) {
            addStr(nd.id);
            addStr(nd.parent);
            addStr(nd.work);
            addStr(nd.stage);
            addStr(nd.state);
            addStr(nd.outcome);
            addStr(nd.waitingOn);
            addNum(nd.pass);
            addNum(nd.passBudget);
            addNum(nd.voidedAttempts);
            addNum(nd.rev);
            addNum(nd.stale ? 1 : 0);
            for (const auto& d : nd.deficiencies) addStr(d);
        }
        for (const auto& it : wf.items) {
            addStr(it.id);
            addStr(it.status);
            addStr(it.tier);
            addNum(it.attempts);
            addNum(it.rung.present ? 1 : 0);
            addNum(it.rung.level);
            addStr(it.rung.name);
            addStr(it.rung.engineId);
            for (const SetAside& gap : it.gaps) { addStr(gap.file); addStr(gap.name); }
        }
    }
    for (const auto& jb : live.jobs) {
        addStr(jb.id);
        addStr(jb.state);
        addStr(jb.workflow);
        addStr(jb.item);
        addStr(jb.role);
        addStr(jb.tool);
        addStr(jb.tier);
        addStr(jb.lastNote);
        addNum(jb.attempt);
        addNum(jb.run);
        addNum(jb.hasProgress ? 1 : 0);
        addNum(jb.done);
        addNum(jb.total);
        addStr(jb.phase);
        addNum(isTerminalStateStr(jb.state) ? 0 : jb.elapsedSec);
    }
    for (const auto& row : live.workRowsSig) addStr(row);
    return h;
}

std::uint64_t storeStampHash(std::string_view stateJson)
{
    std::uint64_t h = 14695981039346656037ULL;
    auto addStr = [&](std::string_view s) {
        h = fnv1a(h, s);
        h = fnv1a(h, std::string_view{"\0", 1});
    };
    auto statFile = [&](const fs::path& p, std::string_view label) {
        std::error_code ec;
        if (!fs::is_regular_file(p, ec)) return;
        const auto sz = fs::file_size(p, ec);
        if (ec) return;
        const auto mt = fs::last_write_time(p, ec);
        if (ec) return;
        addStr(label);
        addStr(std::to_string(sz));
        addStr(std::to_string(mt.time_since_epoch().count()));
    };
    for (const auto& ws : workflowSourcesFromState(stateJson)) {
        addStr(ws.id);
        const fs::path storeDir = ws.sandbox / "store";
        statFile(storeDir / "orchestration.ndjson", "orch");
        std::error_code ec;
        const fs::path segDir = storeDir / "segments";
        if (fs::is_directory(segDir, ec)) {
            std::vector<fs::path> segs;
            for (const auto& e : fs::directory_iterator(segDir, ec))
                if (e.is_regular_file(ec) && e.path().extension() == ".ndjson") segs.push_back(e.path());
            std::sort(segs.begin(), segs.end());
            for (const auto& p : segs) statFile(p, p.filename().string());
        }
        const fs::path feedsDir = storeDir / "feeds";
        statFile(feedsDir / "feeds.json", "feed-index");
        for (const auto& feed : readWorkflowFeeds(ws)) {
            if (!needsLiveFeed(feed)) continue;
            fs::path channel;
            if (!feed.thinkingFile.empty() && insideSandbox(feedsDir, feed.thinkingFile, channel)) statFile(channel, feed.thinkingFile);
            if (!feed.answerFile.empty() && insideSandbox(feedsDir, feed.answerFile, channel)) statFile(channel, feed.answerFile);
        }
    }
    return h;
}

std::vector<WorkflowSource> workflowSourcesFromState(std::string_view stateJson)
{
    std::vector<WorkflowSource> out;
    if (stateJson.empty()) return out;
    try {
        json::withObject(stateJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                if (k == "workflows") collectWorkflowsArray(f.value(), out);
                else if (k == "workSources") {
                    for (auto src : f.value().get_object()) {
                        for (auto sf : src.value().get_object()) {
                            if (json::keyOf(sf) == "workflows") collectWorkflowsArray(sf.value(), out);
                        }
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    std::sort(out.begin(), out.end(), [](const WorkflowSource& a, const WorkflowSource& b) { return a.id < b.id; });
    return out;
}

std::string handlePortalRpc(std::string_view requestBody, const std::string& stateJson, Live& live, std::size_t liveSamples,
                            const std::vector<WorkflowSource>* overrideSources, const PortalAct* act)
{
    RpcRequest req;
    try {
        json::withObject(requestBody, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                auto v = f.value();
                // A viewer sends null for what it does not have yet, such as the first page's cursor.
                if (v.type().value() == simdjson::ondemand::json_type::null) continue;
                if (k == "schema") req.schema = json::toString(v);
                else if (k == "op") req.op = json::toString(v);
                else if (k == "id") {
                    std::string_view raw = v.raw_json();
                    req.idRaw.assign(raw);
                } else if (k == "source") req.source = json::toString(v);
                else if (k == "document") req.document = json::toString(v);
                else if (k == "sequence") req.sequence = json::toString(v);
                else if (k == "frontier") req.frontier = json::toString(v);
                else if (k == "cursor") req.cursor = json::toString(v);
                else if (k == "layerVersion") req.layerVersion = json::toString(v);
                else if (k == "name") req.name = json::toString(v);
                else if (k == "selector") {
                    std::string_view raw = v.raw_json();
                    req.selectorRaw.assign(raw);
                } else if (k == "key") req.key = json::toString(v);
                else if (k == "command") req.command = json::toString(v);
                else if (k == "requestId") req.requestId = json::toString(v);
                else if (k == "confirmation") req.confirmation = json::toString(v);
                else if (k == "request") req.requestRaw = std::string{std::string_view{v.raw_json()}};
                else if (k == "session") req.session = json::toString(v);
                else if (k == "actor") req.actor = json::toString(v);
                else if (k == "path") req.path = json::toString(v);
                else if (k == "text") req.text = json::toString(v);
                else if (k == "layer") req.layer = json::toString(v);
                else if (k == "workflow" || k == "workflowId") req.workflow = json::toString(v);
                else if (k == "node" || k == "nodeId") req.node = json::toString(v);
                else if (k == "from") req.from = v.get_int64();
                else if (k == "to") req.to = v.get_int64();
                else if (k == "ttl") req.ttl = v.get_int64();
                else if (k == "now") req.nowOverride = v.get_int64();
                else if (k == "limit") req.limit = static_cast<std::size_t>(v.get_uint64());
                else if (k == "offsets") {
                    req.hasOffsets = true;
                    for (auto of : v.get_object()) {
                        const std::string_view okKey = json::keyOf(of);
                        if (okKey == "thinking") req.thinkingOffset = static_cast<std::size_t>(of.value().get_uint64());
                        else if (okKey == "answer") req.answerOffset = static_cast<std::size_t>(of.value().get_uint64());
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return rpcError(req, "bad-request", "", "expected a JSON request object");
    }

    if (req.schema != "canvas-event-provider-1") {
        return rpcError(req, "bad-request", "schema", "expected schema 'canvas-event-provider-1'");
    }
    if (req.op != "manifest" && req.op != "changes" && req.op != "document" && req.op != "state" && req.op != "live" &&
        req.op != "transcript" && req.op != "commands" && req.op != "prepare" && req.op != "run" && req.op != "scope" &&
        req.op != "presence" && req.op != "peers" && req.op != "resolve" && req.op != "squad.runStatus" && req.op != "squad.nodeDetail" &&
        req.op != "squad.artifacts") {
        return rpcError(req, "unknown-op", "op",
                        "unsupported operation; expected manifest, changes, document, state, live, transcript, commands, prepare, run, scope, presence, peers, resolve, squad.runStatus, squad.nodeDetail, or squad.artifacts");
    }
    const bool isArchive = (req.source == "archive");
    const bool offered = !isArchive && act && *act;
    if (req.op == "commands") return commandsReply(req, offered, offered && mockOwnerControls(stateJson));
    if (req.op == "prepare") return isArchive ? rpcError(req, "not-offered", "source", "archive mode is read-only") : prepareReply(req, act, stateJson);
    if (req.op == "run") return isArchive ? rpcError(req, "not-offered", "source", "archive mode is read-only") : runReply(req, act, stateJson);
    if (req.op == "scope") return scopeReply(req);
    if (req.op == "presence") return presenceReply(req);
    // The Squad controls and inspector navigation only need the sampled workflow/job state.
    // They do not consume Canvas items or a frontier, and must remain responsive during replay.
    if (req.op == "squad.runStatus") {
        const auto status = runControlsJson(stateJson);
        if (!status) return rpcError(req, "not-available", "status", status.error());
        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", req.op);
        writeIdField(w, req);
        w.kvRaw("status", *status).endObject();
        return w.take();
    }

    const std::vector<WorkflowSource> sources = overrideSources ? *overrideSources : workflowSourcesFromState(stateJson);

    // Reuse the reduced view across RPCs and merge only committed events appended since the previous request.
    std::lock_guard providerLock(live.providerMutex);
    if (!live.providerStore) live.providerStore = std::make_shared<PortalStoreCache>();
    live.providerStore->refresh(sources);
    const RunStores& runs = live.providerStore->runs;
    const sub0canvas::Store& log = *live.providerStore->log;
    std::vector<FeedEntry> allFeeds;
    if (req.op == "manifest" || req.op == "changes" || req.op == "live") {
        for (const auto& ws : sources) {
            auto feeds = readWorkflowFeeds(ws);
            allFeeds.insert(allFeeds.end(), std::make_move_iterator(feeds.begin()), std::make_move_iterator(feeds.end()));
        }
    }

    const sub0canvas::QueryDocument qDoc(nullptr, &log);
    // The viewer returns the store's full writer frontier on every changes request.
    // Large workflows need the same request budget as the portal transport.
    sub0canvas::QueryPolicy queryPolicy;
    queryPolicy.maxRequestBytes = kPortalRequestBytes;
    const sub0canvas::QueryServer qServer(qDoc, queryPolicy);

    const auto currentAtRaw = [&]() -> std::string {
        const std::string infoReply = qServer.handle("{\"op\":\"info\"}");
        std::string atRaw = "{\"frontier\":{}}";
        try {
            json::withObject(infoReply, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "at") atRaw = std::string{std::string_view{f.value().raw_json()}};
            });
        } catch (const simdjson::simdjson_error&) {}
        return atRaw;
    };

    // Handle `peers` (F4 / SQ6): ephemeral local presence (`presence@1`) + live write claims from the runs' stores.
    if (req.op == "peers") {
        const std::int64_t nowSec = epochSeconds(req);
        const std::string doc = req.document.empty() ? "_global" : req.document;
        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "peers");
        writeIdField(w, req);
        w.kvRaw("at", currentAtRaw()).key("peers").beginArray();
        if (!isArchive) {
            std::lock_guard lock(gPresenceMutex);
            auto emitPresence = [&](const std::string& docKey, sub0canvas::PresenceTable& tbl) {
                for (const auto& entry : tbl.others(req.session, nowSec)) {
                    if (!req.path.empty() && entry.path != req.path) continue;
                    w.beginObject().kv("actor", entry.actor.writer).kv("source", "presence").kv("kind", sub0canvas::kPresenceKind)
                        .kv("document", docKey).kv("path", entry.path);
                    if (entry.from != 0) w.kv("from", entry.from).kv("to", entry.to == 0 ? entry.from : entry.to);
                    w.kv("expires", static_cast<std::int64_t>(entry.expires)).endObject();
                }
            };
            if (!req.document.empty()) {
                if (auto it = gPresence.find(doc); it != gPresence.end()) emitPresence(it->first, it->second);
            } else {
                for (auto& [docKey, tbl] : gPresence) emitPresence(docKey, tbl);
            }
        }
        const std::string only = runOfRequest(req, runs);
        for (const auto& [run, store] : runs) {
            if (!only.empty() && run != only) continue;
            for (const auto& claim : sub0canvas::liveClaims(*store, nowSec)) {
                const std::string in = claim.kind == sub0canvas::TargetKind::file ? claim.target
                                       : claim.kind == sub0canvas::TargetKind::region ? claim.target.substr(0, claim.target.find('#'))
                                       : claim.path;
                if (!req.path.empty() && in != req.path) continue;
                w.beginObject().kv("actor", claim.holder.writer).kv("source", "claim")
                    .kv("kind", sub0canvas::targetKindName(claim.kind)).kv("document", run).kv("target", claim.target);
                if (!in.empty()) w.kv("path", in);
                w.kv("mode", claim.mode).kv("expires", static_cast<std::int64_t>(claim.expires)).endObject();
            }
        }
        w.endArray().endObject();
        return w.take();
    }

    // Handle `resolve` (F5 / SQ7): cross-layer deep-link lookup.
    if (req.op == "resolve") return resolveReply(req, runs, currentAtRaw());

    // Handle read-only Work Graph inspector RPCs (`squad.nodeDetail`, `squad.artifacts`).
    if (req.op == "squad.nodeDetail") return nodeDetailReply(req, sources, stateJson, runs, currentAtRaw());
    if (req.op == "squad.artifacts") return artifactsReply(req, sources, currentAtRaw());

    // Handle `document` snapshot requests directly against workflow sandbox/product.
    if (req.op == "document" && req.document == kOverviewDocument) {
        const std::string turn = overviewTurn(runs, stateJson);
        const std::string seq = overviewSequence(turn);
        if (!req.sequence.empty() && req.sequence != seq)
            return rpcError(req, "gone", "sequence", "the requested snapshot sequence is no longer current");
        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "document");
        writeIdField(w, req);
        w.kvRaw("at", currentAtRaw()).kv("document", kOverviewDocument).kv("sequence", seq).key("entries").beginArray();
        w.beginObject().kv("path", "layers/turn-1.json").kv("text", turn).endObject();
        w.endArray().endObject();
        return w.take();
    }
    if (req.op == "document") {
        const auto it = std::find_if(sources.begin(), sources.end(), [&](const WorkflowSource& ws) { return ws.id == req.document; });
        if (it == sources.end()) return rpcError(req, "gone", "document", "unknown workflow document");
        std::vector<std::pair<std::string, std::string>> files;
        std::string seq;
        collectProjectFiles(it->sandbox, files, seq);
        if (!req.sequence.empty() && req.sequence != seq) {
            return rpcError(req, "gone", "sequence", "the requested snapshot sequence is no longer current");
        }
        const std::string infoReply = qServer.handle("{\"op\":\"info\"}");
        std::string atRaw = "{\"frontier\":{}}";
        try {
            json::withObject(infoReply, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "at") atRaw = std::string{std::string_view{f.value().raw_json()}};
            });
        } catch (const simdjson::simdjson_error&) {}
        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "document");
        writeIdField(w, req);
        w.kvRaw("at", atRaw).kv("document", it->id).kv("sequence", seq).key("entries").beginArray();
        for (const auto& [rel, text] : files) w.beginObject().kv("path", rel).kv("text", text).endObject();
        w.endArray().endObject();
        return w.take();
    }

    // Handle `live` streaming text feeds (disabled in archive mode).
    if (req.op == "live") {
        if (isArchive) return rpcError(req, "not-found", "source", "live feeds are unavailable in archive mode");
        if (req.key.empty()) return rpcError(req, "bad-request", "key", "live requires a key");
        const auto named = runItemOf(req, runs);
        if (!named) return rpcError(req, "bad-request", "workflow", named.error());
        const auto fit = std::ranges::find_if(allFeeds, [&](const FeedEntry& e) { return e.workflowId == named->run && e.key == named->key; });
        if (fit == allFeeds.end()) return rpcError(req, "not-found", "key", "live text feed unavailable");
        const fs::path feedsDir = fit->storeDir / "feeds";
        fs::path tf, af;
        std::string tText, aText;
        if (!fit->thinkingFile.empty() && insideSandbox(feedsDir, fit->thinkingFile, tf)) tText = slurp(tf);
        if (!fit->answerFile.empty() && insideSandbox(feedsDir, fit->answerFile, af)) aText = slurp(af);
        const SlicedChunk tSlice = fit->thinkingFile.empty() ? SlicedChunk{} : sliceUtf8Page(tText, req.thinkingOffset);
        const SlicedChunk aSlice = fit->answerFile.empty() ? SlicedChunk{} : sliceUtf8Page(aText, req.answerOffset);

        const std::string infoReply = qServer.handle("{\"op\":\"info\"}");
        std::string atRaw = "{\"frontier\":{}}";
        try {
            json::withObject(infoReply, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "at") atRaw = std::string{std::string_view{f.value().raw_json()}};
            });
        } catch (const simdjson::simdjson_error&) {}

        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "live");
        writeIdField(w, req);
        w.kvRaw("at", atRaw).kv("key", req.key).kv("phase", fit->phase.empty() ? "waiting" : fit->phase);
        writeSlicedChannel(w, "thinking", tSlice);
        writeSlicedChannel(w, "answer", aSlice);
        if (fit->used > 0 || fit->limit > 0) {
            w.key("usage").beginObject().kv("used", static_cast<std::int64_t>(fit->used))
                .kv("limit", static_cast<std::int64_t>(fit->limit)).endObject();
        }
        if (fit->phase == "ended" && fit->hasRecord) {
            w.key("record").beginObject().kv("document", fit->recordDoc).kv("layer", fit->recordLayer)
                .kv("key", fit->recordKey == fit->key ? req.key : qualifiedKey(fit->workflowId, fit->recordKey)).endObject();
        }
        w.kvBool("more", tSlice.more || aSlice.more).endObject();
        return w.take();
    }

    // Handle saved `transcript` paged reads from verified `.bodies/<sha1>`.
    if (req.op == "transcript") {
        if (req.key.empty()) return rpcError(req, "bad-request", "key", "transcript requires a key");
        const auto named = runItemOf(req, runs);
        if (!named) return rpcError(req, "bad-request", "workflow", named.error());
        const sub0canvas::StoredItem* item = named->item;
        if (!item || item->item.layer != "control") return rpcError(req, "not-found", "key", "saved transcript not found");
        std::string thinkingId, answerId;
        extractTextIds(item->data, thinkingId, answerId);
        if (thinkingId.empty() && answerId.empty()) return rpcError(req, "not-available", "key", "transcript holds no captured bodies");

        std::optional<std::string> tBody, aBody;
        const fs::path storeDir = std::ranges::find(sources, named->run, &WorkflowSource::id)->sandbox / "store";
        if (!thinkingId.empty()) tBody = readBody(storeDir, thinkingId);
        if (!answerId.empty()) aBody = readBody(storeDir, answerId);
        if (!thinkingId.empty() && !tBody) return rpcError(req, "not-available", "thinking", "thinking body missing or damaged");
        if (!answerId.empty() && !aBody) return rpcError(req, "not-available", "answer", "answer body missing or damaged");

        const SlicedChunk tSlice = tBody ? sliceUtf8Page(*tBody, req.thinkingOffset) : SlicedChunk{};
        const SlicedChunk aSlice = aBody ? sliceUtf8Page(*aBody, req.answerOffset) : SlicedChunk{};
        const std::string version = thinkingId + ":" + answerId;

        const std::string infoReply = qServer.handle("{\"op\":\"info\"}");
        std::string atRaw = "{\"frontier\":{}}";
        try {
            json::withObject(infoReply, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "at") atRaw = std::string{std::string_view{f.value().raw_json()}};
            });
        } catch (const simdjson::simdjson_error&) {}

        json::Writer w;
        w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "transcript");
        writeIdField(w, req);
        w.kvRaw("at", atRaw).kv("key", req.key).kv("title", item->item.title).kv("version", version);
        if (req.hasOffsets) {
            writeSlicedChannel(w, "thinking", tSlice);
            writeSlicedChannel(w, "answer", aSlice);
            w.kvBool("more", tSlice.more || aSlice.more);
        }
        w.endObject();
        return w.take();
    }

    // Handle `state`: `activity` or `runs`.
    if (req.op == "state") {
        if (req.name == "runs") {
            const std::string infoReply = qServer.handle("{\"op\":\"info\"}");
            std::string atRaw = "{\"frontier\":{}}";
            try {
                json::withObject(infoReply, [&](simdjson::ondemand::object& obj) {
                    for (auto f : obj) if (json::keyOf(f) == "at") atRaw = std::string{std::string_view{f.value().raw_json()}};
                });
            } catch (const simdjson::simdjson_error&) {}

            sub0canvas::Query rq;
            rq.layers.insert("runs");
            rq.hiddenTagPrefixes.clear();
            std::uint64_t rev = 0;
            { std::lock_guard lock(live.m); rev = live.revision; }
            json::Writer w;
            w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "state");
            writeIdField(w, req);
            w.kvRaw("at", atRaw).kv("name", "runs").kv("revision", static_cast<std::int64_t>(rev)).key("runs").beginArray();
            for (const auto& [run, store] : runs) for (const auto* ri : store->items(rq)) {
                w.beginObject().kv("id", ri->item.key).kv("state", ri->item.kind).kv("title", ri->item.title)
                    .kv("detail", ri->item.detail);
                if (!ri->data.empty()) w.kvRaw("data", ri->data);
                w.endObject();
            }
            w.endArray().kvRaw("telemetry", liveJson(live, liveSamples)).kvRaw("status", stateJson.empty() ? "{}" : stateJson).endObject();
            return w.take();
        }
        if (req.name != "activity") return rpcError(req, "not-found", "name", "state offers activity or runs");

        json::Writer qw;
        qw.beginObject().kv("op", "activity");
        if (!req.selectorRaw.empty()) qw.kvRaw("selector", req.selectorRaw);
        if (req.limit) qw.kv("limit", static_cast<std::int64_t>(*req.limit));
        qw.endObject();
        const std::string qReply = qServer.handle(qw.view());

        json::Writer out;
        out.beginObject().kv("schema", "canvas-event-provider-1").kv("op", "state");
        writeIdField(out, req);
        try {
            json::withObject(qReply, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string_view k = json::keyOf(f);
                    if (k == "op" || k == "schema" || k == "id") continue;
                    out.kvRaw(k, std::string_view{f.value().raw_json()});
                }
            });
        } catch (const simdjson::simdjson_error&) {}
        out.endObject();
        return out.take();
    }

    // Handle `manifest` and `changes`.
    json::Writer qw;
    qw.beginObject().kv("op", req.op == "manifest" ? "info" : "events");
    if (req.op == "changes") {
        qw.kv("source", "store");
        if (!req.frontier.empty()) qw.kvRaw("frontier", req.frontier);
        if (req.limit) qw.kv("limit", static_cast<std::int64_t>(*req.limit));
        if (!req.cursor.empty()) qw.kv("cursor", req.cursor);
    }
    qw.endObject();
    const std::string qReply = qServer.handle(qw.view());

    bool hasNext = false;
    bool qOk = true;
    std::string frontierJson = log.frontier().toJson();

    json::Writer out;
    out.beginObject().kv("schema", "canvas-event-provider-1").kv("op", req.op);
    writeIdField(out, req);
    try {
        json::withObject(qReply, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                if (k == "op" || k == "schema" || k == "id") continue;
                const std::string_view raw = f.value().raw_json();
                if (k == "ok") {
                    qOk = f.value().get_bool();
                    out.kvRaw(k, raw);
                } else if (req.op == "manifest" && k != "at" && k != "error") {
                    continue;
                } else if (k == "frontier") {
                    if (f.value().type().value() == simdjson::ondemand::json_type::object) {
                        out.kv("frontier", raw);
                        frontierJson.assign(raw);
                    } else {
                        out.kvRaw("frontier", raw);
                    }
                } else if (k == "next") {
                    hasNext = (raw != "null");
                    out.kvRaw(k, raw);
                } else {
                    out.kvRaw(k, raw);
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return rpcError(req, "not-available", "", "failed to query store");
    }

    if (!qOk) {
        out.endObject();
        return out.take();
    }
    if (req.op == "manifest") out.kv("frontier", frontierJson);
    if (req.op == "changes" && !hasNext) out.key("next").null();

    if (req.op == "manifest" || (req.op == "changes" && !hasNext)) {
        // Product files are not listed: they hold no turn, so the viewer can draw nothing of them, and two runs' files share paths. `document` still serves them by id.
        out.key("documents").beginArray();
        out.beginObject().kv("id", kOverviewDocument).kv("sequence", overviewSequence(overviewTurn(runs, stateJson))).endObject();
        out.endArray().key("feeds").beginArray();
        if (!isArchive) {
            for (const auto& fe : allFeeds) {
                if (!needsLiveFeed(fe)) continue;
                out.beginObject().kv("kind", "text@1").kv("key", qualifiedKey(fe.workflowId, fe.key)).kv("label", fe.workflowId + ": " + fe.label).endObject();
            }
        }
        out.endArray();
        if (req.op == "manifest") {
            out.key("extensions").beginArray().raw(squadExtensionJson()).endArray();
        }
    }

    out.endObject();
    return out.take();
}

}  // namespace sub0squad::portal
