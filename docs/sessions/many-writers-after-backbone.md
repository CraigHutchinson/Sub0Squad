# Follow-up Session: Many Writers on One File (After Backbone)

Status: in progress (`K0`–`K4`, `R1`, `L2-rest`, `M1` `three-leaves-one-page` fixture, daemon `run_document`, per-section claims, `shared_page` lock-dir retirement, cross-writer fault mapping `ownerOfLine`/`ownerOfFault`, and revision-based acceptance in `accepted.json` landed 2026-12-13; T0 real-model regression cases & design-first follow-ons remain). Six open owner choices (with defaults) are in [../core/status.md](../core/status.md#4-open-owner-decisions) (#13).

## Goal

Move concurrent multi-writer editing on one file onto a daemon-owned Sub0Canvas document with per-region/per-section write claims, cross-item fault mapping, and revision-based acceptance.

## Remaining Steps

1. **Real-model T0 regression cases:** 2 R1 + 2 M1 T0 cases on local model (port 8092).
2. **Design-first follow-ons:** S1, P1, D3, D4-rest, D5, D6 ([design-first.md](design-first.md)).

## Done Means

Multiple concurrent workers edit regions/sections of one file across items through the daemon-owned canvas store; acceptance records revisions rather than copying files; L2/M1 and T0 regression cases pass.
