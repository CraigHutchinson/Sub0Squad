# Generalised delivery assurance: how the work is run and reviewed

The design is [../sessions/generalised-delivery-assurance.md](../sessions/generalised-delivery-assurance.md) (G1 to G5 and the planner benchmark). The evidence it answers is [lylat-milestone-audit.md](lylat-milestone-audit.md) and [lylat-iteration-target.md](lylat-iteration-target.md). The milestone snapshot lives outside git in `out/milestones/lylat-run-2-2026-12-21/` (`MILESTONE.md`, `MANIFEST.sha256`); tag `milestone/lylat-run-2-2026-12-21` marks the audited commit.

## The cycle for each phase

1. **Define.** The phase is a row in `validation/g1_phases.json`: id, base commit, files, goal, numbered acceptance criteria, mechanical checks (`command`, `grep`, `exists`) and the commands a reviewer should run.
2. **Implement.** One build at a time (`cmake --build out/build/dev -j$(nproc)`), then the tests under `ulimit -u` and a timeout (host rules: `docs/core/status.md` section 6). Every manual fix also gets a detector, a mend and a regression fixture, logged as a row in [interventions.md](interventions.md). Prove a new test bites by breaking the code and watching it fail.
3. **Commit locally** (never push unless asked), one commit per phase.
4. **Review in isolation.** `python3 -I validation/g1_review.py packet PHASE` writes `out/g1-review/PHASE/run-N/packet.md`: goal, criteria, mechanical results, the diff since the phase base, and the reviewer's rules. A fresh reviewer (agent or person) reads only the packet and the repository, does not edit sources, and writes `findings.txt` (`FINDING | blocking|major|minor | path:line | what | evidence`, or `NO FINDINGS | what was checked`).
5. **Gate.** `g1_review.py verdict PHASE` exits 1 while a blocking or major finding is open. Fix, commit, then build a new packet: runs are numbered and never overwritten, so a phase can be reviewed again as often as needed. `g1_review.py status` lists every phase's latest run; `check PHASE` re-runs only the mechanical checks.
6. **Close.** Record the outcome in the phase's row in the table below and move open points to [../core/backlog.md](../core/backlog.md).

## Phases and state

| Phase | Scope | State |
|---|---|---|
| G1a | `down` pauses (`--cancel` ends); `resume` re-opens cancelled; `retry` takes `root.STEP`; one state x verb table | **closed after 4 review rounds** (run-2 to run-5: findings fell from 1 blocking + 6 major to 2 major edge cases, both fixed or logged in `docs/core/backlog.md`). Re-review any time with `g1_review.py packet G1a --base 3c247241` |
| G1b | report and deliverables stamped at finish from terminal state, open requests and failing checks | implemented; review round 1 (1 blocking, 5 major) fixed: paused is not stamped, failing checks read as the validator writes them, atomic writes, unambiguous stamp separator, stamp cleared on resume/retry, wizard no longer reads a pause as success; round 2 (1 blocking: validation-report parse crash on `#` lines; 2 major: repaired rounds and fenced output miscounted) fixed in a pure, tested `failingChecks`; closed |
| G1c | `validation/scorecard.py` (score, compare, ratchet, selftest), `validation/scorecard/rubric.json`, the milestone oracle and its pinned baseline `validation/scorecard/baseline/lylat-run-2-2026-12-21@mech.json` | implemented; review rounds 1 and 2 (6 blocking + 5 major, then 5 major: oracle inflating the ratchet, oracle weight counted as measured, narrow claim patterns, fenced FAIL lines, NOT DELIVERED matched anywhere) fixed; closed. Run: `python3 -I validation/scorecard.py score WORKFLOW_DIR [--oracle F --view V --state S]` |
| G1d | `validation/plan_bench/` (fingerprint, invariants, pin, check, selftest), requests, and the baselines that exist: `lylat-wars@recorded` (run-1 and run-2 planner samples) and the milestone scorecard | closed after 2 review rounds (round 1: 1 blocking + 9 major; round 2: 6 major, all fixed or in the backlog). Live baselines wait for an authorised real-model run |

Then G2 to G5 and the planner consistency benchmark, per the brief.

## Standing rules this work keeps

Generalised fixes only (nothing specific to one project); automate what can be codified; no legacy or shims; no fixed numeric limits where a structural guard exists; control verbs never strand work.

## Scorecard in one paragraph

`validation/scorecard.py score DIR` reads a workflow directory (`plan.json`, `design-vision.md`, `report.md`, `deliverables.json`, `validation-report.md`, `nodes/*/accepted.json`) and prints plan, parts, assembled and honesty scores with the raw counts beside each. Plan dimensions it cannot measure from files yet (composition, contracts, traceability, test strategy, staging: G2 to G4 supply them) are null; the headline `plan` is a number only when all are present, `plan.floor` counts the missing weight as 0 (so measuring less never looks better), and the card shows the measured mean with the weight it covers. `compare` and `ratchet` read the floor and every other score, and treat a score that disappears as a regression. A pinned oracle (`validation/milestones/*/oracle.json`, keyed by view) supplies audit judgements as data and wins over a measurement, with the measurement shown beside it and compared too: on the lylat milestone the file-level measure says decomposition 10 and ownership 10 where the audit judged 7 and 4, which is exactly the gap G2 must close (overlapping behaviour is invisible to file lists). `ratchet` pins a card as a baseline and refuses a lower one; `compare` exits 1 when a score fell.

## Planner benchmark in one paragraph

`python3 -I validation/plan_bench/bench.py fingerprint WORKFLOW_DIR` summarises a run's plan (items, edges per item, dependents, the sink's direct share of modules, candidate composers, review rounds recorded and their verdict sequence, open majors in the last recorded round, `Observable:` lines). Test-first plans' private test leaves are left out of the composition numbers; `composers` and `sink_direct_share` are approximate until G4's compose items. Offline, only an empty plan fails `invariants`: a single sink is the normal top-level assembler, and `plan-review.json` marks no plan-polish rounds, so "went on with open majors" cannot be read from it (backlog). `pin NAME FP... --kind live|recorded --reason T` keeps samples (an existing baseline needs `--replace`); `check NAME FP...` compares with distribution-free bands: disjoint ranges drift, fewer than two samples on a side is "unreliable", a candidate for a different request or nothing judgeable prints "no verdict" and exits 2, never 0. Only recorded data is pinned: the two historic samples of the lylat request (44 and 234 items; 0 and 36 `Observable:` lines). That baseline is `recorded`, so `check` says its range includes a known-bad run and 'ok' is not 'good'. Live baselines for the small, medium and large requests (`requests.json`; medium and large texts are still to be written) need an authorised real-model run.

`bench.py churn WORKFLOW_DIR` reads the plan revisions a run kept and says how much of the review was of its own rework: blocking and major findings that quote words the last revision wrote, and cards rewritten with nothing stopping filed on them. Words count as new when their sentence was not in the revision before, so it is an upper bound.
