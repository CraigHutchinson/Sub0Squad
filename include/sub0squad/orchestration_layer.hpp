#pragma once
/// @file orchestration_layer.hpp
/// Backbone phase 3, step 3 (docs/sessions/canvas-backbone-adoption.md): the workflow's nodes as the `orchestration` layer of a Sub0Canvas store, one item per
/// work item, so the portal and the viewer read the work graph from the same events as everything else. The layer is a PROJECTION: it is derived from the
/// journal's records (`itemStatuses`) and never read back to decide anything; the journal stays the truth for job state.

#include "sub0canvas/layer.hpp"
#include "sub0squad/workflow.hpp"

#include <filesystem>
#include <vector>

namespace sub0squad {

/// One layer item per work item: key = the item id, kind = its status (pending | running | accepted | failed), title = `<id>: <title>`, detail = a one-line
/// summary (attempts, tier, dependencies). Pure over the record and the jobs.
[[nodiscard]] std::vector<sub0canvas::LayerItem> orchestrationItems(const WorkflowRecord& wf, const JobStore& jobs);

/// Rebuilds the layer in a fresh store and writes its events (canvas-events-1) to `file`; returns the number of events written, or -1 if the file could not be opened.
/// The store is rebuilt each call: the file is the state as of now, and an item that changed between calls reads as one `put` in a new file.
[[nodiscard]] long writeOrchestrationLayer(const std::filesystem::path& file, const WorkflowRecord& wf, const JobStore& jobs);

/// The consumer half (what the portal and the viewer will use): reads an orchestration file back through a Sub0Canvas `Store` and returns the layer's items (key, kind,
/// title, detail) in first-put order. Empty when the file is missing or is not a canvas-events-1 file. An item the producer no longer offers reads as done, as the store says.
[[nodiscard]] std::vector<sub0canvas::LayerItem> readOrchestrationLayer(const std::filesystem::path& file);

/// The layer as the portal serves it (`/api/orchestration`): `{"present":true|false,"items":[{"key","kind","title","detail"}]}`. `present` is false when the file does
/// not exist (the daemon was not run with `SUB0SQUAD_STORE=1`, or has not been asked for status yet): the page then falls back to the status record.
[[nodiscard]] std::string orchestrationJson(const std::filesystem::path& file);

}  // namespace sub0squad
