# Status

One page for the owner and for whoever works on this next: what is proven, how to build and run, what is open for the owner, and the standing rules.
**What has been done is in `git log`; where the work stands is [RESUME.md](RESUME.md).** Sub0Squad is a working title. There is no release and no production code.

## 1. Proven without a model (and the test that proves it)

| Capability | Proof (ctest name) |
|---|---|
| Durable jobs: journal, job store, shim, supervisor, resume, host guards, shedding under memory pressure | test_journal, test_job_store, test_job_spec, test_shim, test_idle, test_host_guard, test_e2e |
| The workflow engine: a process is a list of stages with entry and exit predicates; the decision ladder; goldens of every scenario | test_workflow, test_workflow_stages, test_workflow_mends, test_process, test_predicate, test_policy |
| Three project harnesses: scaffold, gate, integrator, blueprints, with real builds and test runs | test_platforms, test_project, test_plan |
| The mock path end to end, exactly as the README says | test_readme |
| No test runs on stale programs: after a failed link or an unbuilt edit the suite fails and says so (Ninja builds) | build_current |
| Executors `session`, `canvas`, `fork` driven by recorded replies, and through a real daemon | test_agent, test_canvas_agent, test_fork, test_executors |
| Turn control: early abort, continuation, overlap trimming, bounded reads | test_stream, test_agent |
| Self-healing: the mends table, `add-section`, `silence-unused`, a process's own table | test_mends, test_workflow_mends, test_heal |
| Near pass kept, best state never lost, class members as sections, thrash control, first-cause attribution | test_nearpass, test_thrash, test_mends |
| The planner from a bare request: validation, plan checks, repair as edits, JSON mends | test_planner |
| The planning stage that asks once and remembers (`--process clarified`) | test_clarify |
| Stances and the CONCERN channel: the `closed` wording pinned, push-back stated to every worker, the parser, recording, acknowledgement | test_stance, test_agent |
| A tester's request answered by the planner (off by default, `leaf.allow.requests`): the engine, the answer job, and the loop through a real daemon | test_workflow, test_agent, test_executors |
| `sub0squad wizard` from recorded keystrokes | test_wizard |
| The portal page; the archive; the model-free block proofs; the scenario fixtures | test_portal, test_portal_page (needs node), test_archive, test_blocks, test_scenarios |
| Layering: includes go downward and no layer calls upward (one library per layer); only Sub0Platform uses the operating system (no file of this repository does) | layering, link_kernel ... link_presentation |
| The platform library's process launcher: exit codes, signals, capture, timeouts, group kill, no leaked descriptors | Sub0Platform: test_platform_process |
| The platform library's process identity and host facts: `/proc` parsers on fixed text, this process, a child's tree, memory, processor time, disk | Sub0Platform: test_platform_proc, test_platform_host |
| The platform library's files: binary whole-file reads and writes, atomic replace, owner-only appends with sync and truncate, descriptor I/O | Sub0Platform: test_platform_file |
| The platform library's sockets and instance lock: loopback round trip, read and accept deadlines, end of stream, two listeners, a held port, the local socket and its peer, a lock a second taker cannot get | Sub0Platform: test_platform_net |
| The platform library's waits and the shim's process pieces: a timeout, a wake from another thread, socket readiness and hang-up, a child's exit with its status, a stop request to this process and to a child, piped stdout and stderr, the event pipe, a replaced environment | Sub0Platform: test_platform_wait |

## 2. On the real model

Not yet seen on a model: the mends for undefined contract symbols, undefined members and unused entities; contract and member sections; the near-pass keep;
`think` for a stuck section; the diagnostics table; thrash detection; the first-cause gate rule; the planning stage with an llm agent; the stances. Measurements
and their causes: [EXPERIMENTS.md](EXPERIMENTS.md) section 6.

## 3. Build and test

```sh
. scripts/dev-env.sh                                   # every shell that configures or builds (sets the CPM overrides on the dev host)
cmake -S . -B out/build/dev -G Ninja && nice cmake --build out/build/dev -j2
ulimit -u $(( $(ps -u $USER -L --no-headers | wc -l) + 400 )); ctest --test-dir out/build/dev -j1
```

Tests are in two tiers by ctest label ([DEV_SETUP.md](DEV_SETUP.md) "Test tiers", `cmake/TestTiers.cmake`): `ctest -L smoke` is a few fast
tests from every area (structure, kernel, workflow, harness, agents, portal, e2e) for every change and the smoke CI job; the full
suite runs at milestones, releases, a `ci:full` pull request and the weekly CI run.
clang 21 is the reference compiler; GCC 15 builds too (two flow-based GCC diagnostics are warnings, not errors: `CMakeLists.txt`). The program runs on Linux
and natively on Windows (MinGW-w64). On a Windows host use WSL with the checkout cloned inside WSL, or `.gitattributes` keeping the shell scripts LF.
`cmake -DSRC_DIR=$PWD -P cmake/CheckLayers.cmake` is the layer check by hand.

