#pragma once
/// @file loop_process.hpp
/// `process-2`: the node loop as DATA (docs/architecture/loop-core.md sections 4 and 5.1). One loop runs at every depth: the root node is the workflow, every
/// plan item is a node, a divided item is a node with children, and a node passes through six stages (frame, shape, critique, decide, delegate, integrate).
/// A process says which jobs the root runs, how a node's author works, who reviews, which moves the decide stage may take and in what order, the budgets,
/// the termination rules and the acceptance floor. Every parameter is written in a file, an unknown key is refused naming it, and a predicate is checked
/// when the file is LOADED (it may read the steps before it only, so no cycle is describable, and the facts of the node it belongs to).
///
/// Built-in processes are files under `registry/processes/NAME@2.json`, embedded in the binary (no C++ builder): one copy of each. `process-2` is the only
/// process format: a user's file in an earlier schema is refused ("<schema> is retired: write process-2").

#include "sub0squad/context_policy.hpp"
#include "sub0squad/finding_policy.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/trial_policy.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What a root step runs: one registered tool as a job of the workflow.
struct JobParams
{
    std::string step;                      ///< the job's role in the journal, the ledger and the portal (`planner`, `integrator`, ...); unique in the process
    std::string label;                     ///< how the step is named in the workflow's closing note ("integration failed: ...")
    /// A registered stage tool (`stageTools()`): a sub-command of this program, or `kit:integrate` (the integrator of the plan's kit).
    std::string tool;
    /// The tool's arguments. `${task}`, `${sandbox}`, `${workflow}`, `${engine}` (the planner's engine profile in command-line form), `${maxTokens}` (the run's `--max-tokens`, 0 when it set none) and `${request}` (the owner's words) are replaced by the workflow's task name, sandbox directory, id, engine and request; nothing else is.
    std::vector<std::string> args;
    std::string tier = "stub";             ///< the job's tier label
    int wallSeconds = 120;
    int retries = 0;                       ///< a failed job is run again this many times before the workflow fails
    /// What the daemon accepts from the job when it succeeds: "" nothing; "plan" it loads `<sandbox>/plan.json` as the workflow's plan; "brief" it reads
    /// `<sandbox>/questions.json` (clarify.hpp), puts the open questions to the owner as one blocking clarification, and records the brief once they
    /// are answered (or at once when nothing is open).
    std::string accept;
    bool operator==(const JobParams&) const = default;
};

/// One registered stage tool.
struct StageTool
{
    const char* name;          ///< what a root step's `tool` says
    const char* what;          ///< one line for `process tools`
    bool needsPlan;            ///< the tool integrates the plan, so the step cannot run before a plan exists
};
/// Every tool a root step may run. Closed: a process file cannot name an arbitrary program.
[[nodiscard]] const std::vector<StageTool>& stageTools();
/// Whether `name` is a usable process, step or mend name: 1 to 40 characters of a-z, 0-9 and '-', not starting with '-'.
[[nodiscard]] bool validProcessName(std::string_view name);
/// "" or what is wrong with a job's parameters (its step, label, tool, arguments' placeholders, tier, accept, limits), prefixed with `where` ("step 'plan': ").
/// The step names of the jobs a node's pass adds (`review`, `arbitrate`, `revise`, `regate`) are reserved too.
[[nodiscard]] std::string validateJob(const JobParams& job, const std::string& where);

/// The six stages of a node's pass. A root step is one of `frame`, `shape` or `integrate`; the others are the engine's.
enum class LoopStage { frame, shape, critique, decide, delegate, integrate };
[[nodiscard]] std::string_view toString(LoopStage stage);

/// One job of the root: today's job stage (`JobParams` unchanged) in a stage of the root's pass.
struct RootStep
{
    std::string name;                           ///< unique among the steps and the delegate block; what `stage.NAME.done` reads
    LoopStage stage = LoopStage::shape;         ///< frame, shape or integrate: the steps are ordered in that order
    std::string when = "always", done;          ///< predicates: the step does nothing until `when` holds, and is done when entered and `done` holds
    JobParams job;
    bool operator==(const RootStep&) const = default;
};

/// The root's delegation: its plan's top-level items, each a node.
struct DelegateParams
{
    std::string name = "build", when = "always", done = "nodes.all(accepted)";
    int maxDepth = 2;                           ///< the deepest division (1 to 8)
    bool flexibleDivision = false;              ///< allow responsibility-led divisions with independently gradeable owned or reused tests
    bool operator==(const DelegateParams&) const = default;
};

/// How a node's author works (today's leaf parameters, by work kind).
struct AuthorParams
{
    std::string codeExecutor = "session", testsExecutor = "session";   ///< session | canvas | fork for code; session | canvas for tests
    bool contractSections = true, memberSections = true, thrashControl = true, mendsEnabled = true;
    std::vector<std::string> mendsDisabled;
    bool operator==(const AuthorParams&) const = default;
};

/// Who reviews a passing node and how a reviewer is found.
struct CritiqueParams
{
    std::string reviewer = "none";              ///< none | independent
    std::vector<std::string> fallback;          ///< ordered subset of other-engine, fresh-context, mechanical
    std::string trivialWhen = "always", scope = "off";   ///< a predicate over node facts; off | echo | reviewed
    int panel = 1;                              ///< reviewers per review: 1 or 2
    bool operator==(const CritiqueParams&) const = default;
};

