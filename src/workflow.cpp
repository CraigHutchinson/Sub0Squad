#include "sub0squad/workflow.hpp"
#include "sub0squad/prompts.hpp"

#include "sub0squad/loop_engine.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include "json_util.hpp"

#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/predicate.hpp"
#include "sub0squad/stance.hpp"
#include <algorithm>
#include <filesystem>
#include <set>
#include <cstdio>

namespace sub0squad {

namespace {
/// Whether a role can run on `engine` (with its rung's off-machine setting): a role that completes chat needs a completion engine, and a worker reaches a
/// hosted model only through a command-line adapter, whose calls are reserved one by one against the owner's approval (`agentJob`).
bool runsRole(const EngineProfile& engine, bool chat)
{
    return chat ? !engine.isCli() : engine.isCli() || !engine.leavesMachine();
}
}  // namespace

std::string resolutionOf(std::string_view option)
{
    const std::string_view first = option.substr(0, option.find(' '));
    return first == "retry" || first == "uphold" || first == "stop" ? std::string{first} : std::string{};
}

bool needsResolution(const RequestRecord& r)
{
    // Only a blocker judges a rule: the arbitrator's question of intent may offer its decision, `uphold`, as a word to answer in.
    return r.kind == "blocker" && std::ranges::any_of(r.options, [](const std::string& o) { return resolutionOf(o) == "uphold"; });
}

const char* toString(WorkflowState s)
{
    switch (s) { case WorkflowState::running: return "running"; case WorkflowState::awaitingPlan: return "awaiting-plan"; case WorkflowState::paused: return "paused"; case WorkflowState::succeeded: return "succeeded"; case WorkflowState::failed: return "failed"; case WorkflowState::cancelled: return "cancelled"; }
    return "?";
}

const char* toString(WorkflowVerb v)
{
    switch (v) { case WorkflowVerb::pause: return "pause"; case WorkflowVerb::resume: return "resume"; case WorkflowVerb::retry: return "retry"; case WorkflowVerb::cancel: return "cancel"; }
    return "?";
}

bool verbAllowed(WorkflowState state, WorkflowVerb verb)
{
    switch (verb) {
        case WorkflowVerb::pause: return state == WorkflowState::running;
        case WorkflowVerb::resume: return state == WorkflowState::paused || state == WorkflowState::cancelled;
        case WorkflowVerb::retry: return state != WorkflowState::running && state != WorkflowState::awaitingPlan;
        case WorkflowVerb::cancel: return state == WorkflowState::running || state == WorkflowState::awaitingPlan || state == WorkflowState::paused;
    }
    return false;
}

std::string verbRefusal(const std::string& id, WorkflowState state, WorkflowVerb verb)
{
    if (verbAllowed(state, verb)) return {};
    std::string ways;
    for (const WorkflowVerb v : {WorkflowVerb::pause, WorkflowVerb::resume, WorkflowVerb::retry, WorkflowVerb::cancel})
        if (verbAllowed(state, v)) ways += (ways.empty() ? "" : ", ") + std::string{"`project "} + toString(v) + "`";
    const char* done = verb == WorkflowVerb::pause ? "paused" : verb == WorkflowVerb::resume ? "resumed" : verb == WorkflowVerb::retry ? "retried" : "cancelled";
    return "workflow " + id + " is " + toString(state) + ", so it cannot be " + done + (ways.empty() ? std::string{"; nothing acts on it"} : "; it accepts " + ways);
}

std::string WorkflowSpec::toJson() const
{
    json::Writer w;
    w.beginObject().kv("task", task).kv("taskText", taskText).kv("triage", triage).kv("sandbox", sandboxDir).kv("maxLocalAttempts", maxLocalAttempts).kv("agent", agent).kv("treatment", treatment).kv("executor", executor).kvRaw("process", process.toJson()).kv("repairTurns", repairTurns).kv("sizeBudget", sizeBudget).kv("maxTokens", maxTokens).kvBool("ask", ask).key("inject").beginArray();
    for (const auto& i : inject) w.str(i);
    w.endArray().key("engines").beginArray();
    for (const auto& e : engines) w.str(e);
    w.endArray().key("route").beginObject();
    for (const auto& [role, name] : route) w.kv(role, name);
    w.endObject();
    if (!mends.empty()) w.kvRaw("mends", mends);
    if (defaults) w.kvBool("defaults", true);   // written only when set, like `mends`
    if (maxTokensGiven) w.kvBool("maxTokensGiven", true);
    if (scope != "relevant") w.kv("scope", scope);
    if (!polish.empty()) w.kv("polish", polish);
    if (stance != "baseline") w.kv("stance", stance);   // the same: a baseline spec reads exactly as before stances existed
    if (dataClass != "private") w.kv("dataClass", dataClass);
    if (ladder) w.kvRaw("ladder", ladder->toJson());
    if (!loopScript.empty()) w.kvRaw("loopScript", loopScript);   // written only when set
    if (rootBudget != Envelope{}) w.key("rootBudget").beginObject().kv("tokens", static_cast<std::int64_t>(rootBudget.tokens)).kv("costUnits", rootBudget.costUnits).kv("wallSeconds", static_cast<std::int64_t>(rootBudget.wallSeconds)).endObject();
    if (parts) w.kvBool("parts", true);
    if (!partsId.empty()) w.kv("partsId", partsId);
    if (!partsProject.empty()) w.kv("partsProject", partsProject);
    if (!localPartsProject.empty()) w.kv("localPartsProject", localPartsProject);
    if (!stopAfter.empty()) w.kv("stopAfter", stopAfter);
    if (!startFrom.empty()) w.kv("startFrom", startFrom);
    if (harnessDiagnostics) w.kvBool("harnessDiagnostics", true);   // written only when set: a run without it reads exactly as before
    if (!kits.empty()) {
        w.key("kits").beginArray();
        for (const auto& [id, hash] : kits) w.beginObject().kv("id", id).kv("contentHash", hash).endObject();
        w.endArray();
    }
    w.endObject();
    return w.take();
}

std::expected<WorkflowSpec, std::string> WorkflowSpec::fromJson(std::string_view text)
{
    WorkflowSpec s;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "task") s.task = json::toString(v);
                else if (k == "taskText") s.taskText = json::toString(v);
                else if (k == "triage") s.triage = json::toString(v);
                else if (k == "sandbox") s.sandboxDir = json::toString(v);
                else if (k == "maxLocalAttempts") s.maxLocalAttempts = static_cast<int>(v.get_int64());
                else if (k == "inject") { for (auto x : v.get_array()) s.inject.push_back(json::toString(x.value())); }
                else if (k == "agent") s.agent = json::toString(v);
                else if (k == "treatment") s.treatment = json::toString(v);
                else if (k == "stance") s.stance = json::toString(v);
                else if (k == "harnessDiagnostics") s.harnessDiagnostics = v.get_bool();
                else if (k == "parts") s.parts = v.get_bool();
                else if (k == "partsId") s.partsId = json::toString(v);
                else if (k == "partsProject") s.partsProject = json::toString(v);
                else if (k == "localPartsProject") s.localPartsProject = json::toString(v);
                else if (k == "executor") s.executor = json::toString(v);
                else if (k == "process") {
                    std::string_view r = v.raw_json();
                    auto p = LoopProcess::fromJson(r);
                    if (!p) throw std::runtime_error(p.error());
                    s.process = std::move(*p);
                }
                else if (k == "repairTurns") s.repairTurns = static_cast<int>(v.get_int64());
                else if (k == "mends") { std::string_view r = v.raw_json(); s.mends.assign(r); if (auto t = parseMends(s.mends); !t) throw std::runtime_error(t.error()); }
                else if (k == "sizeBudget") s.sizeBudget = static_cast<int>(v.get_int64());
                else if (k == "maxTokens") s.maxTokens = static_cast<int>(v.get_int64());
                else if (k == "ask") s.ask = v.get_bool();
                else if (k == "defaults") s.defaults = v.get_bool();
                else if (k == "kits") {
                    for (auto x : v.get_array()) {
                        std::pair<std::string, std::string> kit;
                        for (auto kf : x.get_object()) {
                            const std::string_view key = kf.unescaped_key();
                            if (key == "id") kit.first = json::toString(kf.value());
                            else if (key == "contentHash") kit.second = json::toString(kf.value());
                        }
                        s.kits.push_back(std::move(kit));
                    }
                }
                else if (k == "maxTokensGiven") s.maxTokensGiven = v.get_bool();
                else if (k == "scope") s.scope = json::toString(v);
                else if (k == "polish") s.polish = json::toString(v);
                else if (k == "loopScript") {
                    std::string_view r = v.raw_json();
                    s.loopScript.assign(r);
                    if (auto t = loopScriptFromJson(s.loopScript); !t) throw std::runtime_error(t.error());
                }
                else if (k == "rootBudget") {
                    for (auto f : v.get_object()) {
                        const std::string_view key = json::keyOf(f);
                        if (key == "tokens") s.rootBudget.tokens = static_cast<double>(f.value().get_int64());
                        else if (key == "costUnits") s.rootBudget.costUnits = f.value().get_double();
                        else if (key == "wallSeconds") s.rootBudget.wallSeconds = static_cast<double>(f.value().get_int64());
                    }
                }
                else if (k == "dataClass") s.dataClass = json::toString(v);
                else if (k == "stopAfter") s.stopAfter = json::toString(v);
                else if (k == "startFrom") s.startFrom = json::toString(v);
                else if (k == "ladder") {
                    std::string_view r = v.raw_json();
                    auto l = LadderSpec::fromJson(r);
                    if (!l) throw std::runtime_error(l.error());
                    s.ladder = std::move(*l);
                }
                else if (k == "engines") { for (auto x : v.get_array()) s.engines.push_back(json::toString(x.value())); }
                else if (k == "route") { for (auto r : v.get_object()) { std::string role{std::string_view{r.unescaped_key()}}; s.route[role] = json::toString(r.value()); } }
            }
        });
    } catch (const simdjson::simdjson_error& e) { return std::unexpected(std::string{"bad workflow spec: "} + e.what()); }
    catch (const std::runtime_error& e) { return std::unexpected(std::string{"bad workflow spec: "} + e.what()); }   // the process it carries is invalid
    if (s.task.empty()) return std::unexpected("workflow needs a task");
    if (s.taskText.size() > 4000) return std::unexpected("task text is too long");
    if (!s.sandboxDir.empty() && !std::filesystem::path{s.sandboxDir}.has_root_directory()) return std::unexpected("workflow sandbox must be an absolute directory");  // empty: the daemon chooses
    if (s.maxLocalAttempts < 1 || s.maxLocalAttempts > 5) return std::unexpected("maxLocalAttempts must be 1..5");
    if (s.agent != "mock" && s.agent != "llm") return std::unexpected("agent must be mock or llm");
    std::set<std::string> names;
    for (const auto& e : s.engines) { auto p = EngineProfile::parse(e); if (!p) return std::unexpected("engine '" + e + "': " + p.error()); if (!names.insert(p->name).second) return std::unexpected("duplicate engine name: " + p->name); }
    if (s.agent == "llm" && s.engines.empty()) return std::unexpected("agent llm needs at least one --engine");
    if (!s.parts && !s.partsId.empty()) return std::unexpected("partsId requires --parts");
    if (!s.parts && !s.partsProject.empty()) return std::unexpected("--parts-from requires --parts");
    if (!s.localPartsProject.empty() && (!s.parts || !s.partsProject.empty()))
        return std::unexpected("--parts-project requires local --parts without --parts-from");
    // Journal recovery must still decode historical local adapters. The daemon applies
    // today's policy before admitting a workflow and again before launching any job.
    if (s.parts && s.partsProject.empty())
        for (const auto& raw : s.engines)
            if (EngineProfile::parse(raw)->leavesMachine()) return std::unexpected("--parts requires local engines only");
    if (s.ladder.has_value() && !s.engines.empty()) {
        for (const auto& [role, rungs] : s.ladder->roles) {
            for (const auto& rung : rungs) {
                for (const auto& cand : rung.candidates) {
                    if (!names.count(cand)) return std::unexpected("ladder candidate '" + cand + "' names an unknown engine");
                    // A role's own rungs name only engines it can run (the default ones serve both kinds of role, each taking what it can).
                    if (role == "default") continue;
                    for (const auto& raw : s.engines)
                        if (auto p = EngineProfile::parse(raw); p && p->name == cand) {
                            if (rung.requiresOffMachine) p->offMachine = true;
                            if (!runsRole(*p, completesChat(role)))
                                return std::unexpected("ladder role " + role + " names '" + cand + "', which it cannot run: " +
                                                       (p->isCli() ? "a role that completes chat needs a completion engine (NAME=URL)"
                                                                   : "a worker reaches a hosted model through a command-line adapter (kind=cli-adapter), not a completion URL"));
                        }
                }
            }
        }
    }
    for (const auto& [role, name] : s.route) {
        if (const std::string retired = retiredRoleProblem(role); !retired.empty()) return std::unexpected("route " + retired);
        if (!names.count(name)) return std::unexpected("route " + role + "=" + name + " names an unknown engine");
    }
    if (s.ladder.has_value())
        for (const auto& [role, rungs] : s.ladder->roles)
            if (const std::string retired = retiredRoleProblem(role); !retired.empty()) return std::unexpected("ladder role " + retired);
    if (s.treatment != "baseline" && s.treatment != "index" && s.treatment != "planfirst") return std::unexpected("treatment must be baseline, index or planfirst");
    if (!isKnownStance(s.stance)) return std::unexpected("stance must be baseline, specialist or closed");
    if (!s.executor.empty() && s.executor != "session" && s.executor != "canvas" && s.executor != "fork") return std::unexpected("executor must be session, canvas or fork");
    if (s.maxTokens < 256 || s.maxTokens > 32768) return std::unexpected("maxTokens must be 256..32768");
    if (!knownScope(s.scope)) return std::unexpected("scope must be asked, relevant or ambitious");
    if (!s.polish.empty() && !knownPolish(s.polish)) return std::unexpected("polish must be none, standard, high or max");
    return s;
}

