# Follow-up Session: verify and set up the kit core on Windows

Status: open (2026-12-14). Backlog: [../core/backlog.md](../core/backlog.md).

## Goal

Make the kit core work on a native Windows machine. The owner keeps development hosts to their own platform: the
[kit core](../architecture/kit-core.md) is built and proven on Linux, and Windows is set up and tested here. Fix what
fails; do not add features.

## Steps

1. Set up per [AGENTS.md](../../AGENTS.md) and the Windows job of the full CI workflow (MinGW-w64 UCRT). Installing anything
   needs the owner's yes. Build all targets and run the full test tier.
2. Process teardown: a timed-out run ends its whole tree, a grandchild that holds the output pipe included.
3. Browser: the helper finds Chrome or Edge, talks over its pipe, renders WebGL, and leaves no process or profile behind.
4. Network guard and scratch directory behave as on Linux. Job-object teardown also works nested under the job shim, and a
   killed caller does not leave its tree behind.
5. Runners (`test_runner_node`, `test_runner_ctest`, `test_runner_unittest`): `--import` of the guard's `file:///C:/...` URL through
   `NODE_OPTIONS` (spaces in the path); `tap.py`'s watchdog limit where there is no `SIGALRM` (it ends the file's run, so the unit test's
   "the tests after it still run" needs a Windows form); compiler diagnostics with drive letters located; the built program found as
   `*.exe`; MinGW without sanitizers reported as such; the delivery start check knows a signal, a negative code
   and 128 or more, not `abort()`'s exit 3 (`test_runner_ctest`'s crashing-app case).
6. Paths and files: embedded kit bytes match the repository (no CRLF), long paths, spaces in paths.
7. The one gate (`test_kit_gate`, `test_kit_cases`): the snapshot of the kits renames a directory into place under
   `<workflow>/kits/`; the workspace and its `.s0q` scratch are removed although a killed program may still hold a file;
   the missing-tool case empties `PATH`, which on Windows also decides how toolchain DLLs are found.
8. The agents (`test_fork`, `test_canvas_agent`: compiler findings with drive letters) and the fixtures' `acceptance` runs
   (arguments with `^` reach the program unchanged; the program found as `app.exe`; the Python frame's line endings).
9. Planner, triage, doctor: the check of a plan's own scaffold (`plan_scaffold`, `test_planner`), `doctor` naming each kit's
   missing tools (`python` against `python3`, Chrome's path), and the data-only kits (`test_executors`: a user kits directory,
   paths with `@`; `test_kit_cases`: `web/library@1` in a `web/app@1` plan).
10. The browser helper's one browser per test process (`test_runner_node`: its profile is removed and no Chrome is left); the C++
    build kept per item (the lock, the mirror, compiler paths rewritten to the attempt's); `kit replay`, both modes.
11. `validation/tiers/product_tiers.py` finds the built program as `app.exe`.
12. Run the Windows job of the full CI workflow and record the result.
13. Known from hosted CI: the MinGW build fails at `src/run_store.cpp` (`kv` with a `long` is ambiguous).
14. Once built, the [loop core](../architecture/loop-core.md#17-windows): embedded `process-2` files and loop scripts without CRLF;
    the baseline workspace under a held file; `crash-resume` (daemon stop and restart, `lost` jobs); the scripted reviewer and
    arbitrator with spaces in paths; the `_loop` end-to-end variants on MinGW; `os-mini-web` single-file delivery. Step 1 of that build
    (`process-2`, built, Linux only): `test_loop_process`, `test_kit`'s embedded-bytes check (now including `registry/processes/*@2.json`)
    and `test_policy`'s ladder grid pass; `loop_process.cpp` writes `budget.tokens` through `std::int64_t` so MinGW's `long long` is not
    ambiguous in `json::Writer::kv` (the item 13 trap), which only a MinGW build shows.
    Step 2 (nodes, budgets, termination, role records, plan-4; Linux only): `test_nodes` and `test_plan` pass; `plan.cpp`, `review.cpp` write
    every number through `int` or `std::int64_t` (no `long long` in `kv`), and `review.cpp` reads with simdjson `get_int64`, so only a MinGW
    build can still show a trap; `fingerprintOf` is FNV-1a over bytes (no `std::hash`), so fingerprints are equal on every platform.
    Step 3 (the test-intent rule; Linux only): `test_kit_gate`'s `intentGate` (a plan-4 node that writes tests and code, Python kit) builds `attempt-N/ws-base/`
    beside `ws/` and removes it at the end, also under a file a killed program still holds; `ws/baseline/` is a second `keep` directory of a C++ build (`.lock`
    file next to it); `kit-gate --test-rule intent` reaches the job through `runTree`'s argv; `endedInCrash` reads the message texts `tap.py`'s watchdog
    ("test timed out after N ms"), node's and the C++ harness's give, so Windows crash texts (an access violation, exit code 0xC0000005) may need adding.
    Step 4 (work kinds; Linux only): the embedded `registry/fixtures/*/plan.json` are plan-4 (no CRLF, `test_kit`'s embedded-bytes check covers them); `stanceText`,
    `systemBlock`, `canvasSystemBlock` and `forkSystemBlock` take a `Work` and print the same words; `test_topic`'s persona guard walks `src/` with
    `recursive_directory_iterator` as the topic guard does; `--engine-for ROLE=NAME` refuses `developer`, `tester` and `integrator` on every platform alike.
    Step 5 (roles as jobs; Linux only): `test_reviewer` runs the scripted author, reviewer, arbitrator and revision and the model-driven reviewer and architect modes
    against the fake engine. On Windows check: `mock-reviewer`, `mock-arbitrator` and `llm-reviewer` with a workflow directory holding spaces; `outputTreeId` (a
    path-order walk with generic separators, so equal on every system); `loop-script.json`, `review.json` and `contract.json` written with LF only; `SUB0SQUAD_RUN_DIR`
    `result.json` written by `publishResult` (atomic rename over an existing file); the `scope.json` of a `=== SCOPE ===` block with CRLF replies (`takeScope` trims `\r`).
    Step 6 (loop engine; Linux only): check `loop-script.json`, `review.json`, `review-2.json` and `contract.json` read back with LF only, `--loop-script` accepts a CRLF file, `test_loop_engine` sandbox paths.

## Done Means

The full tier is green on a Windows machine and in the Windows CI job, or each remaining failure is a backlog item with
its cause.
