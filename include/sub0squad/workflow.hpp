#pragma once
/// @file workflow.hpp
/// Workflows: a project-scope task delegated into nodes (docs/architecture/process-design.md, docs/architecture/loop-core.md). `WorkflowStore` is rebuilt from the journal;
/// `advance()` is the level-triggered engine (the node loop, loop_engine.hpp), a pure function from (workflow, which carries its process, its labelled jobs, settings) to the next
/// actions: it derives every node's stage from the record, so a restarted daemon derives exactly the same next steps and needs no special recovery. No I/O happens here.

#include "sub0squad/budget.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/engine_health.hpp"
#include "sub0squad/engine_ladder.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/loop_process.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/policy.hpp"
#include "sub0squad/review.hpp"

#include <functional>
#include <map>
#include "sub0squad/clarify.hpp"

#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace sub0squad {

struct WorkflowSpec
{
    std::string task;                  ///< a known task name (blueprint), or "custom"
    std::string taskText;              ///< the owner's words, as given to `do`
    std::string triage;                ///< the triage-1 record (JSON) kept with the workflow
    std::string sandboxDir;            ///< absolute directory holding plan.json, nodes/ and product/
    std::vector<std::string> inject;   ///< failure injection for the mock agent: "item" or "item:N" (fail the first N local attempts)
    int maxLocalAttempts = 2;
    std::string agent = "mock";                   ///< "mock" (templates) or "llm" (a real engine on the local tier)
    std::vector<std::string> engines;             ///< engine profiles in command-line form (EngineProfile::toArg); the first is the default
    std::map<std::string, std::string> route;     ///< engine role -> engine name, e.g. test-author=qwen3-6 (roles: author, test-author, reviewer, arbitrator, planner, architect, designer, validator)
    /// How an llm item is executed (docs/architecture/canvas.md): "session" one conversation that carries the files (the baseline); "canvas" replies are transactions on a
    /// revisioned document gated by the precheck; "fork" developers' items are written as forked sections on the canvas, side by side (testers use the canvas).
    /// "" (the default): the process says (developer's and tester's executor). Otherwise this overrides it for every item: developers' items run it, testers'
    /// run it too except that `fork` means the canvas for them (a test file has no sections).
    std::string executor;
    /// The process this workflow runs (`process-2`, docs/architecture/loop-core.md section 5.1): resolved when the workflow is submitted and kept in the spec, so the journal says what ran.
    LoopProcess process = builtinProcess("standard");
    /// A mends table of this workflow's own (`mends-1` JSON, mends.hpp), "" for none: kept in the spec so the journal says which mends could apply, and
    /// written by the daemon to `<sandbox>/mends.json`, where the gate merges it over the built-in table.
    std::string mends;
    std::string treatment = "baseline";           ///< prompt treatment of llm agents: baseline | index | planfirst (the card's shape)
    std::string stance = "baseline";              ///< what llm workers are told they are: baseline | specialist (stance.hpp; docs/proving/experiments.md E1)
    int repairTurns = 2;                          ///< extra turns an llm agent takes to run the tests and fix failures before it says done
    int sizeBudget = 1800;                        ///< estimated completion tokens above which an item that has tests is divided BEFORE the first attempt (0 = never)
    int maxTokens = 3000;                         ///< completion budget of one llm attempt
    /// The owner set `--max-tokens`. Only then does it also cap the planner's reply (`${maxTokens}`): the default above is a worker attempt's budget.
    bool maxTokensGiven = false;
    std::string scope = "relevant";               ///< the scope lever (`--scope`): asked, relevant or ambitious (`` in a process)
    std::string polish;                           ///< the polish lever (`--polish`): none, standard, high, max ("" derives from scope)
    bool defaults = false;                        ///< the owner asked for the defaults: a planning stage asks nothing (clarify.hpp)
    bool useBlueprint = false;                    ///< `--blueprint`: a real-model run may use a hand-written blueprint (a machinery test); by default it plans from the request alone
    bool ask = false;                             ///< governance on: an item the ladder cannot finish is deferred to the owner (a blocking request) instead of failing the workflow
    std::optional<LadderSpec> ladder;             ///< optional configurable multi-engine ladder (`ladder-1`)
    std::string dataClass = "private";            ///< data classification governing off-machine admission ("private", "synthetic", "public")
    std::vector<std::pair<std::string, std::string>> kits{};  ///< `{id, contentHash}` of the kits snapshotted into the sandbox at submit
    std::string loopScript;                       ///< `loop-script-1` JSON (review.hpp) for the scripted agents, "" for none: written to `<sandbox>/loop-script.json` by the daemon
    Envelope rootBudget;                          ///< `do --budget-tokens N --budget-cost C --budget-wall S` (0 = the process's own)
    std::string stopAfter;                        ///< `--stop-after <stage|node>`: pause cleanly once this stage is done or this node is accepted
    std::string startFrom;                        ///< `--start-from <stage>`: skip earlier stages (reusing existing sandbox artefacts) and start at this stage
    /// `--harness-diagnostics`, a developer option (harness_diagnostics.hpp): every model call of the run is also asked to report faults in the harness
    /// itself. Off by default; kept here so a resumed or retried run keeps it, and handed to every job of the run as SUB0SQUAD_HARNESS_DIAGNOSTICS=1.
    bool harnessDiagnostics = false;
    bool parts = false;                          ///< opt in to this installation's personal releases
    std::string partsId{};                       ///< identity of the catalogue frozen by the daemon
    std::string partsProject{};                  ///< explicit source for hosted work, never an approval
    std::string localPartsProject{};             ///< local project releases instead of the personal catalogue

