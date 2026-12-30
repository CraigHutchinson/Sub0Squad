#include "job_args.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/paths.hpp"

#include "json_util.hpp"

#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/budget.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/review.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <cctype>
#include <filesystem>
#include <functional>

namespace sub0squad {

namespace {
constexpr std::string_view kHostedReservationLimit = "hosted call reservation limit reached; owner approval is required to resume";
/// How a refusal for want of an engine begins when the ladder pauses the workflow for it (`pauseWhenAllExhausted`) rather than failing it.
constexpr std::string_view kAwaitingEngine = "waiting for an engine: ";
/// How often one pass is asked again after a fault of the provider (a timeout, a 503, a reset): 15, 30, 60, 120 and 240 s of cooldown, about eight minutes of
/// outage and six reserved calls, then the node asks the owner. A used-up cap or quota is not counted here: waiting does not mend it.
constexpr long kMaxProviderRetries = 5;
}

NodeRules rulesOf(const LoopProcess& process)
{
    NodeRules r;
    r.author = process.author;
    r.wall = process.wall;
    r.moves = process.decide.moves;
    r.lacks = lacksOf(process.decide.moves);
    r.requests = process.decide.requests;
    r.sendBack = process.decide.sendBack;
    r.strategies = !process.decide.strategies.empty();
    r.maxDepth = process.delegate ? process.delegate->maxDepth : 2;
    r.maxRoundTrips = process.budget.branchPasses - 1;
    r.leafPasses = process.budget.leafPasses;
    return r;
}

static unsigned long long jobNumericId(std::string_view id)
{
    unsigned long long n = 0;
    if (id.starts_with("j-")) {
        for (std::size_t i = 2; i < id.size() && std::isdigit(static_cast<unsigned char>(id[i])); ++i) n = n * 10 + static_cast<unsigned long long>(id[i] - '0');
    }
    return n;
}

Mine jobsOf(const WorkflowRecord& wf, const JobStore& store)
{
    Mine m;
    for (const auto& j : store.jobs()) {
        if (j.spec.workflow != wf.id) continue;
        if (const auto it = wf.nodeResetAfterJob.find(j.spec.item); it != wf.nodeResetAfterJob.end() && !it->second.empty() && jobNumericId(j.id) <= jobNumericId(it->second)) continue;
        // A root step's jobs have no item: `project retry root.STEP` marks a watermark under that step's node id, which hides only the jobs of its role.
        if (j.spec.item.empty() && !wf.nodeResetAfterJob.empty()) {
            const auto step = std::ranges::find_if(wf.spec.process.root, [&](const RootStep& r) { return r.job.step == j.spec.role; });
            if (step != wf.spec.process.root.end())
                if (const auto it = wf.nodeResetAfterJob.find("root." + step->name); it != wf.nodeResetAfterJob.end() && !it->second.empty() && jobNumericId(j.id) <= jobNumericId(it->second)) continue;
        }
        m.all.push_back(&j);
        m.byItem[j.spec.item].push_back(&j);
    }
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
    if (wf.spec.harnessDiagnostics) s.env[kHarnessDiagnosticsVariable] = "1";   // every job of the run asks its model calls for harness reports
    return s;
}

bool terminalJob(const JobRecord* j) { return isTerminal(j->state); }
Disputed disputedOf(const WorkflowRecord& wf, const std::string& item)
{
    Disputed out;
    for (const auto& d : wf.decisions) {   // in the order they were made: a node may be disputed, and put back, at the pass it was restored at
        if (d.item != item) continue;
        if (d.action == "disputed") { out.at = std::max(out.at, d.attempt); out.restored = false; }
        else if (d.action == "restored" && d.attempt >= out.at) out.restored = true;
    }
    return out;
}

namespace {
/// The request that asks the owner to judge `rule` for `node`: one title per rule and node, its attempt the pass that put the rule on trial.
std::string trialTitle(const std::string& node, const std::string& rule) { return "Rule " + rule + " of the gate of '" + node + "' is disputed"; }

/// The owner's trials of `rule` for `node`, in the order they were asked; at pass `n` only, unless `n` is 0.
std::vector<const RequestRecord*> trialsOf(const WorkflowRecord& wf, const std::string& node, const std::string& rule, int n)
{
    std::vector<const RequestRecord*> asked;
    const std::string title = trialTitle(node, rule);
    for (const auto& r : wf.requests)
        if (r.kind == "blocker" && r.from == "harness" && r.title == title && (n == 0 || r.attempt == n) && r.scope.size() == 1 && r.scope[0] == node) asked.push_back(&r);
    return asked;
}

/// Whether the owner found `rule` wrong when it refused pass `n` of `node`, so that the attempts it refused are charged to no one: the latest answered trial
/// at that pass says `retry`, and the rule was never upheld for the node. An uphold is final (`ruleOnTrial` asks no more) and says every attempt stays
/// charged, the ones an earlier `retry` voided included: the rule that refused them is the rule the owner has since found right. An answer that names no
/// resolution is no judgement either way (the daemon refuses one, `needsResolution`).
bool foundWrong(const WorkflowRecord& wf, const std::string& node, const std::string& rule, int n)
{
    const RequestRecord* last = nullptr;
    for (const RequestRecord* r : trialsOf(wf, node, rule, 0)) {
        if (r->status != "answered") continue;
        if (r->resolution == "uphold") return false;
        if (r->attempt == n) last = r;
    }
    return last && last->resolution == "retry";
}
}  // namespace

NodeView viewOf(const WorkItem& it, const Mine& mine, const WorkflowRecord& wf)
{
    NodeView v;
    v.item = &it;
    const Disputed disputed = disputedOf(wf, it.id);
    std::set<int> taskPasses, briefPasses, localPasses, frontierPasses, answerPasses, answered;
    // Passes made against a contract that the parent has since revised (the send-back of a failing leaf) count against no budget of the new one, nor do those
    // before a dispute re-opened the node (calc-haiku-full-4: a tester sent its tests back had one pass, no repair, and the disputed tests were restored).
    int oldContract = 0;
    for (const auto& d : wf.decisions) {
        if (d.item == it.id && d.action == "askParent" && d.why == "failed" && it.rev > d.rev) oldContract = std::max(oldContract, d.attempt);
    }
    v.settledAt = std::max(oldContract, disputed.at);
    // Attempts the harness answers for: those a rule on trial refused (refusal.hpp), once the owner has found the rule wrong (`ruleOnTrial`).
    std::set<int> harnessVoided;
    for (const JobRecord* j : mine.of(it.id))
        if (j->spec.role == "gate" && j->state == JobState::failed)
            if (const auto said = verdictOf(*j); said && said->onTrial && foundWrong(wf, it.id, said->onTrial->rule, static_cast<int>(j->spec.attempt)))
                harnessVoided.insert(said->onTrial->attempts.begin(), said->onTrial->attempts.end());
    for (const JobRecord* j : mine.of(it.id)) {
        if (!terminalJob(j)) v.active = true;
        const std::string& role = j->spec.role;
        if (role == "agent" || role == "decompose" || role == "rearchitect" || role == "answer") {
            v.attempts.push_back(j);
            v.maxAttempt = std::max<int>(v.maxAttempt, static_cast<int>(j->spec.attempt));
            const int pass = static_cast<int>(j->spec.attempt);
            const bool ofThisBrief = pass > v.settledAt;
            if (voidsTaskAttempt(*j) || (role == "agent" && harnessVoided.contains(pass))) ++v.voidedAttempts;
            else {
                taskPasses.insert(pass);
                if (role == "answer") { answerPasses.insert(pass); if (j->state == JobState::succeeded) answered.insert(pass); }
                if (ofThisBrief) briefPasses.insert(pass);
                if (ofThisBrief && role == "agent") (j->spec.tier == "frontier-stub" ? frontierPasses : localPasses).insert(pass);
            }
            if (role == "decompose" && ofThisBrief) v.decomposeTried = true;
            if (role == "rearchitect" && ofThisBrief) v.rearchitectTried = true;
            if (!v.latest || j->spec.attempt >= v.latest->spec.attempt) { v.latest = j; v.latestTier = j->spec.tier; }
        } else if (role == "repair-review") {
            v.repairReview = j;
        } else if (role == "referee") {
            v.referee = j;
        } else if (role == "gate") {
            v.gates.push_back(j);
            if (voidsTaskAttempt(*j)) ++v.voidedAttempts;
            if (j->state == JobState::succeeded && j->spec.attempt > disputed.at) v.accepted = true;  // a dispute voids earlier acceptances
            else if (j->state == JobState::succeeded) v.restorable = true;
        }
    }
    // A pass that passed its gate is never lost to a later one: when the improvement asked of it (a review's revise) cannot pass, it is there to restore.
    for (const JobRecord* g : v.gates)
        if (g->state == JobState::succeeded && static_cast<int>(g->spec.attempt) < v.maxAttempt && static_cast<int>(g->spec.attempt) > oldContract) v.restorable = true;
    // A disputed item whose re-run could not pass keeps its earlier accepted version: the dispute ended with the decision "restored".
    if (v.restorable && disputed.restored) v.accepted = true;
    v.gatePassed = v.accepted;
    // A mend's pass is the harness's work, and an attempt that asked and was answered, with the planner's pass on it, is not the author's: none is charged,
    // whoever reads the count and over whichever passes.
    const auto charged = [&](const std::set<int>& passes, int after, bool answers) {
        const auto since = [&](const std::set<int>& of) { return static_cast<int>(std::distance(of.upper_bound(after), of.end())); };
        return std::max(0, static_cast<int>(passes.size()) - mendsApplied(wf, it.id, {}, after) - since(answered) - (answers ? since(answerPasses) : 0));
    };
    v.taskAttempts = charged(taskPasses, 0, true);
    v.briefAttempts = charged(briefPasses, v.settledAt, true);
    v.localAttempts = charged(localPasses, v.settledAt, false);
    v.frontierAttempts = static_cast<int>(frontierPasses.size());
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

std::string answersGivenTo(const WorkflowRecord& wf, const std::string& item)
{
    std::string out;
    for (const auto& r : wf.requests)
        if (r.from == item && r.status == "answered" && r.answeredBy != "harness" && !r.answer.empty()) out += "- " + r.answer + "\n";
    return out;
}

const DecisionRecord* decisionFor(const WorkflowRecord& wf, const std::string& item, int attempt)
{
    for (const auto& d : wf.decisions) if (d.item == item && d.attempt == attempt) return &d;
    return nullptr;
}

namespace {
const RequestRecord* escalationFor(const WorkflowRecord& wf, const std::string& item, int attempt)
{
    for (const auto& r : wf.requests) if ((r.kind == "escalation" || r.kind == "blocker") && r.attempt == attempt && r.scope.size() == 1 && r.scope[0] == item) return &r;
    return nullptr;
}
}  // namespace

std::string workRoute(const WorkflowRecord& wf, const WorkItem& it)
{
    const Work work = workOf(it);
    if (work == Work::tests || !wf.plan || !writesCode(work)) return std::string{engineRoleOf(work)};
    const auto qualified = [](const auto& entry) { return entry.first.starts_with("author."); };
    const bool haveQualified = wf.spec.ladder ? std::ranges::any_of(wf.spec.ladder->roles, qualified)
                                              : std::ranges::any_of(wf.spec.route, qualified);
    if (!haveQualified) return std::string{engineRoleOf(work)};
    const auto kit = kitOfItem(wf.spec.sandboxDir, *wf.plan, it.id);
    if (!kit || kit->authorDiscipline.empty()) return std::string{engineRoleOf(work)};
    std::string specialised = "author." + kit->authorDiscipline;
    if (wf.spec.ladder ? wf.spec.ladder->rungsFor(specialised) != nullptr : wf.spec.route.contains(specialised))
        return specialised;
    return std::string{engineRoleOf(work)};
}

namespace {

/// The task attempts `item` has spent before `attempt`: the attempts before it less those a provider fault voided by a hop to a sibling engine.
int taskAttemptsBefore(const WorkflowRecord& wf, const std::string& item, int attempt)
{
    int voided = 0;
    for (const auto& d : wf.decisions) if (d.item == item && d.action == "failover" && d.attempt < attempt) ++voided;
    return std::max(0, attempt - 1 - voided);
}

}  // namespace

std::size_t ladderRung(const WorkflowRecord& wf, std::string_view role, const std::string& item, int attempt)
{
    const auto* rungs = wf.spec.ladder ? wf.spec.ladder->rungsOf(role) : nullptr;
    if (!rungs || rungs->empty()) return 0;
    std::size_t climbed = 0;   // each `engine` strategy the manager applied before this attempt is one rung more
    for (const auto& d : wf.decisions) if (d.item == item && d.action == "strategy" && d.tier == "engine" && d.attempt < attempt) ++climbed;
    return std::min(LadderSpec::rungAfter(*rungs, taskAttemptsBefore(wf, item, attempt)) + climbed, rungs->size() - 1);
}

namespace {

// The manager's strategies, tried in order when an item's ladder is spent, before anything reaches the owner: think (reasoning on, a bigger
// budget), then a stronger engine when the item's rung has one above it. The owner decides intent and permissions, never how to solve a task.
std::vector<std::string> strategyOrder(const WorkflowRecord& wf, std::string_view role, const std::string& item, int attempt, bool strategies)
{
    if (!strategies) return {};   // the process turns the manager's strategies off (tier 0)
    std::vector<std::string> o{"think"};
    if (const auto* rungs = wf.spec.ladder ? wf.spec.ladder->rungsOf(role) : nullptr; rungs && ladderRung(wf, role, item, attempt + 1) + 1 < rungs->size()) o.push_back("engine");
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

/// The refusal of a job for want of an engine for `role`: one the owner can mend pauses the workflow when its ladder says so, and fails it otherwise.
std::string noEngine(const WorkflowRecord& wf, std::string_view role, const std::string& what)
{
    const bool waits = wf.spec.ladder && wf.spec.ladder->pauseWhenAllExhausted;
    return (waits ? std::string{kAwaitingEngine} : std::string{}) + "no healthy authorized engine for the " + std::string{role} + " role" + what +
           (waits ? "; enable, approve or reset one (`sub0squad engine`), then `sub0squad project resume " + wf.id + "`" : std::string{});
}

/// The engine of a role that completes chat (designer, planner, validator, architect, arbitrator, reviewer): the ladder's, or the routes', permitted under
/// the workflow's off-machine consent, never a command-line worker, and passing `also`. A healthy one first; else one that is only cooling down or used
/// up (the job meets the fault and pauses or retries as a worker's would), never one the owner disabled.
std::optional<EngineProfile> chatEngine(const WorkflowRecord& wf, const WorkflowSettings& st, std::string_view role, const std::function<bool(const EngineProfile&)>& also = {})
{
    if (auto healthy = wf.spec.resolveEngine(role, st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls, also)) return healthy;
    if (!st.engineHealth) return std::nullopt;
    return wf.spec.resolveEngine(role, nullptr, st.offMachine, st.nowSec, st.reservedCalls, [&](const EngineProfile& engine) {
        const auto health = st.engineHealth->stateOf(engine.name);
        return (!health || health->status != EngineHealthStatus::disabled) && (!also || also(engine));
    });
}

/// How an item with this work is executed: the spec's override if it has one (a tests node's `fork` is the canvas), else the process's choice.
std::string executorFor(const WorkflowSpec& spec, const AuthorParams& author, Work work)
{
    const bool tester = work == Work::tests;
    if (!spec.executor.empty()) return tester && spec.executor == "fork" ? std::string{"canvas"} : spec.executor;
    return tester ? author.testsExecutor : author.codeExecutor;
}

}  // namespace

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
                    else if (k == "refusedByDrive") t.refusedByDrive = g.value().get_bool();
                }
                if (said) out = t;
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return out;
}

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
                        else if (k == "onTrial") { std::string_view raw = h.value().raw_json(); said.onTrial = ruleOnTrialFromJson(raw); }
                        else if (k == "outside") { std::string_view raw = h.value().raw_json(); said.outside = outsideReachFromJson(raw); }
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

/// Every concern a worker's job reported (`{.., "result":{"concerns":[{"kind", "text"}]}}`, stance.hpp), in order.
std::vector<ConcernSaid> concernsIn(const std::string& exitJson)
{
    std::vector<ConcernSaid> out;
    if (exitJson.find("\"concerns\"") == std::string::npos) return out;
    try {
        json::withObject(exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object()) {
                    if (json::keyOf(g) != "concerns") continue;
                    for (auto x : g.value().get_array()) {
                        ConcernSaid c;
                        for (auto h : x.get_object()) {
                            const std::string_view k = json::keyOf(h);
                            if (k == "kind") c.kind = json::toString(h.value());
                            else if (k == "text") c.text = json::toString(h.value());
                        }
                        out.push_back(std::move(c));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}

/// A tester's request, as its job reported it: one paragraph per concern that asks for something.
/// A `better-idea` asks for nothing the part needs, so it is not one.
std::string requestIn(const std::string& exitJson)
{
    std::string asked;
    for (const auto& c : concernsIn(exitJson))
        if (c.kind != "better-idea" && !c.text.empty()) asked += (asked.empty() ? "" : "\n") + c.kind + ": " + c.text;
    return asked;
}

/// GW29: a concern a worker's job reported (`result.concerns`) that disputes the tests: kind `wrong` or `contradictory` naming one of `testFiles`, or any
/// kind naming one of the `failing` tests of them (file and name): the name quoted, or beside its file. One such concern is reason enough to send the
/// tests back before a second attempt is spent on a test that cannot pass.
bool concernDisputesTests(const std::string& exitJson, const std::vector<std::string>& testFiles,
                          const std::vector<std::pair<std::string, std::string>>& failing)
{
    const auto quoted = [](std::string_view text, const std::string& name) {
        return std::ranges::any_of(std::string_view{"`'\""}, [&](char q) { return text.contains(q + name + q); });
    };
    for (const auto& c : concernsIn(exitJson)) {
        if (c.kind == "wrong" || c.kind == "contradictory")
            for (const auto& file : testFiles) if (!file.empty() && c.text.contains(file)) return true;
        for (const auto& [file, name] : failing)
            if (!name.empty() && std::ranges::contains(testFiles, file) && c.text.contains(name) && (c.text.contains(file) || quoted(c.text, name))) return true;
    }
    return false;
}

bool namesFinding(std::string_view text, std::string_view id)
{
    if (id.empty()) return false;
    for (auto at = text.find(id); at != std::string_view::npos; at = text.find(id, at + 1)) {
        const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_'; };
        const bool before = at == 0 || !word(text[at - 1]);
        const bool after = at + id.size() >= text.size() || !word(text[at + id.size()]);
        if (before && after) return true;
    }
    return false;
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
int mendsApplied(const WorkflowRecord& wf, const std::string& item, const std::string& name, int after)
{
    int n = 0;
    for (const auto& d : wf.decisions) if (d.item == item && d.attempt > after && d.action == "mend" && (name.empty() || d.tier == name)) ++n;
    return n;
}

int failoversApplied(const WorkflowRecord& wf, const std::string& item, int attempt)
{
    int n = 0;   // each hop starts the next attempt, so the hops of one fault are the run of decisions that ends just before `attempt`
    while (std::ranges::any_of(wf.decisions, [&](const DecisionRecord& d) { return d.item == item && d.action == "failover" && d.attempt == attempt - 1 - n; })) ++n;
    return n;
}

namespace {
/// A text field of the job's published result; empty when it has none.
std::string resultField(const JobRecord& job, std::string_view key)
{
    if (job.exitJson.find("\"" + std::string{key} + "\"") == std::string::npos) return {};
    std::string out;
    try {
        json::withObject(job.exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object())
                    if (json::keyOf(g) == key) out = json::toString(g.value());
            }
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    return out;
}
}  // namespace

std::optional<FailureClass> jobFailureClass(const JobRecord& job) { return parseFailureClass(resultField(job, "failureClass")); }

bool voidsTaskAttempt(const JobRecord& job)
{
    if (job.state == JobState::lost || job.state == JobState::cancelled) return true;
    if (job.state != JobState::failed) return false;
    if (const auto fault = jobFailureClass(job)) return !burnsTaskAttempt(*fault);
    if (const auto verdict = verdictOf(job); verdict && verdict->cls) return !burnsTaskAttempt(*verdict->cls);
    return false;
}

bool stoppedByProvider(const JobRecord& job)
{
    if (job.state != JobState::failed) return false;
    const auto fault = jobFailureClass(job);
    return fault && (*fault == FailureClass::quotaExhausted || *fault == FailureClass::authRequired);
}

bool asksAgain(const WorkflowSettings& settings, const JobRecord& job) { return settings.engineHealth && stoppedByProvider(job); }

bool faultedByHarness(const JobRecord& job)
{
    if (job.state != JobState::failed) return false;
    const auto fault = jobFailureClass(job);
    return fault && failureCategory(*fault) == FailureCategory::harness;
}

namespace {
/// The loop core's scope check (loop-core.md B12): under a process that asks for one (`critique.scope` not `off`) the author is told to write `scope.json` first.
/// Only the session and mock authors take it; today's engine, and a process that asks for none, add nothing to the command line.
void addScopeArgs(JobSpec& job, const WorkflowRecord& wf)
{
    if (wf.spec.process.critique.scope != "off") job.argv.insert(job.argv.end(), {"--scope", wf.spec.process.critique.scope});
}
}  // namespace

/// The `context` settings that are not at their default, for a job whose role may ask or is laid what it may see (context_policy.hpp).
static void addContextArg(JobSpec& job, const WorkflowRecord& wf)
{
    if (const std::string context = wf.spec.process.context.toArg(); !context.empty()) job.argv.insert(job.argv.end(), {"--context", context});
}

std::expected<JobSpec, std::string> agentJob(const WorkflowRecord& wf, WorkflowSettings& st, const WorkItem& it, int attempt, const std::string& tier, const AuthorParams& author, const WallParams& wall)
{
    const std::string role = workRoute(wf, it);
    const std::size_t rung = ladderRung(wf, role, it.id, attempt);
    std::optional<EngineProfile> engine = wf.spec.resolveEngine(role, st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls, {}, rung);
    // A timed outage can leave one queued retry, held by the daemon until a half-open trial is due. With no such engine, one that is used up holds it too: the
    // workflow is then paused (`advancePass`), not failed, and `resume` admits the job.
    for (const bool timed : {true, false}) {
        if (engine || !st.engineHealth) break;
        engine = wf.spec.resolveEngine(role, nullptr, st.offMachine, st.nowSec, st.reservedCalls, [&](const EngineProfile& candidate) {
            const auto health = st.engineHealth->stateOf(candidate.name);
            if (!health) return false;
            const bool waits = health->status == EngineHealthStatus::cooldown || health->status == EngineHealthStatus::exhausted;
            return waits && (!timed || health->untilSec > 0.0);
        }, rung);
    }
    if (wf.spec.agent == "llm" && !engine) {
        if (st.offMachine.policy == OffMachinePolicy::ownerApprovedRun && st.reservedCalls >= st.offMachine.maxCalls)
            return std::unexpected(std::string{kHostedReservationLimit});
        return std::unexpected(noEngine(wf, role, " on item " + it.id));
    }
    const bool llm = wf.spec.agent == "llm" && engine.has_value();
    JobSpec s = baseJob(wf, st, "agent", llm ? "llm-agent" : "mock-agent", tier, llm && tier == "local" ? wall.agentLlm : wall.agentOther);
    s.item = it.id;
    s.attempt = attempt;
    // A mend (mends.hpp): the attempt IS the mend's action on what the attempt before it left. `silence-unused` is an edit by the harness with no model.
    const DecisionRecord* before = attempt > 1 ? decisionFor(wf, it.id, attempt - 1) : nullptr;
    const std::optional<MendMatch> mend = before && before->action == "mend" ? mendIn(before->json, "mend") : std::nullopt;
    if (mend && mend->action == "silence-unused") {
        s.tool = "mend-apply";
        s.argv = {st.exe, "mend-apply", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--action", mend->action, "--file", mend->file,
                  "--line", std::to_string(mend->line), "--column", std::to_string(mend->column), "--symbol", mend->symbol};
        s.wallSeconds = wall.agentOther;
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
                  "--model", engine->model, "--prompt", prompt, "--engine-name", engine->name};
        if (engine->leavesMachine()) s.argv.push_back("--off-machine");
        for (const auto& file : it.files) s.argv.insert(s.argv.end(), {"--allow-write", file});
        addContextArg(s, wf);
        return s;
    }
    if (llm) { s.leaseResource = wf.spec.ladder.has_value() ? ("engine:" + engine->name) : engine->endpoint; s.leaseCap = std::max(1, engine->maxConcurrent); }
    if (llm) {
        s.argv = {st.exe, "llm-agent", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--tier", tier, "--attempt", std::to_string(attempt), "--engine", engine->toArg(),
                  "--max-tokens", std::to_string(wf.spec.maxTokens), "--timeout", "1700", "--treatment", wf.spec.treatment, "--repair-turns", std::to_string(wf.spec.repairTurns), "--size-budget", std::to_string(wf.spec.sizeBudget)};
        const bool sections = before && before->action == "sections";   // the ladder chose forked sections for this attempt
        const std::string executor = executorFor(wf.spec, author, workOf(it));
        if ((executor == "fork" || sections || mend) && tier == "local" && workOf(it) != Work::tests) {   // a developer's item as forked sections; the gate job judges the merged files
            s.tool = "llm-fork";   // the job says what it is: the policy reads it to never repeat the failing attempt's executor (row 73)
            s.argv = {st.exe, "llm-fork", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--engine", engine->toArg(),
                      "--max-tokens", std::to_string(wf.spec.maxTokens), "--timeout", "1700", "--repair-turns", std::to_string(wf.spec.repairTurns), "--agent-exit", "1"};
            if (!author.contractSections) s.argv.insert(s.argv.end(), {"--contract-sections", "0"});
            if (!author.memberSections) s.argv.insert(s.argv.end(), {"--member-sections", "0"});
            if (!author.thrashControl) s.argv.insert(s.argv.end(), {"--thrash-control", "0"});
            if (mend) s.argv.insert(s.argv.end(), {"--mend-section", mend->symbol, "--mend-file", mend->file});   // add-section: only the missing function is written
            addContextArg(s, wf);
        }
        else if (executor != "session") s.argv.insert(s.argv.end(), {"--executor", "canvas"});
        if (wf.spec.stance != "baseline") s.argv.insert(s.argv.end(), {"--stance", wf.spec.stance});   // only when set, so a baseline job's command line is unchanged
        if (s.tool == "llm-agent" && executor == "session") addScopeArgs(s, wf);
    } else {
        s.argv = {st.exe, "mock-agent", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--tier", tier, "--attempt", std::to_string(attempt)};
        for (const auto& i : wf.spec.inject) { s.argv.push_back("--inject"); s.argv.push_back(i); }
        addScopeArgs(s, wf);
    }
    return s;
}

/// What a job of `wallSeconds` can spend: the wall less the 10 s it needs to say what happened.
namespace { std::string budgetArg(int wallSeconds) { return std::to_string(std::max(wallSeconds - 10, 5) * 1000); }
}  // namespace

JobSpec gateJob(const WorkflowRecord& wf, const WorkflowSettings& st, const WorkItem& it, int attempt, const std::string& tier, int wallSeconds, std::string_view role)
{
    JobSpec s = baseJob(wf, st, std::string{role}, "kit-gate", tier, wallSeconds);
    s.item = it.id;
    s.attempt = attempt;
    s.argv = {st.exe, "kit-gate", "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--budget-ms", budgetArg(wallSeconds)};
    if (role == "regate") s.argv.insert(s.argv.end(), {"--accepted", "1"});   // judged again: what is accepted, a validator's repairs included, not the pass's output
    return s;
}

std::expected<JobSpec, std::string> architectJob(const WorkflowRecord& wf, const WorkflowSettings& st, const WorkItem& it, int attempt, const char* mode, const WallParams& wall)
{
    const bool llm = wf.spec.agent == "llm";
    const auto engine = llm ? chatEngine(wf, st, "architect") : std::nullopt;
    if (llm && !engine) return std::unexpected(noEngine(wf, "architect", " (" + std::string{mode} + " of item " + it.id + ")"));
    JobSpec s = baseJob(wf, st, mode, llm ? "llm-architect" : "mock-architect", "local", llm ? wall.architectLlm : wall.architectOther);  // three turns of up to 1700 s each: the first real timeout killed a correction mid-turn
    s.item = it.id;
    s.attempt = attempt;
    s.argv = {st.exe, llm ? "llm-architect" : "mock-architect", "--mode", mode, "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt)};
    if (std::string_view{mode} == "decompose" && wf.spec.process.delegate && wf.spec.process.delegate->flexibleDivision)
        s.argv.insert(s.argv.end(), {"--flexible-division", "1"});
    if (llm) {
        s.leaseResource = engine->endpoint; s.leaseCap = std::max(1, engine->maxConcurrent);
        s.argv.push_back("--engine"); s.argv.push_back(engine->toArg()); s.argv.push_back("--timeout"); s.argv.push_back("1700");
        addContextArg(s, wf);
    }
    return s;
}

WorkflowAction start(JobSpec spec) { WorkflowAction a; a.kind = WorkflowAction::Kind::startJob; a.job = std::move(spec); return a; }
WorkflowAction finish(WorkflowState s, std::string note) { WorkflowAction a; a.kind = WorkflowAction::Kind::finish; a.finalState = s; a.note = std::move(note); return a; }
/// Fail closed when a role has no eligible engine. A mock result would hide a routing failure.
WorkflowAction start(std::expected<JobSpec, std::string> job)
{
    if (!job) return finish(job.error() == kHostedReservationLimit || job.error().starts_with(kAwaitingEngine) ? WorkflowState::paused : WorkflowState::failed, job.error());
    return start(std::move(*job));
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

const char* stateOf(const NodeView& v, const WorkflowRecord& wf)
{
    int attempts = v.maxAttempt;
    if (workOf(*v.item) == Work::compose) for (const JobRecord* x : v.gates) attempts = std::max<int>(attempts, static_cast<int>(x->spec.attempt));
    const DecisionRecord* d = attempts ? decisionFor(wf, v.item->id, attempts) : nullptr;
    return v.accepted ? "accepted" : v.active ? "running" : (d && d->action == "fail") ? "failed" : "pending";
}

// ---- roles -------------------------------------------------------------------------------------------------------------

namespace {

/// The value after `flag` in a job's command line, "" when there is none.
}  // namespace

std::string engineNameOf(const JobSpec& spec)
{
    std::string engine = jobArg(spec.argv, "engine");
    if (const auto eq = engine.find('='); eq != std::string::npos) engine.resize(eq);
    if (engine.empty() && spec.leaseResource.starts_with("engine:")) engine = spec.leaseResource.substr(7);
    return engine;
}

std::string actorOf(const JobSpec& spec)
{
    const std::string& role = spec.role;
    const bool mock = spec.tool.starts_with("mock-");
    const std::string engine = mock ? std::string{"mock"} : engineNameOf(spec);
    const auto named = [&](const char* kind) { return std::string{kind} + ":" + (engine.empty() ? spec.tool : engine); };
    if (spec.tool == "mend-apply") return "harness:mend";
    if (role == "agent" || role == "decompose" || role == "rearchitect" || role == "answer" || role == "revise" || role == "referee") return named("author");
    if (role == "review" || role == "repair-review") return named("reviewer");
    if (role == "arbitrate") return named("arbitrator");
    if (spec.tool == "llm-planner" || spec.tool == "mock-planner") return named("planner");
    if (spec.tool == "llm-designer" || spec.tool == "mock-designer") return named("designer");
    if (spec.tool == "llm-validate") return named("validator");
    if (spec.tool == "plan-questions") return named("clarifier");
    return "harness:" + spec.tool;
}

std::string engineOf(std::string_view actor)
{
    const auto colon = actor.find(':');
    if (colon == std::string_view::npos || actor.starts_with("harness:")) return {};
    return std::string{actor.substr(colon + 1)};
}

namespace {

/// The engine of a review that is `how` (`other-engine` or `fresh-context`) of the work of `author`'s engine. A ladder or a route says the reviewer's
/// engines (`chatEngine`); otherwise they are the completion engines in order. `other-engine` takes none named `author`; `fresh-context` takes the
/// author's own when it can review, else the first that can. Always permitted under the owner's consent, never disabled, never a command-line worker.
[[nodiscard]] std::optional<EngineProfile> reviewerEngine(const WorkflowRecord& wf, const WorkflowSettings& st, std::string_view author, std::string_view how)
{
    const bool other = how == "other-engine";
    if (wf.spec.ladder || wf.spec.route.contains("reviewer"))
        return chatEngine(wf, st, "reviewer", [&](const EngineProfile& engine) { return !other || engine.name != author; });
    std::optional<EngineProfile> first;
    for (const auto& raw : wf.spec.engines) {
        auto p = EngineProfile::parse(raw);
        const auto health = p && st.engineHealth ? st.engineHealth->stateOf(p->name) : std::nullopt;
        if (!p || p->isCli() || (other && p->name == author) || !st.offMachine.permits(p->name, p->leavesMachine(), wf.spec.dataClass, st.reservedCalls) ||
            (health && health->status == EngineHealthStatus::disabled)) continue;
        if (!other && p->name == author) return std::move(*p);
        if (!first) first = std::move(*p);
    }
    return first;
}

} // namespace

std::string independenceFor(const WorkflowRecord& wf, const WorkflowSettings& st, const std::vector<std::string>& fallback, std::string_view authorEngine)
{
    const bool llm = wf.spec.agent == "llm";
    for (const std::string& how : fallback) {
        if (how == "mechanical") return how;
        if (!llm) return how;   // scripted reviewers: every way a reviewer can be found is available, and the script says which it was
        if (reviewerEngine(wf, st, authorEngine, how)) return how;
    }
    return "mechanical";
}

std::expected<JobSpec, std::string> reviewJob(const WorkflowRecord& wf, WorkflowSettings& st, const WorkItem& it, int attempt, const std::string& independence,
                                              std::string_view authorEngine, const CritiqueParams& critique, const WallParams& wall, int panel)
{
    const bool llm = wf.spec.agent == "llm";
    const std::optional<EngineProfile> engine = llm ? reviewerEngine(wf, st, authorEngine, independence) : std::nullopt;
    if (llm && !engine) return std::unexpected(noEngine(wf, "reviewer", " (a " + independence + " review of item " + it.id + ")"));
    JobSpec s = baseJob(wf, st, "review", llm ? "llm-reviewer" : "mock-reviewer", "local", llm ? wall.reviewLlm : wall.reviewOther);
    s.item = it.id;
    s.attempt = attempt;
    s.argv = {st.exe, s.tool, "--workflow-dir", wf.spec.sandboxDir, "--item", it.id, "--attempt", std::to_string(attempt), "--independence", independence};
    if (panel != 1) s.argv.insert(s.argv.end(), {"--panel", std::to_string(panel)});
    if (llm) {
        s.leaseResource = engine->endpoint;
        s.leaseCap = std::max(1, engine->maxConcurrent);
        s.argv.insert(s.argv.end(), {"--engine", engine->toArg(), "--timeout", "1700"});
        if (critique.scope != "off") s.argv.insert(s.argv.end(), {"--scope", critique.scope});
    }
    return s;
}

std::expected<JobSpec, std::string> arbitrateJob(const WorkflowRecord& wf, const WorkflowSettings& st, std::string_view node, int attempt, std::string_view question, const WallParams& wall)
{
    const bool llm = wf.spec.agent == "llm";
    const auto engine = llm ? chatEngine(wf, st, "arbitrator") : std::nullopt;
    if (llm && !engine) return std::unexpected(noEngine(wf, "arbitrator", " (" + std::string{question} + ")"));
    JobSpec s = baseJob(wf, st, "arbitrate", llm ? "llm-architect" : "mock-architect", "local", llm ? wall.architectLlm : wall.architectOther);
    s.item = std::string{node};
    s.attempt = attempt;
    s.argv = {st.exe, s.tool, "--mode", "arbitrate", "--workflow-dir", wf.spec.sandboxDir, "--item", std::string{node}, "--attempt", std::to_string(attempt), "--question", std::string{question}};
    if (llm) {
        s.leaseResource = engine->endpoint;
        s.leaseCap = std::max(1, engine->maxConcurrent);
        s.argv.insert(s.argv.end(), {"--engine", engine->toArg(), "--timeout", "1700"});
        addContextArg(s, wf);
    }
    return s;
}

namespace {

/// The object under `result.KEY` of a job's `exitJson`, read by `read` over its fields.
template <class F>
bool readResult(const JobRecord& job, std::string_view key, F&& read)
{
    if (job.exitJson.find(key) == std::string::npos) return false;
    bool found = false;
    try {
        json::withObject(job.exitJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "result") continue;
                for (auto g : f.value().get_object()) {
                    if (json::keyOf(g) != key) continue;
                    for (auto h : g.value().get_object()) read(json::keyOf(h), h.value());
                    found = true;
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return false; }
    return found;
}

}  // namespace

std::optional<ReviewSaid> reviewOf(const JobRecord& job)
{
    ReviewSaid said;
    const bool found = readResult(job, "review", [&](std::string_view k, auto v) {
        if (k == "verdict") said.verdict = json::toString(v);
        else if (k == "independence") said.independence = json::toString(v);
        else if (k == "now") said.now = static_cast<int>(v.get_int64());
        else if (k == "findings") said.findings = static_cast<int>(v.get_int64());
    });
    return found ? std::optional<ReviewSaid>{said} : std::nullopt;
}

std::optional<ArbitrationSaid> arbitrationOf(const JobRecord& job)
{
    ArbitrationSaid said;
    const bool found = readResult(job, "arbitration", [&](std::string_view k, auto v) {
        if (k == "decision") said.decision = json::toString(v);
        else if (k == "intent") said.intent = v.get_bool();
    });
    return found && !said.decision.empty() ? std::optional<ArbitrationSaid>{said} : std::nullopt;
}

bool retryLost(const WorkflowRecord& wf, const std::string& node, int n, long lost, const std::string& title, const std::string& detail, const std::function<WorkflowAction()>& again, std::vector<WorkflowAction>& out)
{
    std::vector<const RequestRecord*> asked;
    for (const auto& r : wf.requests)
        if (r.kind == "blocker" && r.from == "harness" && r.attempt == n && r.scope.size() == 1 && r.scope[0] == node && r.title == title) asked.push_back(&r);
    if (lost == 1) { out.push_back(again()); return true; }
    if (static_cast<long>(asked.size()) < lost - 1) {
        WorkflowAction rq;
        rq.kind = WorkflowAction::Kind::raiseRequest;
        rq.request.kind = "blocker"; rq.request.from = "harness"; rq.request.attempt = n; rq.request.blocking = true;
        rq.request.scope = {node};
        rq.request.title = title;
        rq.request.detail = detail;
        rq.request.options = {"retry", "stop the workflow"};
        out.push_back(std::move(rq));
        return true;
    }
    if (asked.empty() || asked.back()->status != "answered") return true;
    if (asked.back()->resolution == "stop") return false;
    out.push_back(again());
    return true;
}

namespace {
bool retryLostGate(const WorkflowRecord& wf, const WorkflowSettings& st, const NodeRules& rules, const NodeView& v, int n, const JobRecord& gate, const std::string& tier, std::vector<WorkflowAction>& out)
{
    const auto lost = std::count_if(v.gates.begin(), v.gates.end(), [&](const JobRecord* g) { return g->spec.attempt == n && gateLost(*g); });
    const auto said = verdictOf(gate);
    const std::string fault = !said ? std::string{toString(FailureClass::gateLost)} + ": the gate left no verdict (it was killed, or could not start)"
                                    : std::string{said->cls ? toString(*said->cls) : "harness_defect"} + ": see the gate.txt of the attempt";
    return retryLost(wf, v.item->id, n, lost, "The gate of '" + v.item->id + "' cannot run",
                     "Attempt " + std::to_string(n) + " could not be judged twice, and it is not the worker's fault (" + fault + "). Repair the cause, then answer retry; no attempt is spent.",
                     [&] { return start(gateJob(wf, st, *v.item, n, tier, rules.wall.gate)); }, out);
}

enum class Held { no, yes, failed };

/// A gate whose refusal put a disputed rule on trial (refusal.hpp): the owner judges the rule before another attempt is spent. `retry` (the rule was wrong
/// and is repaired) judges pass `n` again, and the attempts it refused are charged to no one (`viewOf`); `uphold` (the rule is right) lets the refusal stand
/// and the ladder go on, and the rule is not put on trial for this node again; `stop` fails the node.
Held ruleOnTrial(const WorkflowRecord& wf, const WorkflowSettings& st, const NodeRules& rules, const NodeView& v, int n, const JobRecord& gate, const std::string& tier, std::vector<WorkflowAction>& out)
{
    const auto said = verdictOf(gate);
    if (!said || !said->onTrial) return Held::no;
    const std::string& rule = said->onTrial->rule;
    if (std::ranges::any_of(trialsOf(wf, v.item->id, rule, 0), [](const RequestRecord* r) { return r->status == "answered" && r->resolution == "uphold"; })) return Held::no;
    const auto asked = trialsOf(wf, v.item->id, rule, n);
    const auto tried = std::ranges::count_if(v.gates, [&](const JobRecord* g) {
        const auto other = g->spec.attempt == static_cast<unsigned>(n) ? verdictOf(*g) : std::nullopt;
        return other && other->onTrial && other->onTrial->rule == rule;
    });
    if (static_cast<long>(asked.size()) < tried) {
        std::string earlier;
        for (const int a : said->onTrial->attempts) earlier += (earlier.empty() ? "" : ", ") + std::to_string(a);
        WorkflowAction rq;
        rq.kind = WorkflowAction::Kind::raiseRequest;
        rq.request.kind = "blocker"; rq.request.from = "harness"; rq.request.attempt = n; rq.request.blocking = true;
        rq.request.scope = {v.item->id};
        rq.request.title = trialTitle(v.item->id, rule);
        rq.request.detail = std::format("The worker of '{}' disputes rule {}, and the rule refused its changed work for the same thing in attempts {} and {}:\n{}\n"
                                        "Judge the rule. If it misread the file, repair it and answer retry: attempt {} is judged again, and attempts {} are charged to "
                                        "no one. If it is right, answer uphold: the refusal stands, every attempt stays charged and the ladder goes on.",
                                        v.item->id, rule, earlier, n, readArtefact(wf.spec.sandboxDir, artefact::gateText, {v.item->id, n}),
                                        n, earlier);
        rq.request.options = {"retry", "uphold", "stop the workflow"};
        out.push_back(std::move(rq));
        return Held::yes;
    }
    const RequestRecord& last = *asked.back();
    if (last.status != "answered") return Held::yes;
    if (last.resolution == "stop") return Held::failed;
    out.push_back(start(gateJob(wf, st, *v.item, n, tier, rules.wall.gate)));
    return Held::yes;
}

/// A gate of pass `n` that holds the node: a rule on trial, or a gate that could not judge (`retryLostGate`). `failed` when the owner stopped the node.
Held gateHolds(const WorkflowRecord& wf, const WorkflowSettings& st, const NodeRules& rules, const NodeView& v, int n, const JobRecord& gate, const std::string& tier, std::vector<WorkflowAction>& out)
{
    if (const Held trial = ruleOnTrial(wf, st, rules, v, n, gate, tier, out); trial != Held::no) return trial;
    if (!gateLost(gate)) return Held::no;
    return retryLostGate(wf, st, rules, v, n, gate, tier, out) ? Held::yes : Held::failed;
}

/// The tier of a `fail` decision that is the plan's, not the work's.
constexpr std::string_view kPlanTier = "plan";

/// What the gate of `v`'s latest pass found at fault in the plan; nullopt when nothing.
std::optional<OutsideReach> planFaultOf(const NodeView& v)
{
    const JobRecord* gate = nullptr;
    for (const JobRecord* g : v.gates) if (static_cast<int>(g->spec.attempt) == v.maxAttempt) gate = g;
    const auto said = gate && terminalJob(gate) ? verdictOf(*gate) : std::nullopt;
    return said ? said->outside : std::nullopt;
}

/// A gate that found the failure outside the item's reach (`OutsideReach`). No attempt is spent, and the author is not asked again. A page whose writer can be
/// waited for is: the edge is added and the same pass is judged again, once, when the page is there. Anything else needs another plan, which this process has
/// no way to ask for: the node fails with that reason, once for all the items a broken build holds (`heldByPlanFault`). A check nobody can pass is tried as any
/// check is (`onTrial`), not here.
Held outsideReach(const NodeCtx& nc, const NodeView& v, int n, const JobRecord& gate, const std::string& tier, std::vector<WorkflowAction>& out)
{
    const auto said = verdictOf(gate);
    if (!said || !said->outside || said->outside->check) return Held::no;
    const OutsideReach& fault = *said->outside;
    const Plan& plan = *nc.wf.plan;
    const std::string& id = v.item->id;
    const auto built = plan.dependencyClosure(id);
    // A writer of what is at fault that is itself built on this item: no wait can be added, and only the tests can change.
    const bool later = !fault.shared && std::ranges::any_of(fault.writers, [&](const std::string& w) {
        return !w.empty() && w != id && plan.dependencyClosure(w).contains(id);
    });
    int metAsTests = 0;   // the gates of this pass that have found it
    // Tests that need what is written later go to their author at once, no pass of the item's spent: they are sent back, and the same pass is judged again once
    // they are accepted. Once: tests that still need it end the node below.
    if (later) {
        const auto tester = std::ranges::find_if(plan.items, [&](const WorkItem& it) {
            return std::ranges::contains(v.item->deps, it.id) && workOf(it) == Work::tests &&
                   std::ranges::any_of(it.files, [&](const std::string& f) { return std::ranges::contains(v.item->gate.tests, f); });
        });
        metAsTests = static_cast<int>(std::ranges::count_if(v.gates, [&](const JobRecord* g) {
            const auto one = static_cast<int>(g->spec.attempt) == n ? verdictOf(*g) : std::nullopt;
            return one && one->outside && !one->outside->check;
        }));
        if (tester != plan.items.end() && metAsTests == 1) {
            const std::string mark = "\"gate\":\"" + gate.id + "\"";
            if (std::ranges::any_of(nc.wf.decisions, [&](const DecisionRecord& d) { return d.item == tester->id && d.action == "disputed" && d.json.contains(mark); })) {
                out.push_back(start(gateJob(nc.wf, nc.st, *v.item, n, tier, nc.rules.wall.gate)));
                return Held::yes;
            }
            const auto at = std::ranges::find_if(nc.views, [&](const NodeView& x) { return x.item->id == tester->id; });
            const int pass = at == nc.views.end() ? 1 : at->maxAttempt;
            std::string why = fault.why + ". That is written only after '" + id + "' is done, so no test that grades '" + id + "' may need it";
            if (std::ranges::any_of(fault.files, [](const std::string& f) { return f.ends_with(".html"); }))
                why += ": load what is tested into a document of the test's own (openPage({ html }))";
            WorkflowAction send;
            send.kind = WorkflowAction::Kind::writeDispute; send.item = tester->id; send.fromItem = id; send.attempt = n; send.note = why;
            out.push_back(std::move(send));
            WorkflowAction rec;
            rec.kind = WorkflowAction::Kind::recordDecision;
            rec.item = tester->id; rec.attempt = pass; rec.decisionAction = "disputed";
            json::Writer w;
            w.beginObject().kv("action", "disputed").key("reasons").beginArray().str(why).endArray()
                .key("inputs").beginObject().kv("item", tester->id).kv("attempt", pass).kv("gate", gate.id).endObject().endObject();
            rec.decisionJson = w.take();
            out.push_back(std::move(rec));
            return Held::yes;
        }
    }
    if (!fault.shared && std::ranges::none_of(fault.writers, [&](const std::string& w) { return w.empty() || w == id || plan.dependencyClosure(w).contains(id); })) {
        std::string waits;
        for (const std::string& writer : std::set<std::string>(fault.writers.begin(), fault.writers.end()))
            if (!built.contains(writer)) waits += (waits.empty() ? "" : ",") + writer;
        if (!waits.empty()) {
            WorkflowAction a;
            a.kind = WorkflowAction::Kind::addWaits;
            a.item = id; a.note = waits;
            out.push_back(std::move(a));
            return Held::yes;
        }
        const auto met = std::ranges::count_if(v.gates, [&](const JobRecord* g) {
            const auto one = static_cast<int>(g->spec.attempt) == n ? verdictOf(*g) : std::nullopt;
            return one && one->outside;
        });
        if (met == 1) { out.push_back(start(gateJob(nc.wf, nc.st, *v.item, n, tier, nc.rules.wall.gate))); return Held::yes; }
    }
    WorkflowAction rec;
    rec.kind = WorkflowAction::Kind::recordDecision;
    rec.item = id; rec.attempt = n; rec.decisionAction = "fail"; rec.decisionTier = kPlanTier;
    json::Writer w;
    w.beginObject().kv("action", "fail").kv("tier", kPlanTier).key("reasons").beginArray().str(fault.why)
        .str(std::string{"no change to the item's own files can pass its gate, so no attempt is charged and none is made: "} +
             (metAsTests > 1 ? "its tests were sent back and still cannot pass" : "the plan's scaffold or the order of its items has to change"))
        .endArray().key("inputs").beginObject().kv("item", id).kv("attempt", n).endObject().kvRaw("outside", toJson(fault)).endObject();
    rec.decisionJson = w.take();
    out.push_back(std::move(rec));
    return Held::yes;
}
}  // namespace

bool heldByPlanFault(const NodeCtx& nc, const WorkItem& item, const std::vector<WorkflowAction>& out)
{
    const auto isRecorded = [&](const NodeView& v) {
        const DecisionRecord* d = decisionFor(nc.wf, v.item->id, v.maxAttempt);
        return (d && d->action == "fail" && d->tier == kPlanTier) ||
               std::ranges::any_of(out, [&](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::recordDecision && a.item == v.item->id && a.decisionTier == kPlanTier; });
    };
    const auto built = nc.wf.plan->dependencyClosure(item.id);
    return std::ranges::any_of(nc.views, [&](const NodeView& v) {
        if (v.item->id == item.id || !isRecorded(v)) return false;
        const auto fault = planFaultOf(v);
        const auto mayMend = [&](const std::string& id) { return id == item.id || built.contains(id); };
        return fault && fault->shared && std::ranges::none_of(fault->writers, mayMend) && std::ranges::none_of(fault->uses, mayMend);
    });
}

namespace {
std::string substituted(std::string arg, const WorkflowRecord& wf, const std::string& engineArg)
{
    const std::string& request = wf.spec.taskText.empty() ? wf.spec.task : wf.spec.taskText;
    const std::string cap = std::to_string(wf.spec.maxTokensGiven ? wf.spec.maxTokens : 0);   // 0: the run set no cap
    const std::string polish = wf.spec.polish.empty() ? polishLevel("", wf.spec.scope).name : wf.spec.polish;
    const std::pair<const char*, const std::string*> names[] = {{"${task}", &wf.spec.task}, {"${sandbox}", &wf.spec.sandboxDir}, {"${workflow}", &wf.id}, {"${engine}", &engineArg}, {"${request}", &request}, {"${maxTokens}", &cap}, {"${scope}", &wf.spec.scope}, {"${polish}", &polish}};
    for (const auto& [name, value] : names)
        for (std::size_t at = arg.find(name); at != std::string::npos; at = arg.find(name, at + value->size())) arg.replace(at, std::string_view{name}.size(), *value);
    return arg;
}

/// The planning stage's question, while it is open.
bool openPlannerQuestion(const WorkflowRecord& wf)
{
    for (const auto& r : wf.requests) if (r.from == "planner" && r.kind == "clarification" && r.status == "open") return true;
    return false;
}

}  // namespace

std::string times(int n) { return n == 2 ? "twice" : std::to_string(n) + " times"; }

/// A stage of kind `job` that is entered and not done: start its job, wait for it, accept what it wrote, run it again, or fail the workflow.
/// Returns true when the workflow was finished (nothing else may be decided this pass).
bool advanceJobStep(const WorkflowRecord& wf, const Mine& mine, const WorkflowSettings& st, const std::string& name, const JobParams& p, const Snapshot& snap, std::vector<WorkflowAction>& out)
{
    std::string command = p.tool;
    if (p.tool == "kit:integrate") {
        if (!wf.plan) { out.push_back(finish(WorkflowState::failed, "stage '" + name + "' cannot run: it integrates a plan's items, and there is no plan")); return true; }
        command = "kit-integrate";
    }
    const auto it = snap.jobs.find(p.step);
    const Snapshot::JobFacts facts = it == snap.jobs.end() ? Snapshot::JobFacts{} : it->second;
    // A step that names `${engine}` runs on the engine of its own role (the designer, the planner, the validator: the step's name).
    const bool usesEngine = std::ranges::any_of(p.args, [](const std::string& a) { return a.contains("${engine}"); });
    const auto startIt = [&] {
        const auto engine = usesEngine && wf.spec.agent == "llm" ? chatEngine(wf, st, p.step) : std::nullopt;
        if (usesEngine && wf.spec.agent == "llm" && !engine) { out.push_back(start(std::expected<JobSpec, std::string>{std::unexpected(noEngine(wf, p.step, " (stage '" + name + "')"))})); return; }
        JobSpec s = baseJob(wf, st, p.step, command, p.tier, p.wallSeconds);
        s.argv = {st.exe, command};
        const std::string engineArg = engine ? engine->toArg() : std::string{};
        for (const auto& a : p.args) s.argv.push_back(substituted(a, wf, engineArg));
        if (command == "llm-planner")   // the settings that are not at their default
            for (const auto& [flag, policy] : {std::pair{"--findings", wf.spec.process.findings.toArg()}, std::pair{"--context", wf.spec.process.context.toArg()}})
                if (!policy.empty()) s.argv.insert(s.argv.end(), {flag, policy});
        if (command == "kit-integrate") s.argv.insert(s.argv.end(), {"--budget-ms", budgetArg(p.wallSeconds)});
        if (engine) {
            s.leaseResource = engine->endpoint;
            s.leaseCap = std::max(1, engine->maxConcurrent);
        }
        out.push_back(start(std::move(s)));
    };
    const JobRecord* latest = nullptr;
    for (const JobRecord* job : mine.all)
        if (job->spec.item.empty() && job->spec.role == p.step) latest = job;
    // A refusal under the provider's usage policy: nothing in the harness is broken, and the same request would be refused again.
    if (latest && latest->state == JobState::failed && jobFailureClass(*latest) == FailureClass::providerRefused) {
        const std::string call = resultField(*latest, "stoppedCall");
        out.push_back(finish(WorkflowState::paused, "stage '" + name + "' stopped: " + std::string{toString(FailureClass::providerRefused)} +
                             ": the model's provider refused " + (call.empty() ? "a request of step '" + p.step + "'" : "the request of `" + call + "`") +
                             " under its usage policy; it needs the owner's decision (there is nothing to repair), then `sub0squad project resume " + wf.id + "`"));
        return true;
    }
    if (latest && faultedByHarness(*latest)) {
        out.push_back(finish(WorkflowState::paused, "stage '" + name + "' has an infrastructure fault; repair it, then `sub0squad project resume " + wf.id + "`"));
        return true;
    }
    // The cap, the quota or the key: waiting and running again cannot help, and failing would end a run that only needs the owner.
    if (latest && stoppedByProvider(*latest)) {
        out.push_back(finish(WorkflowState::paused, "stage '" + name + "' stopped: " + std::string{toString(*jobFailureClass(*latest))} +
                             " (the spend or call cap or the provider quota is used up, or the key is refused); raise or repair it, then `sub0squad project resume " + wf.id + "`"));
        return true;
    }
    // A lost job spends no try, so a step whose job dies every time would be paid for without end: it is run once more, then the owner is asked, as for a node.
    const auto lost = std::ranges::count_if(mine.all, [&](const JobRecord* j) { return j->spec.item.empty() && j->spec.role == p.step && j->state == JobState::lost; });
    if (latest && latest->state == JobState::lost && wf.spec.process.lostJob == "rerun") {
        const auto again = [&] { startIt(); WorkflowAction a = std::move(out.back()); out.pop_back(); return a; };
        if (!retryLost(wf, "root." + name, 0, lost, "The " + p.label + " step cannot run", "Its job was lost twice. Repair the cause, then answer retry.", again, out)) {
            out.push_back(finish(WorkflowState::failed, p.label + ": stopped by the owner after its job was lost " + times(static_cast<int>(lost))));
            return true;
        }
    }
    else if (facts.tries == 0) startIt();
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

bool advanceLimitations(const NodeCtx& nc, bool anyActive, std::vector<WorkflowAction>& out)
{
    const WorkflowRecord& wf = nc.wf;
    const Plan& plan = *wf.plan;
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
    return false;
}

/// A `rearchitect` or `answer` job that changed the card recorded the pass's `contract`: the daemon applies it (`reviseContract`, which raises the node's revision and
/// journals it) before the next attempt is built from the plan.
void reviseCard(const WorkflowRecord& wf, const WorkItem& item, int pass, std::vector<WorkflowAction>& out)
{
    const auto change = contractChangeFromJson(readArtefact(wf.spec.sandboxDir, artefact::contract, {item.id, pass}));
    if (!change || change->decision != "revised") return;
    WorkflowAction a;
    a.kind = WorkflowAction::Kind::reviseContract;
    a.item = item.id;
    a.attempt = pass;
    out.push_back(std::move(a));
}

namespace {
/// What asks the daemon to set `tests` aside for a failing pass, one action for each item that writes some.
void setAside(const std::vector<std::pair<std::string, SetAside>>& tests, const std::string& item, int pass, std::vector<WorkflowAction>& out)
{
    std::map<std::string, std::vector<SetAside>> byOwner;
    for (const auto& [owner, test] : tests) byOwner[owner].push_back(test);
    for (const auto& [owner, theirs] : byOwner) {
        WorkflowAction a;
        a.kind = WorkflowAction::Kind::setAside;
        a.item = owner; a.fromItem = item; a.attempt = pass; a.note = setAsideJson(theirs);
        out.push_back(std::move(a));
    }
}

/// Whether anyone is there to judge a pass: a model that may be asked, or a scripted ruling.
bool hasJudge(const WorkflowRecord& wf, const WorkflowSettings& st, const std::string& item, int pass)
{
    if (wf.spec.agent == "llm") return chatEngine(wf, st, "architect").has_value();
    if (wf.spec.loopScript.empty()) return false;
    const auto script = loopScriptFromJson(wf.spec.loopScript);
    return script && script->ruling(item, pass);
}
}  // namespace

/// The trial of the failing tests that no draft has passed (referee.hpp), before anything is spent on the failure of pass (or integration round) `n`: true
/// while it goes on. What comes back unchanged is set aside; what no judge has ruled on is put to one, once a pass; a test or card line at fault is put right.
/// Each time the same pass is judged again, which takes no attempt. What is left is the product's, or stands because nobody could rule on it: the ladder's.
bool onTrial(const WorkflowRecord& wf, const WorkflowSettings& st, const NodeRules& rules, const NodeView& v, int n, std::vector<WorkflowAction>& out)
{
    const JobRecord* gate = nullptr;
    for (const JobRecord* g : v.gates) if (g->spec.attempt == n) gate = g;
    if (!gate) return false;
    const auto judgeAgain = [&] { out.push_back(start(gateJob(wf, st, *v.item, n, v.latestTier.empty() ? "local" : v.latestTier, rules.wall.gate))); return true; };
    const JobRecord* judge = v.referee && v.referee->spec.attempt == n ? v.referee : nullptr;
    // A pass that passed its gate has a judge of its own: one before that gate ruled on what failed then.
    if (judge && gate->state == JobState::succeeded && judge->submittedSeq < gate->submittedSeq) judge = nullptr;
    if (judge && asksAgain(st, *judge)) { out.push_back(start(architectJob(wf, st, *v.item, n, "referee", rules.wall))); return true; }
    if (judge && judge->state == JobState::succeeded && gate->submittedSeq < judge->submittedSeq) {
        const auto ruled = judgementFromJson(readArtefact(wf.spec.sandboxDir, artefact::referee, {v.item->id, n}));
        std::set<std::string> owners;
        if (ruled) for (const TestRuling& r : ruled->rulings) if (!r.test.empty()) owners.insert(r.testsItem);
        const bool amendsCards = ruled && !ruled->amends().empty();
        if (amendsCards || !owners.empty()) {
            if (amendsCards) reviseCard(wf, *v.item, n, out);
            for (const std::string& owner : owners) {
                WorkflowAction a;
                a.kind = WorkflowAction::Kind::amendTests;
                a.item = owner; a.fromItem = v.item->id; a.attempt = n;
                out.push_back(std::move(a));
            }
            return judgeAgain();
        }
    }
    std::set<int> sentBack;
    for (const DecisionRecord& d : wf.decisions)
        if (d.item == v.item->id && (d.action == "reviseTests" || d.action == "sendBackTests")) sentBack.insert(d.attempt);
    const bool noJudge = judge || !hasJudge(wf, st, v.item->id, n);   // asked already, or there is none
    const Trial trial = trialOf(wf.spec.sandboxDir, *wf.plan, *v.item, n, sentBack, noJudge);
    if (!trial.aside.empty()) { setAside(trial.aside, v.item->id, n, out); return judgeAgain(); }
    if (trial.unjudged.empty() || noJudge) return false;
    out.push_back(start(architectJob(wf, st, *v.item, n, "referee", rules.wall)));
    return true;
}

void advanceBranch(const NodeCtx& nc, const NodeView& v, std::vector<WorkflowAction>& out, std::string& failedNode)
{
    const WorkflowRecord& wf = nc.wf;
    WorkflowSettings& st = nc.st;
    const NodeRules& rules = nc.rules;
            // The V's ascent. A coordinator has no agent step: when its parts are accepted its own tests run over them (a gate per round). A
            // failing round is sent down to the part the failure points at (the daemon picks it and writes the feedback), the part is redone,
            // and the coordinator integrates again, up to kMaxRoundTrips times; then the item fails with the evidence.
            const int kMaxRoundTrips = rules.maxRoundTrips;
            int round = 0;
            const JobRecord* g = nullptr;
            for (const JobRecord* x : v.gates) if (x->spec.attempt >= round) { round = static_cast<int>(x->spec.attempt); g = x; }
            if (!g) { out.push_back(start(gateJob(wf, st, *v.item, 1, "local", rules.wall.gate))); return; }
            const DecisionRecord* cd = decisionFor(wf, v.item->id, round);
            if (const Held held = cd ? Held::no : gateHolds(wf, st, rules, v, round, *g, "local", out); held != Held::no) {
                if (held == Held::failed) failedNode = v.item->id;
                return;
            }
            if (!cd && onTrial(wf, st, rules, v, round, out)) return;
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
                if (giveUp) failedNode = v.item->id;
                else { WorkflowAction sd; sd.kind = WorkflowAction::Kind::sendDown; sd.item = v.item->id; sd.attempt = round; out.push_back(std::move(sd)); }
            } else if (cd->action == "sendDown") {
                out.push_back(start(gateJob(wf, st, *v.item, round + 1, "local", rules.wall.gate)));  // the redone part is accepted again: integrate once more
            } else failedNode = v.item->id;
            return;
}

/// What the judge of pass `n` held the product at fault for, for whoever works on it next; `all` when that is every test the pass failed.
struct ProductFaults
{
    std::string told;
    bool all = false;
};
static ProductFaults productFaults(const std::string& sandbox, const std::string& item, int n)
{
    ProductFaults out;
    const auto ruled = judgementFromJson(readArtefact(sandbox, artefact::referee, {item, n}));
    if (!ruled) return out;
    const auto failing = failingTestsIn(readArtefact(sandbox, artefact::verdict, {item, n}));
    std::size_t held = 0;
    for (const TestRuling& r : ruled->rulings) {
        if (r.ruling != "product" || r.testsItem == item || !std::ranges::contains(failing, std::pair{r.file, r.name})) continue;
        ++held;
        out.told += "A judge read the failing test \"" + r.name + "\" against the cards and holds the code at fault: " + r.why + " (\"" + r.quote + "\")\n";
    }
    out.all = held > 0 && held == failing.size();
    return out;
}

/// Whether the node has used every pass it may ever have (`Envelope::lifetime`), whatever its present brief has left.
static bool lifetimeSpent(const NodeCtx& nc, const NodeView& v)
{
    const Envelope env = envelopeOf(nc.wf.spec.process, *nc.wf.plan, v.item->id, nc.wf.spec.rootBudget);
    return env.lifetime > 0 && v.taskAttempts >= env.lifetime;
}

void advanceLeaf(const NodeCtx& nc, const NodeView& v, std::vector<WorkflowAction>& out, std::string& failedNode)
{
    const WorkflowRecord& wf = nc.wf;
    WorkflowSettings& st = nc.st;
    const NodeRules& rules = nc.rules;
    const Plan& plan = *wf.plan;
    const auto& views = nc.views;
        if (v.maxAttempt == 0) {
            // Its tests are accepted by now: what they import and another item writes is waited for before the first attempt.
            std::vector<std::string> sources;
            if (writesCode(workOf(*v.item)))
                for (const auto& dep : v.item->deps) {
                    const WorkItem* tests = plan.find(dep);
                    if (!tests || workOf(*tests) != Work::tests) continue;
                    for (const auto& file : tests->files)
                        sources.push_back(acceptedText(wf.spec.sandboxDir, dep, file).value_or(std::string{}));
                }
            std::string waits;
            for (const auto& dep : testImportWaits(plan, v.item->id, sources)) waits += (waits.empty() ? "" : ",") + dep;
            if (!waits.empty()) { WorkflowAction a; a.kind = WorkflowAction::Kind::addWaits; a.item = v.item->id; a.note = waits; out.push_back(std::move(a)); return; }
            out.push_back(start(agentJob(wf, st, *v.item, 1, "local", rules.author, rules.wall))); return;
        }
        const int n = v.maxAttempt;
        const JobRecord* latest = v.latest;
        const DecisionRecord* d = decisionFor(wf, v.item->id, n);
        // A pass can hold more decisions after the first (sent back to its parent; accepted or restored, then disputed): the one that ends it, or that re-opens
        // it, is the one to act on.
        for (const auto& later : wf.decisions)
            if (later.item == v.item->id && later.attempt == n && (later.action == "fail" || later.action == "deferred" || later.action == "disputed")) d = &later;
        const bool disputed = d && d->action == "disputed";
        bool failed = false;
        const std::string& role = latest->spec.role;
        // A job that was stopped (`down`, `cancel JOB`) was not judged: it is run again as the attempt it was, not as a next one decided from nothing. So is
        // the planner's job on a node when a used-up cap or a refused key stopped it: its rung is not spent, and the queued job pauses the run.
        const bool planners = role == "decompose" || role == "rearchitect" || role == "answer";
        if (!d && ((latest->state == JobState::cancelled && (role == "agent" || planners)) || (planners && st.engineHealth && stoppedByProvider(*latest)))) {
            out.push_back(start(role == "agent" ? agentJob(wf, st, *v.item, n, v.latestTier, rules.author, rules.wall) : architectJob(wf, st, *v.item, n, role.c_str(), rules.wall)));
            return;
        }
        if (!d && role == "agent" && latest->state == JobState::failed) {
            const auto fault = jobFailureClass(*latest);
            // A fault of the provider: the same pass is asked again, a bounded number of times, unless the ladder has a sibling engine to hop to. Where the
            // engine is used up the retry is queued and held, and the workflow pauses until the owner resumes it: no pass and no decision is spent.
            if (fault && failureCategory(*fault) == FailureCategory::provider && st.engineHealth &&
                (stoppedByProvider(*latest) || *fault == FailureClass::rateLimited || *fault == FailureClass::engineUnavailable || *fault == FailureClass::engineTimeout)) {
                const auto health = st.engineHealth->stateOf(engineNameOf(latest->spec));
                const std::string route = workRoute(wf, *v.item);
                const auto eligible = wf.spec.resolveEngine(route, st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls, {}, ladderRung(wf, route, v.item->id, n));
                const bool held = !eligible && health && !st.engineHealth->isEligible(health->engineId, st.nowSec);
                const auto faults = std::ranges::count_if(v.attempts, [&](const JobRecord* j) {
                    return j->spec.attempt == n && j->spec.role == "agent" && j->state == JobState::failed && !stoppedByProvider(*j) && jobFailureClass(*j) &&
                           failureCategory(*jobFailureClass(*j)) == FailureCategory::provider;
                });
                // With a ladder and an engine free, the hop below is the answer; with none there is nothing to hop to.
                if ((held || !wf.spec.ladder) && (stoppedByProvider(*latest) || faults <= kMaxProviderRetries)) {
                    // Same logical attempt; no new repair decision or task-attempt rung. Admission waits for the provider cooldown.
                    out.push_back(start(agentJob(wf, st, *v.item, n, v.latestTier, rules.author, rules.wall)));
                    return;
                }
            }
        }
        if (role == "agent" && !disputed) {
            const JobRecord* gate = nullptr;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n) gate = g;
            if (latest->state == JobState::succeeded && !gate) { out.push_back(start(gateJob(wf, st, *v.item, n, v.latestTier, rules.wall.gate))); return; }
            if (gate && !d && outsideReach(nc, v, n, *gate, v.latestTier, out) != Held::no) return;
            if (const Held held = gate && !d ? gateHolds(wf, st, rules, v, n, *gate, v.latestTier, out) : Held::no; held != Held::no) {
                if (held == Held::failed) failedNode = v.item->id;
                return;
            }
            failed = true;
        } else if (role == "decompose" && !disputed) {
            if (latest->state == JobState::succeeded && !wf.rejectedAmends.count(v.item->id + "#" + std::to_string(n))) {
                WorkflowAction a; a.kind = WorkflowAction::Kind::amendPlan; a.item = v.item->id; a.attempt = n; out.push_back(std::move(a));
                return;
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
                reviseCard(wf, *v.item, n, out);   // an answer that changed the card is a contract revision, before the next attempt reads it
                out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local", rules.author, rules.wall)));
                return;
            }
            failed = true;   // no answer: the ladder goes on as if nothing was asked; the request stays open until the node is accepted without one
        } else if (role == "rearchitect" && !disputed) {
            if (latest->state == JobState::succeeded && !d) {
                reviseCard(wf, *v.item, n, out);   // the rewritten card is a contract revision, before the next attempt reads it
                out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local", rules.author, rules.wall)));
                return;
            }
            failed = true;
        }
        // A failed gate that reported a mend: the harness repairs the cause itself. The decision `mend` is journaled; the next attempt is the mend's action and
        // spends no rung of the ladder. The same signature is mended at most `maxPerItem` times for an item; after that the ladder below decides.
        if (!d && failed && !disputed && role == "agent" && writesCode(workOf(*v.item))) {
            const JobRecord* gate = nullptr;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n) gate = g;
            // No mend while the attempt left a section unaccepted (gate exit 8, row 75): what the gate could report is a consequence of the missing section.
            const bool firstCauseIsASection = gate && gateEnded(*gate, FailureClass::unacceptedSection);
            const auto mend = gate && gate->state != JobState::succeeded && rules.author.mendsEnabled && !firstCauseIsASection ? mendIn(gate->exitJson, "result") : std::nullopt;
            const bool runnable = mend && (mend->action == "silence-unused" || (wf.spec.agent == "llm" && !wf.spec.engines.empty()));
            if (runnable && std::find(rules.author.mendsDisabled.begin(), rules.author.mendsDisabled.end(), mend->name) == rules.author.mendsDisabled.end() && mendsApplied(wf, v.item->id, mend->name) < mend->maxPerItem) {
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
                out.push_back(start(agentJob(shadow, st, *v.item, n + 1, "local", rules.author, rules.wall)));
                return;
            }
        }
        if (!d && failed && !disputed && role == "agent" && onTrial(wf, st, rules, v, n, out)) return;
        // Two-way (docs/sessions/unified-workflow.md 3.9): a tester's failed attempt that asked for something is answered before any rung is spent. The
        // request is recorded, the planner's job answers it, and the part waits for that. Bounded: after kMaxRequests the ladder decides as ever.
        constexpr int kMaxRequests = 2;
        // A developer's concern is answered too (GW25), unless it says the tests are wrong and names the test file: that goes to the tests (GW29), not to the planner.
        bool testsDisputed = false;
        if (role == "agent" && writesCode(workOf(*v.item)))
            for (const auto& depId : v.item->deps) if (const WorkItem* dep = plan.find(depId); dep && workOf(*dep) == Work::tests) testsDisputed = concernDisputesTests(latest->exitJson, dep->files, failingTestsIn(readArtefact(wf.spec.sandboxDir, artefact::verdict, {v.item->id, n})));
        if (!d && failed && !disputed && role == "agent" && (workOf(*v.item) == Work::tests || (writesCode(workOf(*v.item)) && !testsDisputed)) && rules.requests) {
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
                out.push_back(start(architectJob(wf, st, *v.item, n + 1, "answer", rules.wall)));
                return;
            }
        }
        // GW25: a developer's concern reaches the owner of the test or card it is about. A failed attempt whose job reported concerns raises one non-blocking proposal in the inbox
        // (scope: the item and what it depends on, the test's owner among them), once per attempt. It changes nothing in the ladder: it is a signal, not a rung.
        if (failed && role == "agent" && workOf(*v.item) != Work::tests && rules.requests) {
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
            const int failovers = failoversApplied(wf, v.item->id, n);   // horizontal provider failovers do not consume task attempts
            ctx.localAttempts = v.localAttempts; ctx.frontierAttempts = v.frontierAttempts;
            ctx.failedRole = role == "agent" ? (latest->state != JobState::succeeded ? "agent" : "gate") : role;
            ctx.failure = std::string{toString(latest->state)} + (latest->note.empty() ? "" : ": " + latest->note);
            ctx.complexity = v.item->complexity;
            ctx.frontier = st.offMachine.policy;
            ctx.maxLocalAttempts = wf.spec.maxLocalAttempts;
            ctx.depth = static_cast<int>(std::count(v.item->id.begin(), v.item->id.end(), '.'));
            ctx.totalAttempts = v.briefAttempts;
            if (wf.spec.ladder.has_value()) {
                ctx.providerHops = failovers;
                ctx.maxProviderHops = wf.spec.ladder->maxProviderHopsPerAttempt;
            }
            // The journal carries the failure class regardless of how the engine was configured.
            auto fc = jobFailureClass(*latest);
            if (ctx.failedRole == "gate") {
                for (const auto* gate : v.gates) if (gate->spec.attempt == n)
                    if (const auto said = verdictOf(*gate)) fc = said->cls;
            }
            if (fc && (!burnsTaskAttempt(*fc) || wf.spec.ladder.has_value())) {
                ctx.failureClass = *fc;
                if (failureCategory(*fc) == FailureCategory::provider && wf.spec.ladder.has_value())
                    if (const auto nextEng = wf.spec.resolveEngine(workRoute(wf, *v.item), st.engineHealth, st.offMachine, st.nowSec, st.reservedCalls, {},
                                                                   ladderRung(wf, workRoute(wf, *v.item), v.item->id, n)))
                        ctx.nextSiblingEngine = nextEng->name;
            }
            {
                const auto kit = kitOfItem(wf.spec.sandboxDir, plan, v.item->id);
                ctx.mostlyPasses = mostlyPassing(readArtefact(wf.spec.sandboxDir, artefact::verdict, {v.item->id, n}),
                                                 kit ? kit->judge : JudgeRules{});
            }
            ctx.splittable = v.item->files.size() > 1 || v.item->complexity >= 2;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::nearPass)) ctx.nearPass = true;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::sameFailures)) ctx.repeatedFailure = true;
            for (const JobRecord* g : v.gates) if (g->spec.attempt == n && gateEnded(*g, FailureClass::stuckNearPass)) ctx.nearPass = ctx.stuckNearPass = true;
            // A near pass whose files change each attempt but whose single failing test says the same thing three attempts running is not repaired by a
            // fourth: same first failure line (with its values) in this and the two previous gates = `sameFailures` for the ladder (lylat-wars-3d run-2:
            // a test contradicting the contract looped on repairs). `tests-repeat` then sends the tests back to the tester.
            if (n >= 3 && !ctx.repeatedFailure) {
                const auto firstFail = [&](int k) {
                    const std::string text = readArtefact(wf.spec.sandboxDir, artefact::gateText, {v.item->id, k});
                    const auto at = text.find("\nFAIL ");
                    return at == std::string::npos ? std::string{} : text.substr(at + 1, text.find('\n', at + 1) - at - 1);
                };
                const std::string last = firstFail(n);
                if (!last.empty() && last == firstFail(n - 1) && last == firstFail(n - 2)) ctx.repeatedFailure = true;
            }
            ctx.thinkTried = hasStrategy(wf, v.item->id, "think");
            for (const JobRecord* g : v.gates) if (gateEnded(*g, FailureClass::unacceptedSection)) { if (g->spec.attempt == n) ctx.unacceptedSection = true; else if (g->spec.attempt == n - 1) ctx.unacceptedBefore = true; }
            for (const JobRecord* g : v.gates) if (gateEnded(*g, FailureClass::interfaceGap)) { if (g->spec.attempt == n) ctx.interfaceGap = true; else if (g->spec.attempt == n - 1) ctx.interfaceGapBefore = true; }
            if (role == "agent" && exitCodeOf(*latest) == 4) ctx.oversize = true;
            if (wf.plan && !wf.plan->scaffold.empty() && !findFixture(wf.plan->task)) ctx.frontierHasReference = false;   // a planner wrote this plan: no reference exists for any of its items (docs/proving/experiments.md)
            else if (wf.plan) { const KitFixture* fixture = mockFixture(wf.plan->task, wf.plan->kit); ctx.frontierHasReference = fixture && !v.item->files.empty(); for (const auto& f : v.item->files) if (fixture && fixture->file(f, false).empty()) ctx.frontierHasReference = false; }
            ctx.work = std::string{toString(workOf(*v.item))};
            ctx.processLacks = rules.lacks;
            ctx.maxDepth = rules.maxDepth;
            ctx.maxTotalAttempts = rules.leafPasses;
            if (const auto kit = kitOfItem(wf.spec.sandboxDir, plan, v.item->id)) ctx.divideBySections = kit->divideBySections;
            for (const auto& dd : wf.decisions) if (dd.item == v.item->id && dd.action == "sections") ctx.sectionsTried = true;
            // What the failing attempt WAS (row 73): the latest agent job of this item. A rung that would run the same executor again is skipped.
            for (const JobRecord* j : v.attempts) if (j->spec.tool == "llm-fork") ctx.forked = true;
            ctx.decomposeTried = v.decomposeTried;
            ctx.rearchitectTried = v.rearchitectTried;
            const auto sentBack = std::ranges::count_if(wf.decisions, [&](const DecisionRecord& dd) { return dd.item == v.item->id && dd.action == "reviseTests" && dd.attempt > v.settledAt; });
            ctx.reviseTried = sentBack > 0;
            {   // Did any of this item's tests ever fail? Only gates that say so count; one that does not say leaves the ladder as it was.
                bool reported = false, failedOnce = false;
                for (const JobRecord* g : v.gates)
                    if (const auto t = gateTestsIn(g->exitJson)) {
                        // Refused with every test passing: the finished page failed in the browser, which is no failure of a test.
                        const bool allPassed = t->ran && t->failed == 0 && t->refusedByDrive;
                        reported = true;
                        failedOnce = failedOnce || (t->ran && !allPassed && (t->failed > 0 || gateEnded(*g, FailureClass::testFailure)));
                        if (g->spec.attempt == n) ctx.testsAllPass = allPassed;
                    }
                ctx.testsNeverFailed = reported && !failedOnce;
            }
            const WorkItem* tester = nullptr;
            for (const auto& depId : v.item->deps) { const WorkItem* dep = plan.find(depId); if (dep && workOf(*dep) == Work::tests) { tester = dep; ctx.hasTestDep = true; break; } }
            if (tester && role == "agent" && rules.requests) ctx.concernDisputesTests = concernDisputesTests(latest->exitJson, tester->files, failingTestsIn(readArtefact(wf.spec.sandboxDir, artefact::verdict, {v.item->id, n})));
            const ProductFaults faults = role == "agent" ? productFaults(wf.spec.sandboxDir, v.item->id, n) : ProductFaults{};
            if (faults.all) ctx.concernDisputesTests = false;   // the judge read the tests, the cards and what the worker said of them
            // Every failing test asks what nobody can do, and the trial could not put them right or aside: only their author can act on that.
            const auto planFault = role == "agent" ? planFaultOf(v) : std::nullopt;
            ctx.testsImpossible = planFault && planFault->check;
            // Tests sent back once and rewritten (not put back as they were) are new tests: a fault a worker finds in them is heard too, once.
            if ((ctx.concernDisputesTests || ctx.testsImpossible) && sentBack == 1) {
                const Disputed redone = disputedOf(wf, tester->id);
                ctx.testsRewritten = redone.at > 0 && !redone.restored &&
                    std::ranges::any_of(views, [&](const NodeView& x) { return x.item->id == tester->id && x.accepted; });
            }
            const std::array infrastructureMoves{Move::pauseHarness, Move::failoverProvider};
            const bool infrastructure = ctx.failureClass && !burnsTaskAttempt(*ctx.failureClass);
            std::vector<Move> testMoves = rules.moves;   // the only ones that help where no work of the item can
            std::erase_if(testMoves, [](Move m) { return m != Move::testsDisputed && m != Move::reviseTests; });
            Decision dec = ctx.testsImpossible ? chooseMove(ctx, testMoves) : infrastructure ? chooseMove(ctx, infrastructureMoves) : chooseMove(ctx, rules.moves);
            const bool spent = !infrastructure && lifetimeSpent(nc, v);   // no brief, strategy or parent gives a node more than its lifetime
            if (spent) {
                dec = Decision{};
                dec.action = Action::fail;
                dec.reasons.push_back("the node's lifetime is spent (" + std::to_string(v.taskAttempts) + " passes over every brief it was given)");
            }
            std::string repairGuidance;
            const auto adaptive = std::ranges::find(rules.moves, Move::adaptiveRepair);
            if (adaptive != rules.moves.end() && !spent && !disputed && !v.restorable && role == "agent" && ctx.failedRole == "gate" && ctx.codeNode() && ctx.totalAttempts < ctx.maxTotalAttempts) {
                const JobRecord* currentGate = nullptr;
                for (const JobRecord* g : v.gates) if (g->spec.attempt == n) currentGate = g;
                const auto taskFailure = [](const JobRecord& gate) {
                    const auto verdict = verdictOf(gate);
                    return gate.state == JobState::failed && verdict && verdict->outcome == "fail" && verdict->cls && failureCategory(*verdict->cls) == FailureCategory::task;
                };
                const bool unresolved = currentGate && taskFailure(*currentGate) &&
                    std::ranges::any_of(v.gates, [&](const JobRecord* previous) {
                        return previous->spec.attempt < n && taskFailure(*previous);
                    });
                const auto earlier = chooseMove(ctx, std::span{rules.moves.begin(), adaptive});
                if (unresolved && earlier.action == Action::fail) {
                    std::vector<std::pair<std::string, Decision>> options;
                    for (const auto& [move, name] : {std::pair{Move::retry, "retry"}, {Move::nearPassRetry, "retry"}, {Move::repairNearPass, "retry"}, {Move::reviseTests, "reviseTests"}, {Move::sections, "sections"}, {Move::divide, "decompose"}, {Move::rearchitect, "rearchitect"}}) {
                        if (std::ranges::find(rules.moves, move) == rules.moves.end()) continue;
                        if ((ctx.nearPass || ctx.mostlyPasses) && move != Move::retry && move != Move::nearPassRetry && move != Move::repairNearPass && move != Move::reviseTests) continue;
                        const Decision candidate = chooseMove(ctx, std::span{&move, 1});
                        if (candidate.action != Action::fail && !std::ranges::any_of(options, [&](const auto& option) { return option.first == name; })) options.emplace_back(name, candidate);
                    }
                    // Ensure adaptive-repair always has focused recovery options (retry with guidance, or diagnosed test revision) even after earlier rungs were spent.
                    if (ctx.totalAttempts < ctx.maxTotalAttempts && !std::ranges::any_of(options, [](const auto& o) { return o.first == "retry"; })) {
                        Decision d; d.action = Action::retry; d.tier = "local"; d.reasons.push_back("focused repair guided by adaptive repair review");
                        options.emplace_back("retry", std::move(d));
                    }
                    if (ctx.hasTestDep && !ctx.testsCleared() && !std::ranges::any_of(options, [](const auto& o) { return o.first == "reviseTests"; })) {
                        Decision d; d.action = Action::reviseTests; d.tier = "local"; d.reasons.push_back("targeted test revision guided by adaptive repair review");
                        options.emplace_back("reviseTests", std::move(d));
                    }
                    const bool llm = wf.spec.agent == "llm";
                    const auto reviewer = llm ? chatEngine(wf, st, "reviewer") : std::nullopt;
                    const bool reviewAvailable = !llm || (reviewer && !reviewer->isCli());
                    if ((!v.repairReview || asksAgain(st, *v.repairReview)) && !options.empty() && reviewAvailable) {
                        JobSpec job = baseJob(wf, st, "repair-review", llm ? "llm-architect" : "mock-architect", "local", llm ? rules.wall.reviewLlm : rules.wall.reviewOther);
                        job.item = v.item->id; job.attempt = n;
                        job.argv = {st.exe, job.tool, "--mode", "repair-review", "--workflow-dir", wf.spec.sandboxDir, "--item", job.item, "--attempt", std::to_string(n)};
                        if (reviewer) {
                            job.leaseResource = wf.spec.ladder ? "engine:" + reviewer->name : reviewer->endpoint; job.leaseCap = std::max(1, reviewer->maxConcurrent);
                            job.argv.insert(job.argv.end(), {"--engine", reviewer->toArg(), "--timeout", "1700"});
                            addContextArg(job, wf);
                        }
                        std::string offered;
                        for (const auto& [name, candidate] : options) { (void)candidate; offered += (offered.empty() ? "" : ",") + name; }
                        job.argv.insert(job.argv.end(), {"--options", offered, "--contract-rev", std::to_string(v.item->rev), "--gate-job", currentGate->id});
                        out.push_back(start(std::move(job)));
                        return;
                    }
                    // Advice that cannot be used stops the run only where someone is there to answer: otherwise the ladder goes on without it.
                    const auto unusable = [&](const std::string& why) {
                        const auto retry = std::ranges::find_if(options, [](const auto& option) { return option.first == "retry"; });
                        if (!wf.spec.ask && !options.empty()) {
                            dec = retry != options.end() ? retry->second : options.front().second;
                            dec.reasons.push_back(why + ": ignored, the ladder goes on");
                        } else {
                            dec.action = Action::pause;
                            dec.reasons.push_back(why + "; owner guidance is required");
                        }
                    };
                    if (!v.repairReview && !options.empty() && !reviewAvailable) {
                        dec.action = Action::pause;
                        dec.reasons.push_back("adaptive repair review has no healthy authorized local completion reviewer; owner guidance is required");
                    } else if (v.repairReview && v.repairReview->spec.attempt == n && v.repairReview->state == JobState::succeeded &&
                        jobArg(v.repairReview->spec.argv, "contract-rev") == std::to_string(v.item->rev) && jobArg(v.repairReview->spec.argv, "gate-job") == currentGate->id) {
                        std::string proposed, evidence, subject;
                        try {
                            json::withObject(v.repairReview->exitJson, [&](simdjson::ondemand::object& obj) {
                                for (auto f : obj) if (json::keyOf(f) == "result") {
                                    for (auto p : f.value().get_object()) {
                                        const auto key = json::keyOf(p);
                                        if (key == "action") proposed = json::toString(p.value());
                                        else if (key == "evidence") evidence = json::toString(p.value());
                                        else if (key == "item") subject = json::toString(p.value());
                                    }
                                }
                            });
                        } catch (const simdjson::simdjson_error&) { proposed.clear(); }
                        const auto accepted = std::ranges::find_if(options, [&](const auto& option) { return option.first == proposed; });
                        if (subject == v.item->id && !evidence.empty() && accepted != options.end()) {
                            dec = accepted->second;
                            dec.reasons.push_back("adaptive repair review selected " + proposed + ": " + evidence);
                            repairGuidance = evidence;
                        } else if (!ctx.nearPass && !ctx.mostlyPasses && subject == v.item->id && !evidence.empty() && !proposed.empty() && !options.empty()) {
                            dec = options.front().second;
                            dec.reasons.push_back("adaptive repair review proposed '" + proposed + "' (not enabled in this process): falling back to eligible option '" + options.front().first + "' with guidance: " + evidence);
                            repairGuidance = evidence;
                        } else unusable("adaptive repair review proposed an ineligible or unscoped action");
                    } else if (v.repairReview && v.repairReview->spec.attempt == n) {
                        unusable("adaptive repair review yielded no decision");
                    }
                }
            }
            // Fall back to the verified gate-passing version from before a dispute/critique when the ladder is spent OR post-critique polish oscillates on repeated/stuck failures.
            const bool restore = v.restorable && (dec.action == Action::fail || ((ctx.repeatedFailure || ctx.stuckNearPass) && v.briefAttempts >= 4));
            const auto order = strategyOrder(wf, workRoute(wf, *v.item), v.item->id, n, rules.strategies);
            const int usedStrategies = strategiesUsed(wf, v.item->id);
            const bool thinkFirst = !restore && dec.action == Action::think;   // the policy chose the first strategy itself (a stuck near pass); recorded as that strategy
            const bool strategy = thinkFirst || (dec.action == Action::fail && !restore && !spent && !ctx.testsImpossible && usedStrategies < static_cast<int>(order.size()));  // the manager acts before anyone is asked
            const std::string strategyName = thinkFirst ? "think" : strategy ? order[static_cast<std::size_t>(usedStrategies)] : std::string{};
            const bool sendBack = dec.action == Action::fail && !restore && !strategy && !spent && rules.sendBack &&
                std::ranges::none_of(wf.decisions, [&](const DecisionRecord& r) { return r.item == v.item->id && r.action == "sendBack"; });
            const bool defer = dec.action == Action::fail && !restore && !strategy && !sendBack && wf.spec.ask;  // governance on and every strategy tried: ask the owner instead of failing
            // Nothing left to try on code that nearly passes: a process that says so takes it, with the tests it fails declared as gaps, rather than losing the run.
            if (dec.action == Action::fail && !restore && !strategy && !defer && ctx.mostlyPasses && writesCode(workOf(*v.item)) && std::ranges::find(rules.moves, Move::acceptNearPass) != rules.moves.end()) {
                // A statement only failing tests cover would be delivered unchecked: the run fails on it instead.
                if (const auto gaps = gapsOf(wf.spec.sandboxDir, plan, *v.item, n, "nothing was left to try on a near pass")) {
                    WorkflowAction note; note.kind = WorkflowAction::Kind::recordDecision; note.item = v.item->id; note.attempt = n; note.decisionAction = "accepted-with-gaps"; note.decisionTier = "local";
                    note.decisionJson = "{\"action\":\"accepted-with-gaps\",\"reasons\":[\"nothing left to try on a near pass: the failing tests are set aside and the code is accepted\"]}";
                    out.push_back(std::move(note));
                    setAside(*gaps, v.item->id, n, out);
                    out.push_back(start(gateJob(wf, st, *v.item, n, v.latestTier, rules.wall.gate)));
                    return;
                }
            }
            WorkflowAction rec;
            rec.kind = WorkflowAction::Kind::recordDecision;
            rec.item = v.item->id; rec.attempt = n; rec.decisionAction = restore ? "restored" : strategy ? "strategy" : sendBack ? "sendBack" : defer ? "deferred" : toString(dec.action); rec.decisionTier = strategy ? strategyName : dec.tier;
            if (restore) dec.reasons.push_back("the re-run could not pass: the version that had passed is restored and the work continues with it");
            if (strategy && !thinkFirst) dec.reasons.push_back("the ladder is spent: the manager applies strategy '" + strategyName + "' (" + std::to_string(usedStrategies + 1) + " of " + std::to_string(order.size()) + ") and tries again");
            if (sendBack) dec.reasons.push_back("the ladder is spent: the contract goes back to the parent before the item fails");
            if (defer) dec.reasons.push_back("the ladder is exhausted: deferred to the owner (a blocking request), who can guide another attempt or stop");
            rec.decisionJson = toJson(ctx, dec);
            rec.note = faults.told + repairGuidance;
            out.push_back(std::move(rec));
            if (restore) return;   // the node is accepted as it was: nothing the ladder chose is started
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
                        out.push_back(start(agentJob(shadow, st, *v.item, n + 1, "local", rules.author, rules.wall)));
                    } else if (defer) {
                        WorkflowAction rq;
                        rq.kind = WorkflowAction::Kind::raiseRequest;
                        rq.request.kind = "escalation"; rq.request.from = "engine"; rq.request.attempt = n; rq.request.blocking = true;
                        rq.request.scope = {v.item->id};
                        rq.request.title = "'" + v.item->id + "' could not be completed";
                        rq.request.detail = "Every rung of the ladder was tried (" + std::to_string(ctx.totalAttempts) + " attempts). Last failure: " + ctx.failure + ". " + (dec.reasons.empty() ? std::string{} : dec.reasons.front() + ".");
                        rq.request.options = {"retry with my guidance", "stop the workflow"};
                        out.push_back(std::move(rq));
                    } else if (!sendBack) failedNode = v.item->id;
                    break;
                case Action::retry: case Action::escalate: out.push_back(start(agentJob(wf, st, *v.item, n + 1, dec.tier.empty() ? "local" : dec.tier, rules.author, rules.wall))); break;
                case Action::failover: {   // a hop spends no task attempt: the next attempt stays on this rung, read from the decision just recorded
                    WorkflowRecord shadow = wf;
                    shadow.decisions.push_back({v.item->id, n, "failover", dec.tier, ""});
                    out.push_back(start(agentJob(shadow, st, *v.item, n + 1, dec.tier.empty() ? "local" : dec.tier, rules.author, rules.wall)));
                    break;
                }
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
                    out.push_back(start(agentJob(shadow, st, *v.item, n + 1, "local", rules.author, rules.wall)));
                    break;
                }
                case Action::decompose: out.push_back(start(architectJob(wf, st, *v.item, n + 1, "decompose", rules.wall))); break;
                case Action::rearchitect: out.push_back(start(architectJob(wf, st, *v.item, n + 1, "rearchitect", rules.wall))); break;
                case Action::reviseTests: {
                    const NodeView* tv = nullptr;
                    for (const auto& x : views) if (tester && x.item->id == tester->id) tv = &x;
                    WorkflowAction w1; w1.kind = WorkflowAction::Kind::writeDispute; w1.item = tester->id; w1.fromItem = v.item->id; w1.attempt = n; w1.note = repairGuidance; out.push_back(std::move(w1));
                    WorkflowAction w2;
                    w2.kind = WorkflowAction::Kind::recordDecision; w2.item = tester->id; w2.attempt = tv ? tv->maxAttempt : 1; w2.decisionAction = "disputed";
                    w2.decisionJson = "{\"action\":\"disputed\",\"reasons\":[\"the tests of '" + tester->id + "' are disputed by a failing attempt of '" + v.item->id + "'\"],\"inputs\":{\"item\":\"" + tester->id + "\",\"attempt\":" + std::to_string(w2.attempt) + "}}";
                    out.push_back(std::move(w2));
                    break;
                }
            }
            return;
        }
        if (!d) return;
        if (d->action == "disputed" && v.restorable && lifetimeSpent(nc, v)) {   // asked to improve with nothing left to do it with: what passed stands
            WorkflowAction rec;
            rec.kind = WorkflowAction::Kind::recordDecision;
            rec.item = v.item->id; rec.attempt = n; rec.decisionAction = "restored"; rec.decisionTier = "local";
            json::Writer w;
            w.beginObject().kv("action", "restored").key("reasons").beginArray()
                .str("the node's lifetime is spent (" + std::to_string(v.taskAttempts) + " passes): the version that had passed stands").endArray()
                .key("inputs").beginObject().kv("item", v.item->id).kv("attempt", n).endObject().endObject();
            rec.decisionJson = w.take();
            out.push_back(std::move(rec));
            return;
        }
        // A decision is recorded; act on it if its follow-up job has not been submitted yet.
        if (d->action == "fail") failedNode = v.item->id;
        else if (d->action == "sendBack" || d->action == "askParent") return;   // the parent is being asked: the loop drives that
        else if (d->action == "strategy" || d->action == "mend") out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local", rules.author, rules.wall)));
        else if (d->action == "deferred" || d->action == "pause") {
            const RequestRecord* rq = escalationFor(wf, v.item->id, n);
            if (rq && rq->status == "answered") { if (rq->resolution == "stop") failedNode = v.item->id; else out.push_back(start(agentJob(wf, st, *v.item, n + 1, "local", rules.author, rules.wall))); }
        }
        else if (d->action == "request") out.push_back(start(architectJob(wf, st, *v.item, n + 1, "answer", rules.wall)));
        else if (d->action == "decompose") out.push_back(start(architectJob(wf, st, *v.item, n + 1, "decompose", rules.wall)));
        else if (d->action == "rearchitect") out.push_back(start(architectJob(wf, st, *v.item, n + 1, "rearchitect", rules.wall)));
        else {
            const std::string jobTier = (d->tier == "local" || d->tier == "stub" || d->tier == "hosted" || d->tier == "frontier-stub") ? d->tier : std::string{"local"};
            out.push_back(start(agentJob(wf, st, *v.item, n + 1, jobTier, rules.author, rules.wall)));  // retry, escalate, reviseTests, disputed
        }
}