std::string retiredRoleProblem(std::string_view key)
{
    if (key == "developer") return "'developer' is retired: a node that writes code is routed as 'author'";
    if (key == "tester") return "'tester' is retired: a node that writes only tests is routed as 'test-author'";
    if (key == "integrator") return "'integrator' is retired: a node that composes its children is routed as 'author'";
    return {};
}

const JobParams* WorkflowSpec::jobStep(std::string_view name) const
{
    const RootStep* s = process.step(name);
    return s ? &s->job : nullptr;
}

bool WorkflowSpec::asksBrief() const
{
    return std::any_of(process.root.begin(), process.root.end(), [](const RootStep& s) { return s.job.accept == "brief"; });
}

std::optional<EngineProfile> WorkflowSpec::engineFor(const std::string& role) const
{
    if (engines.empty()) return std::nullopt;
    std::string want;
    if (auto it = route.find(role); it != route.end()) want = it->second;
    // A role that completes chat messages (`chatCompleteMessages`) cannot use a command-line worker: left unrouted it takes the planner's completion engine
    // (run 8: with hosted command-line workers every architect job failed on the worker's program path), else the first completion engine. Only a spec with
    // no completion engine at all reaches it with a command-line one, which `llm-architect` refuses by name.
    if (want.empty() && completesChat(role)) {
        std::optional<EngineProfile> first;
        const auto planned = route.find("planner");
        for (const auto& e : engines) {
            auto p = EngineProfile::parse(e);
            if (!p || p->isCli()) continue;
            if (planned != route.end() && p->name == planned->second) return std::optional<EngineProfile>{*p};
            if (!first) first = std::move(*p);
        }
        if (first) return first;
    }
    for (const auto& e : engines) { auto p = EngineProfile::parse(e); if (p && (want.empty() || p->name == want)) return std::optional<EngineProfile>{*p}; }
    return std::nullopt;
}

