# Canvas Backbone: Planning Artefacts, Traceable Defect Ledger, and Workflow Bundler

Status: planned (2026-12-18). Backlog: [../core/backlog.md](../core/backlog.md). Builds on [canvas-backbone-adoption.md](canvas-backbone-adoption.md), [plan-quality-hardening.md](plan-quality-hardening.md), and [3d-production/development-evidence.md](../architecture/development-evidence.md).

## Problem Statement

Today, model turns for `llm-designer`, `llm-planner`, and `plan-reviewer` already land in the unified per-workflow Sub0Canvas store (`<workflow>/store/segments/*.ndjson`, `.bodies/<sha1>`, `feeds/`), **but two key classes of planning state still bypass the Canvas backbone**:

1. **Planning artefacts live only as flat side-files:** `design-brief.md`, `design.md`, `plan.json`, and `plan-review.json` are written directly to `<workflow>/` without being published as content-addressed Canvas items or listed as viewable documents in `portal_provider.cpp`. Revisions (such as `design-brief.md` errata or revised `plan.json` passes) are overwritten in place rather than linked in the Canvas graph.
2. **Plan Review defects are not tracked on the Canvas `issues` layer:** Findings live only inside `plan-review.json`. They are not emitted as `ItemState::open` items on the `issues` layer, not linked to their affected modules/plan revisions, and not transitioned to `ItemState::resolved` upon verified closure — making unresolved defects invisible in the portal's attention/issues views and vulnerable to silent drops.
3. **No codified workflow bundler:** Extracting a self-contained review packet for an external reviewer, arbitrator, or human audit requires ad-hoc scripts instead of a generic CLI command over the Canvas store.

## Design

### 1. Canvas `planning` Layer (`src/designer.cpp`, `src/planner.cpp`)
- Whenever `llm-designer` or `llm-planner` writes a planning artefact (`design-brief`, `design`, `plan`, `plan-review`), store its full text immutably via `storeBody(storeDir, text)` → `bodyId` (40-hex SHA-1) and emit a Canvas item on layer `"planning"` through `RunStoreWriter::putItem`:
  - **Key:** `planning/<kind>@r<rev>` (e.g. `planning/design-brief@r1`, `planning/design-brief@r2`, `planning/design@r1`, `planning/plan@r1`, `planning/plan-review@r1`).
  - **Fields:** `title`, `kind`, `revision`, `bodyId`, `bytes`, `actor` (`designer` / `planner` / `plan-reviewer`), `summary`.
  - **Traceability links:**
    - `link(key, "revises", prevKey, actor)` whenever a revision supersedes an earlier revision (e.g. `design-brief@r2` from `brief-errata`, or `plan@r2` after review).
    - `link("planning/design@r1", "derived-from", "planning/design-brief@r1", "designer")`.
    - `link("planning/plan@r1", "derived-from", "planning/design@r1", "planner")`.

### 2. Traceable Defect Ledger on Canvas `issues` Layer (`src/planner.cpp`)
- Every finding emitted by `plan-reviewer` or `plan-polish` is written to the Canvas `"issues"` layer via `RunStoreWriter::putItem("issues", "plan-reviewer", item)`:
  - **Stable key:** `plan-issue/<category>/<normalized-item>/<short-hash>` so identical findings across rounds map to the same Canvas item.
  - **Initial state:** `ItemState::open`, with `severity` (`blocking` | `major` | `minor`), `category`, `item`, `round`, and `text`.
  - **Traceability links:**
    - `link(issueKey, "affects", targetItemId, "plan-reviewer")` (links the defect directly to the plan node(s) it affects).
    - `link(issueKey, "found-in", currentPlanRevKey, "plan-reviewer")`.
- **Closure & non-dropping invariant:**
  - Track the set of currently `open` issue keys emitted in prior rounds.
  - On round `r > 1`, an issue transitions to `ItemState::resolved` via `runStore->setState(key, ItemState::resolved, "plan-reviewer", "verified resolved in round " + r)` **only when** the reviewer no longer reports that defect on the revised plan.
  - Any defect still present in the final round — or any `brief-errata` / `polish` finding that was not re-verified — **remains `ItemState::open`** on the Canvas `issues` layer, ensuring 100% discoverability in the portal and downstream tools.
  - When a finding on the brief changes `design-brief.md`, publish `planning/design-brief@r<N>` (`revises` the last, `derived-from` the plan review) and link the finding's issue `answered-by` that revision; the next round says whether it is resolved.

### 3. Portal & Front-Door Visibility (`src/portal_provider.cpp`, `web/squad-extension.json`)
- **Viewable planning documents:** Extend `portal_provider.cpp` (`manifest`, `changes`, `document`) to list and serve `<wf>/planning/design-brief.md`, `<wf>/planning/design.md`, `<wf>/planning/plan.json`, and `<wf>/planning/plan-review.json` (reading from the Canvas `.bodies/<sha1>` when present in the `planning` layer, with fallback to workflow files for older runs).
- **Overview projection:** Project the `planning` layer summary and open `issues` count into `squad-overview` (`web/squad-extension.json`), adding a `Planning` table/view and highlighting open `issues` in the existing attention/issues view so unresolved planning defects are immediately visible without opening raw files.

### 4. Codified Workflow Bundler (`sub0squad project bundle`)
- Add offline-readable `sub0squad project bundle <wf> [--scope plan|node:<id>|product|all] [--out FILE]` (`src/cli.cpp`, `src/cli_tools.cpp`, `docs/tooling/cli-card.md`, `docs/tooling/cli-reference.md`):
  - `--scope plan`: request, `design-brief.md` (with errata), `design.md`, `plan.json`, `plan-review.json`, open/resolved Canvas `issues` from `loadRunStore`, and scaffold stubs.
  - `--scope node:<id>`: node card, contract revision, worked examples, latest/accepted files, gate verdict, review findings, and decisions.
  - `--scope product`: integrated `product/` files, integration gate verdict, and recorded deficiencies.
  - `--scope all`: full workflow dossier with provenance digests and token/cost totals.
  - Writes to `--out FILE` or `stdout`.

## Implementation Order & Verification

1. **Slice 1 (Store & Planner/Designer):** Emit `planning` layer items + `.bodies/<sha1>` + `revises`/`derived-from` links in `designer.cpp` and `planner.cpp`, and emit/resolve Plan Review defects on the Canvas `issues` layer in `planner.cpp`. Prove via `test_run_store` and `test_planner`.
2. **Slice 2 (Portal & Extension):** Expose planning documents and `planning`/`issues` views in `portal_provider.cpp` and `web/squad-extension.json`. Prove via `test_portal` and `test_portal_page`.
3. **Slice 3 (CLI Bundler):** Implement `sub0squad project bundle` and update CLI docs (`test_cli_docs`, `test_topic`).

## Done Means

- Planning docs and every revision live content-addressed on the Canvas `planning` layer and are viewable in the portal.
- Every Plan Review defect has a full `open` → `resolved` lifecycle on the Canvas `issues` layer, linked to its target node and plan revision, and unresolved defects stay visibly `open`.
- `sub0squad project bundle <wf> --scope plan|node:<id>|product|all` works offline and passes all unit/doc/portal/smoke tests.