    [[nodiscard]] std::string processName() const { return process.name; }
    [[nodiscard]] int processVersion() const { return process.version; }
    [[nodiscard]] bool producesPlan() const { return process.producesPlan(); }
    /// The parameters of the job the process runs as `name` (a root step), or nullptr.
    [[nodiscard]] const JobParams* jobStep(std::string_view name) const;
    /// Whether a job of the process accepts a brief (a planning stage that asks the owner what the request leaves open).
    [[nodiscard]] bool asksBrief() const;

    /// The engine profile the routes give a role (no ladder, consent or health): its route, else (a role that completes chat) the planner's completion
    /// engine or the first completion engine, else the first engine; nullopt when none is configured.
    [[nodiscard]] std::optional<EngineProfile> engineFor(const std::string& role) const;
    /// The engine `role` runs on now: with a ladder (and no route for the role, which names its engine whatever the ladder says), the first candidate that is healthy and permitted under `auth`, from rung `fromRung` upward (then
    /// downward, when the ladder allows degrading), never a command-line engine for a role that completes chat; without one, `engineFor` if it is healthy
    /// and permitted. The optional predicate sees the engine with the rung's effective off-machine setting.
    [[nodiscard]] std::optional<EngineProfile> resolveEngine(std::string_view role, const EngineHealthStore* health, const OffMachineAuthorization& auth, double nowSec = 0.0, int reservedCalls = 0,
                                                             const std::function<bool(const EngineProfile&)>& eligible = {}, std::size_t fromRung = 0) const;
    [[nodiscard]] std::string toJson() const;
    [[nodiscard]] static std::expected<WorkflowSpec, std::string> fromJson(std::string_view text);
};

/// "" or why `key` is not a role of a route or a ladder: the old worker words are retired, and the message names the key that replaces each (`node.hpp`'s `engineRoleOf`).
[[nodiscard]] std::string retiredRoleProblem(std::string_view key);

enum class WorkflowState { running, awaitingPlan, paused, succeeded, failed, cancelled };
[[nodiscard]] const char* toString(WorkflowState s);

/// The control verbs that move a workflow between states. `down` pauses (`resume` brings it back); only `cancel` ends one by request.
enum class WorkflowVerb { pause, resume, retry, cancel };
[[nodiscard]] const char* toString(WorkflowVerb v);

/// The one state × verb table: every control verb and the states it may act on. `resume` also accepts `cancelled`, so a workflow ended by request (or by an
/// older `down`) has a route back; `retry` accepts every state but `running` and `awaiting-plan` (which needs `project plan`), so even a `succeeded` workflow can be re-opened on named nodes.
[[nodiscard]] bool verbAllowed(WorkflowState state, WorkflowVerb verb);

/// The reply text for a verb that the table refuses, naming the verbs that do act on that state; empty when the verb is allowed.
[[nodiscard]] std::string verbRefusal(const std::string& id, WorkflowState state, WorkflowVerb verb);

struct DecisionRecord
{
    std::string item;
    int attempt = 0;
    std::string action;
    std::string tier;
    std::string json;        ///< the whole decision as journalled
    std::string why = {};    ///< `askParent`: why it asked ("failed", ...)
    int rev = 0;             ///< `askParent`: the contract revision it asked at
    std::uint64_t seq = 0;   ///< the journal's, comparable with a job's `submittedSeq`
};

/// A request: something a node, the engine or the owner raises that needs a decision or a clarification, and what became of it. Kinds:
/// question | clarification | requirement | blocker | proposal | escalation. A blocking request holds the nodes in its scope (all nodes when the scope is empty).
struct RequestRecord
{
    std::string id;                      ///< r-1, r-2, ... per workflow
    std::string kind, from, title, detail;
    int attempt = 0;                     ///< escalation: the attempt of `scope[0]` that ended the ladder
    std::vector<std::string> scope, options;
    bool blocking = false;
    std::string status = "open";         ///< open | answered
    std::string triage, analysis;        ///< the first responder's class (guidance | fatal | owner) and its diagnosis
    std::string answer, resolution, answeredBy;  ///< resolution: retry | stop | uphold (a rule on trial is right) | "" (escalations); answer is free text, handed to the scope's nodes as guidance
    double raisedAt = 0, answeredAt = 0;
};

