# Experiments and Clean-Slate Proving

Method, tools, failure taxonomy, and the experiment queue. Historical Nov 2026 run logs (v8–v12, Haiku probe) are in [../archive.md](../archive.md); current engine setup is in [../dev/dev-setup.md](../dev/dev-setup.md) and [../core/resume.md](../core/resume.md).

## 1. Method Rules

- **Clean-slate invariant:** real runs never read blueprints or reference solutions (blueprints are mock-only fixtures; the grading oracle lives only in `validation/`: `grade_run.py`, `grade_blackbox.py`, `validation/reference/`, `validation/fixtures/`).
- **One variable per comparison:** same seeds, pinned binary, same engine profile.
- **Smallest proof first:** `block run`/`ctest` → `replay`/`scenario run` → single project → 20-seed campaign.
- **Prompt discipline:** inspect/diff actual rendered system messages; use neutral examples; make ≥3 distinct paired iterations (not 3 seeds/retries) on promising prompt changes.
- **Statistical bar (the one home for this rule):** paired comparisons reuse identical trial seeds across arms and require non-overlapping 95% Wilson intervals (`scenario compare`); cost measured in tokens + engine ticks, not wall time. Other documents link here instead of restating it.
- **Safety:** new behaviour stays off by default until A/B-proven; archive runs with `sub0squad archive --label NAME`.

## 2. Active Tools & Campaign Driver

- `sub0squad block run`, `scenario run|compare`, `replay WORKFLOW ITEM [--fork] --seeds ... --engine $ENGINE`, `optimize-job`, `llm-planner [--prose]`.
- **Campaigns:** `scripts/campaign.py run --name NAME --runs 20 [--mock]` (or `scripts/start-campaign.sh`). Rules: 20 seeds, pinned binary, outputs `campaign.jsonl` + `campaign-report.md`, aborts on 3 consecutive harness errors; any failure class hitting ≥3 seeds gets an [interventions.md](interventions.md) row.
- **External grading:** `validation/grade_run.py` and `validation/grade_blackbox.py`.
- **MCP & concurrency shootout:** `validation/antigravity_sandbox/shootout.py` (`replay`, `ingest`, `report`) + `shootout_store.py` (`validate`, `render`) + `failure_catalogue.json` (`F01`–`F18`) + `ledger_harness.py` (Scenario 2); results table `results/arms.csv`, per-version overviews in [shootout/](shootout/README.md), historical rounds (`R0`–`R5`, `M1`–`M6`) and failure analysis in [shootout/history/](shootout/history/order-ledger.md) (open follow-up: [../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md)).

## 3. Failure Class Taxonomy

| Code | Class | Code | Class |
|---|---|---|---|
| **P** | Plan / contract | **H** | Harness defect |
| **D** | Decomposition | **M** | Model limit |
| **A** | Assembly | **E** | Environment |
| **S** | Implementation | **B** | Budget |
| **T** | Tests | | |

## 4. Clean-Slate Scientific Calculator Receiving Case (Issue #7)

- **Prompt (verbatim):** `"write a c++ scientific calculator application, make it fancy"`
- **Setup:** fresh workspace, `planned` or `clarified` process, no blueprint/supplied plan; separate from T0/T1 admission.
- **Grading:** `validation/grade_blackbox.py` (scientific group; exercises planner→tester→developer→integration handoffs and nested trig expectations).

## 5. Experiment Queue (E1–E10)

1. **E1 (specialist stance & `CONCERN`):** `--stance specialist` built; run paired replays + campaign (adoption bar: catches more defects than baseline, no more rule bending, ≤10% token overhead on correct card). Also planner wording A/B (prompts as data registry) and `baseline` push-back vs `closed`.
2. **E2 (KV window plan):** read KV bytes/token from engine log; size per-role windows from profile.
3. **E3 (`plan-lint` in planner repair):** unbuilt; feed lint + slot goal into planner repair turns.
4. **E4 (prose → per-item format):** partly built (`llm-planner --prose`); compare against single-reply JSON.
5. **E5 (grammar / JSON schema for format step):** unbuilt; needs owner decision #9 (moot once JSON plan retires in U8).
6. **E6 (slot save/restore):** time `/slots/{id}?action=save|restore` prefill savings vs memory/disk cost.
7. **E7 (executor comparison):** `session` vs `canvas` vs `fork` (decides default executor).
8. **E8 (aggregate decode curve):** throughput vs concurrency slots.
9. **E9 (spec-check first turn):** unbuilt; thin card + forced spec check before coding.
10. **E10 (20-seed clean-slate campaign):** unbuilt; headline project proof.

## 6. Tester rule and gate speed by replay (2026-12-15)

`sub0squad kit replay <run>... --observe` over the recorded runs on the Linux development host, no model called. Web: browser-OS runs 8 and 9.
Older: `run-v5` to `run-v12`, `run-ornith1`, `campaign`, `e2e` (mostly C++ and Python). Attempts that failed before a gate are not counted.