std::optional<EngineProfile> WorkflowSpec::resolveEngine(std::string_view role, const EngineHealthStore* health, const OffMachineAuthorization& auth, double nowSec, int reservedCalls,
                                                         const std::function<bool(const EngineProfile&)>& eligible, std::size_t fromRung) const
{
    if (engines.empty()) return std::nullopt;
    if (ladder.has_value() && !route.contains(std::string{role})) {   // a route names its role's engine, ladder or not
        const auto* rungs = ladder->rungsOf(role);
        if (!rungs || rungs->empty()) return std::nullopt;
        std::map<std::string, EngineProfile> byName;
        std::map<std::string, bool> engineOffMachine;
        for (const auto& raw : engines) {
            if (auto p = EngineProfile::parse(raw)) {
                engineOffMachine[p->name] = p->leavesMachine();
                byName.emplace(p->name, std::move(*p));
            }
        }
        const EngineHealthStore emptyHealth;
        const EngineHealthStore& h = health ? *health : emptyHealth;
        const bool chat = completesChat(role);
        // The item's rung, then the ones above it; with none free there, the ones below it when the ladder allows that.
        std::vector<std::size_t> order;
        const std::size_t from = std::min(fromRung, rungs->size() - 1);
        for (std::size_t i = from; i < rungs->size(); ++i) order.push_back(i);
        if (ladder->allowDegradeOnExhaustion)
            for (std::size_t i = from; i-- > 0;) order.push_back(i);
        for (const std::size_t i : order) {
            const LadderRung& rung = (*rungs)[i];
            LadderRung filtered = rung;
            std::erase_if(filtered.candidates, [&](const auto& name) {
                const auto at = byName.find(name);
                if (at == byName.end()) return true;
                auto effective = at->second;
                if (rung.requiresOffMachine) effective.offMachine = true;
                return !runsRole(effective, chat) || (eligible && !eligible(effective));
            });
            const auto picked = h.selectCandidate(filtered, auth, engineOffMachine, dataClass, reservedCalls, nowSec);
            if (!picked) continue;
            if (const auto it = byName.find(*picked); it != byName.end()) {
                auto selected = it->second;
                if (rung.requiresOffMachine) selected.offMachine = true;
                return selected;
            }
        }
        return std::nullopt;
    }
    const auto ep = engineFor(std::string{role});
    if (!ep || (eligible && !eligible(*ep))) return std::nullopt;
    if (!auth.permits(ep->name, ep->leavesMachine(), dataClass, reservedCalls)) return std::nullopt;
    if (health && !health->isEligible(ep->name, nowSec)) return std::nullopt;
    return ep;
}

