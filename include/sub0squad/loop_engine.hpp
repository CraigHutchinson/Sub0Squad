#pragma once
/// @file loop_engine.hpp
/// The loop engine (docs/architecture/loop-core.md sections 4 and 5): `advance`, the only engine. A level-triggered pure function of the workflow record, its jobs
/// and the settings, so a restarted daemon derives the same next actions. It reads the workflow's process (`process-2`, `WorkflowSpec::process`) and runs every node
/// through the six stages of the loop: frame, shape, critique, decide, delegate, integrate.
///
/// What a node does (its attempt, gate, mends, requests and escalation ladder, a coordinator's integration rounds) is written once, in workflow_jobs.hpp; this file
/// adds the stages around it: the critique of a passing node by a reviewer (or by its gate alone), the decision to accept, revise or arbitrate with the termination
/// rules, the acceptance floor with its deficiencies, a changed contract marking its consumers stale, and a lost job running again at the same pass. The ladder on a
/// failing gate is `chooseMove` over the process's own move list.

#include "sub0squad/workflow.hpp"

#include <string>
#include <vector>

namespace sub0squad {

/// Evaluate one running workflow under the loop core. Idempotent: calling it again before its actions are applied returns the same actions.
[[nodiscard]] std::vector<WorkflowAction> advanceLoop(const WorkflowRecord& wf, const JobStore& jobs, const WorkflowSettings& settings);

/// The stages and items of a workflow as today's status output has them (`stageStatuses`, `itemStatuses` dispatch here): derived from the record, never stored.
[[nodiscard]] std::vector<StageStatus> loopStageStatuses(const WorkflowRecord& wf, const JobStore& jobs);
[[nodiscard]] std::vector<ItemStatus> loopItemStatuses(const WorkflowRecord& wf, const JobStore& jobs);

/// One node as the loop sees it (the root first, id empty, `compose`): its place in the tree, work, stage, state and what it was accepted with.
struct NodeStatus
{
    std::string id, parent, work;
    std::string stage;                         ///< frame | shape | critique | decide | delegate | integrate | done: where the node's pass is
    std::string state;                         ///< pending | running | accepted | failed | held | stale
    std::string outcome;                       ///< "" until decided: accepted | accepted-with-deficiencies | failed
    std::string waitingOn;
    int pass = 0, passBudget = 0, contractRev = 1;
    double tokens = 0, costUnits = 0, wallSeconds = 0;   ///< spent over the node's subtree: tokens and cost units from `settings.ledger`, wall time from its jobs
    bool stale = false;
    std::vector<std::string> deficiencies;
    int rawPass = 0, voidedAttempts = 0; ///< artifact pass identifier and voided infrastructure job count
};
[[nodiscard]] std::vector<NodeStatus> nodeStatuses(const WorkflowRecord& wf, const JobStore& jobs, const WorkflowSettings& settings);

}  // namespace sub0squad
