#pragma once
/// @file workflow_jobs.hpp
/// What the loop engine builds and reads (docs/architecture/loop-core.md section 6.6): the job of each role, the readers of what a job reported (`exitJson`), a
/// node's view of its jobs, and the steps every node takes: a coordinator's integration rounds, a leaf's attempt, gate and escalation ladder, a root job step. The
/// loop engine (loop_engine.hpp) decides how it finds the next node and when a node counts as accepted; everything a node does is written once, here. No I/O beyond
/// reading a failed attempt's own record, and no clock: every function is a function of the workflow record, its jobs and the settings.

#include "sub0squad/failure_class.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/predicate.hpp"
#include "sub0squad/refusal.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/workflow.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sub0squad {

/// What the per-node steps read of a process: how an author works, the wall times of its jobs, the ladder (its moves, and the rungs it lacks, which the decision
/// record names), and the bounds of a division and of a coordinator's rounds.
struct NodeRules
{
    AuthorParams author;
    WallParams wall;
    std::vector<Move> moves = allMoves();     ///< the ladder on a failing gate, in order (`decide.moves`)
    std::vector<std::string> lacks;           ///< the rungs `moves` lacks (`lacksOf`), written into every decision
    bool requests = false, strategies = true;
    bool sendBack = false;    ///< `decide.sendBack`
    int maxDepth = 2, maxRoundTrips = 3;
    int leafPasses = 10;   ///< the attempts a leaf may spend in all (`budget.passes.leaf`): the ladder's `budget-spent` move
};
/// The rules of a `process-2`: the moves it lists say which rungs exist.
[[nodiscard]] NodeRules rulesOf(const LoopProcess& process);

/// The jobs of one workflow, in submission order.
/// The workflow's jobs in submission order, and the same jobs by item (built once per pass, so a node reads only its own jobs: a pass is linear in the jobs).
struct Mine
{
    std::vector<const JobRecord*> all;
    std::unordered_map<std::string, std::vector<const JobRecord*>> byItem;
    [[nodiscard]] const std::vector<const JobRecord*>& of(const std::string& item) const
    {
        static const std::vector<const JobRecord*> none;
        const auto at = byItem.find(item);
        return at == byItem.end() ? none : at->second;
    }
};
[[nodiscard]] Mine jobsOf(const WorkflowRecord& wf, const JobStore& store);
[[nodiscard]] bool terminalJob(const JobRecord* j);

/// A node as the jobs say it is. Nothing here is stored: it is derived on every pass.
struct NodeView
{
    const JobRecord* repairReview = nullptr; ///< the one adaptive repair review, if asked
    const JobRecord* referee = nullptr;   ///< the latest judge of this item's tests on trial (referee.hpp)
    const WorkItem* item = nullptr;
    std::vector<const JobRecord*> attempts, gates;  ///< attempt-like jobs (agent, decompose, rearchitect, answer) and gate jobs
    bool accepted = false, active = false;
    bool gatePassed = false;  ///< a gate passed and no dispute voided it (`accepted` is this, until a process asks for more before a node is accepted)
    bool restorable = false;  ///< an earlier attempt passed before a dispute voided it: its accepted output is still on disk
    int maxAttempt = 0;
    /// The last pass made to an earlier brief: before the node's contract was revised at its asking, or before a dispute re-opened it. What the ladder counts
    /// (`briefAttempts`, local, frontier, `...Tried`) is of the passes after it, so a re-opened node has its attempts, not what earlier work left of them.
    int settledAt = 0;
    int localAttempts = 0, frontierAttempts = 0;
    int taskAttempts = 0, voidedAttempts = 0;  ///< the passes charged to the node over its whole life (`Envelope::lifetime` caps them) and separate non-work job incidents
    int briefAttempts = 0;                     ///< those of them made to the present brief (after `settledAt`): what the per-brief limits are held to
    bool decomposeTried = false, rearchitectTried = false;
    std::string latestTier;
    const JobRecord* latest = nullptr;              ///< the attempt-like job with the highest attempt number
};
/// What the decisions say of a node's disputes: the pass up to which earlier gate passes were voided (0: none), and whether the version that had passed was
/// restored since. The one reading of the two, for the node's view and for the loop's stricter one.
struct Disputed { int at = 0; bool restored = false; };
[[nodiscard]] Disputed disputedOf(const WorkflowRecord& wf, const std::string& item);
/// The body of a `disputed` decision: `item` is to do its work again after pass `pass`. `from`: the node whose failure sends it back, "" for somebody's guidance;
/// `note`: what its author is told beside that failure; `gate`: the gate job that found the fault, when one did. Whoever is asked reads it from the desk
/// (work_findings.hpp), which is told of this decision and of nothing else.
[[nodiscard]] std::string disputedDecision(const std::string& item, int pass, const std::string& reason, const std::string& from = {}, const std::string& note = {}, const std::string& gate = {});
[[nodiscard]] NodeView viewOf(const WorkItem& item, const Mine& mine, const WorkflowRecord& wf);
/// A node's state as the status output and the predicates read it: accepted | running | failed | pending.
[[nodiscard]] const char* stateOf(const NodeView& view, const WorkflowRecord& wf);