namespace wfbody {
std::string submitted(const std::string& id, const WorkflowSpec& spec) { json::Writer w; w.beginObject().kv("id", id).kvRaw("spec", spec.toJson()).endObject(); return w.take(); }
std::string planned(const std::string& id, const Plan& plan) { json::Writer w; w.beginObject().kv("id", id).kvRaw("plan", plan.toJson()).endObject(); return w.take(); }
std::string decision(const std::string& id, const std::string& item, int attempt, const std::string& action, const std::string& tier, const std::string& decisionJson)
{
    json::Writer w;
    w.beginObject().kv("id", id).kv("item", item).kv("attempt", attempt).kv("action", action).kv("tier", tier).kvRaw("decision", decisionJson).endObject();
    return w.take();
}
std::string contractRevised(const std::string& id, const std::string& node, int rev, const std::string& reason, const std::string& by, const Plan& plan)
{
    json::Writer w;
    w.beginObject().kv("id", id).kv("node", node).kv("rev", rev).kv("reason", reason).kv("by", by).kvRaw("plan", plan.toJson()).endObject();
    return w.take();
}
std::string briefed(const std::string& id, const std::string& task, const std::string& executor, const std::string& briefJson) { json::Writer w; w.beginObject().kv("id", id).kv("task", task).kv("executor", executor).kvRaw("brief", briefJson).endObject(); return w.take(); }
std::string awaitingPlan(const std::string& id, const std::string& packetPath) { json::Writer w; w.beginObject().kv("id", id).kv("note", packetPath).endObject(); return w.take(); }
std::string planAmended(const std::string& id, const std::string& replaced, const Plan& plan) { json::Writer w; w.beginObject().kv("id", id).kv("item", replaced).kvRaw("plan", plan.toJson()).endObject(); return w.take(); }
std::string amendRejected(const std::string& id, const std::string& item, int attempt, const std::string& reason) { json::Writer w; w.beginObject().kv("id", id).kv("item", item).kv("attempt", attempt).kv("note", reason).endObject(); return w.take(); }
std::string requestRaised(const std::string& id, const RequestRecord& r)
{
    json::Writer w;
    w.beginObject().kv("id", id).kv("rid", r.id).kv("kind", r.kind).kv("from", r.from).kv("title", r.title).kv("detail", r.detail).kv("attempt", r.attempt).kvBool("blocking", r.blocking);
    w.key("scope").beginArray();
    for (const auto& s : r.scope) w.str(s);
    w.endArray().key("options").beginArray();
    for (const auto& o : r.options) w.str(o);
    w.endArray().endObject();
    return w.take();
}
std::string requestAnalysed(const std::string& id, const std::string& rid, const std::string& triage, const std::string& analysis)
{
    json::Writer w;
    w.beginObject().kv("id", id).kv("rid", rid).kv("triage", triage).kv("analysis", analysis).endObject();
    return w.take();
}
std::string requestAnswered(const std::string& id, const std::string& rid, const std::string& answer, const std::string& resolution, const std::string& by)
{
    json::Writer w;
    w.beginObject().kv("id", id).kv("rid", rid).kv("answer", answer).kv("resolution", resolution).kv("by", by).endObject();
    return w.take();
}
std::string cancelRequested(const std::string& id) { json::Writer w; w.beginObject().kv("id", id).endObject(); return w.take(); }
std::string finished(const std::string& id, WorkflowState state, const std::string& note) { json::Writer w; w.beginObject().kv("id", id).kv("state", toString(state)).kv("note", note).endObject(); return w.take(); }
std::string resumed(const std::string& id, const std::string& stopAfter, const std::string& afterJobId, const std::vector<std::string>& retryNodes)
{
    json::Writer w;
    w.beginObject().kv("id", id).kv("stopAfter", stopAfter).kv("afterJobId", afterJobId).key("retryNodes").beginArray();
    for (const auto& n : retryNodes) w.str(n);
    w.endArray().endObject();
    return w.take();
}
}  // namespace wfbody

