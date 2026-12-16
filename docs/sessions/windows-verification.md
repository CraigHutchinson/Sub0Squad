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
13. Known from hosted CI, not fixed: the MinGW build fails at `src/run_store.cpp:196` (`kv("used", entry.used)`: `kv(const char[5], const long&)` is
    ambiguous among the `int`, `std::int64_t` and `double` overloads, `long` being none of them on Windows).
14. The [loop core](../architecture/loop-core.md#17-windows), built on Linux only so far (its tests pass here): embedded `process-2` files and loop scripts
    without CRLF, `--loop-script` accepting a CRLF file; `json::Writer::kv` fed `int` or `std::int64_t` only (the item 13 trap: `loop_process`, `plan`,
    `review`, `budget`, status code; only a MinGW build shows one); `fingerprintOf` is FNV-1a, equal everywhere. The baseline workspace `ws-base/` and
    `ws/baseline/` built and removed under a held file; `endedInCrash`'s texts may need Windows ones (an access violation, 0xC0000005). `mock-reviewer`,
    `mock-arbitrator` and `llm-reviewer` with spaces in the workflow path; `outputTreeId` (generic separators); `review.json`, `contract.json` and
    `result.json` with LF only (`publishResult` renames over a file); CRLF replies in `takeScope`; `--engine-for` refusing the retired role words;
    `test_loop_engine` sandbox paths. Step 7 (daemon, status, ledger; Linux only): the nine `_loop` end-to-end variants on MinGW; `test_loop_cases`
    (daemon killed and started again mid-pass, a shim and its tool killed to make a `lost` job, `store/segments/ledger.ndjson` deleted under a dead daemon
    and rebuilt from the jobs); `project status` node lines. Step 8 (Linux only): the real C++ builds of `hello-cpp` and `hello-cpp-fn` through `test_ladder` and `test_loop_cases` on MinGW (cmake, ctest, the header scaffold); `os-mini-web`'s `standalone.html` and `node --test` runs with Windows paths; `test_ladder` and `test_loop_cases` reading `tests/data/loop/*/script.json` (LF only).
15. The prompts as files ([prompt-sources.md](../architecture/prompt-sources.md)): `test_prompts`, `test_prompts_census` and `prompts_census_*` (the census files compared
    byte for byte: LF only on a Windows checkout); `registry/prompts` embedded without CRLF; `sub0squad prompts list|show`
    with `std::print` and `<format>` (MinGW 13 lacks `<print>`: check every `std::print` file builds); `json::Writer::kv` fed `std::int64_t` only.

16. The loop core flip ([loop-core.md](../architecture/loop-core.md) step 9; Linux only so far): `process-1` and the `_loop` variants are gone, so the daemon
    end-to-end tests run every workflow under `process-2`; `test_topic`'s grep guards read `src/` and `include/` (LF and CRLF); `reviseContract` after a
    `rearchitect` or `answer` job reads `pass-N/contract.json` (LF only, a path with spaces); `kit.json` files say `testRule` (a CRLF checkout must
    not change a kit's content hash); a user `process-1` file under `state/processes` is refused with its message; `process add --set` paths, `--without STEP`.

17. On-disk renames ([concepts.md](../architecture/concepts.md), C2): `nodes/<id>/pass-N/`, `root/pass-N/` and `product/` with native separators, and the `/` relative
    forms (`recall`, the deliverables list) as text; the `format` marker (`layout-2`) written with LF, read with CRLF; an old state, `kit replay` or `run coverage`
    directory refused, under a path with spaces too.

## Done Means

The full tier is green on a Windows machine and in the Windows CI job, or each remaining failure is a backlog item with
its cause.
