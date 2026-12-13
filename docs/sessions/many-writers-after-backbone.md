# Follow-up Session: Many Writers on One File (After Backbone)

Status: in progress (K0 region folds, K1 unified store, K2 daemon `run_document` + per-section claims + `shared_page` lock-dir retirement landed 2026-12-13; remaining steps below). Six open owner choices (with defaults) are in [../core/status.md](../core/status.md#4-open-owner-decisions) (#13).

## Goal

Move concurrent multi-writer editing on one file onto a daemon-owned Sub0Canvas document with per-region/per-section write claims, cross-item fault mapping, and revision-based acceptance.

## Remaining Steps

1. **R1:** one writer in a claimed region + 2 T0 regression cases.
2. **K3 (Revision acceptance):** acceptance records `{revision, region}` in `accepted.json` rather than copying files into `accepted/`.
3. **K4 (Cross-writer fault mapping):** expand page-level compile/script fault routing across concurrent multi-item writers.
4. **L2-rest & M1:** `three-leaves-one-page` end-to-end fixture + 2 T0 cases.
5. **Design-first follow-ons:** S1, P1, D3, D4-rest, D5, D6 ([design-first.md](design-first.md)).

## Done Means

Multiple concurrent workers edit regions/sections of one file across items through the daemon-owned canvas store; acceptance records revisions rather than copying files; L2/M1 and T0 regression cases pass.