const WorkflowRecord* WorkflowStore::find(std::string_view id) const
{
    for (const auto& w : workflows_) if (w.id == id) return &w;
    return nullptr;
}

std::string WorkflowStore::nextId() const
{
    unsigned long long maxN = 0;
    for (const auto& w : workflows_) { unsigned long long n = 0; if (std::sscanf(w.id.c_str(), "w-%llu", &n) == 1 && n > maxN) maxN = n; }
    char buf[32];
    std::snprintf(buf, sizeof buf, "w-%06llu", maxN + 1);
    return buf;
}

void WorkflowStore::apply(const JournalRecord& rec)
{
    if (rec.type.rfind("workflow", 0) != 0) return;
    std::string id, state, note, item, action, tier, specJson, planJson, decisionJson, task, executor, briefJson;
    RequestRecord rq;
    std::string answer, resolution, by, triage, analysis, node, reason, stopAfter, afterJobId;
    std::vector<std::string> retryNodes;
    std::int64_t attempt = 0, rev = 1;
    try {
        json::withObject(rec.body, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "id") id = json::toString(v);
                else if (k == "state") state = json::toString(v);
                else if (k == "note") note = json::toString(v);
                else if (k == "item") item = json::toString(v);
                else if (k == "action") action = json::toString(v);
                else if (k == "tier") tier = json::toString(v);
                else if (k == "attempt") attempt = v.get_int64();
                else if (k == "spec") { std::string_view r = v.raw_json(); specJson.assign(r); }
                else if (k == "plan") { std::string_view r = v.raw_json(); planJson.assign(r); }
                else if (k == "brief") { std::string_view r = v.raw_json(); briefJson.assign(r); }
                else if (k == "task") task = json::toString(v);
                else if (k == "executor") executor = json::toString(v);
                else if (k == "decision") { std::string_view r = v.raw_json(); decisionJson.assign(r); }
                else if (k == "rid") rq.id = json::toString(v);
                else if (k == "kind") rq.kind = json::toString(v);
                else if (k == "from") rq.from = json::toString(v);
                else if (k == "title") rq.title = json::toString(v);
                else if (k == "detail") rq.detail = json::toString(v);
                else if (k == "blocking") rq.blocking = v.get_bool();
                else if (k == "scope") { for (auto x : v.get_array()) rq.scope.push_back(json::toString(x.value())); }
                else if (k == "options") { for (auto x : v.get_array()) rq.options.push_back(json::toString(x.value())); }
                else if (k == "answer") answer = json::toString(v);
                else if (k == "resolution") resolution = json::toString(v);
                else if (k == "by") by = json::toString(v);
                else if (k == "triage") triage = json::toString(v);
                else if (k == "analysis") analysis = json::toString(v);
                else if (k == "node") node = json::toString(v);
                else if (k == "rev") rev = v.get_int64();
                else if (k == "reason") reason = json::toString(v);
                else if (k == "stopAfter") stopAfter = json::toString(v);
                else if (k == "afterJobId") afterJobId = json::toString(v);
                else if (k == "retryNodes") { for (auto x : v.get_array()) retryNodes.push_back(json::toString(x.value())); }
            }
        });
    } catch (const simdjson::simdjson_error&) { return; }
    if (rec.type == "workflowSubmitted") {
        auto spec = WorkflowSpec::fromJson(specJson);
        if (!spec) return;
        WorkflowRecord w;
        w.id = id; w.spec = std::move(*spec); w.submittedAt = rec.ts;
        workflows_.push_back(std::move(w));
        return;
    }
    WorkflowRecord* w = nullptr;
    for (auto& x : workflows_) if (x.id == id) w = &x;
    if (!w) return;
    if (rec.type == "workflowPlanned") { if (auto p = Plan::fromJson(planJson)) { w->plan = std::move(*p); if (w->state == WorkflowState::awaitingPlan) w->state = WorkflowState::running; } }
    else if (rec.type == "workflowBriefed") { w->brief = briefJson; if (!task.empty()) w->spec.task = task; w->spec.executor = executor; }
    else if (rec.type == "workflowPlanAmended") { if (auto p = Plan::fromJson(planJson)) { w->plan = std::move(*p); w->amendedItems.push_back(item); } }
    else if (rec.type == "workflowPlanWaits") { if (auto p = Plan::fromJson(planJson)) w->plan = std::move(*p); }
    else if (rec.type == "workflowContractRevised") {
        if (auto p = Plan::fromJson(planJson)) {
            w->revisions.push_back({node, static_cast<int>(rev), reason, by, rec.seq});
            for (const WorkItem& item : p->items)   // and whatever took a revision with it (`revisedPlan`)
                if (const WorkItem* was = w->plan ? w->plan->find(item.id) : nullptr; was && item.id != node && item.rev > was->rev)
                    w->revisions.push_back({item.id, item.rev, reason, by, rec.seq});
            w->plan = std::move(*p);
        }
    }
    else if (rec.type == "workflowAmendRejected") w->rejectedAmends.insert(item + "#" + std::to_string(attempt));
    else if (rec.type == "workflowAwaitingPlan") { w->state = WorkflowState::awaitingPlan; w->awaitedPlan = true; w->note = "needs a plan: see " + note; }
    else if (rec.type == "workflowDecision") {
        DecisionRecord d{item, static_cast<int>(attempt), action, tier, decisionJson};
        try {
            json::withObject(decisionJson, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string_view k = json::keyOf(f);
                    if (k == "why") d.why = json::toString(f.value());
                    else if (k == "rev") d.rev = static_cast<int>(f.value().get_int64());
                }
            });
        } catch (const simdjson::simdjson_error&) {}   // a decision with no object says neither
        d.seq = rec.seq;
        w->decisions.push_back(std::move(d));
    }
    else if (rec.type == "workflowRequestRaised") { rq.attempt = static_cast<int>(attempt); rq.raisedAt = rec.ts; w->requests.push_back(std::move(rq)); }
    else if (rec.type == "workflowRequestAnswered") {
        for (auto& r : w->requests)
            if (r.id == rq.id) { r.status = "answered"; r.answer = answer; r.resolution = resolution; r.answeredBy = by; r.answeredAt = rec.ts; }
    }
    else if (rec.type == "workflowRequestAnalysed") { for (auto& r : w->requests) if (r.id == rq.id) { r.triage = triage; r.analysis = analysis; } }
    else if (rec.type == "workflowCancelRequested") w->cancelRequested = true;
    else if (rec.type == "workflowFinished") {
        w->state = state == "succeeded" ? WorkflowState::succeeded : state == "cancelled" ? WorkflowState::cancelled : state == "paused" ? WorkflowState::paused : WorkflowState::failed;
        w->note = note; w->finishedAt = rec.ts;
    }
    else if (rec.type == "workflowResumed") {
        w->state = WorkflowState::running;
        w->note.clear();
        w->finishedAt = 0;
        w->cancelRequested = false;
        w->spec.stopAfter = stopAfter;
        if (!retryNodes.empty()) {
            const std::set<std::string> resetSet(retryNodes.begin(), retryNodes.end());
            const bool rootRetried = std::ranges::any_of(retryNodes, [](const std::string& n) { return n.starts_with("root."); });
            std::erase_if(w->decisions, [&](const DecisionRecord& d) { return resetSet.contains(d.item) || (rootRetried && d.item.empty()); });   // a root step re-run voids the root's own hand-up
            for (auto it = w->rejectedAmends.begin(); it != w->rejectedAmends.end(); ) {
                const auto hash = it->find('#');
                if (hash != std::string::npos && resetSet.contains(it->substr(0, hash))) it = w->rejectedAmends.erase(it);
                else ++it;
            }
            for (const auto& n : retryNodes) w->nodeResetAfterJob[n] = afterJobId;
        }
    }
}