// ---- the record --------------------------------------------------------------------------------------------------------
/// An open blocking request holds the nodes in its scope (every node when the scope is empty): nothing new starts for them.
[[nodiscard]] bool blockedByRequest(const WorkflowRecord& wf, const std::string& item);
[[nodiscard]] bool anyOpenBlocking(const WorkflowRecord& wf);
/// What `item` was answered to its own requests, one paragraph each, oldest first; "" when nothing was. An answer that finds the fault in another's work
/// goes with the dispute that sends that work back: its owner was not in the request's scope.
[[nodiscard]] std::string answersGivenTo(const WorkflowRecord& wf, const std::string& item);
[[nodiscard]] const DecisionRecord* decisionFor(const WorkflowRecord& wf, const std::string& item, int attempt);
/// The mends applied to `item` (of `name` alone, when given) at the passes after `after`.
[[nodiscard]] int mendsApplied(const WorkflowRecord& wf, const std::string& item, const std::string& name = {}, int after = 0);
/// The hops to a sibling engine that led to `attempt`: what the cap of one attempt is held to. A later fault, after an attempt that ran, starts from none.
[[nodiscard]] int failoversApplied(const WorkflowRecord& wf, const std::string& item, int attempt);

// ---- what a job reported -----------------------------------------------------------------------------------------------
/// The mend a failed gate reported (`outer` is `result` for a gate's `exitJson`, `mend` for a recorded decision).
[[nodiscard]] std::optional<MendMatch> mendIn(const std::string& text, const char* outer);
/// What a failed gate said about its tests: whether they ran and how many failed; nullopt when the result does not say.
struct GateTests { bool ran = false; std::int64_t failed = 0; bool refusedByDrive = false; };   // `refusedByDrive`: every test passed, and what was built failed when driven
[[nodiscard]] std::optional<GateTests> gateTestsIn(const std::string& exitJson);
/// What a gate's job said: its outcome, its class, the rule its refusal put on trial (refusal.hpp), and what is at fault when no change of the item's is
/// (verdict.hpp).
struct GateSaid { std::string outcome; std::optional<FailureClass> cls; std::optional<RuleOnTrial> onTrial; std::optional<OutsideReach> outside; };
[[nodiscard]] std::optional<GateSaid> verdictOf(const JobRecord& job);
[[nodiscard]] std::optional<std::int64_t> exitCodeOf(const JobRecord& job);
[[nodiscard]] bool gateEnded(const JobRecord& gate, FailureClass cls);
/// One concern a worker's job reported (`kind` as the worker's CONCERN block: wrong, contradictory, underspecified, missing, too-big, better-idea).
struct ConcernSaid { std::string kind, text; };
[[nodiscard]] std::vector<ConcernSaid> concernsIn(const std::string& exitJson);
/// Whether `text` names `id` as a word (`f1` is in "finding f1 is wrong" and not in "f10").
[[nodiscard]] bool namesFinding(std::string_view text, std::string_view id);
/// A worker's request, one paragraph per concern that asks for something (`better-idea` asks for nothing).
[[nodiscard]] std::string requestIn(const std::string& exitJson);
/// A concern that says the tests are wrong (`wrong`, `contradictory`) and names one of `testFiles`.
[[nodiscard]] bool concernDisputesTests(const std::string& exitJson, const std::vector<std::string>& testFiles,
                                        const std::vector<std::pair<std::string, std::string>>& failing = {});
