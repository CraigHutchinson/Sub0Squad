# Portal Work Overview

Cross-project read-only status and evidence view (`portal_work`, built slices 1–2; slices 3–4 open).

**Relationship to the front door:** [../sessions/canvas-front-door.md](../sessions/canvas-front-door.md) makes Sub0Canvas's viewer the primary UI shell and retires the old native portal in F1; this work-overview registry and evidence model becomes a data provider for the front door (and for optional remote summary viewing in [../sessions/portal-access.md](../sessions/portal-access.md)).

## Launch & Registry (`out/work-overview.json`)

```sh
sub0squad portal --port 0 --work-registry out/work-overview.json
```

Registry keys (all paths relative to the registry file):
- `localProject`: default project identity
- `homes[]`: `SUB0SQUAD_HOME` roots to inspect (reuses `/api/state`, `/api/live`, `?wf=`)
- `work[]`: tracked work items
- `reports[]`: gate (`gate.json`) and scenario (`scenario-results.json`) reports
- `sandboxCampaigns[]`: public `manifest.json` / `verdict.json` only

## Invariants

- **Compound identity:** `(project, source, run)` prevents `w-000001` collisions across homes.
- **Three orthogonal dimensions:**
  1. *Lifecycle:* `Backlog`, `Staged`, `Queued`, `Running`, `Waiting`, `Finished`
  2. *Verdict:* `pass`, `fail`, `incomplete`, `indeterminate`, `cancelled`
  3. *Freshness:* `live`, `stale`, `offline`
- **Evidence honesty:** diagnostic, forced, scripted, replayed, and stale evidence are visually distinct from release-gate evidence.
- **Security & isolation:** private checker artefacts are excluded; server-side path validation enforced; per-row read errors are isolated so one bad file never breaks the page.

## Open (Slices 3–4)

- Linux browser receiving check and measured refresh cost during a live workflow.
- Slice 3: dependency & evidence chain (`T1` → `T0`/scenario → rerun).
- Slice 4: bounded incremental indexing, pagination, and two-home crash/delete fixtures.
- Remote access and scheduling controls await owner decisions ([../sessions/portal-access.md](../sessions/portal-access.md)).

## Responsive workflow workspace (provisional design, 2026-12-19)

The active `lylat-wars-3d` proof has 234 nodes. The Runs page includes a table, stage table and work graph, while the graph also appears in navigation and Attention. The controls dock hides routing health and offers cancellation but has no pause, resume or retry action. Its progress summaries show the first eight nodes/jobs without prioritising actionable work. Recovering a stalled model run and inspecting its test evidence currently requires the CLI.

Keep the Sub0Canvas viewer and provider seam as the front door. Organise the space around the following user tasks, sharing the selected run and node across views.

| Workspace | Purpose and primary data |
|---|---|
| Overview | Current stage, accepted/total, active versus queued jobs, blocked/failed counts, first cause, last event, engine availability and remaining approved calls. Link each count to its filtered work list. |
| Work | Searchable dependency-ordered nodes, filters for state, role and stage, and a graph centred on the selected node's dependencies and consumers. Expand a branch or the whole graph on demand. |
| Attention | Actionable failures, unavailable engines, open requests and unresolved deficiencies, ordered by impact on downstream work. Show recovery eligibility, the reason and the relevant action. |
| Evidence | Selected node's accepted artefacts, dependency revisions, test outcomes, browser drive, screenshots, visual/audio verdicts and attempt history, with links back to the originating node. |
| Activity | Active workers, queued work, recent events and expandable job transcripts. Keep token, timing and cost detail here with per-run and per-engine totals. |

**Desktop:** a compact project/run selector and status strip, a resizable navigation or work-list pane, central workspace, and optional contextual inspector. On wide screens the graph or evidence preview can remain visible beside the selected node. On narrower laptop windows the inspector becomes a drawer and the work list stays in the main workspace. The owner command follows the selected run or node, with pause, resume, retry and cancel available only in their valid states. Start/scoping is a separate action. Keep active transcripts and metrics collapsed until selected.

**Mobile:** the same run selection, state strip and attention counts in a single-column layout. Use compact tabs for Overview, Work, Attention and Activity, with evidence reached through the selected node. Replace dense tables with labelled rows and use a full-screen node/evidence view with back navigation and a persistent context header. Graph viewing is an explicit zoomable mode with an accessible list equivalent. Keep commands within thumb reach, preserve touch targets, allow horizontal scrolling inside code or graph surfaces, and avoid covering primary content with floating panels. Landscape or tablet widths can expand into the split layout when both panes fit.

**Implementation increments**

1. Project a single run summary and attention model from existing workflow/job state. Distinguish actual in-flight jobs from queued jobs, expired cooldown from current health, and accepted test artefacts from passing implementation gates. Expose freshness and bridge connectivity without polling upstream model completions.
2. Bring pause, resume, retry failed and retry selected node into the existing confirmed provider command seam, with a preview of affected downstream nodes and approval/budget effects. Keep archive mode read-only. Consolidate the controls and inbox into their owning views.
3. Restructure the extension views and responsive shell using available container space. Preserve selection, focus, filters and scroll on refresh. Request only the currently visible evidence and use bounded incremental updates for large runs. Shell-level changes belong in Sub0Canvas, followed by Squad integration.

**Acceptance:** exercise the same recovery journey using a small fixture and a run with hundreds of nodes at phone, tablet, laptop and wide desktop sizes, in both themes. Find an engine fault, drill into its affected node and preceding attempts, inspect the actual gate evidence, preview a scoped retry, then observe the updated progress. Verify no duplicated primary navigation, obscured controls, lost selection or silently truncated work. Confirm that local live/archive mode, keyboard navigation and touch interactions all retain their intended capabilities.