/// The answer of a request that only a retry of its node closed: nobody said anything to heed.
inline constexpr std::string_view kNodeRetried = "the node is retried";

/// The resolution an offered option carries when the owner chooses it, read from its first word: `retry` ("retry", "retry with my guidance"), `uphold`,
/// `stop` ("stop the workflow"); "" for an option that is an answer in words ("decline", "platform=python"), which the answer's text says.
[[nodiscard]] std::string resolutionOf(std::string_view option);

/// Whether an answer to `r` must name its resolution: a request that offers `uphold` asks the owner to judge a rule (workflow_jobs.cpp), and only `retry`
/// voids the attempts the rule refused. An answer in words alone says neither, so it is refused rather than read as one or the other.
[[nodiscard]] bool needsResolution(const RequestRecord& r);

struct WorkflowRecord
{
    std::string id;
    WorkflowSpec spec;
    std::optional<Plan> plan;
    std::vector<DecisionRecord> decisions;
    std::vector<RequestRecord> requests;
    std::string brief;                      ///< the `brief-1` record of a planning stage ("" until it is settled): what the workflow runs with and why
    std::vector<ContractRevision> revisions;   ///< `workflowContractRevised` records in journal order (loop core): what a node consumed is read from them (`stalenessOf`)
    std::set<std::string> rejectedAmends;   ///< "item#attempt": a decomposition the daemon refused (invalid plan), which counts as a failed attempt
    std::vector<std::string> amendedItems;  ///< items that were replaced by a division, in order (history)
    bool awaitedPlan = false;   ///< submitted without a plan and waited for one: until `project plan` supplies it, neither `resume` nor `retry` has anything to run
    std::map<std::string, std::string> nodeResetAfterJob;   ///< per-node `project retry` watermark: ignore jobs with id <= watermark
    bool cancelRequested = false;
    WorkflowState state = WorkflowState::running;
    std::string note;
    double submittedAt = 0, finishedAt = 0;
};

/// Journal record bodies for workflows.
namespace wfbody {
[[nodiscard]] std::string submitted(const std::string& id, const WorkflowSpec& spec);
[[nodiscard]] std::string planned(const std::string& id, const Plan& plan);
/// The planning questions are settled: the task and the executor the workflow now runs with, and the whole brief.
[[nodiscard]] std::string briefed(const std::string& id, const std::string& task, const std::string& executor, const std::string& briefJson);
[[nodiscard]] std::string decision(const std::string& id, const std::string& item, int attempt, const std::string& action, const std::string& tier, const std::string& decisionJson);
[[nodiscard]] std::string planAmended(const std::string& id, const std::string& replaced, const Plan& plan);
/// A node's contract changed (loop core): the whole new plan, as `planAmended` carries it, and which node, to which revision, why and by whom.
[[nodiscard]] std::string contractRevised(const std::string& id, const std::string& node, int rev, const std::string& reason, const std::string& by, const Plan& plan);
[[nodiscard]] std::string amendRejected(const std::string& id, const std::string& item, int attempt, const std::string& reason);
[[nodiscard]] std::string requestRaised(const std::string& id, const RequestRecord& r);
[[nodiscard]] std::string requestAnalysed(const std::string& id, const std::string& rid, const std::string& triage, const std::string& analysis);
[[nodiscard]] std::string requestAnswered(const std::string& id, const std::string& rid, const std::string& answer, const std::string& resolution, const std::string& by);
[[nodiscard]] std::string cancelRequested(const std::string& id);
[[nodiscard]] std::string finished(const std::string& id, WorkflowState state, const std::string& note);
[[nodiscard]] std::string resumed(const std::string& id, const std::string& stopAfter, const std::string& afterJobId, const std::vector<std::string>& retryNodes);
[[nodiscard]] std::string awaitingPlan(const std::string& id, const std::string& packetPath);
}  // namespace wfbody

class WorkflowStore
{
public:
    void apply(const JournalRecord& rec);
    [[nodiscard]] const std::vector<WorkflowRecord>& workflows() const { return workflows_; }
    [[nodiscard]] const WorkflowRecord* find(std::string_view id) const;
    [[nodiscard]] std::string nextId() const;

private:
    std::vector<WorkflowRecord> workflows_;
};

struct WorkStanding;

