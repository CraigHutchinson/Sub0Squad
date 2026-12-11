# Follow-up Session: Many Writers on One File (After Backbone)

Status: open (plan only; governs the order of [design-first.md](design-first.md) against the Canvas backbone). Absorbs the reconciled `section-write-claims.md` (archived at `9902b38`). Six open owner choices (with defaults) are in [../core/status.md](../core/status.md#4-open-owner-decisions) (#13).

## Goal

Move concurrent multi-writer editing on one file off the file-copying harness (`shared_page` lock dir, `accepted/` copies, `SUB0SQUAD_CANVAS_TARGET`) onto a daemon-owned Sub0Canvas document with per-region/per-section write claims.

## Ordered Steps

1. **K0 (Sub0Canvas):** region folds in full-file view.
2. **R1:** one writer in a claimed region + 2 T0 regression cases.
3. **K1 (One run store):** merge per-writer event logs into `<workflow>/store/` under `SUB0SQUAD_STORE=1` (aligned with [traceability-f1.md](traceability-f1.md) storage layout).
4. **K2 (Daemon-owned document & claims):** daemon holds the run document over its control socket (`doc.view`, `doc.claim`, `doc.commit`, `doc.release`), gated by process lever `design.sharedCanvas` → `plan.json` `"document": "shared"`; retires `shared_page` lock directory and `SUB0SQUAD_CANVAS_TARGET`.
   - **Per-section write claims (reconciled with Opus review):** forked sections *do* run in parallel, so each section gets its own writer identity/segment; the fork executor queries the daemon's run store/block index for claims; a seeded conflict fails naming the current holder and `orchestration` records ownership; claim TTL must respect Sub0Canvas's max TTL (renewed on heartbeat while the section runs, never "no expiry" violating Sub0Canvas policy).
5. **K3 (Revision acceptance):** acceptance records `{revision, region}` in `accepted.json` rather than copying files into `accepted/`.
6. **K4 (Fault mapping & no-lost-commit):** map page-level compile/script faults back to owning region/holder; assert zero lost commits across concurrent writers.
7. **L2-rest & M1:** `three-leaves-one-page` end-to-end fixture + 2 T0 cases.
8. **Design-first follow-ons:** S1, P1, D3, D4-rest, D5, D6 ([design-first.md](design-first.md)).

## Done Means

Multiple concurrent workers edit regions/sections of one file through the daemon-owned canvas store; conflicting edits are refused naming the holder; faults map to the owning region; `shared_page` lock-dir hacks are deleted; `test_single_file` and new K1–K4 tests pass.