| Rule | Web suites accepted / refused | Older suites accepted / refused | Refused, though a developer was later accepted against it unrevised | Wholly passing on the stub, refused |
|---|---|---|---|---|
| `share-70` | 11 / 11 | 73 / 33 | 0 | 5 of 5 |
| `justified` | 11 / 11 | 73 / 33 | 0 | 5 of 5 |
| `one-fails` | 12 / 10 | 76 / 30 | 0 | 5 of 5 |

- **Choice: `share-70`** ([decision 16](../core/decisions.md#active-adrs)): all three tie on both counts and a tie goes to the stricter rule.
- **What this cannot show:** no developer ever ran against a refused suite, so the second count is zero by construction wherever the run used
  `share-70` or `justified`. It does not say the refused suites were bad. `justified` equalled `share-70`: no recorded suite was saved by its comments.
  The 2026-12-03 run's records are not on this host, so its three refused suites were not read.
- **One-fails only:** run 8 `test-ai-assistant` attempt 2 (1 of 6 failing) and three older suites (1 of 4, 16 of 24, 18 of 27).
- Developer verdicts: run 8 15 of 15 as recorded. Older 92 of 101; the others are recorded runs judged by a gate since changed.

Gate wall time (milliseconds) before and after the step 8 speed work, same host, same kept workspaces, verdicts unchanged:

| Corpus | Role | Gates | Median before / after | Worst before / after |
|---|---|---|---|---|
| Web (runs 8, 9) | developer | 15 | 5761 / 5011 | 9846 / 8859 |
| Web (runs 8, 9) | tester | 22 | 3289 / 1329 | 31241 / 8720 |
| Older | developer | 97 | 386 / 341 | 1707 / 1637 |
| Older | tester | 106 | 1219 / 834 | 1503 / 1449 |

Against F1 ([kit core](../architecture/kit-core.md)): tester median (3 s) and worst case (15 s) met; **web developer median (4 s) not met, 5.0 s**.
What is left is the suites' own time: tests run one after another in a file, hold keys and watch motion for fixed spans, and a failing
developer attempt waits out each limit the test asked for (5 s in one suite).

## 7. The test-intent rule by replay (2026-12-15)

The [test-intent rule](../architecture/loop-core.md#57-the-test-intent-rule-judge) (loop core step 3) judged against `share-70` over what can still be replayed, no model called. Kits stayed on
`share-70` until step 9; the rule is reached with `kit-gate --test-rule intent` and `kit replay --rules intent`.

**Scripted fixtures' tester suites** (`replayRuns`, the code behind `kit replay`, over each fixture's reference tests gated once under `intent`; fixtures as they stood
before the one annotation below):

| Fixture | Suite | Failing on the stub | `share-70` | `intent` |
|---|---|---|---|---|
| calculator-cpp | test-engine, test-app | 16 of 16, 6 of 6 | accepted | accepted |
| calculator-py | test-engine, test-app | 16 of 16, 6 of 6 | accepted | accepted |
| calculator-web | test-engine | 12 of 12 | accepted | accepted |
| calculator-web | test-ui | 7 of 8 | accepted | **refused**: "C clears the expression and the result" passes on the stub, says nothing of why |
| text-stats-web | test-stats, test-page | 5 of 5, 3 of 3 | accepted | accepted |

Eight suites: `share-70` accepts 8 and refuses 0; `intent` accepts 7 and refuses 1. The test that rightly passes (the stub page leaves both fields empty, which is what
clearing must give) now carries `intent: guard: <reason>`, after which both rules accept all eight (`test_kit_gate` asserts it).

**Recorded real-model slice** (`tests/data/gate-replay/`, run 8 of the browser-OS runs; recorded outputs without a plan, so `kit replay` cannot walk them and `test_judge`
judges them under every rule):

| Attempt | Recorded | `share-70`, `justified`, `one-fails` | `intent` |
|---|---|---|---|
| test-wallpaper a1 (1 test, 3 required) | fail | refused (format error) | refused (format error): rows 6 and 8 come first under every rule |
| test-gta-game a1 (6 of 7 fail on the stub) | pass | accepted | **refused**: `destroy() cleans up canvas and resources` passes on the stub unexplained; accepted once it says `intent: guard: <reason>` |
| dev-gta-game a2, dev-utility-apps a1 (developers) | fail | test failure | test failure (a developer's tests are another node's: judged as ever) |

- **What it shows:** the rule is stricter than `share-70` exactly where a suite partly passes on the stub: both such suites in the two sets (one scripted, one recorded) were
  refused until their one test said why, and every suite that fails wholly on the stub (7 of 8 scripted) is accepted with no comment. A suite that passes wholly on the stub is
  refused by default, as under every rule. The prompt text comes from `describeRules`, so the worker is told the comment it needs.
- **What it cannot show:** how a model writes the comments. The kit core's recorded runs (22 web and 106 older tester suites) hold `plan-2` files, which are retired, so
  that corpus can no longer be replayed; real-model refusal rates stay unmeasured until increment C ([risks](../architecture/loop-core.md#16-risks)). A node that wrote tests and
  code has no recorded baseline anywhere yet; `kit replay` judges such a node as a developer.
