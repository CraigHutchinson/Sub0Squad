# Kits and parts: review and increments

Status: design, provisional (2026-12-14, Opus-class review asked for by the owner; revised after the owner's answer: strong foundational
increments, clean-room rework where it is needed, old and new harness side by side while the new one is proven). Nothing here is built.
Vision: [tool-box.md](tool-box.md). Backlog: "Pluggable harnesses" in [../core/backlog.md](../core/backlog.md). **(owner)** marks the
owner's decisions; everything else is a provisional proposal ([standing rules](../core/status.md#5-standing-rules)).

## Goal

A solid harness core that every kind of deliverable plugs into as a **kit**, chosen per plan node, built in a few whole increments. The
first increment is designed here in enough detail to build from. Not in scope: external sources, a second scheduler, new planning
hierarchies.

## 1. Review

### The code today

- A harness is a constant `Harness` struct of function pointers in a kernel-layer registry
  ([harness.hpp](../../include/sub0squad/harness.hpp)), three entries in [harness_registry.cpp](../../src/harness_registry.cpp).
- One harness per plan (`Plan::harness`, [plan.hpp](../../include/sub0squad/plan.hpp)), read in 43 places across 13 source files.
- The gate is a CLI verb per harness (`harness-gate`, `cpp-gate`, `py-gate`) run as a job under the shim; the agent's self-check and the
  canvas precheck call the same code in process. Its body is `runGateFlow` in [harness_common.cpp](../../src/harness_common.cpp).
- Processes are versioned data (`registry/processes/<name>@1.json`) resolved into the workflow spec at submit
  ([process.hpp](../../include/sub0squad/process.hpp)): the model for kits.
- Nesting exists as `Plan::amended` (fragments, depth 2) and coordinator items that run their own tests over their parts. Harness gaps are
  `PlanLimitation`s, always sent to the owner's inbox before any item runs.

### What is wrong in today's code (verified), which the rework must fix

1. **Harness names compared as strings** outside the registry: `plan.harness == "cpp-cmake"` in `plan_checks.cpp` (5) and
   `harness_common.cpp` (2); `triage.cpp` hard-codes `web-static` as "the only one today"; `first_use.cpp` keeps its own tool table.
2. **Time limits disagree.** The web gate runs `node --test` with a fixed 300 s timeout (`webBuildAndRun`), but the processes give a gate
   job 120 s (`leaf.wallSeconds.gate`). The inner limit can never fire; the job is killed instead and the gate writes no `gate.txt`, so the
   worker gets no failure text.
3. **A timeout does not reach the process tree inside the gate.** `harnessutil::run` calls `runCaptured` without `newSession`, so its timeout
   kills `node` only, not Chrome or other grandchildren, and a grandchild holding the pipe keeps the call waiting. The gate job itself runs
   in its own group under the shim, but the agent's in-process self-check does not.
4. **Browser leftovers.** Each `openPage` makes a profile under the system temporary directory and removes it only in `page.close()`; a
   killed test leaves it behind (on this host `/tmp` is a small tmpfs).
5. **The outside network is blocked only inside Chrome** (a dead proxy flag). Test code run by Node can reach the internet; nothing is
   sandboxed by the OS.
6. **Infrastructure faults are charged to the worker.** "No Chrome found" is thrown inside a test, so it fails the attempt like a bug.
7. **The verdict is an exit code** (1, 3, 5, 6, 7, 8) plus `GATE FAIL` text, and settings come from environment variables
   (`SUB0SQUAD_TESTER_GATE`, `SUB0SQUAD_WEB_DRIVE`, `SUB0SQUAD_RUN_DIR`) that no run record captures.
8. **Judgement is tangled with I/O** in one 260-line function, so a rule cannot be replayed on recorded output; the tester rule (70 % must
   fail on the stub) is fixed in code. Counts come from TAP summary lines while passed names come from every `ok` line at any depth, so the
   two can count different things; a file that fails to load counts as one test.
9. Harness content lived as C++ string literals with calculator blueprints (reference answers) beside it; it is now data in
   `registry/kits` and `registry/fixtures` (increment 1, step 2). `printf` remains in the gate, against the style rule.

### Where the note and backlog were wrong or overstated

- "A new harness is one new entry": not true (item 1 above).
- There is no fake-DOM "successor" to compare against: `web-static` ships the fake DOM and the real browser together.
- A source plug-in is a sibling of `engine-adapter-1` (`probe`, `search`, `fetch`), not the same shape.
- Items already carry a contract and worked examples; what is missing is a module name and an origin.
- The kit table has no Python kit; `cpp-cmake` builds an application, not a library.
- A node cannot have its own lighter *process* inside one workflow; a kit can only change what the gate and the worker card do.

