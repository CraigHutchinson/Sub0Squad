#pragma once
/// @file record_check.hpp
/// Whether a run's files and its record say the same (docs/sessions/canvas-file-path-audit-2026-12-24.md, section 8): the run store is the one record of
/// run content, and a file beside it is a working copy, so a difference is a fault of the harness (a writer that went round the record). Asked by
/// `sub0squad project check-record`, and of the golden run by `test_golden_run`.

#include <filesystem>
#include <string>
#include <vector>

namespace sub0squad {

/// One disagreement: the file (relative to the workflow directory) and what is wrong with it.
struct RecordFault
{
    std::string path, text;
};

/// Every disagreement between the files of the run in `workflowDir` and its record:
///   - a working copy of an artefact (run_artefacts.hpp) that is not its latest revision's text, or that was never recorded;
///   - a node with an acceptance but no accepted files, or the reverse; an accepted text the edit log does not end in; an acceptance naming a text that was
///     never this node's accepted text (a later repair by another hand is not a disagreement: the log says who made it);
///   - a pass's concerns that the `concerns` layer does not hold.
/// Reads only.
[[nodiscard]] std::vector<RecordFault> checkRecord(const std::filesystem::path& workflowDir);

/// Publishes `faults` on the run's `harness` layer (harness_diagnostics.hpp) as the harness's own signals; nothing for none. False when the store refused.
bool reportRecordFaults(const std::filesystem::path& workflowDir, const std::vector<RecordFault>& faults);

}  // namespace sub0squad