/// What the decide stage may do.
struct DecideParams
{
    std::vector<Move> moves = allMoves();       ///< the ladder on a failing gate, in order
    std::vector<std::string> strategies = {"think", "engine"};   ///< the manager's strategies when the moves are spent
    bool requests = false, arbitrator = false;
    bool sendBack = false;   ///< a leaf the ladder would fail first asks its parent, once, to revise its contract
    bool operator==(const DecideParams&) const = default;
};

/// Budgets: passes per node kind and the root's envelope (0 = unlimited).
struct BudgetParams
{
    int leafPasses = 10, branchPasses = 4, rootPasses = 1, ceiling = 0;
    long long tokens = 0;
    double costUnits = 0;
    int wallSeconds = 0, reservePercent = 20, estimateFactor = 0;
    bool operator==(const BudgetParams&) const = default;
};

/// Termination rules 3 to 5 (0 / false = off).
struct StopParams
{
    int converged = 0, oscillation = 0;
    bool diminishing = false;
    bool operator==(const StopParams&) const = default;
};

/// The acceptance floor's settings.
struct AcceptanceParams
{
    std::string statements = "off", reviewer = "none";   ///< off | required; none | not-author
    bool operator==(const AcceptanceParams&) const = default;
};

/// Job wall times in seconds.
struct WallParams
{
    int agentLlm = 10800, agentOther = 120, gate = 120, architectLlm = 5400, architectOther = 120, reviewLlm = 1800, reviewOther = 120;
    std::string gateBudget = "fixed";   ///< fixed | scaled: when scaled, a gate whose tests keep finishing before timing out scales once up to `gateMax`
    int gateMax = 300;                  ///< ceiling in seconds for `gateBudget = scaled`
    bool operator==(const WallParams&) const = default;
};

/// `process-2`.
struct LoopProcess
{
    std::string name;
    int version = 2;
    std::string description;
    std::vector<RootStep> root;                 ///< at most 12, ordered frame, shape, integrate
    std::optional<DelegateParams> delegate;     ///< absent: the root does not delegate (a process of jobs only)
    AuthorParams author;
    CritiqueParams critique;
    DecideParams decide;
    BudgetParams budget;
    StopParams stop;
    AcceptanceParams acceptance;
    WallParams wall;
    FindingPolicy findings;                     ///< how what the reviews find is revised, carried and reviewed again; a file holds only what is not at its default
    ContextPolicy context;                      ///< who may ask for more of the run than it was given; the same
    TrialPolicy trial;                          ///< what the judge of a test on trial may change; the same
    std::string lostJob = "rerun";              ///< rerun | attempt: a lost job runs again at the same pass, or counts as a failed attempt
    std::vector<std::string> mayNarrow = {"budget"};   ///< what a node may set narrower than its share: `budget`, or nothing

    bool operator==(const LoopProcess&) const = default;

    /// The root step called `name`, or nullptr.
    [[nodiscard]] const RootStep* step(std::string_view name) const;
    /// True when a step accepts its job's output as the plan.
    [[nodiscard]] bool producesPlan() const;
    /// "" when the process is usable, else the first problem, naming the step and the key (a name, a tool, a predicate with its column, a limit).
    [[nodiscard]] std::string validate() const;
    /// `process-2` JSON, compact, every parameter written in the order of the design's section 5.1.
    [[nodiscard]] std::string toJson() const;
    /// Parse and validate. A key the format does not have is an error that names it; a key a file leaves out means its default.
    [[nodiscard]] static std::expected<LoopProcess, std::string> fromJson(std::string_view text);
    /// Set one parameter by its path (`STEP.job.wallSeconds`, `STEP.when`, `delegate.maxDepth`, `author.executor.code`, `critique.reviewer`,
    /// `budget.passes.leaf`, `decide.moves`, ...) or `description`. A list is set as comma-separated text. All or nothing: the whole process is validated.
    [[nodiscard]] std::expected<void, std::string> set(std::string_view path, std::string_view value);
    /// Remove the root step (or the delegate block) called `name`; refused, and nothing changes, when a later predicate reads it.
    [[nodiscard]] std::expected<void, std::string> removeStep(std::string_view name);
    /// The path of every parameter `set` accepts, in file order.
    [[nodiscard]] std::vector<std::string> parameterPaths() const;
};

/// Every built-in process, in registry order, parsed once from the embedded `registry/processes/*@2.json`.
[[nodiscard]] const std::vector<LoopProcess>& builtinProcesses();
/// The built-in process called `name` (`standard`, `sections`, `reviewed`, `planned`, `clarified`, `designed`, `iterative`); an unknown name is a defect of the caller, not an input.
[[nodiscard]] const LoopProcess& builtinProcess(std::string_view name);
/// The process called `name`: a built-in, else `<userDir>/<name>.json`. `userDir` may be empty or missing (only built-ins are then found).
[[nodiscard]] std::expected<LoopProcess, std::string> findProcess(std::string_view name, const std::filesystem::path& userDir);
/// Names of every process `findProcess` finds, built-ins first then the user's files, sorted within each.
[[nodiscard]] std::vector<std::string> processNames(const std::filesystem::path& userDir);

}  // namespace sub0squad