## 4. Running on the model

The engine is started by the owner as a contained user service; see [EXPERIMENTS.md](EXPERIMENTS.md) section 2 for the profile and section 3 for the tools.
A whole project:

```sh
sub0squad doctor --engine $ENGINE
sub0squad up --frontier off
sub0squad do "write a scientific calculator in C++" --agent llm --engine $ENGINE --executor fork --max-tokens 3500 --repair-turns 2 [--stance specialist]
sub0squad archive --label NAME                         # after the run, daemon stopped
```

## 5. Open questions for the owner

1. **The project name** (still the working title).
2. **The frontier tier** stays `off` or `stub`; it has never sent anything. Prompts have left the machine only through the hosted-model bridge, in runs the
   owner asked for (section 6). Enabling a real frontier tier is the owner's decision.
3. **The wizard and the engine:** may the build fetch and build llama.cpp, and may the wizard start a contained engine service and fetch a model?
4. **Planning questions:** should "the bar for done" and "which engine" become questions? They need the process and the engines to be replaceable after
   submission ([PROCESS_DESIGN.md](PROCESS_DESIGN.md) section 15).
5. **Remembered answers:** is "one record of answers per state directory" the right meaning of "the project"?
6. **Diagnostics table:** grow it only from real runs, or seed it with common compiler diagnostics a 35B trips on?
7. **`leaf.thrashControl`, `leaf.memberSections`, `leaf.allow.thinkFirst` are ON by default** although the rule is "new capability off by default": fixes
   decided by the lead, each with a switch to reproduce the defect. Confirm or reverse.
8. **Plan format:** may a second, smaller local model serve the format step, and may the engine call pass a grammar or JSON schema
   ([CLEAN_SLATE.md](CLEAN_SLATE.md) section 8)?
9. The questions of [METRICS.md](METRICS.md) section 10 (the oracle, whether a healed run counts as success, wall time).
10. The unified workflow's decisions, each with a recommendation ([sessions/unified-workflow.md](sessions/unified-workflow.md) section 17).

## 6. Standing rules

* **Work to [PROJECT.md](PROJECT.md)** (owner, 2026-12-01): it holds the goals, scope, method and workflows. When the owner changes the direction, change
  it there in the same change.
* **No legacy.** There is no production version: remove dead code, compatibility shims and retired documents (git keeps them: [ARCHIVE.md](ARCHIVE.md)).
  A slice that brings a better mechanism removes what it replaces (owner, 2026-12-02: "keep a clean ship"); single-file and many-file canvas views stay very similar.
* **Leave it better than you found it** (owner, 2026-12-03: "boy scout rules shall always apply"). A stale statement, a wrong status or an obsolete file,
  branch or path met in passing is fixed or removed in the same session. Ask the owner a direct question with options only when the resolution is not clear.
  When you spot a concrete opportunity to unify implementations, reuse shared code, clarify module boundaries, deprecate obsolete APIs or remove
  technical debt, fix it within the active scope or record the owning backlog item or brief for follow-up.
