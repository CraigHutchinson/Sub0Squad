# Experiments and Clean-Slate Proving

Method, tools, failure taxonomy, and the experiment queue. Historical Nov 2026 run logs (v8–v12, Haiku probe) are in [../archive.md](../archive.md); current engine setup is in [../dev/dev-setup.md](../dev/dev-setup.md) and [../core/resume.md](../core/resume.md).

## 1. Method Rules

- **Clean-slate invariant:** real runs never read blueprints or reference solutions (blueprints are mock-only fixtures; the grading oracle lives only in `validation/`: `grade_run.py`, `grade_blackbox.py`, `validation/reference/`, `validation/fixtures/`).
- **One variable per comparison:** same seeds, pinned binary, same engine profile.
- **Smallest proof first:** `block run`/`ctest` → `replay`/`scenario run` → single project → 20-seed campaign.
- **Prompt discipline:** inspect/diff actual rendered system messages; use neutral examples; make ≥3 distinct paired iterations (not 3 seeds/retries) on promising prompt changes.
- **Statistical bar:** non-overlapping 95% Wilson intervals (`scenario compare`); cost measured in tokens + engine ticks, not wall time.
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
