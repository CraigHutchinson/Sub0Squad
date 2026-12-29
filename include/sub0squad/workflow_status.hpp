#pragma once
/// @file workflow_status.hpp
/// Workflow view for clients: state, plan and the planner's reasons, per-item status, every decision with its inputs, and the ledger
/// summary (local versus frontier share). Works with the daemon down, from the journal and each workflow's run store.

#include "sub0squad/ledger.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/workflow.hpp"

#include <string>

namespace sub0squad {

/// Builds workflow status with optional journal-replayed engine health.
[[nodiscard]] std::string workflowStatusJson(const WorkflowStore& workflows, const JobStore& jobs,
                                             const std::string& onlyId, const char* source, const EngineHealthStore* engineHealth = nullptr,
                                             const OffMachineAuthorization* authorization = nullptr,
                                             const std::map<std::string, OffMachineAuthorization>* mockScopes = nullptr,
                                             bool compact = false, const std::vector<LedgerRecord>* cachedLedger = nullptr);

/// What the report must say about how the workflow ended (G1b): the delivery step writes `report.md` and `deliverables.json` when the build integrates, long
/// before validation and the owner's verdict, so a run that later failed still read "all items accepted". These facts come from the terminal state.
struct FinishFacts
{
    std::string id, state, note;
    bool hasBody = true;   ///< the report already holds the delivery step's sections
    bool takenBack = false;   ///< an enhancement was taken back (kit_gate.hpp: restoreValidated)
    int items = 0, accepted = 0, failedItems = 0, openBlocking = 0;
    std::vector<std::string> failedChecks;   ///< the `**FAIL**` lines of `validation-report.md`
};

/// The failing verdicts of a `validation-report.md` (`**FAIL**`, `**UNRESOLVED**`), each with its section heading; fenced output and earlier repaired rounds do not count.
[[nodiscard]] std::vector<std::string> failingChecks(const std::string& validationReport);

/// The marked status block placed at the top of `report.md`; it names the state, the note, the item counts, open blocking requests and failing checks.
[[nodiscard]] std::string finishStatusBlock(const FinishFacts& facts);
/// `report` with its status block replaced by `block` (or the block added on top): stamping twice leaves one block.
[[nodiscard]] std::string withFinishStatus(const std::string& report, const std::string& block);
/// `deliverables.json` with a summary that says the delivery did not succeed, when the state is not `succeeded` (any state's own summary stays after it);
/// a succeeded workflow's summary is returned as it is, with any earlier stamp removed.
[[nodiscard]] std::string deliverablesWithOutcome(const std::string& json, const FinishFacts& facts);
/// Reads the finished workflow's facts and stamps its `report.md` and `deliverables.json` (a workflow that wrote neither gets a report holding the block).
void stampFinishStatus(const WorkflowRecord& wf, const JobStore& jobs);
/// Takes the stamp off again when the workflow runs on (resume, retry): a report must not say `cancelled` of a run that is going.
void clearFinishStatus(const WorkflowRecord& wf);

}  // namespace sub0squad
