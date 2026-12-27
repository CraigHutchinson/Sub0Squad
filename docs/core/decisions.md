# Architectural Decisions

Active technical decisions that constrain the codebase. Historical prototypes and superseded specs live in [../archive.md](../archive.md); open owner decisions live in [status.md](status.md#4-open-owner-decisions).

## Active ADRs

1. **Native C++23, no second scheduler or bus:** scheduling uses `Sub0Pipeline`, in-process messaging uses `Sub0Pub`. Only the resource arbiter and durable journal are new. Running `Sub0Pipeline` graphs cannot be extended (SIGSEGV), so planners use staged pipelines.
2. **Single multi-call binary (`sub0squad`):** one executable handles daemon (`serve`), CLI (`do`, `up`, `down`, `status`, `logs`, `cancel`, `wait`, `resume`, `project`, `process`, `archive`, `doctor`, `preflight`, `wizard`), and portal.
3. **Background durable jobs & shared resources:** jobs are delegable, checkable, cancellable, and resumable; scheduling respects cores, memory, per-engine concurrency caps, and exclusive measurement windows.
4. **Multiple engines side by side:** OpenAI-compatible servers (`Basalt`, `llama-server`) and native `Sub0Llm` plug in with declared concurrency caps; future engines (e.g., Strata) plug in via manifest.
5. **Mock-first control loop:** every orchestration/workflow path is proven with scripted stand-ins before real engines attach.
6. **Frontier safety invariant:** frontier tiers are `off`/`stub` for all development. Only the owner may enable live frontier via the portal Status/Settings UI—CLI, agents, and MCP cannot flip it.
7. **Observable & offline-readable:** loopback portal by default (opt-in LAN bind via `--lan` / `--host`), append-only usage ledger, versioned KPI/metrics APIs (`asOf`/`source`); `doctor`, `status`, `project status`, `logs`, and `portal --offline` work without a running daemon.
8. **Registered tool manifests & `Sub0Log`:** agents submit only registered tool manifests, never raw shell commands. Daemon diagnostics use `Sub0Log`.
9. **Dependencies via CPM:** pinned for releases, default branch (`main`) during dev, locally overridable via `CPM_<NAME>_SOURCE` ([../dev/dev-setup.md](../dev/dev-setup.md)).
10. **JSON is `simdjson` 5.x:** on-demand forward reads and `builder::string_builder` writes (no `nlohmann/json`). Keep `simdjson` types out of public headers.
11. **HTTP is Boost.Beast + Asio:** behind `IHttpFront` and `IHttpClient` seams. Asio is not the daemon's event loop.
12. **Performance via `Sub0Perf`:** benchmarks and regression gates use `Sub0Perf` (moved out of `Sub0Math`, ADR 0004).
13. **Linux and Windows first-class:** OS specifics live solely in `Sub0Platform` ([../architecture/components.md](../architecture/components.md)); done-ness is claimed per platform.
14. **Public repo & licence:** `CraigHutchinson/Sub0Squad`, MIT licence. Engine learnings feed back to `Sub0Llm` (#100 model provider plug-ins, #101 chat template/thinking/accounting).
15. **Formatting rule (#25):** use `std::format` / `std::print` / `std::println` (no `printf` or `libfmt`) and `contains` / `starts_with` / `ends_with`. Keep `<format>` out of public headers (compile time). When migrating legacy `printf` code, preserve output byte-for-byte (`%g`→`{:g}`, `%.2f`→`{:.2f}`, `%-12s`→`{:<12}`, `%5d`→`{:5}`; beware bare `{}` on `double`, which prints shortest round-trip).
16. **Tester rule `share-70`, superseded (2026-12-15):** the rule was chosen by replay (all three rules tied:
    [record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)) and was provisional. At
    [loop core](../architecture/loop-core.md) step 9 the test-intent rule of decision 17 became the only rule: each kit says
    `judge.testRule: "intent"`, `share-70`, `justified` and `one-fails` are deleted, and a kit that names `testerRule` is refused.
    Tests-first itself is in question ([iterative workflow](../sessions/iterative-workflow.md)).
17. **One iterative loop, provisional (2026-12-15):** the eight decisions of the
    [workflow design](../architecture/iterative-workflow.md#15-decisions-for-the-owner), taken with their recommended answers and
    built as increment A ([build design](../architecture/loop-core.md)): (1) an acceptance floor of contract statements, harness evidence
    and a non-author reviewer, as process settings (`iterative` asks for it; trivial leaves are reviewed mechanically); (2) the agent
    proposes stop, the harness enforces budget, convergence, oscillation and diminishing returns, defaults set by measurement;
    (3) an integrate-and-hand-up stage, so a child's contract can be revised from below; (4) `process-2`, a bounded node loop, replaces
    `process-1`, the `items` stage, personas, the fixed ladder order and `AscentParams`; (5) a test-intent rule (new, preserve, fix,
    guard against a baseline) replaces fail-on-stub; (6) a fresh context of the same engine counts as review but is marked, and
    `unreviewed` is a deficiency; (7) one `ideas` register per project, built in increment B (increment A records ideas in decisions);
    (8) built after the kit core and before U4 to U7, replacing the backlog items its section 12 lists.
18. **Concept model, owner decisions (2026-12-16):** the [concept review](../architecture/concept-review.md) adopted; the model, terms and
    backlog live in [concepts.md](../architecture/concepts.md). (1) The five corrections: the tree shows scopes, not stores (ledger, journal,
    engine health and inbox are installation files with per-workflow views); a run is under a job, a campaign beside the project, a session
    outside the tree; node types sit over the derived work kind and never restate it; `stance` is split (the experiment setting
    `baseline|specialist|closed` is the `standing`; the who-word and role sentence are the `discipline`); an executor is role, discipline and
    engine; the project becomes a real entity with an id. (2) Names: node replaces item (paths `nodes/`, engine facts; the plan-file field
    stays until plan-5), pass replaces attempt (paths `pass-N`; reverses [loop-core](../architecture/loop-core.md) B2), the built output is
    `product/` and "project" means only the long-lived owner-level thing (CLI `project submit|status|wait|watch` becomes `workflow ...` when
    the project entity lands), ladder is for engines only, the slot model's slot becomes hole in documents. Renames are done in the files a
    commit touches; the rest is a backlog list. (3) **No legacy:** old on-disk state is refused with a message naming the replacement, by a
    format marker file in the state and workflow directories; no conversion script; incompatible old runs are removed. (4) Kits do not own
    processes: a kit nominates a default and the processes it offers, may introduce a namespaced `process-2` file by extension using only the
    closed tool list, and a process never names a node type; the owner's `--process` wins. (5) Review nodes nest one deep, built in increment B.
19. **The canvas viewer is the front door (owner, 2026-12-01 and 2026-12-02):** Squad's extension script runs inside Sub0Canvas's viewer shell, and it is the
    one UI: the native portal was deleted, not kept beside it. Presence on this machine is on by default. A panel to scope a new project is part of it.
    Security: loopback only by default; a remote summary view gets a read provider without commands ([portal access](../sessions/portal-access.md)); no viewer
    control runs a shell command. Provisional: the provider's contract lives in Sub0Canvas, the provider is Squad's own HTTP, `presence@1` lies over claims.
20. **Not planned, provisional (2026-12-27; recommended, the owner may reopen either):** (1) the job journal does not move onto Sub0Fabric's log: it stays Squad's own file and the
    truth of job state, linked from the `orchestration` nodes. (2) The hosted worker's canvas server gets no store mode for `@gate/` and `@findings/`: its
    pasted card carries the same texts.

## Working-Title Rename Checklist

`Sub0Squad` is a working title (recommended candidate; others considered: `Sub0Crew`, `Sub0Dispatch`, `Sub0Foreman`). When finalized, rename in: `CMakeLists.txt` (`project()`), `cmake/`, `src/` (binaries/namespaces), `README.md`, `docs/`, then the repo folder.
