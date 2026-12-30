#pragma once
/// @file kit_gate.hpp
/// The one gate, commit check and integrator (docs/architecture/kit-core.md sections 3.6, 6 and 8). Each reads the kit from the workflow's snapshot
/// (`<workflow>/kits/`), starts programs through the kit's runner and lets `judge` (verdict.hpp) decide.

#include "sub0squad/kit.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/verdict.hpp"

#include <chrono>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

struct GateRequest
{
    std::filesystem::path workflowDir{};
    std::string itemId{};
    int attempt = 1;
    bool publish = true;    ///< false: an agent's self-check or the optimiser (nothing is accepted, no result.json)
    bool ratchet = false;   ///< a test name once accepted must pass again
    bool accepted = false;  ///< judge what the item has accepted, not the pass's output; nothing is accepted anew
    std::optional<std::filesystem::path> candidateDir{};   ///< precheck only: files not yet the attempt's output
    bool partial = false;   ///< precheck only: a file still being written in sections
    std::chrono::milliseconds budget{110'000};           ///< what the caller can wait; the job passes its wall minus 10 s
    bool scaleBudget = false;                            ///< when true and tests kept finishing before timing out, scale once from measured per-test time up to `maxBudget`
    std::chrono::milliseconds maxBudget{0};              ///< ceiling for `scaleBudget`; 0 disables scaling
    std::filesystem::path runDir{};                      ///< where the job's `result.json` goes; empty: none
};

/// Structural budget for a suite that timed out while tests kept finishing (`ran > 0 && declaredTests > ran`): measured time per test times declared tests with
/// headroom, clamped to `[currentBudget, maxBudget]`. Returns 0 when the run hung (`ran == 0`), finished all declared tests, or cannot grow further.
[[nodiscard]] std::chrono::milliseconds scaledGateBudget(const RunReport& report, int declaredTests, std::chrono::milliseconds currentBudget,
                                                         std::chrono::milliseconds maxBudget);

struct GateOutcome
{
    Verdict verdict;
    std::filesystem::path verdictFile;   ///< `pass-N/verdict.json`
    std::optional<MendMatch> mend;       ///< the known repair of a failing developer's first error
    bool reused = false;                 ///< the observation of identical bytes was read back: nothing was run
};

// ---- the parts of the gate a replay of a recorded run shares (kit_replay.hpp) -------------------------------------------------

/// What an item and the record of one of its attempts say before anything is run: the role, the minimum, the sections never accepted, the test files the item
/// writes and its acceptance statements.
[[nodiscard]] GateObservation observationOf(const WorkItem& item, int attempt, const std::filesystem::path& attemptDir);

/// What the judge reads beside a run: the test sources (the intents and reasons they give) when the item writes tests, is a tester or has statements, and, for
/// anyone but a tester, the names the tests import.
void describeSources(const KitManifest& kit, GateObservation& seen, const std::filesystem::path& ws, const std::vector<std::string>& tests);

/// What checking and running a built workspace gave.
struct Observed
{
    std::vector<Diagnostic> precheck;     ///< the runner's cheap check of the attempt's files
    std::vector<Diagnostic> missing;      ///< gate test files that are not in the workspace (nothing was run)
    std::optional<RunReport> run;         ///< absent when the precheck found something or a test file is missing
    std::int64_t precheckMs = 0, runMs = 0;
};

/// The runner's precheck of `files` (none: a coordinator writes nothing) within its share of `request.deadline`, then `request.tests` within the
/// rest. `request.onPhase` is told "test" before the tests run.
[[nodiscard]] Observed observeWorkspace(const IRunner& runner, const RunRequest& request, const std::vector<std::string>& files);

/// The baseline of a pass (docs/architecture/loop-core.md 5.7), written into `ws`: the starting files and the accepted outputs of the dependency closure
/// (`buildWorkspace`), the node's own last accepted output if it has one, then the test files this pass wrote (`ownTests`, from `out`) and nothing else it wrote.
[[nodiscard]] std::expected<void, std::string> buildBaseline(const KitManifest& kit, const Plan& plan, const std::string& itemId, const std::filesystem::path& workflowDir,
                                                             const std::filesystem::path& out, const std::vector<std::string>& ownTests, const GateWorkspace& ws);

/// The workspace beside an attempt's in which files other items write are checked without the item's work (`OtherFile::broken`): no run of the attempt.
inline constexpr const char* kWithoutWorkspace = "ws-without";

/// The gate: scope, workspace, probe, precheck, run, judge, publish. It does not throw: what goes wrong in the gate itself is a verdict of the
/// harness category.
[[nodiscard]] GateOutcome runGate(const GateRequest& req);

/// The commit check: the workspace of the item with the candidate files (default: the attempt's `out`) over it, and the runner's precheck. Nothing is
/// judged or written; the scratch workspace (`pass-N/ws-pre`) is removed. A gate that cannot be set up gives a finding of the harness category.
[[nodiscard]] std::vector<Diagnostic> runPrecheck(const GateRequest& req);

/// runPrecheck as the worker reads it, in the runner's own words (IRunner::checkText): "" when the candidate files pass.
[[nodiscard]] std::string runPrecheckText(const GateRequest& req);

/// Under a workflow directory: what each item an enhancement redoes had accepted before it (`<this>/<item>/...`).
inline constexpr const char* kEnhancementBase = "enhancement-base";

/// What validation proved outlives a later integration, which rebuilds the product from the accepted outputs: a repair to an item's file becomes that item's
/// accepted text (so a redone item starts from it), one to a file no item owns is kept under `<workflow>/repairs/` and laid over every later merge, and the
/// product is copied to `<workflow>/validated-product/`. `repaired` holds the product paths the validator changed; check files and unit tests are not repairs.
[[nodiscard]] std::expected<void, std::string> keepValidated(const std::filesystem::path& workflowDir, const Plan& plan, const std::set<std::string>& repaired);
/// Under a workflow directory while an enhancement has not yet passed validation (the daemon writes it, the validator removes it).
inline constexpr const char* kEnhancementUnproved = "enhancement-unproved";
/// An enhancement that failed validation is taken back: the validated product, its items' accepted files and its reports are put back, the reports saying
/// what was taken back (`discarded`: what did not pass). False when no enhancement is
/// under way or nothing was ever validated.
[[nodiscard]] std::expected<bool, std::string> restoreValidated(const std::filesystem::path& workflowDir, const Plan& plan, std::string_view keepAs = {},
                                                              const std::vector<std::string>& discarded = {});

/// The integrator: every accepted output merged over the root kit's files into `<workflow>/product/`, delivered by the runner, then the report.
/// When the whole does not pass and an enhancement kept its base, the base is put back and integrated instead: an improvement never costs a working product.
/// Prints "INTEGRATION PASS: ..." or "INTEGRATION FAIL: ..." and returns 0 or 1.
[[nodiscard]] int runIntegrate(const std::filesystem::path& workflowDir, std::chrono::milliseconds budget, bool drive = false, bool driveStrict = false);

/// `report.md` and `deliverables.json` (and `capture.txt`, `qa.txt`) of a successful delivery.
void writeReport(const Plan& plan, const KitManifest& kit, const Delivery& delivery, const std::filesystem::path& workflowDir);

/// The files every workspace starts with: the kit's, the stubs of the kit's default fixture when the plan brings no scaffold of its own, then the
/// plan's scaffold and its given tests.
[[nodiscard]] std::map<std::string, std::string> startingFiles(const KitManifest& kit, const Plan& plan);

/// How a worker sees the kit's supplied files (supplied.hpp).
enum class SuppliedSeen
{
    told,    ///< only through its brief: the brief carries what they provide, read from their code (a plain or hosted worker, a fork)
    inView,  ///< in its own view of the project, folded and openable (a canvas worker): the brief says only that they are there
};

/// What a worker is told the workspace of `plan` holds: the kit's brief (its `ownScaffoldBrief` instead when the plan brings a scaffold and the kit has
/// one), followed by the default fixture's brief exactly when startingFiles lays that fixture's stubs, so the files named are the files there; then the test
/// rule (describeTestRule); then, unless the worker sees them itself, what the supplied files provide.
[[nodiscard]] std::string workerBrief(const KitManifest& kit, const Plan& plan, SuppliedSeen seen = SuppliedSeen::told);

/// startingFiles, then the accepted outputs of the dependency closure of `itemId`, written into `ws`.
[[nodiscard]] std::expected<void, std::string> buildWorkspace(const KitManifest& kit, const Plan& plan, const std::string& itemId,
                                                              const std::filesystem::path& workflowDir, const GateWorkspace& ws);

/// `kit-gate --workflow-dir D --item I --attempt N [--no-publish 1] [--ratchet 1] [--budget-ms B]`: exit 0 on pass, 1 otherwise.
int runKitGate(const std::vector<std::string>& args);
/// `kit-integrate --workflow-dir D [--budget-ms B] [--drive 1] [--drive-strict 1]`.
int runKitIntegrate(const std::vector<std::string>& args);

}  // namespace sub0squad