const char* kindName(WorkflowAction::Kind k)
{
    switch (k) {
        case WorkflowAction::Kind::startJob: return "startJob";
        case WorkflowAction::Kind::loadPlan: return "loadPlan";
        case WorkflowAction::Kind::recordDecision: return "recordDecision";
        case WorkflowAction::Kind::cancelJob: return "cancelJob";
        case WorkflowAction::Kind::finish: return "finish";
        case WorkflowAction::Kind::amendPlan: return "amendPlan";
        case WorkflowAction::Kind::sendDown: return "sendDown";
        case WorkflowAction::Kind::raiseRequest: return "raiseRequest";
        case WorkflowAction::Kind::answerRequest: return "answerRequest";
        case WorkflowAction::Kind::setStrategy: return "setStrategy";
        case WorkflowAction::Kind::settleBrief: return "settleBrief";
        case WorkflowAction::Kind::reviseContract: return "reviseContract";
        case WorkflowAction::Kind::addWaits: return "addWaits";
        case WorkflowAction::Kind::setAside: return "setAside";
        case WorkflowAction::Kind::amendTests: return "amendTests";
    }
    return "?";
}

std::string WorkflowAction::toJson() const
{
    json::Writer w;
    w.beginObject().kv("kind", kindName(kind));
    switch (kind) {
        case Kind::startJob: w.kvRaw("job", job.toJson()); break;
        case Kind::loadPlan: break;
        case Kind::answerRequest: w.kv("rid", request.id).kv("answer", request.answer); break;
        case Kind::recordDecision:
            w.kv("item", item).kv("attempt", attempt).kv("action", decisionAction).kv("tier", decisionTier);
            if (!decisionJson.empty()) w.kvRaw("decision", decisionJson);
            break;
        case Kind::cancelJob: w.kv("jobId", jobId); break;
        case Kind::finish: w.kv("state", toString(finalState)).kv("note", note); break;
        case Kind::amendPlan: w.kv("item", item).kv("attempt", attempt); break;
        case Kind::sendDown: w.kv("item", item).kv("attempt", attempt); break;
        case Kind::reviseContract: w.kv("item", item).kv("attempt", attempt); break;
        case Kind::addWaits: w.kv("item", item).kv("waits", note); break;
        case Kind::setAside: w.kv("item", item).kv("from", fromItem).kv("attempt", attempt).kvRaw("tests", note); break;
        case Kind::amendTests: w.kv("item", item).kv("from", fromItem).kv("attempt", attempt); break;
        case Kind::raiseRequest:
            w.kv("requestKind", request.kind).kv("from", request.from).kv("title", request.title).kv("detail", request.detail).kv("attempt", request.attempt).kvBool("blocking", request.blocking).key("scope").beginArray();
            for (const auto& s : request.scope) w.str(s);
            w.endArray().key("options").beginArray();
            for (const auto& o : request.options) w.str(o);
            w.endArray();
            break;
        case Kind::setStrategy: w.kv("item", item).kv("strategy", note); break;
        case Kind::settleBrief: break;
    }
    w.endObject();
    return w.take();
}

