#pragma once
/// @file sandbox.hpp
/// The worker job commands: the mock planner and mock agent (a fixture's plan and reference deliverables, correct or deliberately
/// broken per failure injection), the model-driven agents and the architect jobs. Each is a plain process job: `sub0squad <name> <options>`.
/// Gates and integrators belong to the kits (include/sub0squad/kit_gate.hpp). The reviewer and arbitrator roles of the loop (docs/architecture/loop-core.md
/// section 5.4) have their scripted tools here too, and what every role job shares: the loop script, the pass directory and the job's result.

#include "sub0squad/plan.hpp"
#include "sub0squad/review.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// `mock-planner --task NAME --out FILE`: write the blueprint plan a registered harness has for NAME (exit 3 when none does).
[[nodiscard]] int runMockPlanner(const std::vector<std::string>& args);
[[nodiscard]] int runMockDesigner(const std::vector<std::string>& args);
/// `mock-agent --workflow-dir D --item I --tier T --attempt N [--inject ITEM[:N]]... [--delay-ms MS] [--scope off|echo|reviewed]`: the fixture's files for the item. The
/// workflow's loop script (`loop-script.json`) says per node and pass whether they are `ok`, `bug` (the fixture's defect; never on the frontier-stub tier) or `same` (the
/// previous pass's files again) and which concerns the author raises; a pass it does not name is as `--inject` says. With a `--scope` other than `off` and no `scope.json`
/// of the node's contract revision yet, it writes one that echoes each statement.
[[nodiscard]] int runMockAgent(const std::vector<std::string>& args);
/// `llm-agent --workflow-dir D --item I --tier T --attempt N --engine NAME=URL[,model=..]`: one real engine call per attempt (tier `frontier-stub` stands in
/// with the mock templates: no frontier provider exists in this build). Reports where its tokens went.
[[nodiscard]] int runLlmAgent(const std::vector<std::string>& args);
/// `llm-fork --workflow-dir D --item I --attempt N --engine E [--parallel N] [--sequential-reason TEXT] [--mem-floor-mib N] [--attempt-wall SEC] [--agent-exit 1]`: forked sections
/// on the canvas (include/sub0squad/fork.hpp): a primer writes the skeleton, each function is a section written by a session of its own, side by side up
/// to the idle slots. Exit 0 the merged file passes its gate, 1 it does not, 2 no usable skeleton (`--agent-exit 1`: 0 whenever the files were written).
[[nodiscard]] int runLlmFork(const std::vector<std::string>& args);
/// `mend-apply`: a mend the harness applies with no model (mends.hpp, `silence-unused`): attempt N is attempt N-1's output with the one edit made.
[[nodiscard]] int runMendApply(const std::vector<std::string>& args);
/// `mock-reviewer --workflow-dir D --item I --attempt N [--panel 1|2] [--independence K]`: the review the loop script has for the node and pass (`reviews`, or `panel2` for
/// `--panel 2`), else an accept with no findings by `--independence` (default `other-engine`). Written as `attempt-N/review.json` (`review-2.json` for the second panel
/// reviewer) with the review's summary as the job's result. A script that names a statement or a trace the node does not have is an error (exit 1).
[[nodiscard]] int runMockReviewer(const std::vector<std::string>& args);
/// `mock-arbitrator --workflow-dir D --item I --attempt N --question Q`: the arbitration the loop script has for the node and pass, else `fail` with the reason that nothing
/// was scripted. `--item ""` (or none) is the root, whose passes live in `<dir>/root/attempt-N/`. Written as `arbitration.json` there, the decision as the job's result.
[[nodiscard]] int runMockArbitrator(const std::vector<std::string>& args);
/// `mock-architect --mode decompose|rearchitect|answer|revise|arbitrate ...` and `llm-architect --mode ... --engine ...`: the dedicated jobs of the escalation ladder
/// and of the roles above a node. decompose writes `attempt-N/fragment.json` (a plan-3 fragment the daemon merges) or declines (exit 3); rearchitect writes `card-override.json`;
/// `revise` (the parent's answer to a child's contract request; `--item` is the child, `--request TEXT` its request, else the concerns of that pass) writes
/// `attempt-N/contract.json` (`contract-1`: changes by revisable path, or a decline with its answer) and the decision as the job's result; `arbitrate` (`--question Q`;
/// `--item ""` the root) writes `arbitration.json` (`arbitration-1`) and its decision as the job's result.
[[nodiscard]] int runMockArchitect(const std::vector<std::string>& args);
[[nodiscard]] int runLlmArchitect(const std::vector<std::string>& args);
/// Where a loop script lives in a workflow directory.
inline constexpr const char* kLoopScriptFile = "loop-script.json";
/// The workflow's loop script: an empty one when `<dir>/loop-script.json` does not exist, an error naming the file when it does not read.
[[nodiscard]] std::expected<LoopScript, std::string> readLoopScript(const std::filesystem::path& workflowDir);
/// The directory of one pass of a node: `<dir>/items/<node>/attempt-<pass>/`; the root's is `<dir>/root/attempt-<pass>/`.
[[nodiscard]] std::filesystem::path passDirectory(const std::filesystem::path& workflowDir, std::string_view node, int pass);
/// The content id of a pass's output tree (`out/`): of every file's path and content id, in path order. What a review's `artefact` and the termination rules compare.
[[nodiscard]] std::string outputTreeId(const std::filesystem::path& outDir);
/// The latest `scope.json` of `node` at pass `pass` or before it (what an author wrote about the contract it was given), if it reads.
[[nodiscard]] std::optional<Scope> latestScope(const std::filesystem::path& workflowDir, std::string_view node, int pass);
/// Write `json` as the running job's `result.json` (SUB0SQUAD_RUN_DIR; nothing outside a job): what the shim carries into the journal with the job's end. False on a write failure.
bool publishResult(std::string_view json);
/// Read a `card-override.json` written by a rearchitect job into `card` (false if absent or invalid).
[[nodiscard]] bool readCardOverride(const std::filesystem::path& file, WorkCard& card);
/// `optimize-job --workflow-dir D --item I --engine E --treatments a,b --rounds R`: run ONE item in isolation (its inputs fixed) under each prompt
/// treatment, gate every attempt without publishing, and report pass rate, failing tests, tokens and time per treatment.
[[nodiscard]] int runOptimizeJob(const std::vector<std::string>& args);

}  // namespace sub0squad