/// The planner's answer (`{"decision":"included"|"declined","answer":".."}` in the result): `"decision: answer"`, or empty.
[[nodiscard]] std::string answerIn(const std::string& exitJson);
/// The failure class an author's job reported in its own result (`{"result":{"failureClass":".."}}`, written with `pass-N/failure.json` by `recordAttemptFailure`);
/// nullopt when the job reported none (a job that ended without one, such as a kill, has the daemon's `exit` record only, which is no class).
[[nodiscard]] std::optional<FailureClass> jobFailureClass(const JobRecord& job);
/// A failed/lost job with no work-quality verdict does not spend a task attempt.
[[nodiscard]] bool voidsTaskAttempt(const JobRecord& job);
/// Whether the job failed for a fault that is the harness's own: it is repaired, and the job run again.
[[nodiscard]] bool faultedByHarness(const JobRecord& job);
/// Whether the job failed on a used-up cap or quota or a refused key: only the owner can repair it.
[[nodiscard]] bool stoppedByProvider(const JobRecord& job);
/// Whether a judge's job (review, arbitration, revision, repair review) is to be started again as the one it was because the provider stopped it: it judged
/// nothing and spends no try. The new job waits behind the used-up engine, and the run pauses until the owner resumes it.
[[nodiscard]] bool asksAgain(const WorkflowSettings& settings, const JobRecord& job);
/// Engine identity from a job's profile or named engine lease.
[[nodiscard]] std::string engineNameOf(const JobSpec& spec);
/// A gate that could not judge: it left no verdict (killed, or lost), or says the harness is at fault. The work is not to blame.
[[nodiscard]] bool gateLost(const JobRecord& gate);

// ---- the jobs ----------------------------------------------------------------------------------------------------------
[[nodiscard]] JobSpec baseJob(const WorkflowRecord& wf, const WorkflowSettings& st, const std::string& role, const std::string& tool, const std::string& tier, std::int64_t wall);
/// The job of an author's attempt (`agent`, or `mend-apply` when the attempt before it ended in a mend the harness applies itself); an error when the role has no eligible engine.
/// The engine role `item`'s author runs as: `test-author` for tests, else `author`, or `author.DISCIPLINE` when its kit names a discipline the routes or
/// the ladder give an engine of its own.
[[nodiscard]] std::string workRoute(const WorkflowRecord& wf, const WorkItem& item);
/// The rung (an index into the ladder's rungs for `role`) on which `item`'s attempt `attempt` runs: each rung takes its `maxTaskAttempts` task attempts in
/// turn (a hop to a sibling engine spends none), each `engine` strategy the manager applied climbs one more, and the last rung takes the rest. 0 without a ladder.
[[nodiscard]] std::size_t ladderRung(const WorkflowRecord& wf, std::string_view role, const std::string& item, int attempt);
[[nodiscard]] std::expected<JobSpec, std::string> agentJob(const WorkflowRecord& wf, WorkflowSettings& st, const WorkItem& item, int attempt, const std::string& tier, const AuthorParams& author, const WallParams& wall);
/// The gate of an attempt (`role` `gate`, or `regate` for a stale node's accepted output).
[[nodiscard]] JobSpec gateJob(const WorkflowRecord& wf, const WorkflowSettings& st, const WorkItem& item, int attempt, const std::string& tier, int wallSeconds, std::string_view role = "gate");
/// A dedicated architect job: `mode` is `decompose`, `rearchitect`, `answer` or (loop core) `revise`.
[[nodiscard]] std::expected<JobSpec, std::string> architectJob(const WorkflowRecord& wf, const WorkflowSettings& st, const WorkItem& item, int attempt, const char* mode, const WallParams& wall);
/// How a node's pass can be reviewed: the first of `fallback` (`other-engine`, `fresh-context`, `mechanical`) that is available. `other-engine` needs a configured engine, permitted
/// for the workflow, whose name is not `authorEngine`'s (a run of mock agents always has one: its reviewer is scripted); `fresh-context` is the author's own engine in a separate
/// job; `mechanical` is no job. An empty fallback is `mechanical`.
[[nodiscard]] std::string independenceFor(const WorkflowRecord& wf, const WorkflowSettings& st, const std::vector<std::string>& fallback, std::string_view authorEngine);
/// The engine name of the actor of a job (`author:qwen3-6` is `qwen3-6`; `author:mock` is `mock`; `harness:kit-gate` is empty).
[[nodiscard]] std::string engineOf(std::string_view actor);
/// The reviewer's job for a node's pass: `independence` is what `independenceFor` said (`other-engine` or `fresh-context`; never `mechanical`, which runs no job). Under `agent: mock` the
/// tool is `mock-reviewer`, whose own independence is what the loop script says. `panel` 2 is the second reviewer of a panel.
[[nodiscard]] std::expected<JobSpec, std::string> reviewJob(const WorkflowRecord& wf, WorkflowSettings& st, const WorkItem& item, int attempt, const std::string& independence,
                                                            std::string_view authorEngine, const CritiqueParams& critique, const WallParams& wall, int panel = 1);
