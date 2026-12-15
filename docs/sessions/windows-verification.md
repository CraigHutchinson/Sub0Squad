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
7. The one gate (`test_kit_gate`, `test_kit_parity`): the snapshot of the kits renames a directory into place under
   `<workflow>/kits/`; the workspace and its `.s0q` scratch are removed although a killed program may still hold a file;
   the missing-tool case empties `PATH`, which on Windows also decides how DLLs of the toolchain are found; the
   `cli-ladder` comparison is POSIX only (its adapter is a script).
8. The agents on the kit core (the `<name>_kit` tests): `test_fork_kit` and `test_canvas_agent_kit` (compiler findings with
   drive letters parsed by the fork), and the fixtures' `acceptance` runs (arguments with `^` reach the program unchanged; the
   program found as `calc_cli.exe`; the Python frame's line endings).
9. Planner, triage, doctor on the kit core (step 7): the check of a plan's own scaffold (`plan_scaffold`: compile and link of
   the stubs, `test_planner`), `doctor` naming each kit's missing tools (`python` against `python3`, Chrome's path), and the
   data-only kit end to end (`test_executors`, `test_kit_gate`: a user kits directory, paths with `@`).
10. Step 8: the browser helper's one browser per test process (`test_runner_node`: its profile is removed and no Chrome is left
    when the tests end or are ended); the C++ build kept per item (`items/<id>/ws/tree` and `build`: the lock, the mirror and
    compiler paths rewritten to the attempt's); `kit replay`, both modes, on a run made there.
11. Run the Windows job of the full CI workflow and record the result.

## Done Means

The full tier is green on a Windows machine and in the Windows CI job, or each remaining failure is a backlog item with
its cause.
