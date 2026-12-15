#include "sub0squad/workflow.hpp"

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

const char* toString(WorkflowState s)
{
    switch (s) { case WorkflowState::running: return "running"; case WorkflowState::awaitingPlan: return "awaiting-plan"; case WorkflowState::succeeded: return "succeeded"; case WorkflowState::failed: return "failed"; case WorkflowState::cancelled: return "cancelled"; }
    return "?";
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
    if (stance != "baseline") w.kv("stance", stance);   // the same: a baseline spec reads exactly as before stances existed
    if (dataClass != "private") w.kv("dataClass", dataClass);
    if (ladder) w.kvRaw("ladder", ladder->toJson());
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
                else if (k == "executor") s.executor = json::toString(v);
                else if (k == "process") {
                    std::string_view r = v.raw_json();
                    auto p = Process::fromJson(std::string_view{r});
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
                else if (k == "dataClass") s.dataClass = json::toString(v);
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
    if (s.ladder.has_value() && !s.engines.empty()) {
        for (const auto& [role, rungs] : s.ladder->roles) {
            for (const auto& rung : rungs) {
                for (const auto& cand : rung.candidates) {
                    if (!names.count(cand)) return std::unexpected("ladder candidate '" + cand + "' names an unknown engine");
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
    return s;
}

std::string retiredRoleProblem(std::string_view key)
{
    if (key == "developer") return "'developer' is retired: a node that writes code is routed as 'author'";
    if (key == "tester") return "'tester' is retired: a node that writes only tests is routed as 'test-author'";
    if (key == "integrator") return "'integrator' is retired: a node that composes its children is routed as 'author'";
    return {};
}

std::optional<EngineProfile> WorkflowSpec::engineFor(const std::string& role) const
{
    if (engines.empty()) return std::nullopt;
    std::string want;
    if (auto it = route.find(role); it != route.end()) want = it->second;
    for (const auto& e : engines) { auto p = EngineProfile::parse(e); if (p && (want.empty() || p->name == want)) return std::optional<EngineProfile>{*p}; }
    return std::nullopt;
}

std::optional<EngineProfile> WorkflowSpec::resolveEngine(std::string_view role, const EngineHealthStore* health, const OffMachineAuthorization& auth, double nowSec, int reservedCalls) const
{
    if (engines.empty()) return std::nullopt;
    std::map<std::string, EngineProfile> byName;
    std::map<std::string, bool> engineOffMachine;
    for (const auto& raw : engines) {
        if (auto p = EngineProfile::parse(raw)) {
            engineOffMachine[p->name] = p->leavesMachine();
            byName.emplace(p->name, std::move(*p));
        }
    }
    if (ladder.has_value()) {
        const auto* rungs = ladder->rungsFor(role);
        if (!rungs) rungs = ladder->rungsFor("default");
        if (!rungs) return std::nullopt;
        const EngineHealthStore emptyHealth;
        const EngineHealthStore& h = health ? *health : emptyHealth;
        for (const auto& rung : *rungs) {
            const auto picked = h.selectCandidate(rung, auth, engineOffMachine, dataClass, reservedCalls, nowSec);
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
    if (!ep) return std::nullopt;
    if (!auth.permits(ep->name, ep->leavesMachine(), dataClass, reservedCalls)) return std::nullopt;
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
    std::string answer, resolution, by, triage, analysis;
    std::int64_t attempt = 0;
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
    else if (rec.type == "workflowAmendRejected") w->rejectedAmends.insert(item + "#" + std::to_string(attempt));
    else if (rec.type == "workflowAwaitingPlan") { w->state = WorkflowState::awaitingPlan; w->note = "needs a plan: see " + note; }
    else if (rec.type == "workflowDecision") w->decisions.push_back({item, static_cast<int>(attempt), action, tier, decisionJson});
    else if (rec.type == "workflowRequestRaised") { rq.attempt = static_cast<int>(attempt); rq.raisedAt = rec.ts; w->requests.push_back(std::move(rq)); }
    else if (rec.type == "workflowRequestAnswered") {
        for (auto& r : w->requests)
            if (r.id == rq.id) { r.status = "answered"; r.answer = answer; r.resolution = resolution; r.answeredBy = by; r.answeredAt = rec.ts; }
    }
    else if (rec.type == "workflowRequestAnalysed") { for (auto& r : w->requests) if (r.id == rq.id) { r.triage = triage; r.analysis = analysis; } }
    else if (rec.type == "workflowCancelRequested") w->cancelRequested = true;
    else if (rec.type == "workflowFinished") {
        w->state = state == "succeeded" ? WorkflowState::succeeded : state == "cancelled" ? WorkflowState::cancelled : WorkflowState::failed;
        w->note = note; w->finishedAt = rec.ts;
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
        case WorkflowAction::Kind::writeDispute: return "writeDispute";
        case WorkflowAction::Kind::sendDown: return "sendDown";
        case WorkflowAction::Kind::raiseRequest: return "raiseRequest";
        case WorkflowAction::Kind::answerRequest: return "answerRequest";
        case WorkflowAction::Kind::setStrategy: return "setStrategy";
        case WorkflowAction::Kind::settleBrief: return "settleBrief";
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
        case Kind::writeDispute: w.kv("item", item).kv("from", fromItem).kv("attempt", attempt); break;
        case Kind::sendDown: w.kv("item", item).kv("attempt", attempt); break;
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

namespace {

struct Mine { std::vector<const JobRecord*> all; };

Mine jobsOf(const WorkflowRecord& wf, const JobStore& store)
{
    Mine m;
    for (const auto& j : store.jobs()) if (j.spec.workflow == wf.id) m.all.push_back(&j);
    return m;
}

JobSpec baseJob(const WorkflowRecord& wf, const WorkflowSettings& st, const std::string& role, const std::string& tool, const std::string& tier, std::int64_t wall)
{
    JobSpec s;
    s.cwd = wf.spec.sandboxDir;
    s.tool = tool;
    s.tier = tier;
    s.owner = "workflow:" + wf.id;
    s.workflow = wf.id;
    s.role = role;
    s.wallSeconds = wall;
    s.graceSeconds = 2;
    s.argv = {st.exe};
    return s;
}

bool terminalJob(const JobRecord* j) { return isTerminal(j->state); }

struct ItemView
{
    const WorkItem* item = nullptr;
    std::vector<const JobRecord*> attempts, gates;  ///< attempt-like jobs (agent, decompose, rearchitect) and gate jobs
    bool accepted = false, active = false;
    bool restorable = false;  ///< an earlier attempt passed before a dispute voided it: its accepted output is still on disk
    int maxAttempt = 0;
    int localAttempts = 0, frontierAttempts = 0;
    bool decomposeTried = false, rearchitectTried = false;
    int answerJobs = 0, answersGiven = 0;   ///< the planner's jobs on this item's requests, and those that answered
    std::string latestTier;
    const JobRecord* latest = nullptr;              ///< the attempt-like job with the highest attempt number
};

ItemView viewOf(const WorkItem& it, const Mine& mine, const WorkflowRecord& wf)
{
    ItemView v;
    v.item = &it;
    int disputedAt = 0;
    for (const auto& d : wf.decisions) if (d.item == it.id && d.action == "disputed") disputedAt = std::max(disputedAt, d.attempt);
    for (const JobRecord* j : mine.all) {
        if (j->spec.item != it.id) continue;
        if (!terminalJob(j)) v.active = true;
        const std::string& role = j->spec.role;
        if (role == "agent" || role == "decompose" || role == "rearchitect" || role == "answer") {
            v.attempts.push_back(j);
            v.maxAttempt = std::max<int>(v.maxAttempt, static_cast<int>(j->spec.attempt));
            if (role == "agent") { if (j->spec.tier == "frontier-stub") ++v.frontierAttempts; else ++v.localAttempts; }
            if (role == "decompose") v.decomposeTried = true;
            if (role == "rearchitect") v.rearchitectTried = true;
            if (role == "answer") { ++v.answerJobs; if (j->state == JobState::succeeded) ++v.answersGiven; }
            if (!v.latest || j->spec.attempt >= v.latest->spec.attempt) { v.latest = j; v.latestTier = j->spec.tier; }
        } else if (role == "gate") {
            v.gates.push_back(j);
            if (j->state == JobState::succeeded && j->spec.attempt > disputedAt) v.accepted = true;  // a dispute voids earlier acceptances
            else if (j->state == JobState::succeeded) v.restorable = true;
        }
    }
    // A disputed item whose re-run could not pass keeps its earlier accepted version: the dispute ended with the decision "restored".
    if (!v.accepted && v.restorable)
        for (const auto& d : wf.decisions) if (d.item == it.id && d.action == "restored" && d.attempt > disputedAt) v.accepted = true;
    return v;
}

// An open blocking request holds the nodes in its scope (every node when the scope is empty): nothing new starts for them.
bool blockedByRequest(const WorkflowRecord& wf, const std::string& item)
{
    for (const auto& r : wf.requests)
        if (r.status == "open" && r.blocking && (r.scope.empty() || std::find(r.scope.begin(), r.scope.end(), item) != r.scope.end())) return true;
    return false;
}
bool anyOpenBlocking(const WorkflowRecord& wf)
{
    for (const auto& r : wf.requests) if (r.status == "open" && r.blocking) return true;
    return false;
}
const RequestRecord* escalationFor(const WorkflowRecord& wf, const std::string& item, int attempt)
{
    for (const auto& r : wf.requests) if ((r.kind == "escalation" || r.kind == "blocker") && r.attempt == attempt && r.scope.size() == 1 && r.scope[0] == item) return &r;
    return nullptr;
}

// The manager's strategies, tried in order when an item's ladder is spent, before anything reaches the owner: think (reasoning on, a bigger
// budget), then a stronger local engine when one is configured. The owner decides intent and permissions, never how to solve a task.
const Stage& itemsStageOf(const WorkflowRecord& wf);
std::vector<std::string> strategyOrder(const WorkflowRecord& wf, std::string_view role)
{
    if (!itemsStageOf(wf).leaf.allowStrategies) return {};   // the process turns the manager's strategies off (tier 0)
    std::vector<std::string> o{"think"};
    if (wf.spec.ladder) {
        const auto* rungs = wf.spec.ladder->rungsFor(role);
        if (!rungs) rungs = wf.spec.ladder->rungsFor("default");
        if (rungs && rungs->size() > 1) o.push_back("engine");
    }
    return o;
}
int strategiesUsed(const WorkflowRecord& wf, const std::string& item)
{
    int n = 0;
    for (const auto& d : wf.decisions) if (d.item == item && d.action == "strategy") ++n;
    return n;
}
bool hasStrategy(const WorkflowRecord& wf, const std::string& item, const char* name)
{
    for (const auto& d : wf.decisions) if (d.item == item && d.action == "strategy" && d.tier == name) return true;
    return false;
}

const DecisionRecord* decisionFor(const WorkflowRecord& wf, const std::string& item, int attempt)
{
    for (const auto& d : wf.decisions) if (d.item == item && d.attempt == attempt) return &d;
    return nullptr;
}

/// How an item with this work is executed: the spec's override if it has one (a tests node's `fork` is the canvas), else the process's choice.
std::string executorFor(const WorkflowSpec& spec, const LeafParams& leaf, Work work)
{
    const bool tester = work == Work::tests;
    if (!spec.executor.empty()) return tester && spec.executor == "fork" ? std::string{"canvas"} : spec.executor;
    return tester ? leaf.testerExecutor : leaf.developerExecutor;
}

/// The parameters of the stage that runs the plan's items (the standard values when the process has no such stage: nothing then runs an item).
const Stage& itemsStageOf(const WorkflowRecord& wf)
{
    static const Stage standard = [] { Stage s; s.kind = StageKind::items; return s; }();
    const Stage* st = wf.spec.process.itemsStage();
    return st ? *st : standard;
}

/// The mend a failed gate reported in its result (`{"code":N, ..., "result":{"mend":{...}}}`: the gate looked its first error up in the mends table).
std::optional<MendMatch> mendIn(const std::string& text, const char* outer)
{
    std::string raw;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != outer) continue;
                if (std::string_view{outer} == "mend") { std::string_view r = f.value().raw_json(); raw.assign(r); continue; }
                for (auto g : f.value().get_object()) if (json::keyOf(g) == "mend") { std::string_view r = g.value().raw_json(); raw.assign(r); }
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return raw.empty() ? std::nullopt : MendMatch::fromJson(raw);
}

/// What a failed gate said about its tests (`{"code":N, ..., "result":{"testsRan":true,"tests":24,"failed":15}}`): whether they ran and how many failed.
/// Nullopt when the result does not say (a gate before the field, or a simulated one).
struct GateTests { bool ran = false; std::int64_t failed = 0; };
std::optional<GateTests> gateTestsIn(const std::string& exitJson)
{
    if (exitJson.find("\"testsRan\"") == std::string::npos) return std::nullopt;   // the common case, without a parse
    std::optional<GateTests> out;
    try {
        json::withObject(exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                GateTests t;
                bool said = false;
                for (auto g : f.value().get_object()) {
                    const std::string_view k = json::keyOf(g);
                    if (k == "testsRan") { t.ran = g.value().get_bool(); said = true; }
                    else if (k == "failed") t.failed = g.value().get_int64();
                }
                if (said) out = t;
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return out;
}

/// What a kit-core gate judged (`{"code":N, ..., "result":{"verdict":{"outcome":"fail","class":"near_pass",...}}}`).
struct GateSaid { std::string outcome; std::optional<FailureClass> cls; };
std::optional<GateSaid> verdictOf(const JobRecord& job)
{
    if (job.exitJson.find("\"verdict\"") == std::string::npos) return std::nullopt;
    std::optional<GateSaid> out;
    try {
        json::withObject(job.exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object()) {
                    if (json::keyOf(g) != "verdict") continue;
                    GateSaid said;
                    for (auto h : g.value().get_object()) {
                        const std::string_view k = json::keyOf(h);
                        if (k == "outcome") said.outcome = json::toString(h.value());
                        else if (k == "class") said.cls = parseFailureClass(json::toString(h.value()));
                    }
                    out = said;
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return out;
}

/// The exit code a job's record carries; nullopt when it has none.
std::optional<std::int64_t> exitCodeOf(const JobRecord& job)
{
    std::optional<std::int64_t> code;
    try {
        json::withObject(job.exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj)
                if (json::keyOf(f) == "code") code = f.value().get_int64();
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return code;
}

/// Whether a failed gate's verdict has the class `cls`.
bool gateEnded(const JobRecord& gate, FailureClass cls)
{
    const auto said = verdictOf(gate);
    return said && said->outcome != "pass" && said->cls == cls;
}

/// A tester's request, as its job reported it (`{.., "result":{"concerns":[..]}}`, stance.hpp): one paragraph per concern that asks for something.
/// A `better-idea` asks for nothing the part needs, so it is not one.
std::string requestIn(const std::string& exitJson)
{
    if (exitJson.find("\"concerns\"") == std::string::npos) return {};
    std::string asked;
    try {
        json::withObject(exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object()) {
                    if (json::keyOf(g) != "concerns") continue;
                    for (auto x : g.value().get_array()) {
                        std::string kind, text;
                        for (auto h : x.get_object()) {
                            const std::string_view k = json::keyOf(h);
                            if (k == "kind") kind = json::toString(h.value());
                            else if (k == "text") text = json::toString(h.value());
                        }
                        if (kind != "better-idea" && !text.empty()) asked += (asked.empty() ? "" : "\n") + kind + ": " + text;
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return asked;
}

/// GW29: a concern a worker's job reported (`result.concerns`) that says the tests are wrong (kind `wrong` or `contradictory`) and names one of `testFiles`. One such concern is
/// reason enough to send the tests back before a second attempt is spent on a test that cannot pass.
bool concernDisputesTests(const std::string& exitJson, const std::vector<std::string>& testFiles)
{
    if (exitJson.find("\"concerns\"") == std::string::npos) return false;
    bool found = false;
    try {
        json::withObject(exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object()) {
                    if (json::keyOf(g) != "concerns") continue;
                    for (auto x : g.value().get_array()) {
                        std::string kind, text;
                        for (auto h : x.get_object()) {
                            const std::string_view k = json::keyOf(h);
                            if (k == "kind") kind = json::toString(h.value());
                            else if (k == "text") text = json::toString(h.value());
                        }
                        if (kind != "wrong" && kind != "contradictory") continue;
                        for (const auto& file : testFiles) if (!file.empty() && text.find(file) != std::string::npos) found = true;
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return false; }
    return found;
}

/// The planner's answer, as its job reported it (`{.., "result":{"decision":"included"|"declined","answer":".."}}`). Empty when there is none.
std::string answerIn(const std::string& exitJson)
{
    std::string decision, answer;
    try {
        json::withObject(exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object()) {
                    const std::string_view k = json::keyOf(g);
                    if (k == "decision") decision = json::toString(g.value());
                    else if (k == "answer") answer = json::toString(g.value());
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return (decision != "included" && decision != "declined") || answer.empty() ? std::string{} : decision + ": " + answer;
}

/// How many times a mend was applied to an item (`name` empty: any mend). Mends are decisions, so this is read from the journal.
int mendsApplied(const WorkflowRecord& wf, const std::string& item, const std::string& name = {})
{
    int n = 0;
    for (const auto& d : wf.decisions) if (d.item == item && d.action == "mend" && (name.empty() || d.tier == name)) ++n;
    return n;
}

int failoversApplied(const WorkflowRecord& wf, const std::string& item)
{
    int n = 0;
    for (const auto& d : wf.decisions) if (d.item == item && d.action == "failover") ++n;
    return n;
}

std::optional<FailureClass> attemptFailureClass(const std::filesystem::path& attemptDir)
{
    const std::string text = attemptFailureJson(attemptDir);
    if (text.empty()) return std::nullopt;
    std::string kind;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) == "kind" && f.value().type().value() == simdjson::ondemand::json_type::string) {
                    kind = json::toString(f.value());
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return std::nullopt;
    }
    if (const auto fc = parseFailureClass(kind)) return fc;
    return classifyLegacyFailureKind(kind);
}

std::expected<JobSpec, std::string> agentJob(const WorkflowRecord& wf, WorkflowSettings& st, const WorkItem& it, int attempt, const std::string& tier)
{
    std::optional<EngineProfile> engine;
    const std::string_view role = engineRoleOf(workOf(it));
    if (wf.spec.ladder.has_value()) {
        engine = wf.spec.resolveEngine(role, st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls);
        if (hasStrategy(wf, it.id, "engine")) {
            auto promoted = wf.spec;
            for (auto& [role, rungs] : promoted.ladder->roles)
                if (!rungs.empty()) rungs.erase(rungs.begin());
            if (auto next = promoted.resolveEngine(role, st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls)) engine = next;
        }
    } else {
        engine = wf.spec.resolveEngine(role, st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls);
    }
    if (wf.spec.agent == "llm" && !engine)
        return std::unexpected("no healthy authorized engine for the " + std::string{role} + " role on item " + it.id);
    const bool llm = wf.spec.agent == "llm" && engine.has_value();
    const LeafParams& leaf = itemsStageOf(wf).leaf;
    JobSpec s = baseJob(wf, st, "agent", llm ? "llm-agent" : "mock-agent", tier, llm && tier == "local" ? leaf.agentWallLlmSeconds : leaf.agentWallOtherSeconds);
    s.item = it.id;
    s.attempt = attempt;
    // A mend (mends.hpp): the attempt IS the mend's action on what the attempt before it left. `silence-unused` is an edit by the harness with no model.
    const DecisionRecord* before = attempt > 1 ? decisionFor(wf, it.id, attempt - 1) : nullptr;
    const std::optional<MendMatch> mend = before && before->action == "mend" ? mendIn(before->json, "mend") : std::nullopt;
    if (mend && mend->action == "silence-unused") {
        s.tool = "mend-apply";
        s.argv = {st.exe, "mend-apply", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--action", mend->action, "--file", mend->file,
                  "--line", std::to_string(mend->line), "--column", std::to_string(mend->column), "--symbol", mend->symbol};
        s.wallSeconds = leaf.agentWallOtherSeconds;
        return s;
    }
    if (llm && engine->leavesMachine()) {
        // A completion worker can make multiple requests per job. Never equate that with one call.
        if (!engine->isCli()) return std::unexpected("hosted completion jobs require per-request accounting");
        s.reservesOffMachineCall = true;
        ++st.reservedCalls;
    }
    if (llm && engine->isCli()) {
        const bool claude = engine->kind == "cli-claude";
        s.tool = "cli-agent";
        s.leaseResource = "engine:" + engine->name;
        s.leaseCap = engine->maxConcurrent;
        std::string prompt = it.title + "\n" + it.goal + "\nEditable files:";
        for (const auto& file : it.files) prompt += "\n" + file;
        s.argv = {st.exe, s.tool, "--backend", claude ? "claude" : "adapter", claude ? "--claude-exe" : "--adapter-cmd",
                  engine->endpoint, "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt),
                  "--model", engine->model, "--prompt", prompt};
        for (const auto& file : it.files) s.argv.insert(s.argv.end(), {"--allow-write", file});
        return s;
    }
    if (llm) { s.leaseResource = wf.spec.ladder.has_value() ? ("engine:" + engine->name) : engine->endpoint; s.leaseCap = std::max(1, engine->maxConcurrent); }
    if (llm) {
        s.argv = {st.exe, "llm-agent", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--tier", tier, "--attempt", std::to_string(attempt), "--engine", engine->toArg(),
                  "--max-tokens", std::to_string(wf.spec.maxTokens), "--timeout", "1700", "--treatment", wf.spec.treatment, "--repair-turns", std::to_string(wf.spec.repairTurns), "--size-budget", std::to_string(wf.spec.sizeBudget)};
        const bool sections = before && before->action == "sections";   // the ladder chose forked sections for this attempt
        const std::string executor = executorFor(wf.spec, leaf, workOf(it));
        if ((executor == "fork" || sections || mend) && tier == "local" && workOf(it) != Work::tests) {   // a developer's item as forked sections; the gate job judges the merged files
            s.tool = "llm-fork";   // the job says what it is: the policy reads it to never repeat the failing attempt's executor (row 73)
            s.argv = {st.exe, "llm-fork", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--engine", engine->toArg(),
                      "--max-tokens", std::to_string(wf.spec.maxTokens), "--timeout", "1700", "--repair-turns", std::to_string(wf.spec.repairTurns), "--agent-exit", "1"};
            if (!leaf.contractSections) s.argv.insert(s.argv.end(), {"--contract-sections", "0"});
            if (!leaf.memberSections) s.argv.insert(s.argv.end(), {"--member-sections", "0"});
            if (!leaf.thrashControl) s.argv.insert(s.argv.end(), {"--thrash-control", "0"});
            if (mend) s.argv.insert(s.argv.end(), {"--mend-section", mend->symbol, "--mend-file", mend->file});   // add-section: only the missing function is written
        }
        else if (executor != "session") s.argv.insert(s.argv.end(), {"--executor", "canvas"});
        if (wf.spec.stance != "baseline") s.argv.insert(s.argv.end(), {"--stance", wf.spec.stance});   // only when set, so a baseline job's command line is unchanged
    } else {
        s.argv = {st.exe, "mock-agent", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--tier", tier, "--attempt", std::to_string(attempt)};
        for (const auto& i : wf.spec.inject) { s.argv.push_back("--inject"); s.argv.push_back(i); }
    }
    return s;
}

/// What a job of `wallSeconds` can spend: the wall less the 10 s it needs to say what happened.
std::string budgetArg(int wallSeconds) { return std::to_string(std::max(wallSeconds - 10, 5) * 1000); }

JobSpec gateJob(const WorkflowRecord& wf, const WorkflowSettings& st, const WorkItem& it, int attempt, const std::string& tier)
{
    const int wall = itemsStageOf(wf).leaf.gateWallSeconds;
    JobSpec s = baseJob(wf, st, "gate", "kit-gate", tier, wall);
    s.item = it.id;
    s.attempt = attempt;
    s.argv = {st.exe, "kit-gate", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--budget-ms", budgetArg(wall)};
    return s;
}

JobSpec architectJob(const WorkflowRecord& wf, const WorkflowSettings& st, const WorkItem& it, int attempt, const char* mode)
{
    const auto engine = wf.spec.engineFor("architect");
    const bool llm = wf.spec.agent == "llm" && engine.has_value();
    JobSpec s = baseJob(wf, st, mode, llm ? "llm-architect" : "mock-architect", "local", llm ? itemsStageOf(wf).leaf.architectWallLlmSeconds : itemsStageOf(wf).leaf.architectWallOtherSeconds);  // three turns of up to 1700 s each: the first real timeout killed a correction mid-turn
    s.item = it.id;
    s.attempt = attempt;
    s.argv = {st.exe, llm ? "llm-architect" : "mock-architect", "--mode", mode, "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt)};
    if (llm) {
        s.leaseResource = engine->endpoint; s.leaseCap = std::max(1, engine->maxConcurrent);
        s.argv.push_back("--engine"); s.argv.push_back(engine->toArg()); s.argv.push_back("--timeout"); s.argv.push_back("1700");
    }
    return s;
}

WorkflowAction start(JobSpec spec) { WorkflowAction a; a.kind = WorkflowAction::Kind::startJob; a.job = std::move(spec); return a; }
WorkflowAction finish(WorkflowState s, std::string note) { WorkflowAction a; a.kind = WorkflowAction::Kind::finish; a.finalState = s; a.note = std::move(note); return a; }
/// Fail closed when a role has no eligible engine. A mock result would hide a routing failure.
WorkflowAction start(std::expected<JobSpec, std::string> job)
{
    if (!job) return finish(WorkflowState::failed, job.error());
    return start(std::move(*job));
}


}  // namespace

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

namespace {

/// An item's state as the status output and the predicates read it.
const char* stateOf(const ItemView& v, const WorkflowRecord& wf)
{
    int attempts = v.maxAttempt;
    if (workOf(*v.item) == Work::compose) for (const JobRecord* x : v.gates) attempts = std::max<int>(attempts, static_cast<int>(x->spec.attempt));
    const DecisionRecord* d = attempts ? decisionFor(wf, v.item->id, attempts) : nullptr;
    return v.accepted ? "accepted" : v.active ? "running" : (d && d->action == "fail") ? "failed" : "pending";
}

/// One stage as derived this pass. Nothing here is stored: it is a function of the workflow record and its jobs (docs/PROCESS_DESIGN.md 2.2), so a dispute
/// that voids an accepted item re-opens the stage it belongs to and closes the ones that waited for it, with no bookkeeping to repair.
struct StageView
{
    const Stage* stage = nullptr;
    bool entered = false, done = false, failed = false;
    std::string waitingOn;   ///< the first atom that keeps it from being entered, or from being done
};

struct Derived
{
    Snapshot snapshot;
    std::vector<StageView> stages;
};

Derived derive(const WorkflowRecord& wf, const Mine& mine, const std::vector<ItemView>& views)
{
    Derived d;
    Snapshot& snap = d.snapshot;
    snap.planPresent = wf.plan.has_value();
    snap.briefPresent = !wf.brief.empty();
    snap.openBlocking = anyOpenBlocking(wf);
    for (const ItemView& v : views) {
        const std::string_view state = stateOf(v, wf);
        ++(state == "accepted" ? snap.accepted : state == "running" ? snap.running : state == "failed" ? snap.failed : snap.pending);
    }
    Vocabulary vocabulary;
    for (const Stage& stage : wf.spec.process.stages) if (stage.kind == StageKind::job) vocabulary.steps.push_back(stage.job.step);
    for (const JobRecord* j : mine.all) {
        if (!j->spec.item.empty() || std::find(vocabulary.steps.begin(), vocabulary.steps.end(), j->spec.role) == vocabulary.steps.end()) continue;
        Snapshot::JobFacts& f = snap.jobs[j->spec.role];   // jobs are in submission order: the last one seen is the latest
        ++f.tries;
        f.active = !terminalJob(j);
        f.succeeded = j->state == JobState::succeeded;
        f.failed = terminalJob(j) && !f.succeeded;
    }
    for (const Stage& stage : wf.spec.process.stages) {
        StageView sv;
        sv.stage = &stage;
        const auto entry = Predicate::parse(stage.entry, vocabulary), exit = Predicate::parse(stage.exit, vocabulary);   // checked when the process was loaded
        sv.entered = entry && entry->eval(snap);
        sv.done = sv.entered && exit && exit->eval(snap);
        if (!sv.entered) sv.waitingOn = entry ? entry->firstFalse(snap) : entry.error();
        else if (!sv.done) sv.waitingOn = exit ? exit->firstFalse(snap) : exit.error();
        if (stage.kind == StageKind::job) { const auto it = snap.jobs.find(stage.job.step); sv.failed = !sv.done && it != snap.jobs.end() && it->second.failed && it->second.tries >= 1 + stage.job.retries; }
        else sv.failed = sv.entered && snap.failed > 0;
        snap.stages[stage.name] = {sv.done, sv.entered && !sv.done, sv.failed};
        vocabulary.stages.push_back(stage.name);
        d.stages.push_back(std::move(sv));
    }
    return d;
}

/// The planning stage's question, while it is open.
bool openPlannerQuestion(const WorkflowRecord& wf)
{
    for (const auto& r : wf.requests) if (r.from == "planner" && r.kind == "clarification" && r.status == "open") return true;
    return false;
}

std::string substituted(std::string arg, const WorkflowRecord& wf)
{
    const auto engine = wf.spec.engineFor("planner");
    const std::string engineArg = engine ? engine->toArg() : std::string{};
    const std::string& request = wf.spec.taskText.empty() ? wf.spec.task : wf.spec.taskText;
    const std::string cap = std::to_string(wf.spec.maxTokensGiven ? wf.spec.maxTokens : 0);   // 0: the run set no cap
    const std::pair<const char*, const std::string*> names[] = {{"${task}", &wf.spec.task}, {"${sandbox}", &wf.spec.sandboxDir}, {"${workflow}", &wf.id}, {"${engine}", &engineArg}, {"${request}", &request}, {"${maxTokens}", &cap}};
    for (const auto& [name, value] : names)
        for (std::size_t at = arg.find(name); at != std::string::npos; at = arg.find(name, at + value->size())) arg.replace(at, std::string_view{name}.size(), *value);
    return arg;
}

/// "twice", as the engine has always said it.
std::string times(int n) { return n == 2 ? "twice" : std::to_string(n) + " times"; }

/// A stage of kind `job` that is entered and not done: start its job, wait for it, accept what it wrote, run it again, or fail the workflow.
/// Returns true when the workflow was finished (nothing else may be decided this pass).
bool advanceJobStage(const WorkflowRecord& wf, const Mine& mine, const WorkflowSettings& st, const Stage& stage, const Snapshot& snap, std::vector<WorkflowAction>& out)
{
    const JobParams& p = stage.job;
    std::string command = p.tool;
    if (p.tool == "kit:integrate") {
        if (!wf.plan) { out.push_back(finish(WorkflowState::failed, "stage '" + stage.name + "' cannot run: it integrates a plan's items, and there is no plan")); return true; }
        command = "kit-integrate";
    }
    const auto it = snap.jobs.find(p.step);
    const Snapshot::JobFacts facts = it == snap.jobs.end() ? Snapshot::JobFacts{} : it->second;
    const auto startIt = [&] {
        JobSpec s = baseJob(wf, st, p.step, command, p.tier, p.wallSeconds);
        s.argv = {st.exe, command};
        for (const auto& a : p.args) s.argv.push_back(substituted(a, wf));
        if (command == "kit-integrate") s.argv.insert(s.argv.end(), {"--budget-ms", budgetArg(p.wallSeconds)});
        if (command == "llm-planner") {
            if (const auto engine = wf.spec.engineFor("planner")) {
                s.leaseResource = engine->endpoint;
                s.leaseCap = std::max(1, engine->maxConcurrent);
            }
        }
        out.push_back(start(std::move(s)));
    };
    if (facts.tries == 0) startIt();
    else if (facts.active) {}   // wait
    else if (facts.succeeded) {
        // The job is done and the stage is not: either its output is still to be accepted, or the stage's exit asks for more than the job (a stall the
        // status shows, with the atom that is false).
        if (p.accept == "plan" && !wf.plan) { WorkflowAction a; a.kind = WorkflowAction::Kind::loadPlan; out.push_back(std::move(a)); }
        // A brief: the daemon reads the questions the job wrote and asks them or records the brief; while the owner's answer is awaited, nothing.
        if (p.accept == "brief" && wf.brief.empty() && !openPlannerQuestion(wf)) { WorkflowAction a; a.kind = WorkflowAction::Kind::settleBrief; out.push_back(std::move(a)); }
    }
    else if (facts.tries < 1 + p.retries) startIt();
    else {
        std::string note;
        for (const JobRecord* j : mine.all) if (j->spec.item.empty() && j->spec.role == p.step) note = j->note;   // the latest one's
        out.push_back(finish(WorkflowState::failed, facts.tries == 1 ? p.label + " failed: " + note : p.label + " failed " + times(facts.tries)));
        return true;
    }
    return false;
}

/// What a finished workflow achieved, from its stages: the standard process reads "all items accepted; integration passed".
std::string successNote(const Process& process)
{
    std::string note;
    for (const Stage& s : process.stages) {
        if (s.kind == StageKind::job && s.job.accept == "plan") continue;   // that there was a plan goes without saying
        note += (note.empty() ? "" : "; ") + (s.kind == StageKind::items ? std::string{"all items accepted"} : s.job.label + " passed");
    }
    return note.empty() ? "every stage is done" : note;
}

/// A gate that could not judge: it left no verdict (killed, or lost), or says the harness is at fault. The work is not to blame.
bool gateLost(const JobRecord& gate)
{
    if (!terminalJob(&gate) || gate.state == JobState::succeeded) return false;
    const auto said = verdictOf(gate);
    return !said || said->outcome == "infra";
}

/// What follows a gate that could not judge attempt `n`: the gate runs once more, then the owner is asked (a blocking request); no attempt is spent.
/// Returns false when the owner answered "stop": the item then fails.
bool retryLostGate(const WorkflowRecord& wf, const WorkflowSettings& st, const ItemView& v, int n, const JobRecord& gate, const std::string& tier, std::vector<WorkflowAction>& out)
{
    const auto lost = std::count_if(v.gates.begin(), v.gates.end(), [&](const JobRecord* g) { return g->spec.attempt == n && gateLost(*g); });
    std::vector<const RequestRecord*> asked;
    for (const auto& r : wf.requests)
        if (r.kind == "blocker" && r.from == "harness" && r.attempt == n && r.scope.size() == 1 && r.scope[0] == v.item->id) asked.push_back(&r);
    if (lost == 1) { out.push_back(start(gateJob(wf, st, *v.item, n, tier))); return true; }
    if (static_cast<long>(asked.size()) < static_cast<long>(lost) - 1) {
        const auto said = verdictOf(gate);
        const std::string fault = !said ? std::string{"gate_lost: the gate left no verdict (it was killed, or could not start)"}
                                        : std::string{said->cls ? toString(*said->cls) : "harness_defect"} + ": see the gate.txt of the attempt";
        WorkflowAction rq;
        rq.kind = WorkflowAction::Kind::raiseRequest;
        rq.request.kind = "blocker"; rq.request.from = "harness"; rq.request.attempt = n; rq.request.blocking = true;
        rq.request.scope = {v.item->id};
        rq.request.title = "The gate of '" + v.item->id + "' cannot run";
        rq.request.detail = "Attempt " + std::to_string(n) + " could not be judged twice, and it is not the worker's fault (" + fault + "). Repair the cause, then answer retry; no attempt is spent.";
        rq.request.options = {"retry", "stop the workflow"};
        out.push_back(std::move(rq));
        return true;
    }
    if (asked.empty() || asked.back()->status != "answered") return true;
    if (asked.back()->resolution == "stop") return false;
    out.push_back(start(gateJob(wf, st, *v.item, n, tier)));
    return true;
}

/// The stage of kind `items`: every item of the plan under its executor (a coordinator ascends, anything else is a leaf), in plan order.
/// Returns true when `advance` must return what is in `out` now (an item failed: see the end of the function).
bool advanceItems(const WorkflowRecord& wf, const std::vector<ItemView>& views, WorkflowSettings& st, const IDecisionPolicy& policy, bool anyActive, std::vector<WorkflowAction>& out)
{
    const Plan& plan = *wf.plan;
    // Harness limitations go to the owner before anything is built. A blocking one holds every item until answered; `stop` rejects the request.
    if (!plan.limitations.empty()) {
        const auto asked = std::ranges::find_if(wf.requests, [](const RequestRecord& r) { return r.kind == "requirement" && r.from == "planner"; });
        if (asked == wf.requests.end()) {
            WorkflowAction raise;
            raise.kind = WorkflowAction::Kind::raiseRequest;
            raise.request.kind = "requirement";
            raise.request.from = "planner";
            raise.request.blocking = std::ranges::any_of(plan.limitations, &PlanLimitation::blocking);
            raise.request.title = "The harness cannot deliver part of this request";
            for (const auto& l : plan.limitations)
                raise.request.detail += std::string{l.blocking ? "[blocking] " : "[degraded] "} + l.need + ": missing " + l.missing + ". Proposal: " + l.proposal + "\n";
            raise.request.detail += "Answer with --resolution retry to build the plan as it stands, or stop to reject the request and handle the harness first.";
            out.push_back(std::move(raise));
            return true;
        }
        if (asked->status == "answered" && asked->resolution == "stop" && !anyActive) {
            out.push_back(finish(WorkflowState::failed, "rejected: the harness cannot deliver the request (" + asked->id + ")"));
            return true;
        }
        if (asked->status == "answered" && asked->resolution == "stop") return true;
    }
    std::string failedItem;
    auto isAccepted = [&](const std::string& id) { for (const auto& v : views) if (v.item->id == id) return v.accepted; return false; };
    for (const ItemView& v : views) {
        if (v.accepted) continue;
        if (v.active) continue;
        if (!std::all_of(v.item->deps.begin(), v.item->deps.end(), isAccepted)) continue;
        if (blockedByRequest(wf, v.item->id)) continue;  // waiting for the owner or the architect: nothing new starts for this node
        if (workOf(*v.item) == Work::compose) {
            // The V's ascent. A coordinator has no agent step: when its parts are accepted its own tests run over them (a gate per round). A
            // failing round is sent down to the part the failure points at (the daemon picks it and writes the feedback), the part is redone,
            // and the coordinator integrates again, up to kMaxRoundTrips times; then the item fails with the evidence.
            const int kMaxRoundTrips = itemsStageOf(wf).ascent.maxRoundTrips;
            int round = 0;
            const JobRecord* g = nullptr;
            for (const JobRecord* x : v.gates) if (x->spec.attempt >= round) { round = static_cast<int>(x->spec.attempt); g = x; }
            if (!g) { out.push_back(start(gateJob(wf, st, *v.item, 1, "local"))); continue; }
            const DecisionRecord* cd = decisionFor(wf, v.item->id, round);
            if (!cd && gateLost(*g)) {
                if (!retryLostGate(wf, st, v, round, *g, "local", out)) failedItem = v.item->id;
                continue;
            }
            if (!cd) {
                int sends = 0;
                for (const auto& dd : wf.decisions) if (dd.item == v.item->id && dd.action == "sendDown") ++sends;
                const bool giveUp = sends >= kMaxRoundTrips;
                WorkflowAction rec;
                rec.kind = WorkflowAction::Kind::recordDecision;
                rec.item = v.item->id; rec.attempt = round; rec.decisionTier = "local";
                rec.decisionAction = giveUp ? "fail" : "sendDown";
                rec.decisionJson = std::string{"{\"action\":\""} + rec.decisionAction + "\",\"reasons\":[\"integration of '" + v.item->id + "' failed in round " + std::to_string(round) + "\",\"" +
                                   (giveUp ? "the round-trip budget (" + std::to_string(kMaxRoundTrips) + ") is spent: the item fails with the evidence" : "send the failure down to the part it points at, redo that part, integrate again") +
                                   "\"],\"inputs\":{\"item\":\"" + v.item->id + "\",\"attempt\":" + std::to_string(round) + ",\"sends\":" + std::to_string(sends) + "}}";
                out.push_back(std::move(rec));
                if (giveUp) failedItem = v.item->id;
                else { WorkflowAction sd; sd.kind = WorkflowAction::Kind::sendDown; sd.item = v.item->id; sd.attempt = round; out.push_back(std::move(sd)); }
            } else if (cd->action == "sendDown") {
                out.push_back(start(gateJob(wf, st, *v.item, round + 1, "local")));  // the redone part is accepted again: integrate once more
            } else failedItem = v.item->id;
            continue;
        }
        if (v.maxAttempt == 0) { out.push_back(start(agentJob(wf, st, *v.item, 1, "local"))); continue; }
        const int n = v.maxAttempt;
        const JobRecord* latest = v.latest;
        const DecisionRecord* d = decisionFor(wf, v.item->id, n);
        const bool disputed = d && d->action == "disputed";
        bool failed = false;
        const std::string& role = latest->spec.role;
        if (role == "agent" && !disputed) {
            const JobRecord* gate = nullptr;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n) gate = g;
            if (latest->state == JobState::succeeded && !gate) { out.push_back(start(gateJob(wf, st, *v.item, n, v.latestTier))); continue; }
            if (gate && !d && gateLost(*gate)) {
                if (!retryLostGate(wf, st, v, n, *gate, v.latestTier, out)) failedItem = v.item->id;
                continue;
            }
            failed = true;
        } else if (role == "decompose" && !disputed) {
            if (latest->state == JobState::succeeded && !wf.rejectedAmends.count(v.item->id + "#" + std::to_string(n))) {
                WorkflowAction a; a.kind = WorkflowAction::Kind::amendPlan; a.item = v.item->id; a.attempt = n; out.push_back(std::move(a));
                continue;
            }
            failed = true;
        } else if (role == "answer" && !disputed) {
            const std::string answer = latest->state == JobState::succeeded ? answerIn(latest->exitJson) : std::string{};
            if (!answer.empty() && !d) {
                for (const auto& r : wf.requests)
                    if (r.kind == "question" && r.from == v.item->id && r.attempt == n - 1 && r.status == "open") {
                        WorkflowAction a;
                        a.kind = WorkflowAction::Kind::answerRequest;
                        a.request.id = r.id; a.request.answer = answer.substr(0, 4000);
                        out.push_back(std::move(a));   // before the next attempt: its prompt carries the answer
                    }
                out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local")));
                continue;
            }
            failed = true;   // no answer: the ladder goes on as if nothing was asked, and the request stays open
        } else if (role == "rearchitect" && !disputed) {
            if (latest->state == JobState::succeeded && !d) { out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local"))); continue; }
            failed = true;
        }
        // A failed gate that reported a mend: the harness repairs the cause itself. The decision `mend` is journaled; the next attempt is the mend's action and
        // spends no rung of the ladder. The same signature is mended at most `maxPerItem` times for an item; after that the ladder below decides.
        if (!d && failed && !disputed && role == "agent" && writesCode(workOf(*v.item))) {
            const JobRecord* gate = nullptr;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n) gate = g;
            const LeafParams& leaf = itemsStageOf(wf).leaf;
            // No mend while the attempt left a section unaccepted (gate exit 8, row 75): what the gate could report is a consequence of the missing section.
            const bool firstCauseIsASection = gate && gateEnded(*gate, FailureClass::unacceptedSection);
            const auto mend = gate && gate->state != JobState::succeeded && leaf.mendsEnabled && !firstCauseIsASection ? mendIn(gate->exitJson, "result") : std::nullopt;
            const bool runnable = mend && (mend->action == "silence-unused" || (wf.spec.agent == "llm" && !wf.spec.engines.empty()));
            if (runnable && std::find(leaf.mendsDisabled.begin(), leaf.mendsDisabled.end(), mend->name) == leaf.mendsDisabled.end() && mendsApplied(wf, v.item->id, mend->name) < mend->maxPerItem) {
                const int applied = mendsApplied(wf, v.item->id, mend->name) + 1;
                json::Writer w;
                w.beginObject().kv("action", "mend").kv("signature", mend->name).kvRaw("mend", mend->toJson()).key("reasons").beginArray()
                    .str("the gate of '" + v.item->id + "' attempt " + std::to_string(n) + " failed with a known mechanical error: " + mend->error)
                    .str("mend '" + mend->name + "' (" + std::to_string(applied) + " of at most " + std::to_string(mend->maxPerItem) + " for this item): the harness applies '" + mend->action + "' to `" + mend->symbol + "` itself; no rung of the ladder is spent")
                    .endArray().key("inputs").beginObject().kv("item", v.item->id).kv("attempt", n).kv("applied", applied).endObject().endObject();
                WorkflowAction rec;
                rec.kind = WorkflowAction::Kind::recordDecision;
                rec.item = v.item->id; rec.attempt = n; rec.decisionAction = "mend"; rec.decisionTier = mend->name; rec.decisionJson = w.take();
                WorkflowRecord shadow = wf;   // the next attempt's job is built from the decision just recorded
                shadow.decisions.push_back({v.item->id, n, "mend", mend->name, rec.decisionJson});
                out.push_back(std::move(rec));
                out.push_back(start(agentJob(shadow, st, *v.item, n + 1, "local")));
                continue;
            }
        }
        // Two-way (docs/sessions/unified-workflow.md 3.9): a tester's failed attempt that asked for something is answered before any rung is spent. The
        // request is recorded, the planner's job answers it, and the part waits for that. Bounded: after kMaxRequests the ladder decides as ever.
        constexpr int kMaxRequests = 2;
        // A developer's concern is answered too (GW25), unless it says the tests are wrong and names the test file: that goes to the tests (GW29), not to the planner.
        bool testsDisputed = false;
        if (role == "agent" && writesCode(workOf(*v.item)))
            for (const auto& depId : v.item->deps) if (const WorkItem* dep = plan.find(depId); dep && workOf(*dep) == Work::tests) testsDisputed = concernDisputesTests(latest->exitJson, dep->files);
        if (!d && failed && !disputed && role == "agent" && (workOf(*v.item) == Work::tests || (writesCode(workOf(*v.item)) && !testsDisputed)) && itemsStageOf(wf).leaf.allowRequests) {
            const std::string asked = requestIn(latest->exitJson);
            const auto before = std::count_if(wf.decisions.begin(), wf.decisions.end(), [&](const DecisionRecord& x) { return x.item == v.item->id && x.action == "request"; });
            if (!asked.empty() && before < kMaxRequests) {
                json::Writer w;
                w.beginObject().kv("action", "request").key("reasons").beginArray()
                    .str("'" + v.item->id + "' attempt " + std::to_string(n) + " asked for something it needs: the planner answers it; no rung of the ladder is spent")
                    .endArray().key("inputs").beginObject().kv("item", v.item->id).kv("attempt", n).endObject().endObject();
                WorkflowAction rec;
                rec.kind = WorkflowAction::Kind::recordDecision;
                rec.item = v.item->id; rec.attempt = n; rec.decisionAction = "request"; rec.decisionTier = "planner"; rec.decisionJson = w.take();
                out.push_back(std::move(rec));
                WorkflowAction rq;
                rq.kind = WorkflowAction::Kind::raiseRequest;
                rq.request.kind = "question"; rq.request.from = v.item->id; rq.request.attempt = n; rq.request.blocking = false;
                rq.request.scope = {v.item->id};
                for (const auto& other : plan.items)   // the parts built on this one hear the answer too
                    if (std::find(other.deps.begin(), other.deps.end(), v.item->id) != other.deps.end()) rq.request.scope.push_back(other.id);
                rq.request.title = "'" + v.item->id + "' asks the planner";
                rq.request.detail = asked.substr(0, 4000);
                out.push_back(std::move(rq));
                out.push_back(start(architectJob(wf, st, *v.item, n + 1, "answer")));
                continue;
            }
        }
        // GW25: a developer's concern reaches the owner of the test or card it is about. A failed attempt whose job reported concerns raises one non-blocking proposal in the inbox
        // (scope: the item and what it depends on, the test's owner among them), once per attempt. It changes nothing in the ladder: it is a signal, not a rung.
        if (failed && role == "agent" && workOf(*v.item) != Work::tests && itemsStageOf(wf).leaf.allowRequests) {
            const std::string raised = requestIn(latest->exitJson);
            const bool already = std::any_of(wf.requests.begin(), wf.requests.end(), [&](const RequestRecord& r) { return r.kind == "proposal" && r.from == v.item->id && r.attempt == n; });
            if (!raised.empty() && !already) {
                WorkflowAction rq;
                rq.kind = WorkflowAction::Kind::raiseRequest;
                rq.request.kind = "proposal"; rq.request.from = v.item->id; rq.request.attempt = n; rq.request.blocking = false;
                rq.request.scope = {v.item->id};
                for (const auto& dep : v.item->deps) rq.request.scope.push_back(dep);
                rq.request.title = "'" + v.item->id + "' attempt " + std::to_string(n) + " raised a concern";
                rq.request.detail = raised.substr(0, 4000);
                out.push_back(std::move(rq));
            }
        }
        if (!d && (failed || disputed)) {
            DecisionContext ctx;
            ctx.workflow = wf.id; ctx.item = v.item->id; ctx.attempt = n;
            const int mended = mendsApplied(wf, v.item->id);   // a mend's attempt is the harness's work: it counts against no budget of the ladder
            const int failovers = failoversApplied(wf, v.item->id);   // horizontal provider failovers do not consume task attempts
            // An attempt that asked and was answered, and the planner's job on it, count against no budget either.
            ctx.localAttempts = v.localAttempts - mended - v.answersGiven - failovers; ctx.frontierAttempts = v.frontierAttempts;
            ctx.failedRole = role == "agent" ? (latest->state != JobState::succeeded ? "agent" : "gate") : role;
            ctx.failure = std::string{toString(latest->state)} + (latest->note.empty() ? "" : ": " + latest->note);
            ctx.complexity = v.item->complexity;
            ctx.frontier = st.offMachine.policy;
            ctx.maxLocalAttempts = wf.spec.maxLocalAttempts;
            ctx.depth = static_cast<int>(std::count(v.item->id.begin(), v.item->id.end(), '.'));
            ctx.totalAttempts = n - mended - v.answersGiven - v.answerJobs - failovers;
            if (wf.spec.ladder.has_value()) {
                ctx.providerHops = failovers;
                ctx.maxProviderHops = wf.spec.ladder->maxProviderHopsPerAttempt;
                if (!wf.spec.sandboxDir.empty()) {
                    const auto fc = attemptFailureClass(std::filesystem::path{wf.spec.sandboxDir} / "items" / v.item->id / ("attempt-" + std::to_string(n)));
                    if (fc.has_value()) {
                        ctx.failureClass = *fc;
                        if (failureCategory(*fc) == FailureCategory::provider) {
                            if (const auto nextEng = wf.spec.resolveEngine(engineRoleOf(workOf(*v.item)), st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls))
                                ctx.nextSiblingEngine = nextEng->name;
                        }
                    }
                }
            }
            ctx.splittable = v.item->files.size() > 1 || v.item->complexity >= 2;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::nearPass)) ctx.nearPass = true;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::sameFailures)) ctx.repeatedFailure = true;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::stuckNearPass)) ctx.nearPass = ctx.stuckNearPass = true;
            ctx.thinkTried = hasStrategy(wf, v.item->id, "think");
            for (const JobRecord* g : v.gates) if (gateEnded(*g, FailureClass::unacceptedSection)) { if (g->spec.attempt == n) ctx.unacceptedSection = true; else if (g->spec.attempt == n - 1) ctx.unacceptedBefore = true; }
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::interfaceGap)) ctx.interfaceGap = true;
            if (role == "agent" && exitCodeOf(*latest) == 4) ctx.oversize = true;
            if (wf.plan && !wf.plan->scaffold.empty() && !findFixture(wf.plan->task)) ctx.frontierHasReference = false;   // a planner wrote this plan: no reference exists for any of its items (docs/CLEAN_SLATE.md)
            else if (wf.plan) { const KitFixture* fixture = mockFixture(wf.plan->task, wf.plan->kit); ctx.frontierHasReference = fixture && !v.item->files.empty(); for (const auto& f : v.item->files) if (fixture && fixture->file(f, false).empty()) ctx.frontierHasReference = false; }
            ctx.setWork(workOf(*v.item));
            const LeafParams& leaf = itemsStageOf(wf).leaf;
            ctx.allowDecompose = leaf.allowDecompose; ctx.allowSections = leaf.allowSections; ctx.allowReviseTests = leaf.allowReviseTests;
            ctx.allowRearchitect = leaf.allowRearchitect; ctx.allowEscalate = leaf.allowEscalate; ctx.allowThinkFirst = leaf.allowThinkFirst;
            if (!leaf.allowNearPassRepair) ctx.maxNearPassRepairs = 0;
            if (const auto kit = kitOfItem(wf.spec.sandboxDir, plan, v.item->id)) ctx.divideBySections = kit->divideBySections;
            for (const auto& dd : wf.decisions) if (dd.item == v.item->id && dd.action == "sections") ctx.sectionsTried = true;
            // What the failing attempt WAS (row 73): the latest agent job of this item. A rung that would run the same executor again is skipped.
            for (const JobRecord* j : v.attempts) if (j->spec.tool == "llm-fork") ctx.forked = true;
            ctx.decomposeTried = v.decomposeTried;
            ctx.rearchitectTried = v.rearchitectTried;
            for (const auto& dd : wf.decisions) if (dd.item == v.item->id && dd.action == "reviseTests") ctx.reviseTried = true;
            {   // Did any of this item's tests ever fail? Only gates that say so count; one that does not say leaves the ladder as it was.
                bool reported = false, failedOnce = false;
                for (const JobRecord* g : v.gates)
                    if (const auto t = gateTestsIn(g->exitJson)) { reported = true; failedOnce = failedOnce || (t->ran && t->failed > 0); }
                ctx.testsNeverFailed = reported && !failedOnce;
            }
            const WorkItem* tester = nullptr;
            for (const auto& depId : v.item->deps) { const WorkItem* dep = plan.find(depId); if (dep && workOf(*dep) == Work::tests) { tester = dep; ctx.hasTesterDep = true; break; } }
            if (tester && role == "agent" && itemsStageOf(wf).leaf.allowRequests) ctx.concernDisputesTests = concernDisputesTests(latest->exitJson, tester->files);
            Decision dec = policy.decide(ctx);
            const bool restore = dec.action == Action::fail && v.restorable;  // fall back to the accepted version from before the dispute
            const auto order = strategyOrder(wf, engineRoleOf(workOf(*v.item)));
            const int usedStrategies = strategiesUsed(wf, v.item->id);
            const bool thinkFirst = dec.action == Action::think;   // the policy chose the first strategy itself (a stuck near pass); recorded as that strategy
            const bool strategy = thinkFirst || (dec.action == Action::fail && !restore && usedStrategies < static_cast<int>(order.size()));  // the manager acts before anyone is asked
            const std::string strategyName = thinkFirst ? "think" : strategy ? order[static_cast<std::size_t>(usedStrategies)] : std::string{};
            const bool defer = dec.action == Action::fail && !restore && !strategy && wf.spec.ask;  // governance on and every strategy tried: ask the owner instead of failing
            WorkflowAction rec;
            rec.kind = WorkflowAction::Kind::recordDecision;
            rec.item = v.item->id; rec.attempt = n; rec.decisionAction = restore ? "restored" : strategy ? "strategy" : defer ? "deferred" : toString(dec.action); rec.decisionTier = strategy ? strategyName : dec.tier;
            if (restore) dec.reasons.push_back("the re-run could not pass: the version accepted before the dispute is restored and the work continues with it");
            if (strategy && !thinkFirst) dec.reasons.push_back("the ladder is spent: the manager applies strategy '" + strategyName + "' (" + std::to_string(usedStrategies + 1) + " of " + std::to_string(order.size()) + ") and tries again");
            if (defer) dec.reasons.push_back("the ladder is exhausted: deferred to the owner (a blocking request), who can guide another attempt or stop");
            rec.decisionJson = toJson(ctx, dec);
            out.push_back(std::move(rec));
            switch (dec.action) {
                case Action::think:
                case Action::fail:
                    if (strategy) {
                        WorkflowAction ss;
                        ss.kind = WorkflowAction::Kind::setStrategy;
                        ss.item = v.item->id; ss.note = strategyName;
                        out.push_back(std::move(ss));
                        // the strategy file is written before the job starts, and the engine choice for "engine" is read from the decision just recorded
                        WorkflowRecord shadow = wf;
                        shadow.decisions.push_back({v.item->id, n, "strategy", strategyName, ""});
                        out.push_back(start(agentJob(shadow, st, *v.item, n + 1, "local")));
                    } else if (defer) {
                        WorkflowAction rq;
                        rq.kind = WorkflowAction::Kind::raiseRequest;
                        rq.request.kind = "escalation"; rq.request.from = "engine"; rq.request.attempt = n; rq.request.blocking = true;
                        rq.request.scope = {v.item->id};
                        rq.request.title = "'" + v.item->id + "' could not be completed";
                        rq.request.detail = "Every rung of the ladder was tried (" + std::to_string(ctx.totalAttempts) + " attempts). Last failure: " + ctx.failure + ". " + (dec.reasons.empty() ? std::string{} : dec.reasons.front() + ".");
                        rq.request.options = {"retry with my guidance", "stop the workflow"};
                        out.push_back(std::move(rq));
                    } else if (!restore) failedItem = v.item->id;
                    break;
                case Action::retry: case Action::escalate: case Action::failover: out.push_back(start(agentJob(wf, st, *v.item, n + 1, dec.tier.empty() ? "local" : dec.tier))); break;
                case Action::pause: {
                    WorkflowAction rq;
                    rq.kind = WorkflowAction::Kind::raiseRequest;
                    rq.request.kind = "blocker"; rq.request.from = "engine"; rq.request.attempt = n; rq.request.blocking = true;
                    rq.request.scope = {v.item->id};
                    rq.request.title = "'" + v.item->id + "' paused";
                    rq.request.detail = dec.reasons.empty() ? ctx.failure : dec.reasons.back();
                    rq.request.options = {"retry", "stop the workflow"};
                    out.push_back(std::move(rq));
                    break;
                }
                case Action::sections: {   // the executor of the next attempt is read from the decision just recorded
                    WorkflowRecord shadow = wf;
                    shadow.decisions.push_back({v.item->id, n, "sections", "local", ""});
                    out.push_back(start(agentJob(shadow, st, *v.item, n + 1, "local")));
                    break;
                }
                case Action::decompose: out.push_back(start(architectJob(wf, st, *v.item, n + 1, "decompose"))); break;
                case Action::rearchitect: out.push_back(start(architectJob(wf, st, *v.item, n + 1, "rearchitect"))); break;
                case Action::reviseTests: {
                    const ItemView* tv = nullptr;
                    for (const auto& x : views) if (tester && x.item->id == tester->id) tv = &x;
                    WorkflowAction w1; w1.kind = WorkflowAction::Kind::writeDispute; w1.item = tester->id; w1.fromItem = v.item->id; w1.attempt = n; out.push_back(std::move(w1));
                    WorkflowAction w2;
                    w2.kind = WorkflowAction::Kind::recordDecision; w2.item = tester->id; w2.attempt = tv ? tv->maxAttempt : 1; w2.decisionAction = "disputed";
                    w2.decisionJson = "{\"action\":\"disputed\",\"reasons\":[\"the tests of '" + tester->id + "' are disputed by a failing attempt of '" + v.item->id + "'\"],\"inputs\":{\"item\":\"" + tester->id + "\",\"attempt\":" + std::to_string(w2.attempt) + "}}";
                    out.push_back(std::move(w2));
                    break;
                }
            }
            continue;
        }
        if (!d) continue;
        // A decision is recorded; act on it if its follow-up job has not been submitted yet.
        if (d->action == "fail") failedItem = v.item->id;
        else if (d->action == "strategy" || d->action == "mend") out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local")));
        else if (d->action == "deferred" || d->action == "pause") {
            const RequestRecord* rq = escalationFor(wf, v.item->id, n);
            if (rq && rq->status == "answered") { if (rq->resolution == "stop") failedItem = v.item->id; else out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local"))); }
        }
        else if (d->action == "request") out.push_back(start(architectJob(wf, st, *v.item, n + 1, "answer")));
        else if (d->action == "decompose") out.push_back(start(architectJob(wf, st, *v.item, n + 1, "decompose")));
        else if (d->action == "rearchitect") out.push_back(start(architectJob(wf, st, *v.item, n + 1, "rearchitect")));
        else out.push_back(start(agentJob(wf, st, *v.item, n + 1, d->tier.empty() ? "local" : d->tier)));  // retry, escalate, reviseTests, disputed
    }
    if (!failedItem.empty()) {
        // Never discard progress (owner rule): an item that ran out of options stops its own branch, not the others. Jobs in flight and work this pass
        // started carry on; the workflow fails once nothing else can move (everything that depended on the failed item stays pending).
        if (anyActive || !out.empty()) return true;
        if (!anyActive) {
            // Name the FIRST cause (row 14), not whichever item the loop above reached last, and say what failed after it.
            const std::string cause = firstCause(wf).empty() ? failedItem : firstCause(wf);
            std::string note = "item '" + cause + "' failed after the policy ran out of options";
            const auto later = laterFailures(wf);
            if (!later.empty()) { note += " (it failed first; later failures:"; for (const auto& l : later) note += " '" + l + "'"; note += ")"; }
            // GW26 (6): integration cannot send the work back to planning; say so, since the owner otherwise looks for a re-plan that does not exist.
            if (const WorkItem* c = wf.plan ? wf.plan->find(cause) : nullptr; c && workOf(*c) == Work::compose)
                note += "; integration cannot return to planning in this process: the plan is not revised once it is accepted";
            out.push_back(finish(WorkflowState::failed, note));
        }
        return true;
    }
    return false;
}

}  // namespace

std::vector<WorkflowAction> advance(const WorkflowRecord& wf, const JobStore& store, const WorkflowSettings& settings, const IDecisionPolicy& policy)
{
    WorkflowSettings st = settings;
    st.offMachine = settings.offMachine.forWorkflow(wf.id);
    st.reservedCalls = 0;
    std::vector<WorkflowAction> out;
    if (wf.state != WorkflowState::running) return out;
    const Mine mine = jobsOf(wf, store);
    bool anyActive = false;
    for (const JobRecord* j : mine.all) {
        if (!terminalJob(j)) anyActive = true;
        if (j->spec.reservesOffMachineCall) ++st.reservedCalls;
    }

    if (wf.cancelRequested) {
        for (const JobRecord* j : mine.all) if (!terminalJob(j) && j->state != JobState::cancelling) {
            WorkflowAction a; a.kind = WorkflowAction::Kind::cancelJob; a.jobId = j->id; out.push_back(std::move(a));
        }
        if (!anyActive) out.push_back(finish(WorkflowState::cancelled, "cancelled by request"));
        return out;
    }

    // The process: its stages in order, each derived from the record, each doing what its kind says. No stage, step or tool is named here.
    std::vector<ItemView> views;
    if (wf.plan) for (const auto& it : wf.plan->items) views.push_back(viewOf(it, mine, wf));
    const Derived derived = derive(wf, mine, views);
    bool allDone = true;
    for (const StageView& sv : derived.stages) {
        allDone = allDone && sv.done;
        if (!sv.entered) continue;
        if (sv.stage->kind == StageKind::job) { if (!sv.done && advanceJobStage(wf, mine, st, *sv.stage, derived.snapshot, out)) return out; }
        else if (wf.plan && advanceItems(wf, views, st, policy, anyActive, out)) return out;
    }
    if (allDone) {
        std::string note = successNote(wf.spec.process), unanswered;
        for (const auto& r : wf.requests)
            if (r.kind == "question" && r.status == "open") unanswered += (unanswered.empty() ? "" : ", ") + r.id + " from '" + r.from + "'";
        if (!unanswered.empty()) note += "; NOT a clean pass, unanswered requests: " + unanswered;   // what was asked and never answered is never lost
        out.push_back(finish(WorkflowState::succeeded, note));
    }
    return out;
}

std::vector<StageStatus> stageStatuses(const WorkflowRecord& wf, const JobStore& store)
{
    const Mine mine = jobsOf(wf, store);
    std::vector<ItemView> views;
    if (wf.plan) for (const auto& it : wf.plan->items) views.push_back(viewOf(it, mine, wf));
    std::vector<StageStatus> r;
    for (const StageView& sv : derive(wf, mine, views).stages)
        r.push_back({sv.stage->name, sv.stage->kind == StageKind::job ? "job" : "items", sv.done ? "done" : sv.failed ? "failed" : sv.entered ? "active" : "waiting", sv.waitingOn});
    return r;
}

std::vector<ItemStatus> itemStatuses(const WorkflowRecord& wf, const JobStore& store)
{
    std::vector<ItemStatus> r;
    if (!wf.plan) return r;
    const Mine mine = jobsOf(wf, store);
    for (const auto& it : wf.plan->items) {
        const ItemView v = viewOf(it, mine, wf);
        ItemStatus s;
        s.id = it.id; s.title = it.title; s.attempts = v.maxAttempt; s.tier = v.latestTier;
        if (workOf(it) == Work::compose) { for (const JobRecord* x : v.gates) s.attempts = std::max<int>(s.attempts, static_cast<int>(x->spec.attempt)); s.tier = v.gates.empty() ? "" : "local"; }
        s.status = stateOf(v, wf);
        r.push_back(std::move(s));
    }
    return r;
}

}  // namespace sub0squad