bool closeFailed(const NodeCtx& nc, const std::string& failedItem, bool anyActive, std::vector<WorkflowAction>& out)
{
    const WorkflowRecord& wf = nc.wf;
    if (!failedItem.empty()) {
        // Never discard progress (owner rule): an item that ran out of options stops its own branch, not the others. Jobs in flight and work this pass
        // started carry on; the workflow fails once nothing else can move (everything that depended on the failed item stays pending).
        if (anyActive || !out.empty()) return true;
        if (!anyActive) {
            // Name the FIRST cause (row 14), not whichever item the loop above reached last, and say what failed after it.
            const std::string cause = firstCause(wf).empty() ? failedItem : firstCause(wf);
            std::string faults, held;   // what the plan has to change, and who waits for that
            bool ofThePlan = false;     // the first cause
            for (const NodeView& v : nc.views) {
                const DecisionRecord* d = decisionFor(wf, v.item->id, v.maxAttempt);
                if (d && d->action == "fail" && d->tier == kPlanTier) {
                    if (const auto fault = planFaultOf(v)) faults += "; the plan has to change: " + fault->why;
                    ofThePlan = ofThePlan || v.item->id == cause;
                } else if (!v.accepted && heldByPlanFault(nc, *v.item, out)) held += (held.empty() ? "'" : ", '") + v.item->id + "'";
            }
            std::string note = "item '" + cause + (ofThePlan ? "' cannot be built as the plan stands" : "' failed after the policy ran out of options");
            const auto later = laterFailures(wf);
            if (!later.empty()) { note += " (it failed first; later failures:"; for (const auto& l : later) note += " '" + l + "'"; note += ")"; }
            note += faults;
            if (!held.empty()) note += "; not worked on because of it: " + held + " (repair the plan, then retry them)";
            // GW26 (6): integration cannot send the work back to planning; say so, since the owner otherwise looks for a re-plan that does not exist.
            if (const WorkItem* c = wf.plan ? wf.plan->find(cause) : nullptr; c && workOf(*c) == Work::compose)
                note += "; integration cannot return to planning in this process: the plan is not revised once it is accepted";
            out.push_back(finish(WorkflowState::failed, note));
        }
        return true;
    }
    return false;
}

}  // namespace sub0squad
