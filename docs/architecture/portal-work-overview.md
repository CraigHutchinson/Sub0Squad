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
- **Security & isolation:** private checker artifacts are excluded; server-side path validation enforced; per-row read errors are isolated so one bad file never breaks the page.

## Open (Slices 3–4)

- Linux browser receiving check and measured refresh cost during a live workflow.
- Slice 3: dependency & evidence chain (`T1` → `T0`/scenario → rerun).
- Slice 4: bounded incremental indexing, pagination, and two-home crash/delete fixtures.
- Remote access and scheduling controls await owner decisions ([../sessions/portal-access.md](../sessions/portal-access.md)).
