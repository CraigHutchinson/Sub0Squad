#pragma once
/// @file loop_process.hpp
/// `process-2`: the node loop as DATA (docs/architecture/loop-core.md sections 4 and 5.1). One loop runs at every depth: the root node is the workflow, every
/// plan item is a node, a divided item is a node with children, and a node passes through six stages (frame, shape, critique, decide, delegate, integrate).
/// A process says which jobs the root runs, how a node's author works, who reviews, which moves the decide stage may take and in what order, the budgets,
/// the termination rules and the acceptance floor. Every parameter is written in a file, an unknown key is refused naming it, and a predicate is checked
/// when the file is LOADED (it may read the steps before it only, so no cycle is describable, and the facts of the node it belongs to).
///
/// Built-in processes are files under `registry/processes/NAME@2.json`, embedded in the binary (no C++ builder): one copy of each. Until the flip
/// (design step 9) today's `process-1` processes are converted by `fromProcess1`, and a test holds each built-in file equal to the conversion.

#include "sub0squad/moves.hpp"
#include "sub0squad/process.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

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
    std::string name = "build", when = "always", done = "items.all(accepted)";
    int maxDepth = 2;                           ///< the deepest division (1 to 8)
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
    std::string statements = "off", reviewer = "none", testRule = "kit";   ///< off | required; none | not-author; kit | intent
    bool operator==(const AcceptanceParams&) const = default;
};

/// Job wall times in seconds.
struct WallParams
{
    int agentLlm = 10800, agentOther = 120, gate = 120, architectLlm = 5400, architectOther = 120, reviewLlm = 1800, reviewOther = 120;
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
    std::string lostJob = "attempt";            ///< attempt | rerun: a lost job counts as a failed attempt, or runs again at the same pass
    std::vector<std::string> mayNarrow = {"budget", "critique", "delegate", "kit"};   ///< what a node's `narrow` may set: a subset of these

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

/// Today's process in loop form (design steps 1 to 8 only; deleted in step 9): the stage rules of section 8 of the design. Refuses a process-1 that has
/// no loop form, naming the stage.
[[nodiscard]] std::expected<LoopProcess, std::string> fromProcess1(const Process& old);

/// Every built-in process, in registry order, parsed once from the embedded `registry/processes/*@2.json`.
[[nodiscard]] const std::vector<LoopProcess>& builtinLoopProcesses();
/// The process called `name`: a built-in, else `<userDir>/<name>.json`. `userDir` may be empty or missing (only built-ins are then found).
[[nodiscard]] std::expected<LoopProcess, std::string> findLoopProcess(std::string_view name, const std::filesystem::path& userDir);
/// Names of every process `findLoopProcess` finds, built-ins first then the user's files, sorted within each.
[[nodiscard]] std::vector<std::string> loopProcessNames(const std::filesystem::path& userDir);

}  // namespace sub0squad
