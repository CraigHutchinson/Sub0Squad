# Components: Units, Layers, and Libraries

The words used here (node, pass, job, product, and so on) are defined once in [concepts.md](concepts.md).

A **unit** is one source/header pair with one responsibility. A **layer** is a static library that may depend only on lower layers. Single source of truth for unit membership: `cmake/Layers.cmake`.

## Layer Stack

Below layer 0 sits **[Sub0Platform](https://github.com/CraigHutchinson/Sub0Platform)** (fetched by `cmake/dependencies.cmake`, following `main` with `NO_CACHE` during development): the **only** code allowed to include OS headers or read `/proc`.

| Layer | Library | Responsibility | Units (`cmake/Layers.cmake`) |
|---|---|---|---|
| 0 | `sub0squad_kernel` | Durable events, jobs, framing, host guards and footprint monitoring | `build_id`, `paths`, `machine_paths`, `frame`, `journal`, `job_spec`, `job_store`, `progress`, `event_channel`, `call_usage`, `host_guard`, `footprint`, `reply` |
| 1 | `sub0squad_runtime` | Running one job safely (session leader, subreaper, resume); offline status | `shim`, `supervisor`, `status`, `mock_worker` |
| 2 | `sub0squad_domain` | Pure rules over data: plans, design, policy, predicates, `process-2` loop processes, mends, the trial of a test no draft has passed, findings (the core, its types, the replay of a finished run), failure classes, refusals with evidence, harness diagnostics (the developer option's `harness` layer), engine ladders & health, workflow `advance()`, unified run store, its record of the artefacts roles hand each other (`run_artefacts`) & shared document, orchestration/event logs, coverage, Sub0Canvas forwarding headers, the kit core (embedded registry, prompt renderer, kit manifest and catalogue, TAP report, browser drive report, verdict; [kit-core.md](kit-core.md)) | `attempt_failure`, `failure_class`, `refusal`, `clarify`, `stance`, `harness_diagnostics`, `engine`, `engine_ladder`, `engine_health`, `plan`, `design`, `division`, `policy`, `predicate`, `mends`, `contract`, `composer`, `scenario_compare`, `moves`, `loop_process`, `node`, `budget`, `review`, `termination`, `plan_lint`, `plan_checks`, `brief_amend`, `ledger`, `workflow`, `run_folder`, `workflow_jobs`, `loop_engine`, `workflow_status`, `orchestration_layer`, `event_log`, `run_store`, `run_record`, `run_artefacts`, `record_check`, `run_document`, `coverage`, `overseer`, `briefing`, `recall`, `triage`, `edits`, `outline`, `canvas`, `doc_layers`, `throughput`, `qa`, `registry_files`, `prompts`, `kit`, `part`, `part_capture`, `part_mesh`, `part_digest`, `part_workflow`, `fixtures`, `stubs`, `supplied`, `kit_snapshot`, `surface`, `test_report`, `verdict`, `drive_report`, `last_verdict`, `gate_records`, `test_source`, `referee`, `enhance`, `findings`, `run_history`, `finding_replay`, `work_findings`, `finding_reply`, `finding_route`, `policy_words`, `finding_policy`, `context_policy`, `trial_policy`, `finding_desk` |
| 3 | `sub0squad_harnesses` | Running kits: the runners, the one gate and integrator, replay, the check of a plan's own scaffold ([kit-core.md](kit-core.md)) | `kit_process`, `runner`, `runner_node`, `runner_ctest`, `runner_unittest`, `runner_mesh`, `part_check`, `project_checks`, `window_drive`, `qt_install`, `kit_gate`, `kit_replay`, `plan_scaffold`, `item_checks`, `sandbox`, `base_product` |
| 4 | `sub0squad_agents` | Model-driven workers (`session`, `canvas`, `fork`), unified CLI backend (`worker_contract`, `cli_backend`), planner, designer, validator, enhancer, scenarios, blocks | `llm_agent`, `agent_card`, `context_scope`, `context_desk`, `laid_files`, `view`, `model_calls`, `ask_context`, `canvas_agent`, `fork`, `architect`, `reviewer`, `planner`, `planner_document`, `planner_modules`, `planner_review`, `planner_slices`, `designer`, `judged_shots`, `validator`, `enhancer`, `optimizer`, `replay`, `scenario`, `blocks`, `worker_contract`, `cli_backend`, `plan_findings`, `plan_check_desk`, `plan_replay` |
| 5 | `sub0squad_orchestration` | Daemon reactor, IPC, leases, shedding, workflow execution, governance | `daemon`, `daemon_impl`, `daemon_jobs`, `daemon_workflow`, `daemon_governance`, `daemon_mock_controls` |
| 6 | `sub0squad_presentation` | CLI, `doctor`/`up`/`down`, wizard, Sub0Canvas portal extension (`web/squad-{extension.json,boot.js}`) & RPC provider | `portal`, `portal_impl`, `portal_sampler`, `portal_files`, `portal_page`, `portal_provider`, `portal_work`, `client`, `cli`, `cli_impl`, `cli_jobs`, `cli_project`, `cli_record`, `cli_tools`, `cmd_process`, `cmd_part`, `cmd_archive`, `first_use`, `wizard`, `sub0squad` |

`src/sub0squad.cpp` is `main()` (the **composition root**, in no library): it calls `registerBuiltinRunners()` and dispatches commands.

## Downward-Only Enforcement

1. **Include & OS check (`layering` test):** `cmake -DSRC_DIR=<repo> -P cmake/CheckLayers.cmake`. Enforces that every file belongs to a layer, includes only same/lower layers, and `KNOWN_SYSTEM_USERS` is empty (only `Sub0Platform` touches OS headers or `/proc`).
2. **Whole-archive link proofs (`link_<layer>`):** links `tests/link_main.cpp` against each layer's whole static library and only lower layers, catching upward calls declared low and defined high.
3. **Explicit runner registration:** `registerBuiltinRunners()` (L3) registers the runners at startup (never static-init objects, which static-library linkers drop). Kits and fixtures are data embedded in L2 (`cmake/EmbedTree.cmake`).
4. **Scoped test linking:** tests use `sub0squad_add_test(name layer)` to link only their highest needed layer.

## Private Headers & New-Unit Checklist

- Layer-private headers live in `src/*.hpp` (`daemon_impl.hpp` L5; `agent_impl.hpp` L4; `portal_impl.hpp`, `cli_impl.hpp`, `cmd_*.hpp`, `first_use.hpp`, `wizard.hpp` L6; `json_util.hpp` shared with zero project includes).
- New unit: add stem to the lowest layer in `cmake/Layers.cmake`; add unit test at that layer and label it in `cmake/TestTiers.cmake`; use `sub0platform/<module>.hpp` for OS/binary I/O; pass executable paths explicitly (never `/proc/self/exe`); follow style rules in [../core/status.md](../core/status.md#5-standing-rules) and [../core/decisions.md](../core/decisions.md).

## Known Shape Debts

- `fork.cpp` (1,270 lines) and `workflow.cpp` (628 lines) combine multiple concerns.
- L5 (`sub0squad_orchestration`) has no direct unit test (exercised only via binary/e2e tests).

## Footprint monitoring

While jobs run, the daemon samples (`footprint`, over `sub0platform/proc.hpp`) each job's process tree (children and everything left in its sessions), its own process and the host: processes, threads,
resident memory, permitted threads and free memory. Sampling is every 30 s, every 5 s while something is short or warned about, and once before admitting a queued job. Warnings are raised once and stand
until their cause goes, each a share of this host or a change against the subject's own history: `threads-low` (under a tenth of the permitted threads free; no job starts), `memory-low`, `large-share`
(a job holds a quarter of memory or threads), `runaway` (a tree's processes keep doubling), `daemon-growth`, `left-behind` (processes alive after their job ended). They go to the daemon log,
`<state>/footprint.json` (`footprint-1`, with peaks) and `project status`; each job's peak is kept in its run directory. Not covered: processes the daemon did not start (an engine or bridge run by hand).