struct WorkflowSettings
{
    std::string exe;                                   ///< the sub0squad binary the item jobs run
    OffMachineAuthorization offMachine{OffMachinePolicy::stub, {}, {}, 0};  ///< Local reference escalation only by default.
    const EngineHealthStore* engineHealth = nullptr;
    double nowSec = 0.0;
    int reservedCalls = 0;  ///< Rebuilt for each advance from this run’s submitted jobs.
    /// The ledger records of this workflow (loop core): where tokens and cost units are read for the budgets (docs/architecture/loop-core.md B7). The daemon keeps them in
    /// memory; `advance` reads no file for them. Empty: nothing spent.
    std::span<const LedgerRecord> ledger{};
    const WorkStanding* work = nullptr;   ///< how the findings of the work stand (work_findings.hpp), told up to the journal's last record; null: nobody may be asked
};

/// What the engine asks the daemon to do, in order.
struct WorkflowAction
{
    enum class Kind { startJob, loadPlan, recordDecision, cancelJob, finish, amendPlan, sendDown, raiseRequest, setStrategy, settleBrief, answerRequest, reviseContract, addWaits, setAside, amendTests } kind = Kind::finish;
    JobSpec job;                                       ///< startJob
    std::string jobId;                                 ///< cancelJob
    std::string item;                                  ///< recordDecision; reviseContract: the node whose `contract.json` of pass `attempt` the daemon validates, writes into `plan.json` and journals
    int attempt = 0;                                   ///< recordDecision, reviseContract
    std::string decisionAction, decisionTier, decisionJson;  ///< recordDecision
    std::optional<ReviewSettlement> reviewSettlement;  ///< recordDecision of a reviewed pass: settled review findings recorded on the findings desk (`work_findings.hpp`)
    RequestRecord request;                             ///< raiseRequest (the daemon assigns the id); answerRequest: its id and the answer
    std::string fromItem;                              ///< setAside, amendTests: the item whose failure is about `item`'s output (attempt is that item's attempt)
    WorkflowState finalState = WorkflowState::failed;  ///< finish
    std::string note;                                  ///< finish; setAside: the tests, as `setAsideJson` (referee.hpp)
    /// The action as one JSON object: its kind and every field that kind uses. The golden action logs (tests/data/actions) are lists of these, and the
    /// shadow comparison of two engines is a comparison of their serialised lists.
    [[nodiscard]] std::string toJson() const;
};

/// What `settleBrief` does next for a workflow whose planning job wrote `questions` (clarify.hpp): put the open questions to the owner as ONE blocking
/// clarification (`ask`), or record the brief (`brief`: nothing was open, or the owner answered), or nothing yet (`wait`: the request is open).
struct BriefStep
{
    enum class Kind { ask, brief, wait, error } kind = Kind::wait;
    RequestRecord request;      ///< ask (the daemon assigns the id)
    Brief brief;                ///< brief
    std::string error;          ///< error
};
[[nodiscard]] BriefStep nextBriefStep(const WorkflowRecord& wf, const ClarifyPlan& questions);

/// Evaluate one running workflow: the node loop (loop_engine.hpp). Idempotent: calling it again before its actions are applied returns the same actions.
[[nodiscard]] std::vector<WorkflowAction> advance(const WorkflowRecord& wf, const JobStore& jobs, const WorkflowSettings& settings);

/// The FIRST cause of a failed workflow (catalogue row 14): the item whose ladder ended first, by journal order. Items that fail later may have failed because of
/// it (a coordinator whose part failed, a dependant) or independently; blaming the last one reported a part that was never attempted. "" when no item failed.
[[nodiscard]] std::string firstCause(const WorkflowRecord& wf);
/// Items other than the first cause that also failed, in journal order.
[[nodiscard]] std::vector<std::string> laterFailures(const WorkflowRecord& wf);

/// Per-item view for status output.
struct ItemStatus
{
    std::string id, title, status;  ///< pending | running | accepted | failed
    int attempts = 0;
    std::string tier;               ///< tier of the latest attempt
    int taskAttempts = 0, voidedAttempts = 0; ///< logical work passes and separately recorded infrastructure incidents
};
[[nodiscard]] std::vector<ItemStatus> itemStatuses(const WorkflowRecord& wf, const JobStore& jobs);

/// Per-step view of the workflow's process (its root steps and its delegation), DERIVED from the record and its jobs on every call (nothing about a stage is journaled).
struct StageStatus
{
    std::string name, kind;   ///< kind: job | nodes
    std::string state;        ///< waiting (its entry does not hold) | active | done | failed (a job out of tries, or an item that failed)
    std::string waitingOn;    ///< waiting: the first atom of its entry that is false; active: of its exit; "" when done
};
[[nodiscard]] std::vector<StageStatus> stageStatuses(const WorkflowRecord& wf, const JobStore& jobs);

}  // namespace sub0squad
