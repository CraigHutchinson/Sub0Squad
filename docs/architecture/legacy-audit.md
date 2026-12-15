# Legacy, Fallback and Healing Audit (2026-12-15)

Audit for the backlog item "Retire legacy, fallback and redundant behaviour" ([../core/backlog.md](../core/backlog.md)), taken at `main` after loop-core step 9 ([loop-core.md](loop-core.md)). The RETIRE and REHOME verdicts and the placement moves were carried out the same day (the Status column; commits in `git log` from "Prove the live run layout alone"). Held items (section 5) and KEEP items are untouched. Evidence is by `grep` over `src/`, `include/`, `tests/`, `registry/`, `cmake/`, `scripts/`, `validation/` and by reading the tests; no coverage tool is configured, so "no test reaches it" means no test file names or sets it.

**Verdicts:** RETIRE (delete after its proof), REHOME (keep the behaviour, move source, data, docs or test), KEEP (with the reason). **Levels** follow the top-down model: installation, project, workflow, node, pass, job.

## 1. Harness Healing Processes

| Id | Location | What it protects | Evidence | Verdict | Proving test before change | Risk | Status |
|---|---|---|---|---|---|---|---|
| H1 | `src/mends.cpp`, `registry/mends.json` (4 rows) | A known mechanical first error (undefined contract symbol, undefined declared member, helper never defined, unused entity) is repaired by the harness without spending a ladder rung | Read by `gate_records.cpp:75` (`gateMend`), `kit_gate.cpp:208`, engine `workflow_jobs.cpp:877-897`; `test_mends` holds each row to its fixture in `tests/data/mends/` | **KEEP: still unique.** No move repairs a link error without a rung; `test_heal` asserts exactly one `mend` and zero `rearchitect`/`retry` | exists: `test_heal`, `test_workflow_mends` goldens `mend-*` | n/a | KEEP |
| H2 | `src/fork.cpp:546-592` (`add-section`), `:1141-1143` (`mendable` stop) | The fork applies `add-section`: only the missing function is written | `workflow_jobs.cpp:411,418` turns any author into a fork for a mend attempt (also a `session` executor's item) | **KEEP: still unique** (the only application of `add-section`) | exists: `test_heal` heal case, golden `mend-add-section` | n/a | KEEP |
| H3 | `runMendApply`: declared `include/sub0squad/sandbox.hpp:36` (L3), defined `src/fork.cpp:1177` (L4) | `silence-unused` applied with no model | Called only from `sub0squad.cpp:248` and `test_mends.cpp:285-293`; uses only `silenceUnused` (L2) and file copies | **REHOME** to `src/sandbox.cpp` (declared low, defined high is the layering fault the `link_*` proofs exist for) | exists: `test_mends` mend-apply block, golden `mend-silence-unused` | low | Done: `runMendApply` is in `sandbox.cpp` (L3) |
| H4 | `registry/diagnostics.json`, `matchDiagnostic`/`applyDiagnosticEdit` (`mends.cpp:227`) | A known compiler diagnostic gets a hint and, for `const-iterators`, a mechanical edit | Only consumer is `fork.cpp:926,1021` under `thrashControl`; `session` and `canvas` executors never see the hint | **KEEP: still unique** (no other path turns a refusal into a remedy). Log the fork-only reach as a backlog gap, not a retirement | exists: `test_thrash` known-diagnostic case, `test_mends` | n/a | KEEP |
| H5 | `errorKind` (`mends.cpp:237`) | Thrash measure: the first error without its place | `fork.cpp` only | **KEEP** (fork metric) | exists: `test_thrash`, `test_mends` | n/a | KEEP |
| H6 | `unacceptedSections`, `isUnusedConsequence` (`mends.cpp:244,256`, declared in `mends.hpp`) | Gate first-cause attribution (catalogue row 75): an unwritten section explains `-Wunused` errors | Used by `kit_gate.cpp`, `verdict.cpp`; no mend uses them | **REHOME** to `verdict.hpp`/`verdict.cpp` (gate concern, not a mend) | exists: `test_judge` (4 uses), golden `unaccepted-section-is-first-cause`, `test_thrash` | low | Done: in `verdict.hpp`/`verdict.cpp`; its checks are in `test_judge` |
| H7 | `src/failure_class.cpp` table of 22 classes | The gate failure classes: provider, task, harness axes that the moves ladder reads | Producers in `verdict.cpp`, `test_report.cpp`, `worker_contract.cpp`, `workflow_jobs.cpp` | **KEEP: this is the replacement** the other pieces are measured against | exists: `test_failure_class`, `test_policy` grid | n/a | KEEP |
| H7a | `classifyLegacyFailureKind`, `kLegacyTable` (`failure_class.cpp:42-58,109`); callers `daemon_jobs.cpp:345`, `workflow_jobs.cpp:343` | Maps the attempt-failure words (`engine`, `compile`, `tests`, `gate`, `format`, `oversize`, `budget`, `sections-missing`, `skeleton`) to classes | Not dead: every `recordAttemptFailure` writer still writes these words (`llm_agent.cpp:148,240,404,418`, `canvas_agent.cpp:770,1137,1143`, `fork.cpp:509`, `kit_gate.cpp:235`). Two vocabularies for one thing | **RETIRE** the mapping after the writers write canonical class names (`engine_unavailable`, `format_error`, ...) | new, in `test_agent`: every `failure.json` an agent writes has a `kind` that `parseFailureClass` accepts (daemon `exit` records excepted); `test_ladder_failover` unchanged | med (status `lastFailure` and architect brief show the word) | Done in two commits: `recordAttemptFailure` takes a `FailureClass` (daemon job exits use `recordAttemptExit`); mapping and its 11 checks deleted |
| H7b | `triggersCircuitBreaker` and the `circuitBreaker` column (`failure_class.cpp:17-40,81`) | Which classes trip the engine breaker | Read only by `test_failure_class` (11 checks). The daemon trips on the whole provider category (`daemon_jobs.cpp:346`), so `engine_timeout` and `protocol_error` trip although the column says no | **RETIRE** the column (it states a rule nothing applies) | new, in `test_engine_health`: an `engine.fault` of `engine_timeout` puts the engine in `cooldown` (pins what runs). If the column was the intended rule, that is an owner decision (section 5) | low | Done: column and `triggersCircuitBreaker` deleted, current rule pinned in `test_engine_health`; owner question in the backlog |
| H7c | `FailureClass::gateLost`; literal `"gate_lost: ..."` at `workflow_jobs.cpp:668` | A gate that left no verdict | The enum value is never constructed; the text is typed by hand | **KEEP**, write it with `toString(FailureClass::gateLost)` | exists: `test_kit_gate.cpp:406` | low | Done: written with `toString(FailureClass::gateLost)` |
| H8 | `src/attempt_failure.cpp` (`attempt-N/failure.json`); read at decide time by `attemptFailureClass` (`workflow_jobs.cpp:326`, used `:969`) | Why an attempt failed; the provider class that makes `failover-provider` fire | The gate's class travels in its job result (`verdictOf`, journaled); the author's class is read back from a file during `advance()`, the only decide input not in the journal | **REHOME**: the author job carries `failureClass` in its `result.json` (as the gate does, `cli_backend` already writes it to `outcome.json`); `failure.json` stays as the status and brief record | new, in `test_loop_cases`: a provider fault, then `failure.json` removed before the daemon restarts: the resumed decision is still `failover` | med | Done: the author job result carries `failureClass`; decide reads it from the journal (`jobFailureClass`); proof in `test_ladder_failover` |
| H9 | `src/engine_health.cpp` (`EngineHealthStore`) | Engine cooldown, exhaustion and disable, rebuilt from the journal and shared by every workflow | `daemon_impl.hpp`, `workflow.cpp:183-201`, `daemon_workflow.cpp:290`, `workflow_status.cpp:111` | **KEEP: still unique** (no move or resume path remembers an engine's health across jobs) | exists: `test_engine_health`, `test_ladder_failover` | n/a | KEEP |
| H9a | `engine_health.cpp:109` `value_or(FailureClass::engineUnavailable)` | A fault record with an unknown class | Every writer goes through `enginebody::fault(FailureClass)`; nothing writes an unknown name | **RETIRE** the default: skip the record and count it in the status | none needed: nothing reaches it (only `enginebody::fault` writes `engine.fault`) | low | Done: an unknown-class fault is skipped and counted (`engineHealthSkipped` in the status) |
| H10 | `tests/test_heal.cpp` | End to end: a real link error, one `mend`, `healed` in the status; the prevention case passes with no mend | Only test that runs the mend through a daemon, real gate and real build | **KEEP: still unique** | itself | n/a | KEEP |
| H11 | `tests/test_nearpass.cpp` | Best-state undo, `think` first for a stuck near pass, member-section heal | Goldens `near-pass-repairs`, `stuck-near-pass-thinks-first` cover the decisions only; undo and best state are only here | **KEEP: still unique** | itself | n/a | KEEP |
| H12 | `tests/test_thrash.cpp` | Diagnostic edit in a section turn, identical-reply thrash, first cause with gate exit 8 | Golden `unaccepted-section-is-first-cause` covers the decision only | **KEEP: still unique** | itself | n/a | KEEP |
| H13 | `author.contractSections`, `memberSections`, `thrashControl`, `mends.enabled` (`loop_process.cpp:85`, `workflow_jobs.cpp:415-417,884`) | Ablation switches | Every shipped process sets `true`; `false` only in `test_heal.cpp:23`, `test_nearpass.cpp:131` | **KEEP: deliberate.** They are how the tests reproduce the defect a mend still has to repair; removing them removes the proof | n/a | n/a | KEEP |
| H14 | `tests/test_diagnostics.cpp` | TAP failure detail and `qaScan` | Misnamed: no diagnostics table check; includes `mends.hpp` unused | **REHOME** as `test_qa`, linked at `domain` | itself, renamed (same checks) | low | Done: renamed `test_qa`, linked at `domain` |

**Replaced, by the brief's question:** none of the healing pieces is replaced outright. The moves ladder replaced the old persona ladder, not the mends: a mend is the one decision that spends no rung. Lost jobs are rerun by `retryLost` and resume is at stage grain; neither repairs content, so neither overlaps H1 to H6.

## 2. Legacy Formats and Readers

| Id | Location | What it protects | Evidence | Verdict | Proving test | Risk | Status |
|---|---|---|---|---|---|---|---|
| L1 | `src/coverage.cpp:20-26` (`store/events.ndjson`), `:111-112` (`reply-N.txt`, `planner/turn-N.txt`), `:143` | Counts calls from file layouts of earlier tooling | Nothing in `src/` writes `reply-N.txt`, `planner/turn-N.txt` or `store/events.ndjson` (the planner writes `planner/doc/turn-N/`, the store writes `orchestration.ndjson` and `segments/`); only `test_coverage.cpp:24-63` makes them | **RETIRE** | new in `test_coverage`: a workflow with `calls.ndjson` and store transcripts only, counted with none unaccounted; then a store transcript with no `calls.ndjson` is reached. Drop the reply-file cases | low | Done |
| L2 | `src/run_store.cpp:468-469` legacy `store/events.ndjson` | Reads a pre-segment store | No writer | **RETIRE** | exists: `test_run_store` cases 3 and later (segments, orchestration) | low | Done |
| L3 | `src/replay.cpp:137-138` counts `reply-*` files when the store has no transcript | Turn count of old runs | No writer of `reply-*`; store is written by default | **RETIRE** | none needed: nothing writes the files it reads | low | Done |
| L4 | `LadderSpec::defaultLocal` (`engine_ladder.cpp:246`, header says "backwards compatibility") | A one-rung ladder for single-engine CLI runs | Only caller `test_engine_ladder.cpp:41` | **RETIRE** | replace that test's round trip with one over a parsed `ladder-1` | low | Done: `defaultLocal` deleted; the test round-trips a parsed ladder |
| L5 | Retired-form refusals: `plan.cpp:309` (plan-2, plan-3), `loop_process.cpp:567` (process-N), `kit.cpp:281` (`testerRule`), `workflow.cpp:155` (`developer`, `tester`, `integrator` route keys) | Name the replacement when an old file or flag arrives | They refuse; nothing old is accepted | **KEEP: deliberate** (a refusal is not a shim). Drop with the next minor release (section 5) | exist: `test_plan`, `test_loop_process`, `test_kit` | n/a | KEEP |
| L6 | `kit.cpp:515` "legacy kits": description words searched when a kit has no facets | Search over user kits without `tasks`/`themes` | Every built-in kit has facets; `kit-1` still allows none | **KEEP: deliberate**, reword the comment (not legacy: a facet-less user kit) | n/a | n/a | KEEP (comment not reworded: a KEEP item) |

## 3. Fallbacks, Switches and Redundant Scaffolding

| Id | Location | What it protects | Evidence | Verdict | Proving test | Risk | Status |
|---|---|---|---|---|---|---|---|
| R1 | `SUB0SQUAD_STORE=0` opt-out: `run_store.cpp:208` and 17 `storeEnabled()` branches (`llm_agent`, `canvas_agent`, `fork`, `planner`, `designer`, `architect`, `reviewer`, `kit_process`, `daemon*`) | Rollback from backbone phase 3 | Store is the record: coverage, replay, recall and the portal read it; only `test_run_store.cpp:25-31` and `test_canvas_agent.cpp:812-839` set `0` | **RETIRE** the switch (store always on) | exists: `prompts_census_*` (prompts unchanged with the store on) and `test_heal`'s store reads; remove the on/off cases | med | Done: store always on; 17 branches unwrapped; census unchanged |
| R2 | `tests/data/games-pushback/games-stub.js` | Evidence of a 2026-12-01 run | No test reads it (`test_agent`, `test_workflow` read `plan.json`, `request.txt`) | **RETIRE** (git keeps it); fix that folder's README | none needed: no reader | low | Done |
| R3 | `SUB0SQUAD_CUTOFF` in `validation/tiers/t0_sandbox.py:321` | Forwarded knob | Nothing in `src/` reads it | **RETIRE** | none needed | low | Done |
| R4 | `docs/architecture/components.md` layer table | The layer map | Lists `process` (the unit is `loop_process`); misses `moves`, `node`, `budget`, `review`, `termination`, `workflow_jobs`, `loop_engine`, `reviewer` that `cmake/Layers.cmake` holds | **REHOME** (table from `Layers.cmake`) | new guard: `test_cli_docs` checks every stem of `Layers.cmake` appears in the table | low | Done: table from `Layers.cmake`, guarded in `test_cli_docs` |

## 4. Placement of Survivors

| Id | Piece | Layer now, then | Level | Move | Status |
|---|---|---|---|---|---|
| P1 | `runMendApply` (H3) | L4, then L3 `sandbox` | job | source to `sandbox.cpp`; `test_mends` links `harnesses`; delete the debt line in [components.md](components.md#known-shape-debts) | Done |
| P2 | Mend table and matcher, `silenceUnused`, diagnostics (H1, H4, H5) | L2, stays | job (data: installation table, merged with a workflow's own `--mends` table, filtered by the process's `author.mends`) | split `test_mends`: pure checks at `domain`, mend-apply at `harnesses` | Done: `test_mends` at `domain`, `test_mends_harness` at `harnesses`, `test_fork_text` at `agents` |
| P3 | First cause (H6) | L2 `mends`, then L2 `verdict` | job | with `test_judge` | Done |
| P4 | Attempt failure (H8) | L2, stays | job (result in the journal; file for people) | class into the job result | Done (with H8) |
| P5 | Failure classes (H7) | L2, stays | job | none | None needed |
| P6 | Moves ladder | L2 | node (decide stage across passes) | none | None needed |
| P7 | Lost-job rerun, resume | L5 and L2 | workflow | none | None needed |
| P8 | Engine health (H9) | L2 rules, L5 state | installation | none; document the level in the concepts document | None needed |
| P9 | `test_diagnostics` (H14) | `harnesses`, then `domain` as `test_qa` | n/a | rename in `CMakeLists.txt` and `cmake/TestTiers.cmake` | Done |

Docs: the healing rules live in [process-design.md](process-design.md) (mends, gate exit codes) and [../proving/interventions.md](../proving/interventions.md) (rows); keep them there and add the level column when the concepts document lands.

## 5. Held: Owner, Windows or Hosted CI

- **`optimize-job`** (`src/optimizer.cpp`, `sandbox.hpp:63`) and the `llm-agent --treatment index|planfirst` it alone sends (`llm_agent.cpp:46,175`, `agent_card.cpp:132`): no test, the engine always sends `baseline`; it is a campaign tool in [../proving/experiments.md](../proving/experiments.md). Retire both together only on the owner's word.
- **Experiment switches** forwarded by `shim.cpp:123`: `SUB0SQUAD_FIXSITE` (no test or script sets `1`), `THINKPLAN`, `T0_SIMPLE`, `EDIT_ADDRESS`, `FOLDS`, `ISSUE_LAYER`, `ISSUE_INLINE`: each closes when its experiment record does.
- **H7b intent:** if timeouts were meant not to trip the breaker, that is a behaviour change, not a deletion.
- **L5 expiry:** when to drop the retired-form messages.
- **Windows:** the Windows names in `shim.cpp:119` and the `_putenv_s` branches of the tests that R1 removes; check on the [Windows run](../sessions/windows-verification.md). The e2e heal tests (H10 to H12) build real C++ and are in the `full` tier, which PR CI does not run.

## 6. Order

Each commit reverts alone. Proofs first, then deletions, then moves.

1. **Proofs:** `test_coverage` live-layout case (L1); `test_engine_health` timeout pin (H7b); `test_cli_docs` layer-table guard with the table fixed (R4).
2. **Delete L1, L2, L3** (old run layouts) and the reply-file cases of `test_coverage`.
3. **Delete L4** with its test lines.
4. **Delete H7b** column and its checks; **H9a** default.
5. **Delete R2, R3.**
6. **H7a:** writers write class names plus the `test_agent` check, then delete the mapping and its `test_failure_class` checks (two commits).
7. **R1:** store always on; drop the on/off test cases (census stays the proof).
8. **Moves:** P1 with the `test_mends` split (P2), P3, P9, H7c literal, then H8 with its `test_loop_cases` resume proof.

Counts: RETIRE 10 (H7a, H7b, H9a, L1, L2, L3, L4, R1, R2, R3), REHOME 5 (H3, H6, H8, H14, R4), KEEP 13 (H1, H2, H4, H5, H7, H7c, H9, H10, H11, H12, H13, L5, L6), held 5 (section 5).
