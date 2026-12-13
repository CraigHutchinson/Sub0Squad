#include "portal_provider.hpp"

#include "json_util.hpp"
#include "sub0canvas/query.hpp"
#include "sub0squad/portal.hpp"
#include "sub0squad/run_store.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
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
    const fs::path projRoot = sandbox / "project";
    std::error_code ec;
    if (!fs::is_directory(projRoot, ec)) return;

    std::vector<std::string> rels;
    for (const auto& entry : fs::recursive_directory_iterator(projRoot, fs::directory_options::skip_permission_denied, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        const fs::path rel = fs::relative(entry.path(), projRoot, ec);
        if (ec || rel.empty()) continue;
        fs::path verified;
        if (insideSandbox(projRoot, rel.generic_string(), verified)) rels.push_back(rel.generic_string());
    }
    std::sort(rels.begin(), rels.end());

    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto& rel : rels) {
        fs::path verified;
        if (!insideSandbox(projRoot, rel, verified)) continue;
        std::string body = slurp(verified);
        hash = fnv1a(hash, rel);
        hash = fnv1a(hash, body);
        filesOut.emplace_back(rel, std::move(body));
        if (filesOut.size() >= 128) break;
    }
    seqOut = "s-" + hexDigest64(hash);
}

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
// is one of the three below, forwarded to the daemon's own control socket by the `act` callback.

struct CommandInfo { std::string_view id, label; };
constexpr CommandInfo kCommands[] = {
    {"run.start", "Start a run"},
    {"run.cancel", "Cancel a run"},
    {"inbox.answer", "Answer an inbox request"},
};

struct Pending
{
    std::string command, request, token, reply;
    bool done = false;
    std::chrono::steady_clock::time_point at;
};
std::mutex gPendingMutex;
std::map<std::string, Pending> gPending;

bool knownCommand(std::string_view id) { return std::ranges::any_of(kCommands, [&](const CommandInfo& c) { return c.id == id; }); }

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
struct ControlFields { std::string workflow, rid, answer, resolution, text, agent; };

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
    return "unknown command";
}

std::string commandsReply(const RpcRequest& req, bool offered)
{
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "commands");
    writeIdField(w, req);
    w.kvRaw("at", "{\"frontier\":{}}").key("commands").beginArray();
    for (const auto& c : kCommands) w.beginObject().kv("id", c.id).kv("class", "steer").kv("label", c.label).kvBool("available", offered).endObject();
    w.endArray().endObject();
    return w.take();
}

std::string prepareReply(const RpcRequest& req, const PortalAct* act)
{
    if (!act || !*act) return rpcError(req, "not-offered", "command", "this portal has no daemon to control");
    if (!knownCommand(req.command)) return rpcError(req, "not-found", "command", "unknown command");
    if (!safeName(req.requestId)) return rpcError(req, "bad-request", "requestId", "a request name of 1 to 64 letters, digits, - _ .");
    const auto fields = parseControlFields(req.requestRaw);
    if (!fields) return rpcError(req, "bad-request", "request", "expected a request object");
    if (const std::string why = controlProblem(req.command, *fields); !why.empty()) return rpcError(req, "bad-request", "request", why);

    std::string token;
    {
        std::lock_guard lock(gPendingMutex);
        const auto now = std::chrono::steady_clock::now();
        std::erase_if(gPending, [&](const auto& kv) { return now - kv.second.at > std::chrono::minutes(10); });
        if (gPending.size() >= 64 && !gPending.contains(req.requestId)) return rpcError(req, "busy", "requestId", "too many commands waiting; try again shortly");
        auto& p = gPending[req.requestId];
        if (p.done) return rpcError(req, "conflict", "requestId", "that request name was already used");
        token = randomToken();
        p = Pending{.command = std::string{req.command}, .request = req.requestRaw, .token = token, .reply = {}, .done = false, .at = now};
    }
    json::Writer show;
    show.beginObject();
    if (req.command == "run.start") show.kv("request", fields->text).kv("agent", fields->agent.empty() ? "mock" : fields->agent);
    else if (req.command == "run.cancel") show.kv("run", fields->workflow);
    else show.kv("run", fields->workflow).kv("request", fields->rid).kv("answer", fields->answer);
    show.endObject();
    const char* title = req.command == "run.start" ? (fields->agent == "llm" ? "Start a run on the local model?" : "Start a run?")
                        : req.command == "run.cancel" ? "Cancel this run?" : "Send this answer?";
    json::Writer w;
    w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "prepare");
    writeIdField(w, req);
    w.kvRaw("at", "{\"frontier\":{}}").kv("confirmation", token).key("summary").beginObject().kv("title", title).kvRaw("show", show.view()).endObject().endObject();
    return w.take();
}