* **Automate with best judgement** (owner, 2026-12-02: "It shouod be the squad that owns the orchestration of the work... currently we should automate using best
  judgement as if I am not available"). Take the recommended option and record it as provisional rather than stopping on a question; in the squad's own design a
  clarification is settled the same way with its justification recorded. What this list says to stop and ask about still waits.
* **Plans and reviews get a strong model** (owner, 2026-12-02): a new decision or an aspect outside the plan is planned or reviewed by an Opus agent before it is
  treated as settled. This is standing permission to start that agent.
* **Version tags have standing permission** (2026-11-30) on the Sub0 projects, once the release checks pass; this does not cover moving a pushed tag.
* **Style:** C++23, camelCase, Doxygen on every interface, `#pragma once`, `[[nodiscard]]`, `-Wall -Wextra -Werror` clean; `std::format`/`std::print`, not `printf` ([DECISIONS.md](DECISIONS.md) 25). New capability off by default.
* **Self-mending:** every manual fix is a missing rule: catalogue it in [INTERVENTIONS.md](INTERVENTIONS.md) with a detector, a mend and a regression fixture.
* **Prompt experiments:** review the rendered system messages for each arm and make at least three distinct paired iterations on promising approaches. See [EXPERIMENTS.md](EXPERIMENTS.md) for the method.
* **Report faithfully:** a failing test is reported with its output; what was not verified is said.
* **Stop and ask:** the final name; enabling any frontier tier; changes to Sub0Pipeline or Sub0Pub; downloads; installing software; credentials.
* **Dependencies during development** (2026-12-01): the Sub0 libraries and Version.cmake follow their default branch, so a fresh build verifies against the
  latest; a release pins tags ([DEV_SETUP.md](DEV_SETUP.md) "Pin policy").
* **Sub0Canvas is built from its local checkout** (owner, 2026-12-01, "to avoid retag churn"): configure with `CPM_Sub0Canvas_SOURCE` set to the sibling
  checkout (the dev machine sets it for the user; do not clear it with the other `CPM_*` variables unless a fresh-`main` build is the point). CI has no checkout and fetches `main`, so push Sub0Canvas first and read CI after. A fix
  made there is used by the next build here, with no tag or push in between. Record the revision it was at with any measurement.
  After pushing, read the CI run: a local pass uses the local checkouts and does not show what CI fetches.
* **Nothing leaves the machine:** local models only (frontier off); no uploading of code or data. A run through the hosted-model bridge
  ([DEV_SETUP.md](DEV_SETUP.md)) needs the owner to ask for that run; one such request is not a standing permission. This repository is public, so it
  never names or links a private repository (the pre-push gate checks, [DEV_SETUP.md](DEV_SETUP.md)).
* **Commit as you go** to `main` (fetch, rebase, build, run the tests first), as the owner's GitHub identity already set in the clone, with a
  `Co-Authored-By` trailer for the agent. **Pushing and merging done work is permitted** (owner, 2026-12-01: "Remember standing rule that pushing and
  merging done work is permitted for all Sub0 projects"): once work is done and its checks pass, push and merge it without asking, then say what went
  where. It covers done work only. Never force-push or skip hooks. In a checkout another session shares, commit only your own files and never stash,
  reset or switch branches (use a worktree). When the owner says "all work", include other agents' uncommitted files.
* **Clean up as you go** (standing permission, 2026-11-17): once work is merged, superseded or obsolete, delete its branches (local and remote),
  worktrees and stale folders (old run data under `out/`) without asking, after checking that it really is merged or superseded. Retire one-off
  handoff notes and legacy documents once integrated. "Never throw work away" protects unique, unmerged work only.
* **CI:** never dispatch the full tier after a routine push. Verify locally (the pre-push gate runs the quick tier; `ctest` for full), then check
  only the smoke run. Full runs are for releases, version bumps and milestones; the one exception is a change only another platform can prove
  (a Windows Server runner's behaviour): batch such changes and dispatch once ([DEV_SETUP.md](DEV_SETUP.md)).
* **Follow-up work** that belongs in its own session is written as a brief in [sessions/](sessions/README.md) (write, pick up, close with an
  `## Outcome`, then delete the brief once its open points are in the backlog), listed there and pointed at from [BACKLOG.md](BACKLOG.md). Not left in a chat or a session card, which other
  devices cannot open.
* **The shared engine:** the server on port 8092 is shared by every session. The owner permits the main session to start the local engine when a test needs
  it (2026-12-02), after checking none is running; never stop, restart or retune one in use, and never start a second server on its port. Use it for small
  sandbox tests; long validation runs wait until the backlog is nearly done. Coordinate tier 0 runs with the session running them.
* **Git is the record of work done** (owner, 2026-12-02): status pages and briefs hold what is current and open. When work lands, remove its entry; do not add a
  log of what was built.
* **The canvas library** is [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) (that spelling in prose and URLs; its code identifiers,
  `sub0canvas::`, the `sub0canvas/` headers, stay lower-case; its CPM package is `Sub0Canvas`). Changes to it are made there first and reach a fresh build here
  from its `main`; push the library first, then the change here that needs it (its `docs/INTEGRATION.md`).
* **This list is complete.** Everything needed to work here is in this repository; nothing depends on notes kept outside it (an assistant's local
  memory, a chat, a session card). When the owner gives a new standing instruction, add it here in the same change.

## 7. Host safety (the dev host ran out of memory twice)

* Builds at `-j2`, one at a time; never while a real run needs the machine unless told it is idle. The 35B needs about 23 GB of the host's 30.
* Every test or command that starts processes runs under a process cap and a timeout (the `ulimit` line above). Nothing re-executes `/proc/self/exe`
  (catalogue row 32: a fork bomb); a program path is passed in and verified.
* A delegated agent never starts, stops or restarts an engine, a daemon, a portal or a service that is not its own test's, and makes no real-model run.
  The main session's one exception is the local engine (section 6).
* Do not edit a source file while the compiler is reading it (the compile dies with SIGBUS).
* In an agent's shell tool a dollar-brace reference in a heredoc may be expanded to nothing: write such files with the file tool.
