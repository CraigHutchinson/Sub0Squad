# Working in Sub0Squad

Everything needed to work here is in this repository. Keep context lean: read only the doc your task needs ([docs/README.md](docs/README.md)).

0. **Direction & method:** [docs/PROJECT.md](docs/PROJECT.md) — read first; changes working against it need the owner's say.
1. **Standing rules & host safety:** [docs/STATUS.md](docs/STATUS.md#5-standing-rules) (complete, binding: style, commits/pushes, clean-up, CI, shared engine, stop-and-ask).
2. **Current state & open work:** [docs/RESUME.md](docs/RESUME.md), [docs/BACKLOG.md](docs/BACKLOG.md), and [docs/sessions/unified-workflow.md](docs/sessions/unified-workflow.md) (phase order).
3. **Session briefs:** [docs/sessions/README.md](docs/sessions/README.md) — start a session with *"Read `docs/sessions/<file>.md` and do it."*
4. **Build, test & architecture:** [docs/DEV_SETUP.md](docs/DEV_SETUP.md) (toolchains, presets, test tiers, CI, pre-push gate) and [docs/COMPONENTS.md](docs/COMPONENTS.md) (layers).
5. **Canvas library:** [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) (`cmake/dependencies.cmake` follows `main`). Keep `CPM_Sub0Canvas_SOURCE` set to the sibling checkout; make canvas fixes there first under its own `AGENTS.md`.
6. **Before you build, test, or run** ([docs/STATUS.md](docs/STATUS.md#6-host-safety)):
   - Check for running builds/daemons. One build at a time at `-j2`, never while a real model run needs the host.
   - Build all targets, read the result, then test (`STALE BUILD` / `LINK WILL FAIL` means binaries on disk are stale).
   - Port 8092's model server is shared: query it, never stop/restart/retune it. Stop only processes you started and verify no orphaned jobs remain after `down`.
   - Never commit while a push is running.