### Run 8

Run 8 (14 items: 5 accepted, 6 failed, 3 never started) failed on **tests and their judgement**: testers wrote one `test()` where three
were asked for, one blank-canvas check was inverted, and the three unstarted items waited on failed testers. That points at the gate and
the tester rule, so the tester-gate redesign belongs in the first increment (below), not after it.

### Standing rules

- **No legacy** against coexisting versions: the owner allows the old harness beside the new while the new is proven. Proposal: the old
  path is deleted in the same increment, once the new one passes every scripted run the old one passes.
- **ADR 2 and static layers** rule out loading C++ kits in process (`dlopen`). **ADR 8** rules out kits carrying shell commands: a kit
  names a built-in runner. **Nothing leaves the machine**: external sources wait for M6 owner identity
  ([multi-engine-backbone.md](multi-engine-backbone.md#owner-approved-hosted-launch-owner-2026-12-14)).

## 2. Increment 1: the kit core (clean room)

**Goal:** one gate flow, data-defined kits over a few built-in runners, a kit per plan node, and a pure, replayable judgement, running
the three existing harnesses as kits plus one new data-only kit, robust on Linux and Windows. **Size:** L. **Tester gate: inside**,
as a judgement rule that can be swapped and replayed; the default rule is chosen by replaying recorded attempts (run 8 and the
2026-12-03 run) through the judge (done: [tester rule record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)).

### Layers

| Layer | New | Holds |
|---|---|---|
| L2 domain | `kit` | `KitId`, `KitManifest`, manifest parsing and hashing, the kit catalogue (built-in plus the user's kits directory), plan-time kit checks |
| L2 domain | `judge` | `GateObservation`, `JudgeRules`, `Verdict`; a pure function, no I/O |
| L3 harnesses | `runner`, `runner_node`, `runner_ctest`, `runner_unittest` | `IRunner` and the three runners |
| L3 harnesses | `workspace`, `kit_gate` | The layered workspace; the one gate, precheck and integrate flow |

The kernel registry (`harness.hpp`) goes away: the workflow and the agents need only manifest data (L2); only L3 runs anything. The
composition root registers runners, as it registers harnesses today.

### Types (sketch, provisional)

```cpp
struct KitId { std::string family, kind; int version = 1; };   // "web/app@1"; parsed and printed one way only

struct KitManifest {                    // registry/kits/<family>/<kind>@<n>/kit.json plus its files; schema "kit-1"
    KitId id;
    std::string runner;                 // a registered runner id: "node-test", "ctest", "unittest" (later "pty")
    std::vector<std::string> targets;   // where its output runs: "browser", "node", "native"
    std::vector<KitFile> scaffold;      // harness-owned files (helpers, build files, stub page): read from disk, hashed
    std::string brief, facts, deliverableStyle, testSuffix;
    std::vector<std::string> cannot;    // known limits shown to the planner (no network, no third-party code, ...)
    std::vector<std::string> needs;     // host tools probed before use (node, chrome, cmake, python3)
    std::vector<std::string> children;  // kits a node of this kit may contain
    bool divideBySections = false;
    JudgeRules judge;                   // per role: minimum tests, the tester rule, near-pass bounds
    std::string contentHash;            // of manifest and files: the identity a run records
};

struct Diagnostic { std::string file; int line = 0, column = 0; std::string message, hint; FaultClass cls; };  // I, H, M, C

struct TestResult { std::string name, parent, message, expected, actual, location; Outcome outcome; std::chrono::milliseconds took; };

struct RunRequest { std::filesystem::path ws; std::vector<std::string> tests; std::chrono::seconds wall; bool network = false; };
struct RunReport { std::vector<TestResult> tests; std::vector<Diagnostic> loadErrors; bool timedOut = false;
                   std::optional<Diagnostic> infra; std::string rawId; };   // raw output stored by content id

class IRunner {                         // one per kind of check; built in, never loaded
public:
    virtual ~IRunner() = default;
    [[nodiscard]] virtual std::string_view id() const = 0;
    [[nodiscard]] virtual std::vector<Diagnostic> probe(const KitManifest&) const = 0;           // host tools present: class I if not
    [[nodiscard]] virtual std::vector<Diagnostic> precheck(const Workspace&, std::span<const std::string> files) const = 0;
    [[nodiscard]] virtual RunReport run(const RunRequest&) const = 0;
    [[nodiscard]] virtual Delivery deliver(const Workspace&) const = 0;                          // integrate: assemble and check the deliverable
};

struct GateObservation { Role role; RunReport onAttempt; std::optional<RunReport> onStub; std::vector<Diagnostic> precheck; History history; };
struct Verdict { Outcome outcome; FailureKind kind; std::vector<Diagnostic> findings; std::string forWorker; };   // replaces exit codes
[[nodiscard]] Verdict judge(const GateObservation&, const JudgeRules&);   // pure: replayed on recorded reports in tests
```

`FailureKind` names what today's exit codes mean (failed, near pass, same failures, interface mismatch, stuck near pass, unaccepted
section, infrastructure). The gate job writes `verdict.json` and exits 0 or 1; the workflow reads the verdict, not the code.

### Plan, per node

- Plan schema `plan-3`: `kit` at plan level (the root) and optionally per item; `PlanLimitation` gains `kit` (whose limit) and `wants` (a
  kit that would serve, or empty). `plan-2` with `harness` keeps going down the old path until it is deleted.
- Plan checks: every item's kit is installed and listed in its parent's `children` (or is the root); the kit's `targets` include the root
  target where the item is consumed; one file belongs to one kit. A missing kit is a blocking limitation, which already goes to the inbox.
- The workflow spec pins every kit used by `KitId` and `contentHash` at submit, as processes are pinned.

### The gate flow (`kit_gate`)

1. Read the item, its kit and its runner from the pinned spec (not from the environment).
2. Allowlist and missing-file checks as today, with `Diagnostic`s.
3. Build the workspace inside the attempt directory: kit scaffold, plan scaffold, accepted dependencies, attempt output. All temporary
   files, the browser profile included, live under `attempt-N/ws/.s0q/` and are removed when the gate ends.
4. `probe`: a missing host tool is class I (retry, then pause, GW13), never an attempt spent.
5. `precheck`, then `run` on the attempt; for a tester, also `run` on the stubs.
6. `judge`; write `verdict.json`, `gate.txt` (the worker's text) and the issue rows; publish on acceptance as today.

Mends stay: the C++ runner returns the first error as a `Diagnostic` and the existing mends table is matched against it.

### Robustness

- **Time:** the runner's wall is derived from the gate job's wall minus a margin and passed in; per-test limits go to the test runner
  (`node --test --test-timeout`). A timeout always produces a verdict that names the slow test.
- **Process cleanup:** every runner command runs with `newSession` (a process group on POSIX, a job object on Windows) so a timeout ends
  the whole tree; the gate also sweeps `.s0q/` on exit. The browser helper keeps its pipe link and its `finally` close.
- **Windows as well as Linux:** no shell, generic paths, Chrome found on both; the scripted runs below run in Windows CI too.
- **Outside network:** blocked for Chrome as today, and for Node test code by a harness preload that refuses non-loopback connections.
  That is a guard, not a sandbox: an OS sandbox (a network namespace on Linux, an AppContainer on Windows) is increment 3.
- **Errors a worker can act on:** every failure names file and line, expected and actual, and what to do; infrastructure and harness
  faults (I, H) are reported as such and never sent to the worker as its bug.

### Rewritten, kept, deleted

| Rewritten | Kept as is, and why | Deleted once the new path passes |
|---|---|---|
| `harness_common` gate flow into `kit_gate` and `judge`; `harness_web`, `harness_cpp`, `harness_py` into runners; template sources into files under `registry/kits/` (embedded at build) | `plan` (extended), `workflow` (reads verdicts), `contract`, `mends`, `Plan::amended`, processes, `sandbox`, `fork`, the browser helper's protocol code: all sound, only their harness lookups change | `harness.hpp`, `harness_registry`, the three gate verbs, `Plan::harness` and `plan-2`, the string comparisons, the calculator blueprints (moved to test data) |

### Old and new side by side

New capabilities are off by default: the planner writes `plan-2` unless `--kits` is given. Both paths run the same scripted suite; a test
compares their verdict sequences item by item. When the kit core passes every scripted run the old path passes, the default flips and
the old path is deleted in the same increment.

### Done means

- `test_kit` (manifest parse, hash, catalogue, plan-3 checks), `test_judge` (every rule on recorded TAP from run 8, the 2026-12-03 run and
  fixtures; today's verdicts reproduced where they were right), `test_runner_*` (timeout ends the tree, no leftovers in `.s0q/` or the
  temporary directory, a non-loopback connection refused, a missing tool gives class I).
- The scripted suite passes on the kit core with the same verdicts as the old path: `test_scenarios`, `test_e2e`, `test_readme`,
  `test_platforms`, `test_project`, workflow goldens and ladder fixtures L0 to L5, on Linux and Windows.
- A `web/app@1` plan with a `web/library@1` node (Node only, no page) runs end to end with zero model calls.
- The tester rule decision recorded with its numbers; the old path deleted; full tier passes.

## 3. Increment 2: planning with kits and parts in house

**Goal:** the planner chooses kits per node and reuses its own earlier work. **Size:** L. **Depends on:** increment 1, GW6 salvage.

- The planner's prompt lists kits with their limits; it names a kit per node; an unknown or missing kit becomes a blocking limitation.
- Cross-kit checks: for every dependency edge between kits, a test in the consumer's kit loads the child in the consumer's target.
  A child fragment (`Plan::amended`) is refused unless its stubs define the parent's contract (`contract.hpp`, extended to JavaScript
  exports). A planner per node is GW28 ([unified-workflow.md](../sessions/unified-workflow.md)), not separate work.
- Parts in house: a part record (name, contract, files, tests, kit, hash, origin, licence) cut from an accepted node and reused by hash;
  it passes the consuming project's gates. Plans gain `module` and `origin` per item, as typed facts that U3 can project.
- **Done means:** scripted nested plans two levels deep; refusal fixtures for each check; a part cut in one scripted run passes in a
  second; one paired real-model look (5 seeds) on the browser OS request.

## 4. Increment 3: new kinds of deliverable

**Goal:** kits for programs, not only pages and libraries, inside a real sandbox. **Size:** L. **Depends on:** increment 1.

- A `pty` runner in `Sub0Platform` (a pseudo-terminal on Linux, ConPTY on Windows): start a program, send keys, read the screen, check
  exit; kits `terminal/app@1`, `cpp/library@1`.
- The OS sandbox for every runner: no network, write access to the workspace only.
- **Done means:** runner tests on both platforms; a scripted terminal hello world inside a `terminal/app` with a `cpp/library` child.

## 5. Later (short list)

`desktop/app` (needs a display server decision, may need installs: stop and ask); more web kits (bundled and framework apps, services,
other browser engines); trust and external sources (design below, blocked on M6 owner identity); publishing parts back; a planner that
writes a missing kit.

**Trust, provisional:** two grants, `search` (a source; words may go to it) and `use` (a package version by content hash); not
transitive, a package locks its closure and each member needs trust; kept in an owner file outside every workspace and agent write
scope, journaled by hash and re-checked before every fetch, load, gate and resume; withdrawal holds running items with an inbox request
and marks accepted work as a deficiency, never deletes it; external use needs a per-run flag and trust, never one alone.

## 6. Alignment

- **First, regardless:** the `harness == "cpp-cmake"` comparisons and the stale `triage` text go when increment 1 deletes them.
- **Tester gate and built-page gates** become kit rules and `web/app` kit content; the brief's measurement is done inside increment 1.
- **Unified workflow:** fault classes (U2) are used by `Diagnostic`; GW13 handles class I; U3 must carry `kit`, `module` and `origin` as
  typed facts; U8's "delete the losing arm" matches the coexistence rule.
- **Design first:** `design.md` leaf modules are where node kits and module names come from.
- **Many writers:** "one file, one kit" keeps region claims and kits apart. Serialize increment 1 with any slice that edits
  `harness_common` or `workflow`.
- **Proving ladder:** increment 1 changes no model-facing behaviour by default; hello world and T0 can run beside it, never during a build.

## 7. Recommendation

**Make increment 1 the next major increment** (the browser-OS rerun is parked by the owner, so it is not a condition). It removes the defects run 8 and today's code show (judgement,
time limits, cleanup, network, infrastructure blamed on workers), settles the tester gate by measurement, and gives every later kit,
part and nesting step one core to stand on. Build order inside it: the judge and the runner robustness first (they fix real faults on
their own), then kits and the per-node choice.

## Decisions for the owner

1. Increment 1 next. **(owner)**
2. Delete the old path in the same increment once the scripted suite matches. **(owner)**
3. Kit names for today's harnesses (proposal: `web/app@1`, `cpp/app@1`, `py/library@1`). **(owner)**
4. The tester rule: chosen by the replay in increment 1, or set now. **(owner)**
