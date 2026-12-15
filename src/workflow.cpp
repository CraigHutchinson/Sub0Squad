#include "sub0squad/workflow.hpp"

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
    if (loopCore) {   // the loop core's settings, written only when it is on
        w.kvBool("loopCore", true).kvRaw("loop", loop.toJson());
        if (!loopScript.empty()) w.kvRaw("loopScript", loopScript);
        if (rootBudget != Envelope{}) w.key("rootBudget").beginObject().kv("tokens", static_cast<std::int64_t>(rootBudget.tokens)).kv("costUnits", rootBudget.costUnits).kv("wallSeconds", static_cast<std::int64_t>(rootBudget.wallSeconds)).endObject();
    }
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
                else if (k == "loopCore") s.loopCore = v.get_bool();
                else if (k == "loop") {
                    std::string_view r = v.raw_json();
                    auto p = LoopProcess::fromJson(r);
                    if (!p) throw std::runtime_error(p.error());
                    s.loop = std::move(*p);
                }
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

const JobParams* WorkflowSpec::jobStep(std::string_view name) const
{
    if (loopCore) { const RootStep* s = loop.step(name); return s ? &s->job : nullptr; }
    const Stage* s = process.stage(name);
    return s && s->kind == StageKind::job ? &s->job : nullptr;
}

bool WorkflowSpec::asksBrief() const
{
    if (loopCore) return std::any_of(loop.root.begin(), loop.root.end(), [](const RootStep& s) { return s.job.accept == "brief"; });
    return std::any_of(process.stages.begin(), process.stages.end(), [](const Stage& s) { return s.kind == StageKind::job && s.job.accept == "brief"; });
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
    std::string answer, resolution, by, triage, analysis, node, reason;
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
    else if (rec.type == "workflowContractRevised") {
        if (auto p = Plan::fromJson(planJson)) { w->plan = std::move(*p); w->revisions.push_back({node, static_cast<int>(rev), reason, by, rec.seq}); }
    }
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
        case WorkflowAction::Kind::reviseContract: return "reviseContract";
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
        case Kind::reviseContract: w.kv("item", item).kv("attempt", attempt); break;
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

// ---- the engine of process-1 ----------------------------------------------------------------------------------------------
// Everything a node does is in workflow_jobs.cpp; what is here is how this format finds the node: the stages of a `Process`, derived on every pass, the items
// stage walking the plan's items in order. The loop engine (loop_engine.cpp) reads the same record through a `LoopProcess`.

namespace {

/// The parameters of the stage that runs the plan's items (the standard values when the process has no such stage: nothing then runs an item).
const Stage& itemsStageOf(const WorkflowRecord& wf)
{
    static const Stage standard = [] { Stage s; s.kind = StageKind::items; return s; }();
    const Stage* st = wf.spec.process.itemsStage();
    return st ? *st : standard;
}

/// One stage as derived this pass. Nothing here is stored: it is a function of the workflow record and its jobs (docs/architecture/process-design.md section 1), so a dispute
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

Derived derive(const WorkflowRecord& wf, const Mine& mine, const std::vector<NodeView>& views)
{
    Derived d;
    Snapshot& snap = d.snapshot;
    snap.planPresent = wf.plan.has_value();
    snap.briefPresent = !wf.brief.empty();
    snap.openBlocking = anyOpenBlocking(wf);
    for (const NodeView& v : views) {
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

/// The stage of kind `items`: every item of the plan under its executor (a coordinator ascends, anything else is a leaf), in plan order.
/// Returns true when `advance` must return what is in `out` now.
bool advanceItems(const WorkflowRecord& wf, const std::vector<NodeView>& views, WorkflowSettings& st, const IDecisionPolicy& policy, bool anyActive, std::vector<WorkflowAction>& out)
{
    const Stage& stage = itemsStageOf(wf);
    const NodeRules rules = rulesOf(stage.leaf, stage.ascent);
    const NodeCtx nc{wf, st, rules, policy, views};
    if (advanceLimitations(nc, anyActive, out)) return true;
    std::string failedItem;
    const auto isAccepted = [&](const std::string& id) { for (const auto& v : views) if (v.item->id == id) return v.accepted; return false; };
    for (const NodeView& v : views) {
        if (v.accepted || v.active) continue;
        if (!std::all_of(v.item->deps.begin(), v.item->deps.end(), isAccepted)) continue;
        if (blockedByRequest(wf, v.item->id)) continue;  // waiting for the owner or the architect: nothing new starts for this node
        if (workOf(*v.item) == Work::compose) advanceBranch(nc, v, out, failedItem);
        else advanceLeaf(nc, v, out, failedItem);
    }
    return closeFailed(wf, failedItem, anyActive, out);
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

std::vector<WorkflowAction> advance(const WorkflowRecord& wf, const JobStore& store, const WorkflowSettings& settings, const IDecisionPolicy& policy)
{
    if (wf.spec.loopCore) return advanceLoop(wf, store, settings);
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
    std::vector<NodeView> views;
    if (wf.plan) for (const auto& it : wf.plan->items) views.push_back(viewOf(it, mine, wf));
    const Derived derived = derive(wf, mine, views);
    bool allDone = true;
    for (const StageView& sv : derived.stages) {
        allDone = allDone && sv.done;
        if (!sv.entered) continue;
        if (sv.stage->kind == StageKind::job) { if (!sv.done && advanceJobStep(wf, mine, st, sv.stage->name, sv.stage->job, derived.snapshot, out)) return out; }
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
    if (wf.spec.loopCore) return loopStageStatuses(wf, store);
    const Mine mine = jobsOf(wf, store);
    std::vector<NodeView> views;
    if (wf.plan) for (const auto& it : wf.plan->items) views.push_back(viewOf(it, mine, wf));
    std::vector<StageStatus> r;
    for (const StageView& sv : derive(wf, mine, views).stages)
        r.push_back({sv.stage->name, sv.stage->kind == StageKind::job ? "job" : "items", sv.done ? "done" : sv.failed ? "failed" : sv.entered ? "active" : "waiting", sv.waitingOn});
    return r;
}

std::vector<ItemStatus> itemStatuses(const WorkflowRecord& wf, const JobStore& store)
{
    if (wf.spec.loopCore) return loopItemStatuses(wf, store);
    std::vector<ItemStatus> r;
    if (!wf.plan) return r;
    const Mine mine = jobsOf(wf, store);
    for (const auto& it : wf.plan->items) {
        const NodeView v = viewOf(it, mine, wf);
        ItemStatus s;
        s.id = it.id; s.title = it.title; s.attempts = v.maxAttempt; s.tier = v.latestTier;
        if (workOf(it) == Work::compose) { for (const JobRecord* x : v.gates) s.attempts = std::max<int>(s.attempts, static_cast<int>(x->spec.attempt)); s.tier = v.gates.empty() ? "" : "local"; }
        s.status = stateOf(v, wf);
        r.push_back(std::move(s));
    }
    return r;
}

}  // namespace sub0squad
