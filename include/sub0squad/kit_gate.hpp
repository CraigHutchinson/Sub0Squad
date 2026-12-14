#pragma once
/// @file kit_gate.hpp
/// The one gate, commit check and integrator of the kit core (docs/architecture/kit-core.md sections 3.6, 6 and 8). Every path reads the kit from the
/// workflow's snapshot (`<workflow>/kits/`), starts programs through the kit's runner and lets `judge` (verdict.hpp) decide. It is used while the
/// workflow spec says `kitCore`; the project harnesses' own gates serve the rest until the two paths are one.

#include "sub0squad/kit.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/verdict.hpp"

#include <chrono>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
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
    bool publish = true;    ///< false: an agent's self-check or the optimiser (no accepted/, no result.json)
    bool ratchet = false;   ///< a test name once accepted must pass again
    std::optional<std::filesystem::path> candidateDir{};   ///< precheck only: files not yet the attempt's output
    bool partial = false;   ///< precheck only: a file still being written in sections
    std::chrono::milliseconds budget{110'000};           ///< what the caller can wait; the job passes its wall minus 10 s
    std::filesystem::path runDir{};                      ///< where the job's `result.json` goes; empty: none
};

struct GateOutcome
{
    Verdict verdict;
    std::filesystem::path verdictFile;   ///< `attempt-N/verdict.json`
    std::optional<MendMatch> mend;       ///< the known repair of a failing developer's first error
    bool reused = false;                 ///< the observation of identical bytes was read back: nothing was run
};

/// The gate: scope, workspace, probe, precheck, run, judge, publish. It does not throw: what goes wrong in the gate itself is a verdict of the
/// harness category.
[[nodiscard]] GateOutcome runGate(const GateRequest& req);

/// The commit check: the workspace of the item with the candidate files (default: the attempt's `out`) over it, and the runner's precheck. Nothing is
/// judged or written; the scratch workspace (`attempt-N/ws-pre`) is removed. A gate that cannot be set up gives a finding of the harness category.
[[nodiscard]] std::vector<Diagnostic> runPrecheck(const GateRequest& req);

/// runPrecheck as the worker reads it, in the runner's own words (IRunner::checkText): "" when the candidate files pass.
[[nodiscard]] std::string runPrecheckText(const GateRequest& req);

/// The integrator: every accepted output merged over the root kit's files into `<workflow>/project/`, delivered by the runner, then the report.
/// Prints "INTEGRATION PASS: ..." or "INTEGRATION FAIL: ..." and returns 0 or 1.
[[nodiscard]] int runIntegrate(const std::filesystem::path& workflowDir, std::chrono::milliseconds budget, bool drive = false);

/// `report.md` and `deliverables.json` (and `capture.txt`, `qa.txt`) of a successful delivery.
void writeReport(const Plan& plan, const KitManifest& kit, const Delivery& delivery, const std::filesystem::path& workflowDir);

/// The files every workspace starts with: the kit's, the stubs of the kit's default fixture when the plan brings no scaffold of its own, then the
/// plan's scaffold and its given tests.
[[nodiscard]] std::map<std::string, std::string> startingFiles(const KitManifest& kit, const Plan& plan);

/// startingFiles, then the accepted outputs of the dependency closure of `itemId`, written into `ws`.
[[nodiscard]] std::expected<void, std::string> buildWorkspace(const KitManifest& kit, const Plan& plan, const std::string& itemId,
                                                              const std::filesystem::path& workflowDir, const Workspace& ws);

/// `<workflow>/kits`: the snapshot taken at submit, the only kits a gate reads.
[[nodiscard]] std::filesystem::path kitSnapshotDir(const std::filesystem::path& workflowDir);
/// Write every kit of `kits` to the workflow's snapshot; returns `{id, contentHash}` of each.
[[nodiscard]] std::expected<std::vector<std::pair<std::string, std::string>>, std::string> snapshotKits(const KitCatalogue& kits,
                                                                                                        const std::filesystem::path& workflowDir);
/// The kit an item is judged by (its own, else the plan's root kit), from the snapshot; `itemId` empty: the root kit.
[[nodiscard]] std::expected<KitManifest, std::string> kitOfItem(const std::filesystem::path& workflowDir, const Plan& plan, const std::string& itemId);
/// Plan::validateKits against the workflow's snapshot.
[[nodiscard]] std::expected<void, std::string> validateAgainstSnapshot(const Plan& plan, const std::filesystem::path& workflowDir);

/// `kit-gate --workflow-dir D --item I --attempt N [--no-publish 1] [--ratchet 1] [--budget-ms B]`: exit 0 on pass, 1 otherwise.
int runKitGate(const std::vector<std::string>& args);
/// `kit-integrate --workflow-dir D [--budget-ms B] [--drive 1]`.
int runKitIntegrate(const std::vector<std::string>& args);

}  // namespace sub0squad
