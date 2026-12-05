# Working in Sub0Squad

Instructions for agents and people continuing this project. Everything needed is in this repository; nothing depends on notes kept outside it.

0. **What the project is for and how work is done: [docs/PROJECT.md](docs/PROJECT.md).** Read it first; a change that works against it needs the
   owner's say.
1. **The owner's standing rules: [docs/STATUS.md](docs/STATUS.md) section 6.** Read them first; they are the complete list (style, commits and
   pushes, clean-up, CI, briefs, the shared engine, what to stop and ask about).
2. **Where the work stands:** [docs/RESUME.md](docs/RESUME.md), then [docs/BACKLOG.md](docs/BACKLOG.md). The design and order of the work not yet built is
   [docs/sessions/unified-workflow.md](docs/sessions/unified-workflow.md) (section 15 is the groundwork, section 17 the owner's open decisions).
3. **A task with its own brief:** [docs/sessions/](docs/sessions/README.md). Start a session with "Read `docs/sessions/<file>.md` and do it."
4. **Building and testing:** [docs/DEV_SETUP.md](docs/DEV_SETUP.md) (toolchains, presets, test tiers and labels, the pre-push gate, CI).
   **The code's layers:** [docs/COMPONENTS.md](docs/COMPONENTS.md).
5. **The canvas library** (outline, edits, canvas, stable block ids and layers) lives in
   [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas). `cmake/dependencies.cmake` follows its `main`; day to day it is built from the sibling checkout
   named by `CPM_Sub0Canvas_SOURCE`, so keep that variable set. A change to it is made there first, under its own `AGENTS.md`.
6. **Before you build, test or run** (the rules are in STATUS.md sections 6 and 7; these are the ones that are easy to break):
   * Look for builds, runs and daemons already going. One build at a time, at `-j2`, and none while a real run needs the machine.
   * Build everything, read the build's result, then test. A `STALE BUILD` banner or `LINK WILL FAIL` means the programs on disk are old
     ([docs/DEV_SETUP.md](docs/DEV_SETUP.md) "Test tiers").
   * The model server on port 8092 is shared: query it, never stop, restart or retune it. Stop only processes you started, and after a run check that
     none of its jobs or waiters are left (`down` has left a job alive: [docs/sessions/generic-harness.md](docs/sessions/generic-harness.md)).
   * Commit nothing while a push is running: over HTTPS the push can take the new commit with it, unchecked.
