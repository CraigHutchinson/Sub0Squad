#pragma once
/// @file orchestration_layer.hpp
/// Backbone Phase 2 (docs/sessions/canvas-backbone-adoption.md): the workflow's nodes and run summary as the `orchestration` and `runs` layers of a
/// Sub0Canvas store, with file anchors, journal linkage (`jobIds`, `lastJobId`, `lastJournalSeq`), and `partOf`/`blocks` links. The layer is a
/// PROJECTION: it is derived from the journal's records and never read back as job-state truth.

#include "sub0canvas/layer.hpp"
#include "sub0canvas/store.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/workflow.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace sub0squad {

/// One layer item per work item with file anchors from the plan: key = item id, kind = status (`pending | running | accepted | failed`),
/// title = `<id>: <title>`, detail = summary (attempts, tier, work, deps). Pure over the record and jobs.
[[nodiscard]] std::vector<sub0canvas::LayerItem> orchestrationItems(const WorkflowRecord& wf, const JobStore& jobs);

/// Enriched `ItemInput`s per work item carrying `sourceAnchors` and JSON `data` (`item`, `workflow`, `status`, `attempts`, `tier`, `work`, `revision`, `deps`,
/// `files`, `jobIds`, `lastJobId`, `lastJournalSeq`). With the previous projection, unchanged nodes retain their last change sequence.
[[nodiscard]] std::vector<sub0canvas::ItemInput> orchestrationItemInputs(const WorkflowRecord& wf, const JobStore& jobs,
                                                                         std::uint64_t lastJournalSeq = 0,
                                                                         const sub0canvas::StoreState* previous = nullptr);

/// The `concerns` layer (Front Door F2 / SQ4): one item per `## CONCERN:` an agent raised, read from the run's record (`artefact::concerns`) (`kind = concern`)
/// and per line of `<sandbox>/design-deficiencies.txt` (`kind = deficiency`). `detail` holds the text (clipped); `data` names the `item`, attempt and
/// who raised it. Pure over the files; empty when there are none.
[[nodiscard]] std::vector<sub0canvas::ItemInput> concernItemInputs(const WorkflowRecord& wf);

/// Workflow-level summary item for the `runs` layer (`key = wf.id`, `kind = state`).
[[nodiscard]] sub0canvas::ItemInput orchestrationRunItem(const WorkflowRecord& wf, const JobStore& jobs, std::uint64_t lastJournalSeq = 0);

/// Incrementally synchronizes `runs`, `orchestration`, `concerns`, `partOf`, `blocks`, and `about` into `writer` only when state/links differ.
/// Returns the number of new events emitted.
[[nodiscard]] long syncOrchestrationStore(RunStoreWriter& writer, const WorkflowRecord& wf, const JobStore& jobs,
                                          std::uint64_t lastJournalSeq = 0);

/// Opens/appends `<file>` (typically `<sandbox>/store/orchestration.ndjson`) via `RunStoreWriter` and syncs incrementally.
/// Does not write to `<file>` when nothing has changed; returns total events held in the store, or -1 if parent creation failed.
[[nodiscard]] long writeOrchestrationLayer(const std::filesystem::path& file, const WorkflowRecord& wf, const JobStore& jobs,
                                           std::uint64_t lastJournalSeq = 0);

/// Replays `<file>` (and sibling `segments/*.ndjson` when `<file>` is `orchestration.ndjson`) through a Sub0Canvas `Store` and returns
/// `orchestration` items in first-put order. Empty when missing or invalid.
[[nodiscard]] std::vector<sub0canvas::LayerItem> readOrchestrationLayer(const std::filesystem::path& file);

/// The layer as JSON: `{"present":true|false,"items":[{"key","kind","title","detail"}]}`.
[[nodiscard]] std::string orchestrationJson(const std::filesystem::path& file);

}  // namespace sub0squad