/// The arbitrator's job for a node's pass (`node` empty: the root, whose pass is the root's).
[[nodiscard]] std::expected<JobSpec, std::string> arbitrateJob(const WorkflowRecord& wf, const WorkflowSettings& st, std::string_view node, int attempt, std::string_view question, const WallParams& wall);
/// Who did the job (`author:qwen3-6`, `reviewer:mock`, `harness:kit-gate`): derived from its role, tool and `--engine`, never stored (B6).
[[nodiscard]] std::string actorOf(const JobSpec& spec);
/// What a reviewer reported in its result: `{"review": {"verdict", "now", "findings", "independence"}}`; nullopt when it did not.
struct ReviewSaid { std::string verdict, independence; int now = 0, findings = 0; };
[[nodiscard]] std::optional<ReviewSaid> reviewOf(const JobRecord& job);
/// What an arbitrator reported in its result: `{"arbitration": {"decision", "intent"}}`.
struct ArbitrationSaid { std::string decision; bool intent = false; };
[[nodiscard]] std::optional<ArbitrationSaid> arbitrationOf(const JobRecord& job);

[[nodiscard]] WorkflowAction start(JobSpec spec);
[[nodiscard]] WorkflowAction finish(WorkflowState state, std::string note);
/// Fail closed when a role has no eligible engine. A mock result would hide a routing failure.
[[nodiscard]] WorkflowAction start(std::expected<JobSpec, std::string> job);

// ---- the steps of a node -----------------------------------------------------------------------------------------------
/// What the per-node steps of one pass read.
struct NodeCtx
{
    const WorkflowRecord& wf;
    WorkflowSettings& st;
    const NodeRules& rules;
    const std::vector<NodeView>& views;
};
/// Harness limitations go to the owner before anything is built (a blocking one holds every node until answered; `stop` rejects the request). True when the pass
/// must end with what is in `out`.
[[nodiscard]] bool advanceLimitations(const NodeCtx& nc, bool anyActive, std::vector<WorkflowAction>& out);
/// A coordinator ascends: when its parts are accepted its own tests run over them, a gate per round; a failing round is sent down to the part it points at, up to
/// `rules.maxRoundTrips` times, then the node fails. Sets `failed` when the node ends.
void advanceBranch(const NodeCtx& nc, const NodeView& v, std::vector<WorkflowAction>& out, std::string& failed);
/// The trial of the tests of pass `n` that has been judged (referee.hpp): the failing ones no draft has passed, or the passing ones said to exclude the card.
/// True while it goes on.
[[nodiscard]] bool onTrial(const WorkflowRecord& wf, const WorkflowSettings& st, const NodeRules& rules, const NodeView& v, int n, std::vector<WorkflowAction>& out);
/// A leaf: its attempt, its gate, then, when it did not pass, the mends, the two-way requests and the ladder. Sets `failed` when the node ends.
void advanceLeaf(const NodeCtx& nc, const NodeView& v, std::vector<WorkflowAction>& out, std::string& failed);
/// Whether a fault of the plan that is on record (a `fail` decision of tier `plan`, made or among `out`) breaks the build of `item` as well: nothing starts
/// for it, since no work of its can pass. An item that writes a file at fault or one it uses, or waits for such an item, is not held.
[[nodiscard]] bool heldByPlanFault(const NodeCtx& nc, const WorkItem& item, const std::vector<WorkflowAction>& out);
/// What a node that ran out of options does to the workflow: stops its own branch, and when nothing else can move fails the workflow naming the first cause
/// and every fault of the plan.
/// True when the pass must end with what is in `out`.
[[nodiscard]] bool closeFailed(const NodeCtx& nc, const std::string& failed, bool anyActive, std::vector<WorkflowAction>& out);
/// A job of a node's pass that could not do its work (it ended `lost`, or a gate left no verdict) runs once more at the same pass, spending nothing; when it is lost again a
/// blocking `blocker` request from the harness goes to the owner (`title`, `detail`), and once it is answered `retry` the job runs again (`again` builds it). False when the owner
/// answered `stop`: the node then fails. `lost` is how many times the job was lost at pass `n`.
[[nodiscard]] bool retryLost(const WorkflowRecord& wf, const std::string& node, int n, long lost, const std::string& title, const std::string& detail,
                             const std::function<WorkflowAction()>& again, std::vector<WorkflowAction>& out);
/// A job step of the root that is entered and not done: start its job, wait for it, accept what it wrote, run it again, or fail the workflow. True when the workflow was finished.
[[nodiscard]] bool advanceJobStep(const WorkflowRecord& wf, const Mine& mine, const WorkflowSettings& st, const std::string& name, const JobParams& job, const Snapshot& snap, std::vector<WorkflowAction>& out);
/// "twice", as the engine has always said it.
[[nodiscard]] std::string times(int n);

}  // namespace sub0squad