BriefStep nextBriefStep(const WorkflowRecord& wf, const ClarifyPlan& questions)
{
    BriefStep step;
    const RequestRecord* asked = nullptr;
    for (const auto& r : wf.requests) if (r.from == "planner" && r.kind == "clarification") asked = &r;
    if (!questions.questions.empty() && !asked) {
        step.kind = BriefStep::Kind::ask;
        step.request.kind = "clarification"; step.request.from = "planner"; step.request.blocking = true;
        step.request.title = questions.requestTitle(); step.request.detail = questions.requestDetail(); step.request.options = questions.requestOptions();
        return step;
    }
    if (asked && asked->status == "open") return step;   // wait
    auto brief = resolveBrief(questions, asked ? asked->answer : std::string{});
    if (!brief) { step.kind = BriefStep::Kind::error; step.error = brief.error(); return step; }
    step.kind = BriefStep::Kind::brief;
    step.brief = std::move(*brief);
    return step;
}

// ---- engine ---------------------------------------------------------------------------------------------------------
// The engine is the node loop (loop_engine.cpp); what is here is what is read of a failed workflow and the record's plain views.

std::string firstCause(const WorkflowRecord& wf)
{
    for (const auto& d : wf.decisions) if (d.action == "fail" && (!wf.plan || wf.plan->find(d.item))) return d.item;
    return {};
}

std::vector<std::string> laterFailures(const WorkflowRecord& wf)
{
    const std::string first = firstCause(wf);
    std::vector<std::string> later;
    for (const auto& d : wf.decisions)
        if (d.action == "fail" && d.item != first && (!wf.plan || wf.plan->find(d.item)) && std::find(later.begin(), later.end(), d.item) == later.end()) later.push_back(d.item);
    return later;
}

std::vector<WorkflowAction> advance(const WorkflowRecord& wf, const JobStore& store, const WorkflowSettings& settings) { return advanceLoop(wf, store, settings); }

std::vector<StageStatus> stageStatuses(const WorkflowRecord& wf, const JobStore& store) { return loopStageStatuses(wf, store); }

std::vector<ItemStatus> itemStatuses(const WorkflowRecord& wf, const JobStore& store) { return loopItemStatuses(wf, store); }

}  // namespace sub0squad