std::string runReply(const RpcRequest& req, const PortalAct* act)
{
    if (!act || !*act) return rpcError(req, "not-offered", "command", "this portal has no daemon to control");
    Pending job;
    {
        std::lock_guard lock(gPendingMutex);
        const auto it = gPending.find(req.requestId);
        if (it == gPending.end()) return rpcError(req, "not-found", "requestId", "nothing prepared under that name");
        if (it->second.token != req.confirmation) return rpcError(req, "bad-confirmation", "confirmation", "not the confirmation given for this request");
        if (it->second.done) return it->second.reply;   // asked again after a lost answer: the same answer, nothing done twice
        job = it->second;
    }
    const auto fields = parseControlFields(job.request);
    if (!fields) return rpcError(req, "bad-request", "request", "expected a request object");
    std::string daemon;
    if (job.command == "run.cancel") daemon = (*act)("workflowCancel", fields->workflow, "{}");
    else if (job.command == "inbox.answer") {
        json::Writer spec;
        spec.beginObject().kv("rid", fields->rid).kv("answer", fields->answer).kv("resolution", fields->resolution).kv("by", "user").endObject();
        daemon = (*act)("requestAnswer", fields->workflow, spec.take());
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
        if (ok) { it->second.done = true; it->second.reply = reply; }
        else gPending.erase(it);
    }
    return reply;
}

}  // namespace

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
        req.op != "transcript" && req.op != "commands" && req.op != "prepare" && req.op != "run") {
        return rpcError(req, "unknown-op", "op", "unsupported operation; expected manifest, changes, document, state, live, transcript, commands, prepare, or run");
    }
    if (req.op == "commands") return commandsReply(req, act && *act);
    if (req.op == "prepare") return prepareReply(req, act);
    if (req.op == "run") return runReply(req, act);

    const std::vector<WorkflowSource> sources = overrideSources ? *overrideSources : workflowSourcesFromState(stateJson);

    // Load and merge all workflow run stores into a unified Store view.
    sub0canvas::StoreOptions storeOpts;
    storeOpts.registry = fullReducerRegistry();
    sub0canvas::Store merged(std::move(storeOpts));
    std::vector<sub0canvas::Event> allEvents;
    std::vector<FeedEntry> allFeeds;
    for (const auto& ws : sources) {
        const fs::path storeDir = ws.sandbox / "store";
        std::error_code ec;
        if (fs::is_directory(storeDir, ec)) {
            auto loaded = loadRunStore(storeDir);
            allEvents.insert(allEvents.end(), loaded.events.begin(), loaded.events.end());
        }
        auto feeds = readWorkflowFeeds(ws);
        allFeeds.insert(allFeeds.end(), std::make_move_iterator(feeds.begin()), std::make_move_iterator(feeds.end()));
    }
    if (!allEvents.empty()) merged.merge(std::move(allEvents));

    const sub0canvas::QueryDocument qDoc(nullptr, &merged);
    const sub0canvas::QueryServer qServer(qDoc);

    // Handle `document` snapshot requests directly against workflow sandbox/project.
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

    // Handle `live` streaming text feeds.
    if (req.op == "live") {
        if (req.key.empty()) return rpcError(req, "bad-request", "key", "live requires a key");
        const auto fit = std::find_if(allFeeds.begin(), allFeeds.end(), [&](const FeedEntry& e) { return e.key == req.key; });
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
        w.kvRaw("at", atRaw).kv("key", fit->key).kv("phase", fit->phase.empty() ? "waiting" : fit->phase);
        writeSlicedChannel(w, "thinking", tSlice);
        writeSlicedChannel(w, "answer", aSlice);
        if (fit->used > 0 || fit->limit > 0) {
            w.key("usage").beginObject().kv("used", static_cast<std::int64_t>(fit->used))
                .kv("limit", static_cast<std::int64_t>(fit->limit)).endObject();
        }
        if (fit->phase == "ended" && fit->hasRecord) {
            w.key("record").beginObject().kv("document", fit->recordDoc).kv("layer", fit->recordLayer)
                .kv("key", fit->recordKey).endObject();
        }
        w.kvBool("more", tSlice.more || aSlice.more).endObject();
        return w.take();
    }

    // Handle saved `transcript` paged reads from verified `.bodies/<sha1>`.
    if (req.op == "transcript") {
        if (req.key.empty()) return rpcError(req, "bad-request", "key", "transcript requires a key");
        const sub0canvas::StoredItem* item = merged.state().find(req.key);
        if (!item || item->item.layer != "control") return rpcError(req, "not-found", "key", "saved transcript not found");
        std::string thinkingId, answerId;
        extractTextIds(item->data, thinkingId, answerId);
        if (thinkingId.empty() && answerId.empty()) return rpcError(req, "not-available", "key", "transcript holds no captured bodies");

        std::optional<std::string> tBody, aBody;
        for (const auto& ws : sources) {
            const fs::path storeDir = ws.sandbox / "store";
            if (!thinkingId.empty() && !tBody) tBody = readBody(storeDir, thinkingId);
            if (!answerId.empty() && !aBody) aBody = readBody(storeDir, answerId);
        }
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
            const auto runItems = merged.items(rq);
            json::Writer w;
            w.beginObject().kv("schema", "canvas-event-provider-1").kvBool("ok", true).kv("op", "state");
            writeIdField(w, req);
            w.kvRaw("at", atRaw).kv("name", "runs").key("runs").beginArray();
            for (const auto* ri : runItems) {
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
    std::string frontierJson = merged.frontier().toJson();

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
                    hasNext = true;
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
        out.key("documents").beginArray();
        for (const auto& ws : sources) {
            std::vector<std::pair<std::string, std::string>> files;
            std::string seq;
            collectProjectFiles(ws.sandbox, files, seq);
            if (!files.empty()) out.beginObject().kv("id", ws.id).kv("sequence", seq).endObject();
        }
        out.endArray().key("feeds").beginArray();
        for (const auto& fe : allFeeds) {
            out.beginObject().kv("kind", "text@1").kv("key", fe.key).kv("label", fe.label).endObject();
        }
        out.endArray().key("extensions").beginArray().raw(squadExtensionJson()).endArray();
    }

    out.endObject();
    return out.take();
}

}  // namespace sub0squad::portal
