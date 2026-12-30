# Kit core: build design

Status: approved increment 1 of [kits-and-parts.md](kits-and-parts.md) *(owner, 2026-12-14: "thorough, resilient, extensible, dry, fast,
effective")*. Design by an Opus-class agent; to be built step by step from this document. Proposals marked **(provisional)** are taken
under "Automate with best judgement" ([status.md](../core/status.md#5-standing-rules)); everything else is settled for the implementer.
Backlog: [../core/backlog.md](../core/backlog.md).

## 0. What is built

One harness core: **kits** (data) chosen per plan node, run by a few built-in **runners** (code), through **one gate flow** whose
judgement is a **pure function** of a recorded observation. The three harnesses of today (`web-static`, `cpp-cmake`, `py-unittest`)
became three kits; a fourth, data-only kit (`web/library@1`) proves that a kit needs no C++. The old path ran beside the new one until the
new one passed the same scripted suite, then it was deleted (step 9). All nine steps are built.

Not built here: the planner choosing kits per node, cross-kit test checks, parts, terminal and window runners, trust, external sources
(increments 2 and 3 of [kits-and-parts.md](kits-and-parts.md)). The types below leave room for each.

## 1. Requirements (the owner's six words, made checkable)

| Id | Requirement | Checked by |
|---|---|---|
| **T1** thorough | Every gate, precheck, self-check and integration of every kit goes through `kit_gate`; nothing else runs tests. | Step 9: no caller of the deleted functions remains; `layering` test |
| T2 | Every harness decision the code makes today is either kept as a judge rule (with a golden) or deleted with a reason in this document. | `test_judge` goldens, section 7 |
| **R1** resilient | A timeout ends the whole process tree, Chrome included, on Linux and Windows; no process survives a gate. | `test_kit_process` (grandchild and Chrome-like sleeper); shim `survivors` stays empty |
| R2 | Time limits nest: job wall > gate budget > phase budget > per-test limit, every one derived from the one above; a timeout always yields a verdict naming what was slow. | `test_kit_gate` deadline cases |
| R3 | No temporary file outside the attempt directory; a killed gate's leftovers are removed by the next gate of that item. | `test_kit_gate` leftovers; `test_kit_process` |
| R4 | A missing tool (node, Chrome, cmake, ninja, compiler, python3) is an infrastructure fault: no attempt spent, a clear message, the workflow pauses per GW13. | `test_kit_gate` with an empty `PATH` |
| R5 | A gate job killed from outside (no verdict written) is classed `harnessDefect`, never charged to the worker. | `test_workflow` case |
| R6 | Test code cannot reach a non-loopback address by accident (Chrome and Node). Stated as a guard, not a sandbox. | `test_runner_node` network case |
| **E1** extensible | A new data-only kit is a directory under `registry/kits/` (or the user's kits directory): no C++, no CMake edit. | Step 9 adds `web/library@1` with no source change |
| E2 | A new runner is one source unit implementing `IRunner` plus one registration line. | Code review rule; `runner_*.cpp` |
| E3 | Terminal and window kits fit without changing `kit_gate`, `judge` or the plan schema (a `pty` runner, `targets` values). | Section 3 types reviewed against them |
| **D1** DRY | One TAP parser, one workspace builder, one process runner, one gate flow, one integration report writer, one host-tool table, one failure taxonomy (`FailureClass`). | Section 11 list; grep checks in step 9 |
| **F1** fast | Web gate median ≤ 4 s for a developer and ≤ 3 s for a tester, worst case ≤ 15 s on run 8's suites (today 5.8 s, 3.3 s, 31.2 s). | `sub0squad kit replay --observe` timing table (step 8) |
| F2 | No repeated work: a gate after a passing self-check on identical inputs reuses that observation; a C++ item configures CMake once. | `test_kit_gate` reuse case; step 8 timings |
| **X1** effective | Every failing verdict carries at least one finding with file and line (or test name), expected and actual where the runner gives them, and one next step in plain words. | `test_judge`: no failing verdict without a finding |
| X2 | Run 8's failure shapes produce exact, actionable text: "you wrote 1 test, write 3 separate `test()` calls"; a file that fails to load is a load error, not "1 test"; an infrastructure fault is never a test failure. | `test_judge` goldens from run 8 |

Within the standing rules: one binary (ADR 2: runners are compiled in, never loaded); ADR 8 (a kit names a runner, never a command); no
legacy (step 9 deletes the old path); `std::format`/`std::print`, Doxygen, `[[nodiscard]]`, `#pragma once`, `simdjson` out of headers.

## 2. Decisions taken (provisional)

1. **Kit names:** `web/app@1` (was `web-static`), `cpp/app@1` (was `cpp-cmake`), `py/app@1` (was `py-unittest`: it builds a package
   with a `-m` entry point, so `app`, not `library`), and the new `web/library@1`.
2. **Old path deleted** in step 9, once the parity test is green on Linux (owner, 2026-12-14: this host is Linux only; Windows
   is verified in [its own session](../sessions/windows-verification.md)).
3. **Tester rule:** the default is chosen by replay (section 7.4); since loop core step 9 every kit says `testRule: "intent"` (section 7.3). The
   recommendation going in is `justified` (already built behind `SUB0SQUAD_TESTER_GATE=justified`).
4. **Calculator content leaves the kits:** blueprints, mock references and the `2^3^2` smoke check move to fixtures (section 4.5).
5. **Kits are snapshotted into the workflow directory at submit**; gates read the snapshot, never the live catalogue.

## 3. Types and signatures

All new headers are in `include/sub0squad/`, sources in `src/`. Sketches show members and signatures; Doxygen on each in the code.

### 3.1 `kit.hpp` (L2 domain)

```cpp
#pragma once
/// @file kit.hpp
/// A kit: how one kind of deliverable is scaffolded, checked and delivered, as DATA (`kit-1`). Code lives in runners (runner.hpp, L3).

namespace sub0squad {

/// `family/kind@version`, for example `web/app@1`. Parsed and printed in one place only.
struct KitId
{
    std::string family, kind;
    int version = 0;
    [[nodiscard]] std::string str() const;                                   ///< "web/app@1"
    [[nodiscard]] static std::expected<KitId, std::string> parse(std::string_view text);
    auto operator<=>(const KitId&) const = default;
};

/// One file a kit supplies to every workspace (helpers, build files, the stub page). `role` says who may touch it.
struct KitFile
{
    std::string path;            ///< workspace-relative, generic separators
    std::string content;
    enum class Role { instrument, stub } role = Role::instrument;   ///< instrument: never editable by an item; stub: the plan may replace it
};

/// What the judge needs per role; a rule set is named so a run records which one judged it.
struct JudgeRules
{
    std::string testRule = "intent";         ///< the one test rule (section 7.3)
    int defaultMinTests = 1;                 ///< used when an item gives none
    int nearPassMinTests = 10;               ///< a near pass needs at least this many tests ...
    int nearPassMaxFailPercent = 15;         ///< ... and at most this share failing
    int sameFailuresMinTests = 5;            ///< "the same tests fail again": the tests are suspect ...
    int sameFailuresMaxFailPercent = 40;
    bool countSubtests = true;               ///< leaf tests count toward the minimum (a parent with 3 subtests is 3)
    [[nodiscard]] std::string id() const;    ///< stable text of every field, recorded in the verdict
};

/// The manifest (`kit.json`) and its files.
struct KitManifest
{
    KitId id;
    std::string description;
    std::string runner;                       ///< a registered runner id ("node-test", "ctest", "unittest")
    std::vector<std::string> targets;         ///< where its output runs: "browser", "node", "native", "python", "desktop"; later "terminal"
    std::vector<std::string> children;        ///< kit ids (any version: "web/library") a node of this kit may contain
    std::vector<std::string> needs;           ///< host tools: "node", "chrome", "cmake", "ninja", "cxx", "python3", "qt6"
    std::vector<std::string> cannot;          ///< known limits, shown to the planner (no network, no third-party packages, ...)
    std::string testSuffix;                   ///< "tests/x<testSuffix>" tests "src/x.<ext>"
    std::string sourceGlob;                   ///< files a developer item may own: "src/**.js" ...
    std::string deliverableStyle, brief, facts, ownScaffoldBrief;
    bool divideBySections = false;
    std::string planRules;                    ///< the check of a plan's own scaffold: "", "cpp-interface", "web-modules"
    std::string planBrief;                    ///< what a plan of this kit must supply, shown to the planner
    std::vector<std::string> requestWords;    ///< detection hints for triage (replaces claimsTask)
    JudgeRules judge;
    std::vector<KitFile> files;               ///< loaded from the kit directory, sorted by path
    std::string contentHash;                  ///< sub0canvas::contentId over toJson(*this) and every file (path, role, content), in path order

    [[nodiscard]] const KitFile* file(std::string_view path) const;
};

/// The canonical kit.json: every field in one order, long texts inline. The hash is over this, so layout, `@file:` or a snapshot do not change it.
[[nodiscard]] std::string toJson(const KitManifest& kit);
/// Parse `kit.json` text plus the files beside it; `texts` holds the side files named by "@file:". Refuses unknown or repeated fields, a missing
/// runner name, an unknown tester rule, duplicate paths, absolute or `..` paths.
[[nodiscard]] std::expected<KitManifest, std::string> parseKit(std::string_view manifestJson, std::vector<KitFile> files,
                                                              const std::map<std::string, std::string>& texts = {});
/// Write a kit directory (manifest and files) and read one back: the snapshot taken at submit, and user kits.
[[nodiscard]] std::expected<void, std::string> writeKitDir(const KitManifest& kit, const std::filesystem::path& dir);
[[nodiscard]] std::expected<KitManifest, std::string> readKitDir(const std::filesystem::path& dir);

/// Every kit that can be named: the built-ins (embedded at build) then `<userDir>/<family>/<kind>@<n>/`. A user kit may not shadow a built-in id.
class KitCatalogue
{
public:
    [[nodiscard]] static std::expected<KitCatalogue, std::string> load(const std::filesystem::path& userDir);
    [[nodiscard]] const KitManifest* find(const KitId& id) const;
    [[nodiscard]] const KitManifest* find(std::string_view text) const;   ///< "web/app@1"
    [[nodiscard]] std::span<const KitManifest> all() const;
private:
    std::vector<KitManifest> kits_;
};

/// The built-in catalogue, embedded at build time (kit_builtin.cpp, generated). Loaded once; immutable.
[[nodiscard]] const KitCatalogue& builtinKits();

}  // namespace sub0squad
```

### 3.2 `test_report.hpp` (L2 domain): one parser for every runner

```cpp
/// One located finding a worker can act on (here, not in verdict.hpp: a run report holds them, and verdict.hpp includes this header).
struct Diagnostic
{
    FailureClass cls = FailureClass::testFailure;
    std::string file;  int line = 0, column = 0;
    std::string test;                          ///< the test's name, when the finding is a test
    std::string message, expected, actual;
    std::string hint;                          ///< one next step in plain words
};

/// How one test ended.
enum class TestOutcome { passed, failed, skipped, todo };

/// One test as the runner reported it, leaf or parent.
struct TestResult
{
    std::string name, parent;                  ///< parent: "" for a top-level test
    int number = 0;                            ///< the runner's number (`not ok 3`): the worker-facing line is "FAIL 3 - name"
    bool leaf = true;                          ///< no subtests, or a parent that failed of its own (a hook); a suite is never a leaf
    TestOutcome outcome = TestOutcome::passed;
    std::string message, expected, actual;     ///< the assertion's own text and values, clipped to 300 / 120 characters
    std::string file;                          ///< workspace-relative, from the runner's location
    int line = 0;
    std::chrono::milliseconds took{};
    bool infra = false;                        ///< the failure message starts with "S0Q-INFRA:" (a helper's infrastructure fault)
};

/// What one run of a runner saw. Plain data: written to and read from `observation.json`, so a judgement can be replayed.
struct RunReport
{
    std::vector<TestResult> tests;             ///< every test, leaves and parents, in report order
    std::vector<Diagnostic> loadErrors;        ///< a test file that failed before any test ran (import, syntax, top-level throw)
    std::vector<Diagnostic> buildErrors;       ///< a build that failed (C++), with located diagnostics
    std::optional<Diagnostic> infra;           ///< the run could not happen (tool missing, browser failed to start)
    bool complete = true;                      ///< the report reached its own summary; false after a crash, a kill or no output
    std::string note;                          ///< the end of the raw output of an incomplete report
    bool timedOut = false;
    std::string slowest;                       ///< the test running when time ran out, if known
    std::string rawId;                         ///< content id of the raw output in the run store's bodies
    std::chrono::milliseconds took{};

    [[nodiscard]] int leafCount() const;       ///< leaves that ran (passed or failed); skipped and todo tests did not
    [[nodiscard]] int leafFailed() const;
    [[nodiscard]] std::vector<const TestResult*> leaves() const;
};

/// Parse TAP 13/14 as written by `node --test --test-reporter=tap`, the C++ kit's `tests/helpers/main.cpp` and the Python kit's
/// `tests/helpers/tap.py`: nesting by indentation, YAML diagnostic blocks (`error`, `expected`, `actual`, `location`, `duration_ms`).
/// A file-level failure (node 22+ reports it as a test named after the file, with `exitCode`; the reason is in the `#` comment lines before it)
/// becomes a `loadErrors` entry, not a test. Locations are made relative to `root`; without it, to the last `tests/` or `src/`.
[[nodiscard]] RunReport parseTap(std::string_view output, std::string_view root = {});
[[nodiscard]] std::string toJson(const RunReport&);
[[nodiscard]] std::expected<RunReport, std::string> runReportFromJson(std::string_view);
```

`failure_class.hpp`, `test_report.hpp` and `verdict.hpp` are all L2.

### 3.3 `verdict.hpp` (L2 domain): the pure judgement

```cpp
enum class Role { developer, tester, coordinator };

/// What the judge reads. Built by kit_gate from files; built by `kit replay` from recorded runs.
struct GateObservation
{
    std::string item;  int attempt = 1;        ///< named in the pass line
    Role role = Role::developer;
    int minTests = 0;                          ///< 0: the item gives none (JudgeRules::defaultMinTests); at least 1 test is always required
    std::vector<Diagnostic> scope;             ///< allowlist and missing-file findings (scopeViolation, formatError)
    std::vector<Diagnostic> precheck;          ///< compileError findings from the runner's precheck
    std::optional<RunReport> run;              ///< absent when scope or precheck failed
    std::vector<std::string> testSources;      ///< the tester's test files' text (the "passes on stub:" comments)
    std::vector<std::string> unacceptedSections; ///< fork sections still stubbed (today's exit 8)
    struct Previous { std::vector<std::string> failingTests; bool sameFiles = false; };
    std::optional<Previous> previous;          ///< the attempt before, for "same failures" and "stuck near pass"
    std::vector<std::string> importedNames;    ///< names the tests import, for interface findings
};

enum class Outcome { pass, fail, infra };

/// The judge's answer. Serialized as `verdict.json` (`verdict-1`).
struct Verdict
{
    Outcome outcome = Outcome::fail;
    FailureClass cls = FailureClass::testFailure;  ///< meaningless when outcome == pass
    int tests = 0, failed = 0;                 ///< leaf counts
    std::vector<Diagnostic> findings;          ///< first cause first; at most 12 in forWorker, all in the file
    std::string forWorker;                     ///< the text `gate.txt` carries: findings, then one next step
    std::string rules;                         ///< JudgeRules::id() that judged it
};

/// Pure: no clock, no file, no environment. The same observation and rules give the same verdict on every machine.
[[nodiscard]] Verdict judge(const GateObservation& seen, const JudgeRules& rules);
/// The failed leaves as sorted `parent > name`: what `Previous::failingTests` holds.
[[nodiscard]] std::vector<std::string> failingTestNames(const RunReport& report);
[[nodiscard]] std::string toJson(const Verdict&);
[[nodiscard]] std::expected<Verdict, std::string> verdictFromJson(std::string_view);
```

`FailureClass` ([failure_class.hpp](../../include/sub0squad/failure_class.hpp)) gains three classes: `sameFailures` (today's exit 5, task),
`toolMissing` (harness category: no attempt spent), `gateLost` (harness category: the gate ended without a verdict). Existing classes
cover the rest: `compileError`, `testFailure`, `interfaceGap`, `nearPass`, `stuckNearPass`, `scopeViolation`, `formatError`,
`unacceptedSection`, `harnessDefect`, `workspaceCorrupt`.

### 3.4 `runner.hpp` (L3 harnesses)

```cpp
/// A workspace a runner works in: the root, and the directory for its own temporary files (empty: `<root>/.s0q/`). `ScratchDir` makes that
/// directory and removes it again only if it made it, so each runner call leaves nothing and a caller's own guard spans several calls.
struct Workspace { std::filesystem::path root, scratch; };

struct RunRequest                                  ///< a limit of zero means "only the deadline"
{
    const KitManifest* kit = nullptr;
    Workspace ws;
    std::vector<std::string> tests;                ///< workspace-relative test files
    Deadline deadline;                             ///< all of the work
    std::chrono::milliseconds perTest{30'000};     ///< one test (`ctest`: one test executable); `perTestLimit(run)` = min(30 s, run / 2)
    std::chrono::milliseconds perStep{0};          ///< one build, or one run of the tests of a file or suite
    std::chrono::milliseconds perCheck{0};         ///< one cheap check: a file's syntax, a delivery check, a program's start
    bool network = false;                          ///< false: the network guard is installed
    bool startProgram = true, drive = false;       ///< delivery: start the built program; drive the page and report
    std::function<void(std::string_view)> onPhase;
};

/// One built-in check. Stateless: every input is in the request.
class IRunner
{
public:
    virtual ~IRunner() = default;
    [[nodiscard]] virtual std::string_view id() const = 0;
    [[nodiscard]] virtual std::span<const std::string_view> tools() const = 0;   ///< the runner's own host tools
    /// The cheapest check of `files`: per fault, what the tool wrote and the located findings. `partial`: a file still written in sections.
    [[nodiscard]] virtual std::vector<CheckFault> check(const RunRequest&, std::span<const std::string> files, bool partial) const = 0;
    /// Build what the tests need and run them: each program's result, a failed build's log and located errors.
    [[nodiscard]] virtual Execution execute(const RunRequest&) const = 0;
    /// Integration: every test over the merged project, then the kit's delivery checks (web: served check, one-file page). Stops at the first
    /// failure. Returns the programs run, problems, `deliverables.json` entries and the kit's report sections.
    [[nodiscard]] virtual Delivery deliver(const RunRequest&) const = 0;

    [[nodiscard]] std::vector<Diagnostic> probe(const KitManifest&) const;       ///< `kit.needs` and tools(): the missing ones, toolMissing
    [[nodiscard]] std::vector<Diagnostic> precheck(const RunRequest&, std::span<const std::string> files, bool partial) const;  ///< check()
    [[nodiscard]] RunReport run(const RunRequest&) const;                        ///< reportOf(execute())
};

void registerRunner(std::unique_ptr<IRunner> runner);       ///< start-up only, before threads
[[nodiscard]] const IRunner* findRunner(std::string_view id);
void registerBuiltinRunners();                              ///< node-test, ctest, unittest (makeNodeRunner() ...); idempotent
```

`check` and `execute` give what the programs wrote, `precheck` and `run` the same as data: the old harnesses word their messages from the
first and `kit_gate` judges the second, so each program is started in one place. `reportOf` sets `timedOut`, `rawId` (the first failing
program's body, else the first) and `took`, passes the workspace root to `parseTap`, merges the programs' reports, and turns a non-zero exit
with no failed test, or a report that never came, into a `loadErrors` entry.

### 3.5 `kit_process.hpp` (L3): the one way a runner starts a program

```cpp
/// The time left for a piece of work; split, never extended. Built from the job's wall time. Here, not in runner.hpp: runTree takes one.
class Deadline
{
public:
    explicit Deadline(std::chrono::steady_clock::duration budget);
    [[nodiscard]] std::chrono::milliseconds left() const;
    [[nodiscard]] Deadline share(double fraction, std::chrono::milliseconds floor) const;  ///< a child budget, never more than left()
    [[nodiscard]] bool expired() const;
};

struct ProcResult { int exitCode = -1; bool timedOut = false, killed = false, leftovers = false, truncated = false;
                    std::string output; std::chrono::milliseconds took{}; std::string outputId; };

/// Run `argv` in `cwd` in a NEW process group (POSIX: session) or job object (Windows), never through a shell, and end the whole tree: at the
/// deadline, and when the program has ended but something it started is still there. `env` adds to the inherited environment. Output capped at
/// `maxOutput` (8 MiB; head and tail kept).
[[nodiscard]] ProcResult runTree(std::span<const std::string> argv, const std::filesystem::path& cwd, const Deadline& deadline,
                                 std::span<const std::pair<std::string, std::string>> env = {}, std::size_t maxOutput = kMaxProcOutput);
/// While one lives, every runTree on this thread is recorded in the workflow's run store (today's `run()` side effect) and returns its `outputId`.
class ScopedRunStore { public: ScopedRunStore(const std::filesystem::path& workflowDir, const std::string& itemId, int attempt, bool precheck); };
/// Whether `tool` (a `needs` name) is on this host, and the program path to use. One table for doctor, preflight, first use and runners.
[[nodiscard]] std::expected<std::filesystem::path, Diagnostic> hostTool(std::string_view tool);
```

`runTree` is its own loop over `sub0platform::spawn` (`newSession = true`), not `runCaptured`: that one never ends what a program leaves
running after it exits, waits out the whole timeout when such a process holds the output, keeps only the tail, and does not reach a
descendant in a session of its own. `runTree` lists the descendants before it kills the group at a deadline; a leftover is killed 250 ms
after its parent exits. Two limits, both Sub0Platform's: a descendant that takes its own session AND outlives a parent that exits by
itself is found only by a subreaper (the gate job's shim); and the child, being in its own session, does not get the caller's Ctrl+C.
`hostTool` holds the table `first_use.cpp` kept and the `CXX` lookup of `harness_cpp.cpp`, and finds Chrome the way `browser.mjs` does
(`SUB0SQUAD_CHROME`, then the standard paths on Linux, Windows and macOS). It remembers only what it found (keyed on `PATH` and the
override), so a tool installed meanwhile is seen.

### 3.6 `kit_gate.hpp` (L3): the one flow

```cpp
struct GateRequest
{
    std::filesystem::path workflowDir;
    std::string itemId;
    int attempt = 1;
    bool publish = true;                       ///< false: an agent's self-check or the optimiser (nothing is accepted, no result.json)
    std::optional<std::filesystem::path> candidateDir;   ///< precheck only: files not yet the attempt's output
    bool partial = false;
    std::chrono::milliseconds budget{110'000}; ///< what the caller can wait; the job passes its wall minus 10 s
};

struct GateOutcome { Verdict verdict; std::filesystem::path verdictFile; };

[[nodiscard]] GateOutcome runGate(const GateRequest& req);                       ///< the gate, in process (agents) or as the `kit-gate` job
[[nodiscard]] std::vector<Diagnostic> runPrecheck(const GateRequest& req);       ///< the canvas commit check (candidateDir)
[[nodiscard]] int runIntegrate(const std::filesystem::path& workflowDir, std::chrono::milliseconds budget);  ///< the `kit:integrate` stage
/// The workspace every attempt of `itemId` starts from: kit stubs and instruments, the plan's scaffold, given tests, accepted dependencies.
/// Replaces `writeScaffold` and `startingFiles`.
[[nodiscard]] std::map<std::string, std::string> startingFiles(const KitManifest& kit, const Plan& plan, const std::string& itemId);
void buildWorkspace(const KitManifest& kit, const Plan& plan, const std::string& itemId, const std::filesystem::path& workflowDir, const Workspace& ws);
/// The kit an item is judged by: its own `kit`, else the plan's root kit, from the workflow's snapshot (`<workflow>/kits/`).
[[nodiscard]] std::expected<KitManifest, std::string> kitOfItem(const std::filesystem::path& workflowDir, const Plan& plan, const std::string& itemId);
```

CLI verbs (in `sub0squad.cpp`, documented in [../tooling/cli-reference.md](../tooling/cli-reference.md) and the card, which `test_cli_docs`
holds in step): `kit-gate --workflow-dir D --item I --attempt N [--no-publish 1] [--budget-ms B]`, `kit-integrate --workflow-dir D
[--budget-ms B]`, `kit list`, `kit show <id>`, `kit replay <dir>... [--rules R] [--observe] [--json]`.

## 4. Kit manifest (`kit-1`) and the built-in kits

### 4.1 Layout

```
registry/kits/<family>/<kind>@<n>/kit.json        the manifest
registry/kits/<family>/<kind>@<n>/files/<path>     every KitFile, at its workspace path
registry/kits/<family>/<kind>@<n>/roles.json       {"stub": ["index.html", ...]}  (absent: every file is an instrument)
registry/parts/<name>/                             a part: part.json, brief.md, facts.md, plan.md, items.md, files/, roles.json, each optional
```

**Parts: what several kits share, one axis each** (`KitPart`, `kit.hpp`): a runner's language (`node-test`), a module form (`es-module`), a page
(`web-page`), a test helper (`browser`, `dom-stub`), a language with its build (`python`, `cpp-cmake`). A manifest names them, `"parts": ["node-test", "es-module", "dom-stub"]`, and
they are resolved as the kit is read (`kitFromTree`):

- **Fields** (`part.json`): what a language, page or helper decides (`runner`, `testSuffix`, `modulePath`, `sourceGlob`, `planRules`, `importPattern`,
  `moduleFiles`, `stubFunction`, `hostCalls`, `lineComment`, `stubFailure`), and `needs` and `cannot`, whose entries come before the kit's own. What a kit
  is chosen by (`id`, `description`, facets, `requestWords`, `children`) is the kit's alone.
- **Texts** (`brief.md`, `facts.md`, `plan.md`, `items.md`): a paragraph each, after the kit's own words, in the order the parts are named. The paragraph on
  how to use a helper lies beside the helper.
- **Files** and their roles, laid beside the kit's own.

A field, entry or file given by two sources is refused, naming the part: there is no override, so a part that fits only half is split. Once read a
kit is its resolved fields, texts and files: the names are not kept, so the content hash, a workflow's snapshot, `writeKitDir` and what a model is shown
are one self-contained kit. `kit show ID --sources` prints each piece with the part it came from. A user's kit may name a built-in part.

`test_kit` holds the sharing up: no two identical files under `registry/kits` or `registry/parts`, no part that no kit names, no field that restates what
the kit has without it, no clause that two of them both say (exact, once case and marks are folded), and the designer's list of parts equal to the registry's.

**A manifest holds only what the kit chooses.** The judge's rules (`JudgeRules`), `divideBySections: false` and an empty `children` are code
defaults: a field that restates one is refused by `test_kit`, which removes each field of each built-in manifest and expects the resolved kit
to change (`restatedFields`; a part's fields too). `toJson` writes every value, so a snapshot and `kit show --json` still show the whole kit.

**The test rule is the judge's to state.** `describeTestRule(kit)` (`verdict.hpp`) is the one sentence that tells a model a test of new
behaviour fails against the stubs, and how a test that rightly passes says so. The kit gives only what its language decides: `lineComment`
(`//`, `#`) and `stubFailure` ("a failed assertion rather than a hang"), both or neither. `workerBrief` ends the kit's own words with it, and
every role that repairs or judges tests reads it through `kitBrief`. No kit or part text words it (`test_kit`).

**A plan brief is per path.** `planBrief` says what any plan of the kit supplies; `planItems` says which items it has and what they wait for, and
only a planner that decides the items is told it (`describeKit`, `kit show`). The per-module path derives both from the design.

**What the supplied files provide is read from their code** (`supplied.hpp`, L2), never written in a brief. For every instrument file
`suppliedFiles` gives its purpose (its opening comment: every helper a kit authors has one, `test_kit` checks) and its members: a
script's exports (a function's signature, its doc line, and the members of the object it returns, so a test sees that `openPage()` gives
`fill(selector, text)` and no `fillForm`), a Python file's public names, a header's declarations and function-like macros outside any
`detail` namespace (the C++ helpers keep their machinery in `check::detail` and `app::detail`). Three views of it:

- a worker's brief (`workerBrief`) ends with the signatures view, fitted to `kSuppliedRoom` by folding the largest file first (to its
  names, then to a count: `vendor/three.module.min.js` is "415 names, open the file"). A canvas worker is not told it
  (`SuppliedSeen::inView`): its project view already shows the supplied files folded, and a READ opens any of them;
- the planner's description of each kit (`describeKit`) ends with one line naming each file and what it exports, so a plan's acceptance
  names only what exists (calc-haiku-1's plan required a `serveStatic` that `serve.mjs` never had);
- `unsuppliedUses(kit, path, source)` lists what a test uses of a supplied file that the file does not provide: a named, default,
  namespace or dynamic import, and a member read of what one of its functions returned. The gate refuses such a test when it is written
  (section 7), as "a test that cannot pass", and tells its author to raise a CONCERN if the acceptance asks for more.

A supplied helper that is called in a way no program can satisfy throws an error that starts `S0Q-MISUSE:` (`kMisuseMarker`): the judge
holds the test's author to it although, against stubs, a failure was expected, whichever of the failed tests it is. The fake DOM's `add()` takes any element name a browser
takes (HTML, SVG, custom: `calc-display`), so an id given as the tag (`add('input-a')`) is known for one only when that id is looked for
and an element of that tag with no id is what the test made.

The briefs say how to use the helpers (which to choose, what to close, what to wait for) and no longer list their methods.

Long text fields (`brief`, `facts`, `ownScaffoldBrief`, `planBrief`, `planItems`, `discoveryBrief`) may be given as `"@file:brief.md"`, read from the kit directory without its last line break (`readKitDir` hands those files to `parseKit`; `writeKitDir` writes the canonical `toJson`, texts inline); this keeps the
manifest small and the prose editable. The same layout serves the user's kits directory (`<state>/kits/`) and the snapshot
(`<workflow>/kits/`). A kit directory is refused for: a link or other non-file, a file over 1 MiB, a directory other than `files/`,
a `roles.json` with another field or naming an absent file. A directory's id must be `<family>/<kind>@<n>`. `writeKitDir` builds
`<dir>.new` and renames it into place.

### 4.2 `web/app@1`

The manifest is [kit.json](../../registry/kits/web/app@1/kit.json).

Everything but its own words and facets comes from parts: `node-test` (`tests/helpers/net-guard.mjs`, section 9), `es-module`, `web-page` (`package.json`,
`serve.mjs`, `index.html`, role `stub`), `browser` (`tests/helpers/browser.mjs`) and `dom-stub` (`tests/helpers/dom-stub.mjs`). `web/3d@1` names the
same five and adds ThreeJS (`vendor/`), `tests/helpers/measure.mjs` and its rendering rules; `web/library@1` names three and adds its own `package.json`.

### 4.3 `cpp/app@1`

The manifest is [kit.json](../../registry/kits/cpp/app@1/kit.json).

Files (instruments): `CMakeLists.txt`, `tests/helpers/check.hpp` and `tests/helpers/main.cpp` from the part `cpp-cmake`, and its own `tests/helpers/app.hpp`. The
calculator-specific `include/calc/calc.hpp`, `src/calc.cpp` and `src/main.cpp` stubs leave the kit (section 4.5). The files and
texts moved byte for byte in step 2, so they still say `calc`. In step 9, with the old path gone, `CMakeLists.txt`
loses the name `calc`: the library target becomes `project_lib`, the program `app`, the define `APP_PATH` (was `CALC_CLI_PATH`);
`app.hpp` reads `APP_PATH`. The runner learns the program's name from the build (the executable at the top of the build
directory that is not a `test_*`, told by its first bytes: a mounted Windows drive marks every file executable), never from a constant.

### 4.3.1 `cpp/qt-app@1`

The manifest is [kit.json](../../registry/kits/cpp/qt-app@1/kit.json): a program with windows in Qt 6 Widgets, from the parts `cpp-cmake` (which includes every
`cmake/*.cmake` a part or the project brings), `qt-widgets` (`cmake/qt.cmake`, `tests/helpers/window.hpp` and `toolkit.hpp`) and `cpm` (`cmake/cpm.cmake`).

- **Where Qt is:** where CMake finds it, or the prefix `SUB0SQUAD_QT` names, and then nowhere else (`qt_install.hpp`; host tool `qt6`, checked by `doctor`
  and before a gate: a missing Qt is an infrastructure fault, not the worker's). Builds, tests and the drive get the variables that prefix needs, and draw
  off screen (`QT_QPA_PLATFORM=offscreen`).
- **Compile checks** take each file's flags from the project's own CMake build, so a header Qt generates or a package supplies is found as the build finds it.
- **The drive** (`window_drive.hpp`) builds a small Qt plugin in the scratch directory and starts the delivered program, unchanged, with it. Journeys, checks
  file and report are the page drive's (`project_checks.hpp`, `drive_report.hpp`); a selector is an object name. A program that crashes, ends or stops
  answering fails the journey it did it in; one the drive could not get into is NOT CHECKED.
- **Packages:** a project may name CPM packages in `cmake/packages.cmake`. A gate's build downloads nothing: a verdict must not hang on a network, and what a
  model names is not fetched unseen. What is in the host's cache (`CPM_SOURCE_CACHE`) is used, anything else fails the build by name; a person adds a
  package by configuring the project once by hand, without `SUB0SQUAD_OFFLINE`. Qt itself is never a package.

What a person opens, a page or a window, is asked in one place, `surfaceOf(kit)` (`surface.hpp`); the validator's prompts carry both wordings in `window` sections.

### 4.4 `py/app@1` and `web/library@1`

`py/app@1`: runner `unittest`, targets `["python"]`, needs `["python3"]`, test suffix `_test.py`, files `tests/helpers/tap.py` (the part `python`) and
`tests/helpers/cli.py` (instruments; `cli.py` runs `python -m <package>` with the package read from the plan's scaffold, not `calc`);
the `calc/` stubs leave the kit (`cli.py` and the texts still say `calc` until step 9). `web/library@1` (step 9, data only): runner `node-test`, targets `["node", "browser"]`, needs
`["node"]`, files `package.json`, `tests/helpers/dom-stub.mjs` and `tests/helpers/net-guard.mjs` only (without the guard the `node-test`
runner refuses to run), no page, no browser helper; facts say a library is tested in
Node and must not touch `document` at import time.

### 4.5 Fixtures leave the kits

The blueprint plans (`calculator-web`, `calculator-cpp`, `calculator-py`), their reference files, their deliberate defects and the
calculator stubs of the C++ and Python harnesses are **fixtures**, named for their task:

```
registry/fixtures/<name>/fixture.json    {"schema": "fixture-1", "kit": "<id>", "default": true, "bugs": [{"item", "file", "from", "to"}],
                                         "acceptance": [{"args": [...], "contains": "...", "capture": true}]}
registry/fixtures/<name>/plan.json       the plan
registry/fixtures/<name>/files/<path>    reference deliverables
registry/fixtures/<name>/stubs/<path>    laid over the kit's files when a plan brings no scaffold (the default fixture only)
registry/fixtures/<name>/brief.md        what a worker is told of those stubs, after the kit's brief (workerBrief)
```

They are embedded with the kits and read by the L3 unit `fixtures` (`findFixture(name)`, `defaultFixture(kitId)`,
`builtinFixtures()`); `parseFixture` refuses a defect that no longer matches its file. A kit has at most one `default` fixture: its
mock project, which the old harnesses use, so no code names a project. The old `2^3^2` and `--screen` checks are the default
fixture's `acceptance` runs: the delivered program is run with those arguments after the merged tests, and a `capture` run's output is
the report's screen capture (step 6). The old integrators keep their own copy until step 9. The new path
must give a fixture's workspaces its stubs too: its plan has no scaffold of its own. Kits stay generic, as
[project.md](../core/project.md) asks. (`sci-calc-cpp`, listed here before, is a project name inside a plan, not a blueprint.)

### 4.6 Embedding

[EmbedTree.cmake](../../cmake/EmbedTree.cmake) writes every file under `registry/kits` and `registry/fixtures` into `kit_builtin.cpp`,
defining `std::span<const EmbeddedFile> embeddedRegistryFiles()` (`{path, content}` sorted;
[registry_files.hpp](../../include/sub0squad/registry_files.hpp)), added to the domain library with `target_sources`. The bytes are
written as arrays, not raw strings: no delimiter, no literal length limit, no source character set; a carriage return is refused.
The registry's directories are configure inputs, so an added or removed file regenerates the source. Not `CONFIGURE_DEPENDS`: it makes
`ninja -n` stop at "Re-running CMake", which blinds `build_current`. `builtinKits()` reads the embedded kits once. `test_kit` holds
the embedded bytes equal to the files on disk (as `test_process` does for processes).

## 5. A kit per node in the plan (`plan-3`)

```json
{"schema": "plan-3", "task": "...", "kit": "web/app@1", "project": "browser-os",
 "items": [
   {"id": "test-physics", "persona": "tester", "kit": "web/library@1", "files": ["tests/physics.test.mjs"], "...": "..."},
   {"id": "dev-physics", "persona": "developer", "kit": "web/library@1", "files": ["src/physics.js"], "deps": ["test-physics"]},
   {"id": "dev-page", "persona": "developer", "files": ["index.html", "src/main.js"], "deps": ["dev-physics"]}
 ],
 "limitations": [{"need": "...", "missing": "...", "proposal": "...", "blocking": false, "kit": "web/app@1", "wants": ""}]}
```

- `Plan::kit` (root) replaces `Plan::harness`; `WorkItem::kit` is empty for "the root kit". `PlanLimitation` gains `kit` and `wants`.
- `GateSpec::kind` is removed: the kit says how a gate runs; `GateSpec::mustFailOnStub` becomes the role (a tester is judged as one).
- `Plan::validate(const KitCatalogue&)`: every kit installed; an item's kit is the root or listed in the root's `children`; one file is
  owned by items of one kit; test files end in their kit's `testSuffix`; a plan scaffold file never shadows a kit instrument.
- `Plan::amended`: a fragment inherits the parent item's kit unless it names one the parent kit allows.
- While both paths exist, `Plan::fromJson` accepts `plan-2` and maps `harness` to the kit (`web-static` → `web/app@1`, ...): the
  only conversion, in one function `kitForLegacyHarness`, deleted in step 9.
- At submit the daemon writes every kit the plan uses to `<workflow>/kits/` (`writeKitDir`) and records `{id, contentHash}` in the
  workflow spec; the plan's kits are checked again when the plan is accepted after planning. A gate reads only the snapshot.

## 6. The gate flow

`runGate` (identical for the job and for in-process self-checks; only `publish` and `budget` differ):

1. **Load:** `plan.json`, the item, `kitOfItem`, the runner. A failure here is `workspaceCorrupt` (harness category).
2. **Sweep:** remove `pass-N/ws/` of this attempt and any `.s0q/` left in this item's earlier attempts (R3).
3. **Scope:** allowlist and missing or empty files, as today, as `scopeViolation` / `formatError` findings. Stop if any.
4. **Workspace:** `buildWorkspace` into `pass-N/ws/` (kit instruments and stubs, plan scaffold, given tests, accepted outputs of the
   dependency closure, then the attempt's output). Scratch is `ws/.s0q/`.
5. **Probe:** `runner.probe(kit)`; any finding → verdict `infra` / `toolMissing`; stop.
6. **Reuse (F2):** key = hash of (kit `contentHash`, `JudgeRules::id()`, the workspace tree's content ids, test list, runner id). If
   `nodes/<id>/observations/<key>.json` exists, read it and skip 7 and 8.
7. **Static rules** (a test the node wrote; `refusal.hpp`): `unpassablePageTest` (`page-later`: it opens a page whose item is built on
   the item it grades, however it names the page; `page-copy`) and `unsuppliedUses`
   (`supplied-uses`) give refusals that name the rule, file, line and excerpt, kept as `pass-N/refusals.json` (`refusals-1`, with the
   rules the pass's `concerns.md` disputes). Any refusal is `intentMismatch`. When the pass's worker disputed the rule and the same rule
   refused the same thing in the pass before, in different files, the verdict also carries `onTrial` (the rule and the earlier attempts
   of the run) and the owner judges the rule before another attempt: `retry` (it was wrong and is repaired) judges the attempt again and
   voids those attempts; `uphold` (it is right) keeps them charged, lets the ladder go on and puts the rule on trial for the node no more.
   **Precheck:** `runner.precheck` over the attempt's files (partial for a fork still writing sections).
8. **Run:** `runner.run`; write `pass-N/observation.json` (the `GateObservation` minus judgement) and the reuse copy.
9. **Judge:** `judge(observation, kit.judge)`; write `pass-N/verdict.json`, `pass-N/gate.txt` (= `forWorker`), and, for a failing
   developer, `failures.txt` (every finding). Mends: for a `compileError` first finding of a developer item, the existing mends table
   is matched against it (`mends.hpp` unchanged; the C++-only "requires" checks read `contract.hpp` as today).
10. **Publish** (when `publish`): on pass, the accepted files (`run_record.hpp`) and `accepted.json` as today (revision and provenance unchanged) plus the kit id
    and hash; always, `result.json` in the job's run directory: `{"verdict": {"outcome", "class", "tests", "failed", "onTrial"}, "mend": ...}`.
11. **Clean:** remove `ws/.s0q/` (always, also on exceptions, by a scope guard); kill nothing (runTree already did).

The job exits 0 on pass, 1 otherwise. **The workflow reads `class` from the job's result, never an exit code**: `workflow.cpp` lines
that search `exitJson` for `"code":3`, `5`, `6`, `7`, `8` are replaced by one `verdictOf(job)`; a gate job with no `result.json` is
`gateLost` (R5); `replay.cpp` reads `verdict.json`.

`runPrecheck`: steps 1, 4 (into `pass-N/ws-pre/`, candidate files last), 7; returns findings; nothing written but the scratch,
which is removed.

`runIntegrate`: merge every accepted output over the root kit's files into `<workflow>/product/` (one function, today copied three
times), `runner.deliver` with all test files, then one `writeReport(plan, delivery, workflowDir)` for `report.md` and
`deliverables.json` (provenance, quality scan and "Why this split" as today). `web.drive` stays report-only and is switched by the
process stage's arguments (`--drive 1`), not by `SUB0SQUAD_WEB_DRIVE`.

Process files: the stage tool `harness:integrate` becomes `kit:integrate` in all six `registry/processes/*.json` and in
`stageTools()`, in step 9.

## 7. The judgement

### 7.1 Order (first cause first; the first that applies decides the class)

| # | Condition | Class | `forWorker` says |
|---|---|---|---|
| 1 | `scope` findings | `scopeViolation` / `formatError` | which file is outside the allowlist or missing |
| 2 | `unacceptedSections` **and** one of rows 4 to 13 refused | `unacceptedSection` | "FIRST CAUSE: never accepted: ..." before that row's text; a gate that passes is not refused |
| 3 | `run.infra`, a harness-class precheck finding, or any test with `infra`; also no run at all, or an unknown tester rule | outcome `infra`, `toolMissing` / `harnessDefect` | the tool and how to provide it; the worker is not blamed |
| 3a | no change to the item's files can mend it: every located error of rows 4 to 6 is in files other items (or none) write, at least one of which fails the check without the item's work and uses none of it; or a developer's failed test, run by itself, opened only pages that are other items' stubs and was served nothing of the item's; or every failed test misuses its helper (`S0Q-MISUSE`) in a test file another item wrote | `outsideReach` (category plan) | the files and who writes them; no attempt is charged; a page written later sends the tests back to their writer and the same pass is judged again, once; a test that misuses its helper goes on trial (`trialOf`), and to its writer when that leaves it standing |
| 4 | `precheck` findings | `compileError` (or `interfaceGap` when a missing name) | file:line and the compiler's words; "fix the first error" |
| 5 | `run.buildErrors` | `compileError` / `interfaceGap` | located errors; for an interface gap, the names the tests import |
| 6 | `run.loadErrors`, or a report that is not `complete` and not `timedOut` | missing export: `interfaceGap` (any role); else `formatError` (tester) / `compileError` (developer, `SyntaxError`) / `testFailure` | "a file failed while loading", file:line, the error; a report that only stopped short says the run ended before it reported a result, and names no file as loading; never counted as a test |
| 7 | `run.timedOut` | `testFailure` | "time ran out in <slowest>: look for a loop or a wait that never ends", after a "measured:" line saying how many tests had finished. A build that used the time says so and names no loop. When tests kept finishing (three or more, none ended by its own limit, and the unaccounted time no more than one more test): "N of M tests ran, about X s each", and the author of the tests is told to share setup, anyone else to raise a CONCERN |
| 8 | tests < minimum (leaves, or top-level tests without `countSubtests`) | `formatError` (tester) / `testFailure` (developer), `interfaceGap` when a failure names a missing symbol | "only N test(s) ran, at least M are required", "you wrote: <names>", "write M separate tests" |
| 9 | tester rule fails (7.3) | `testFailure` | the passing-on-stub tests by name, and the CONCERN option (today's text) |
| 10 | developer failures that name a missing symbol (the existing `interfaceGap` text test, first) | `interfaceGap` | the names the tests import |
| 11 | developer leaves failed, same failing set as previous, files differ, counts within `sameFailures*` | `sameFailures` | failures, "the same tests fail again: they may be wrong" |
| 12 | developer, files same as previous, near-pass counts | `stuckNearPass` | failures |
| 13 | developer, near-pass counts; then any other failure | `nearPass`; `testFailure` | up to 6 failures with expected, actual, file:line |
| 14 | otherwise | pass | "GATE PASS: <item> attempt N (T tests, F failing against stubs where expected)" |

Three differences from the order first written here, each keeping what the code does today: a missing name is asked before the near-pass rows
(today's exit 6 comes before 5, 7 and 3); a missing export sends a tester up a scope too (it cannot add an export to a stub); and an unaccepted
section only explains a failure. One difference from today: an unaccepted section is the class even when the counts alone would say near pass or
same failures (today's exits 3, 5 and 7 overrode 8). The headlines ("GATE FAIL: N of M tests failed", "FAIL n - name: ...", "does not compile:
file", "INTERFACE MISMATCH: ...") stay as today's, because `briefing`, `fork`, `overseer`, the canvas agent and the mends read them.

Coordinators (today's `integrator` persona) follow rows 3 to 13 as developers do, with no scope check. The ratchet (`--ratchet 1`,
`suite.txt`) stays in `kit_gate` after a pass, as a check of files, not of the judge.

### 7.2 Facts generated from the rules

The worker-facing gate rules (the "Tester gate: ..." and "Developer gate: ..." lines of `facts`) are rendered from `JudgeRules` by
`describeRules(rules)` in `verdict.cpp`, so the card and the judge cannot disagree.

### 7.3 Test rule

One rule, since [loop core](loop-core.md#57-the-test-intent-rule-judge) step 9: `intent` (`judge.testRule: "intent"`, recorded in every verdict). Each test the node wrote
does what its `intent:` comment says (new, preserve, fix, guard) against a baseline. A kit that names `testerRule` is refused with this replacement. The rules
`share-70` (at least 70 % of leaves fail on the stub), `justified` and `one-fails`, and the environment variable `SUB0SQUAD_TESTER_GATE`, were deleted
(the replay that chose between them is kept in [the record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)). Rows 6 and 8 (loads, enough leaves)
come first; skipped and todo tests did not run and count neither way. A tests node's statements are not evidenced by its own run (loop core 5.7).

### 7.4 Replay and the rule decision

`sub0squad kit replay <workflow-dir>...` walks `nodes/*/pass-*` and, per attempt:

- **Recorded mode (pure, default):** builds the `GateObservation` from what was kept: the `node --test` / test-program output bodies
  in `store/.bodies/` named by the `gate-<item>-a<n>` segments (`test` layer, `gate-cmd` items), the item from `plan.json`, the test
  files from `pass-N/ws/tests/`, the previous attempt's `gate.txt` and `out/`. Then `judge` under each rule set given by `--rules`.
- **Observe mode (`--observe`):** for runs without bodies, re-runs the runner on the kept `pass-N/ws/` (needs the tools; writes only
  under `<scratch>/replay/`), then judges. Also records wall times (F1).
- **Output:** one row per attempt: item, role, attempt, old verdict (from `gate.txt` and the job's exit code), new verdict per rule,
  and downstream facts: was a developer later accepted against this exact suite; was the suite revised after a dispute.

Corpus on this host (2026-12-14): `out/runs/browser-os-qwen-8` (34 gate segments with bodies), `out/runs/browser-os-qwen-9` (3 so far),
and about 220 kept attempts without bodies for observe mode (`out/run-v5`, `out/run-ornith1` web; `out/run-v7`, `out/run-v8` C++;
`out/run-v9` to `out/run-v12`; `out/campaign`, `out/e2e`). The 2026-12-03 run's records are not on this host.

**Decision rule (provisional):** pick the rule that (a) refuses every suite that passes entirely on the stub, and (b) refuses the
fewest suites that a developer was later accepted against without revision. Ties go to the stricter rule. Record the table in
[../proving/experiments.md](../proving/experiments.md) and the choice in [decisions.md](../core/decisions.md); set it in every kit's
`judge.testerRule`; this closes the tester-gate brief (done: [tester rule record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)).

`test_judge` carries a small slice of this corpus as fixtures (`tests/data/gate-replay/`: run 8's `test-wallpaper` a1, `test-gta-game`
a1, `dev-gta-game` a2, `dev-utility-apps` a1, plus synthetic cases for every row of 7.1) with expected verdicts.

## 8. Verdict file and fault classes

```json
{"schema": "verdict-1", "item": "dev-gta-game", "attempt": 2, "kit": "web/app@1", "kitHash": "…", "rules": "intent;min=1;np=10/15;sf=5/40;sub=1",
 "role": "developer", "outcome": "fail", "class": "test_failure", "category": "task", "burnsAttempt": true,
 "tests": 7, "failed": 1,
 "findings": [{"class": "test_failure", "test": "loads without errors and renders a 3D city scene", "file": "tests/gta-game.test.mjs", "line": 32,
               "message": "Canvas should render non-blank 3D scene", "expected": "0", "actual": "139", "hint": "..."}],
 "observation": "pass-2/observation.json", "rawId": "…", "durationMs": {"prepare": 120, "precheck": 300, "run": 5200, "judge": 1}}
```

Who is at fault is `FailureCategory` of the class (existing `failureCategory()`): **task** (the worker's: compile, test, interface,
near pass, scope, format, same failures, unaccepted section) spends an attempt; **harness** (`toolMissing`, `gateLost`,
`harnessDefect`, `workspaceCorrupt`) never does: the workflow retries the gate once, then raises a blocking inbox request naming the
fault (GW13's pause, when built, replaces the request); **provider** classes do not arise in a gate.

## 9. Resilience, concretely

- **Nested time:** gate job wall `W` (process `leaf.wallSeconds.gate`, 120 s) → `GateRequest::budget = W − 10 s` (passed as
  `--budget-ms`) → probe and prepare ≤ 10 % → precheck ≤ 20 % → run = the rest → per-test limit `min(30 s, run / 2)` given to the
  runner (`node --test --test-timeout` on Node 24 or newer; older Node limits whole files, so none is asked there, the C++ runner's per-executable deadline, `tap.py --timeout`). The integrator job: 300 s → 290 s.
  An agent's self-check uses its own remaining time as budget. No constant timeout remains in a runner (today: 100, 240, 60, 90, 15,
  30, 20, 120 s literals).
- **Trees:** every child through `runTree` (new group or job object). The browser helper keeps its pipe link (Chrome exits when its
  parent dies) and its `finally` close; Chrome is a grandchild inside the gate's group, so `runTree` ends it on timeout.
- **Temporary files:** `browser.mjs` puts its profile in `process.env.S0Q_SCRATCH` (set by the runner to `ws/.s0q/`), falling back to
  the system directory only outside a gate; `cppCheckPlanScaffold` and the sanitizer probe use a scratch under the workflow or state
  directory, not `temp_directory_path`: the sanitizer probe in the workspace's scratch, plan and page checks under the job's run directory,
  else the state directory (`CheckDirectory`). Compilers get `TMPDIR` in the scratch directory.
- **Windows:** no shell; paths built with `std::filesystem` and passed as generic strings to Node; `app.exe` found by the build's
  output; Chrome found under `ProgramFiles`; the GPU flags stay Linux-only; `runTree` uses the job object. The parity and runner
  tests run in the Windows CI leg.
- **Network guard:** the runner sets `NODE_OPTIONS=--import=<ws>/tests/helpers/net-guard.mjs` (inherited by every test process
  `node --test` starts). It wraps `net.Socket.prototype.connect`, `dns.lookup`, `dgram.Socket.prototype.send` and
  `http2.connect` (and the connect of a UDP socket, and `dns.promises.lookup`) to refuse any host but `127.0.0.1`, `::1` and `localhost`
  with `S0Q-NET: <host> is outside this machine`; an address written out is still looked up, since that asks nobody and `listen` goes
  through it. Chrome keeps its dead-proxy flags. Python and C++ tests get no guard in this increment (stated in their `cannot`); the OS sandbox is
  increment 3. The runner writes the kit's guard back if the workspace lost it, and appends to any `NODE_OPTIONS` already set. Confirmed on
  Node 26: test subprocesses and the processes a test starts inherit it.
- **Per-test limits:** `node --test --test-timeout` ends a test that waits, not one that loops, and not the handles a timed-out test leaves
  open: those last until the run's deadline. `tap.py --timeout` uses `SIGALRM`; without it (Windows) a watchdog thread reports the stuck test
  and ends the file's run.
- **Missing tools:** `hostTool` probes once per process; a missing tool is `toolMissing`. The browser helper throws
  `S0Q-INFRA: no Chrome or Chromium found ...` and `parseTap` marks such a test `infra` (row 3). Convention: a message that starts
  `S0Q-INFRA: no ` is `toolMissing`, any other `S0Q-INFRA:` is `harnessDefect`.
- **Killed jobs:** a gate killed from outside leaves no `result.json` → `gateLost` (harness category). The next gate's sweep removes
  its `.s0q/`.

## 10. Speed

Measured from the shim's exit records of run 8 (`durationMs`): developer gates median 5.8 s, max 9.8 s (15 gates); tester gates
median 3.3 s, max 31.2 s (19 gates; the slow ones are tester suites run against stubs, where each `waitFor` runs to its 3 s limit).
Developer model attempts took a median 45.8 s, so the gate is about 11 % of an attempt; every accepted attempt was gated twice
(self-check in the agent, then the gate job) on the same files.

| Technique | Where | Expected effect |
|---|---|---|
| One Chrome per test process: `openPage` reuses a browser started once per `node --test` child and isolates each page in its own browser context (`Target.createBrowserContext`); closed at process exit | `browser.mjs` | saves ~0.5–1 s per extra `openPage` (run 8 suites open 3 to 6 pages) |
| Reuse a self-check's observation in the gate on identical inputs (section 6 step 6) | `kit_gate` | removes the second run of every accepted attempt |
| On a stub run (tester), `waitFor` defaults to 1 s instead of 3 s (`S0Q_STUB_RUN=1` set by the runner); replay checks no verdict changes | `browser.mjs`, `runner_node` | tester worst case 31 s → about 12 s |
| Precheck all files in one `node --check`-style process (`node -e` over the list, reporting each) instead of one process per file | `runner_node` | ~50 ms × files |
| C++: configure once per item in `nodes/<id>/build/` and build only the test targets; reuse across attempts | `runner_ctest` | saves the configure (seconds) on every attempt after the first |
| `node --test --test-concurrency=2`, never more (host rule: shared machine) | `runner_node` | parallel test files without starving the engine |

Targets are F1 and F2; step 8 measures them with `kit replay --observe` on run 8's kept workspaces and records the table.

## 11. Duplication removed

- Three gate verbs, three `runXxxGate`, three `runXxxPrecheck`, three `GateHooks` → one `kit-gate`, one `runGate`, three runners.
- Three integrators repeating merge, test loop, `report.md` table, `deliverables.json` and provenance → one `runIntegrate` +
  `writeReport`; runners supply only `Delivery`.
- Three `*Scaffold()` lists, `*ScaffoldBytes()`, `fileOf`/`pathsOf` templates → the manifest's files.
- TAP parsing inline in each harness's loop (C++ sums per executable by hand) → `parseTap` once, `RunReport` merged by one function.
- Host-tool lists in `first_use.cpp`, `compiler()` in `harness_cpp.cpp`, Chrome lookup → `hostTool`.
- Harness-name string comparisons (`plan_checks.cpp` ×5, `harness_common.cpp` ×2, `triage.cpp`, `scenario.cpp`) → manifest fields
  (`divideBySections`, stub roles, `requestWords`) and fixtures.
- Gate rule text written in `facts` and enforced in C++ separately → `describeRules`.
- Exit codes 1/3/5/6/7/8 interpreted by string search in `workflow.cpp` and by number in `replay.cpp` → `FailureClass` in the verdict.
- Settings by environment (`SUB0SQUAD_TESTER_GATE`, `SUB0SQUAD_WEB_DRIVE`) → kit rules and stage arguments, recorded.

## 12. Files

**Add:** `include/sub0squad/{registry_files,kit,test_report,verdict,runner,kit_process,kit_gate,fixtures}.hpp`; `src/{registry_files,kit,
test_report,verdict,runner,runner_node,runner_ctest,runner_unittest,kit_process,kit_gate,fixtures}.cpp`; `src/runner_check.hpp` (private); `cmake/EmbedTree.cmake`; `registry/kits/**`,
`registry/fixtures/**`; tests `test_kit`, `test_judge`, `test_kit_process`, `test_runner_node`, `test_runner_ctest`,
`test_runner_unittest`, `test_kit_gate`, `test_kit_parity`; `tests/data/gate-replay/`.

**Layers** ([Layers.cmake](../../cmake/Layers.cmake)): `registry_files kit test_report verdict` join `LAYER2`; `runner runner_node runner_ctest
runner_unittest kit_process kit_gate fixtures` join `LAYER3`. Step 2 removed the four template units and
`calculator_spec`; step 9 removes `harness` from `LAYER0` and `harness_registry harness_common harness_web harness_cpp harness_py` from `LAYER3`.

**Rewrite (in the step named):** `plan.hpp/.cpp` (kit fields, plan-3, validate with catalogue; 5), `plan_checks.cpp` (manifest fields;
6), `workflow.cpp` (gate command `kit-gate`, verdict classes, `kit:integrate`; 5), `failure_class.*` (three classes; 1),
`llm_agent.cpp`, `canvas_agent.cpp`, `fork.cpp`, `blocks.cpp`, `scenario.cpp`, `replay.cpp` (call `runGate`/`runPrecheck`, read
`Verdict`; 6), `planner.cpp`, `architect.cpp`, `agent_card.cpp`, `division.cpp`, `triage.cpp`, `sandbox.cpp`, `mock_worker.cpp`,
`first_use.cpp`, `daemon_governance.cpp`, `cli_backend.cpp` (manifest and fixtures instead of `Harness`; 6–7), `sub0squad.cpp`
(verbs; 5, 9), `process.cpp` and `registry/processes/*.json` (`kit:integrate`; 9), docs listed in step 9.

**Keep unchanged, and why:** `mends.*` and `registry/mends.json` (matched against a finding's text as today), `contract.*` (reads
stubs; now given the kit's stub file), `Plan::amended` (kit inheritance is a field copy), `shim`/`supervisor` (already group
teardown and `survivors` records), the run store and acceptance records (one field added), processes' stage model, `browser.mjs`'s
protocol code (only the profile, reuse and infra-message parts change).

**Delete (step 9):** `include/sub0squad/harness.hpp`, `harness_registry.hpp`, `harness_common.hpp`, `harness_web.hpp`,
`harness_cpp.hpp`, `harness_py.hpp` and their sources; `src/harness.cpp` (the template units and `calculator_spec` went in step 2);
verbs `harness-gate`, `harness-integrate`, `cpp-gate`, `cpp-integrate`, `py-gate`, `py-integrate`; `plan-2` and
`kitForLegacyHarness`; `SUB0SQUAD_TESTER_GATE`, `SUB0SQUAD_WEB_DRIVE`; the 17 `plan-2` fixtures are rewritten as `plan-3`.

## 13. Steps

Each step is one sitting, ends with the tree building (all targets, read the result), the **full** tier green (`ctest` without `-L
smoke`), and a commit. New behaviour is off until step 9. Before each step: no real model run is using the host.

1. **Pure core.** `kit.hpp` (types, `parseKit`, ids, hash; no catalogue yet), `test_report` (`parseTap`), `verdict` (`judge` with
   `share-70` and `justified`, `describeRules`), the three `FailureClass` additions. Tests: `test_kit` (parse, refusals, id round
   trip), `test_judge` (every row of 7.1; run 8 fixtures in `tests/data/gate-replay/`; for every old gate fixture in the suite, the
   judge's class equals the old exit code's meaning). Nothing wired.
2. **Kit data and embedding.** Extract today's template strings byte for byte into `registry/kits/{web/app@1,cpp/app@1,py/app@1}` and
   calculator content into `registry/fixtures/`; `EmbedTree.cmake`; `KitCatalogue`, `builtinKits()`; `fixtures` unit. The old
   `webScaffold()`, `cppScaffold()`, `pyScaffold()`, blueprints and mock files now read the catalogue and fixtures (their string
   literals deleted now: no duplicate copies). Tests: `test_kit` (embedded equals disk; catalogue; user kit shadowing refused);
   existing suite unchanged and green (it proves the bytes are the same).
3. **Process core.** `kit_process` (`runTree`, `Deadline`, `hostTool`); the old `harnessutil::run` becomes a wrapper over `runTree`
   (old path gains tree teardown now); `first_use` reads `hostTool`. Browser helper: profile in `S0Q_SCRATCH`, `S0Q-INFRA:` message,
   `net-guard.mjs` file (not yet installed by the old path). Tests: `test_kit_process` (a child that starts a sleeping grandchild is
   ended entirely on timeout, Linux and Windows; output cap; missing tool gives `toolMissing`).
4. **Runners.** `IRunner`, `runner_node`, `runner_ctest`, `runner_unittest` with probe, precheck, run, deliver; per-test limits; network
   guard installed by `runner_node`. A runner sets `timedOut`, `rawId` and `took` on the parsed report, passes the workspace root to `parseTap`, merges
   per-file reports, and turns a non-zero exit with no failure into a `loadErrors` entry. The old `GateHooks` of the three harnesses call the runners (DRY now; old path still the one in
   use). The old path therefore has the network guard and the per-test limit from this step (an open network only under
   `SUB0SQUAD_WEB_NETWORK=1`); its messages and exit codes are unchanged, and it still passes a C++ app that a signal ends, which the
   runner's `deliver` refuses. Tests: `test_runner_*` on tiny workspaces built from the kits (a pass, a fail with expected/actual, a load error, a hang, a
   non-loopback connect refused, a C++ build error located).
5. **One gate, plan-3, side by side.** `kit_gate` (`runGate`, `runPrecheck`, `runIntegrate`, `writeReport`, workspace, reuse),
   verbs `kit-gate` and `kit-integrate`, `verdict.json` and `result.json`; plan-3 parsing and validation, `kitForLegacyHarness`,
   snapshot at submit; `workflow.cpp` uses `kit-gate` and verdict classes **when the workflow spec says `kitCore`** (new spec field,
   off; set by `--kit-core` on `do` and `project run`), else the old gate and codes. Tests: `test_kit_gate` (each flow step, deadline
   nesting, leftovers swept, reuse hit and miss, a killed gate gives `gateLost`); `test_kit_parity`: every scripted scenario of
   `test_scenarios`, `test_e2e` and `test_readme` run twice, old and `kitCore`, with equal per-item verdict sequences (class by class).
   **As built (step 5)**, where it differs from the text above:
   - `--kit-core` is on `do` and `project submit` (there is no `project run`).
   - The agents and the workers still plan and self-check with the harnesses until step 6, so a `plan-3` gets the harness its
     root kit means (`legacyHarnessForKit`, the reverse of `kitForLegacyHarness`, in the same table) and its `gate.kind`; a root kit
     no harness builds is refused. `startingFiles(kit, plan)` takes no item id (dependencies are copied by `buildWorkspace`), and adds the
     default fixture's stubs whenever the plan has no scaffold of its own, for every kit.
   - Every installed kit is snapshotted at submit, not only the plan's: a plan usually arrives after the submit.
   - `result.json` also keeps `testsRan`, `tests` and `failed`, as the harness gates write them (a file that fails while loading counts
     as one failed test), so the ladder's "no test ever failed" reads both paths alike.
   - A gate with no verdict, or a harness-category one, runs once more, then raises a `blocker` request from `harness`; each
     `retry` answer runs it once, `stop` fails the item.
   - A scope refusal is not prefixed with an unaccepted section (row 1 comes before row 2), and a developer's failure with an
     unaccepted section is `unaccepted_section` even where the harness gate's near-pass, same-failures or stuck codes overrode its 8.
   - The calculator's smoke check (`512`, the `--screen` frame) was left in the harness integrators only until step 6.
   - Parity (`test_kit_parity`) compares the near pass, same failures, interface gap, stuck near pass and unaccepted section by name;
     the harness gates have one exit code for every other failure, so those compare as "fail". The scripted scenarios exercise pass,
     fail, near pass and stuck near pass; the other classes are held by `test_judge`.

6. **Agents and checks on the kit API.** `llm_agent`, `canvas_agent`, `fork`, `blocks`, `scenario`, `replay` call `runGate` /
   `runPrecheck` and read `Verdict` under `kitCore`; `plan_checks`, `division`, `agent_card`, `sandbox`, `contractOf`,
   `startingFiles` read the manifest. Parity extended to `test_agent`, `test_canvas_agent`, `test_fork`, `test_executors`,
   `test_platforms`, `test_project`, the workflow action goldens and ladder fixtures L0 to L5.
   **As built (step 6)**, where it differs from the text above:
   - One L3 unit, `item_checks`, answers for both paths (starting files, brief, scaffold bytes, contract, commit check, self-check);
     the agents, the canvas and the fork ask it and nothing else, so step 9 removes the harness branch there. A workflow is a kit core
     one when it holds the kit snapshot; no job argument says so. `replay` copies the snapshot into each variant.
   - The self-check is `kit-gate --no-publish`, and the agents read `gate.txt` (the verdict's `forWorker`), not the `Verdict`: its
     headlines are the contract the canvas, the fork and the mends already read. The commit check is `runPrecheckText`, which words a
     fault as the harness did (`IRunner::faultText` and `faultSummary`, used by both paths). `failures.txt` numbers every failure.
   - A crashed test program is listed by the kit gate under the files that did not load; the canvas reads both wordings.
   - The calculator's checks are `acceptance` runs in the fixtures (section 4.5), not given test files: the captured frame is part of
     the delivery, and a test file would have joined every workspace and the counts. A plan with its own scaffold has none, as before.
   - `blocks`' parallel-sections proof takes the path as a parameter (`block run` itself stays on the harness); `scenario run` takes
     `--kit-core 1`.
   - `plan_checks`, `division` and the mock worker still ask the harness registry for values the registry reads from the kits
     (`testSuffix`, `gateKind`, `divideBySections`, the fixture's files); they, and the registry questions in `workflow.cpp`, move when
     the registry goes (step 9). The C++ rules for a plan's own interface still test the harness name: the manifest has no field for them.
   - Tests: `test_agent`, `test_canvas_agent`, `test_fork`, `test_executors`, `test_platforms`, `test_project` and the three workflow
     golden programs run a second time as `<name>_kit` (`SUB0SQUAD_TEST_KIT_CORE`, read only by the tests' helpers) with the same
     assertions; the one that differs is the wording of a Python syntax error (`syntax error` there, `SyntaxError` here). The sim
     says a failed gate as a verdict and names the kit commands back before comparing with the same goldens.
   - `test_kit_parity` adds scripted cases on the three platforms: same failures, interface gap, stuck near pass, unaccepted section,
     near pass, a tester's empty suite, scope, empty file, compile error, both integrators (equal captures; an app that gets `2^3^2`
     wrong is refused by both) and ladder rung L0. L1 is pending data and L2 to L5 are not written. `test_fork`, `test_canvas_agent`
     and `test_agent` hold the agents' side; a recorded difference remains the unaccepted-section one of step 5.
7. **Planner, triage, doctor.** `planner.cpp` and `architect.cpp` list kits from the catalogue (names, briefs, limits) and, under
   `kitCore`, write `plan-3` with the root `kit`; `triage` uses `requestWords`; `doctor`/`preflight` report each kit's `needs`.
   Tests: `test_planner` recorded replies for plan-3; `test_wizard`, `test_topic` unchanged.
   **As built (step 7)**, where it differs from the text above:
   - `kitCore` is the workflow holding the kit snapshot. The planner, the architect's division, triage and the `needs-plan.md` packet list
     the kits of that snapshot (`describeKit`, one wording for all of them). Off, the rendered prompts are byte for byte as before
     (`tests/data/planner/golden/`). The planner upgrades a `plan-2` reply to `plan-3` under the kit core.
   - Two manifest fields replace the tests of a harness name: `planRules` (which check of a plan's own scaffold applies; `plan_scaffold`)
     and `planBrief` (what such a plan must supply). `web/app@1` also claims "web", "website", "page" and "frontend".
   - `plan-3` needs no project harness. Without the kit core a plan of a kit with no harness is refused ("has no project harness"); with
     it the kit must be in the snapshot. `triage` picks such a kit when the request uses more of its `requestWords` than of any other's.
   - A kit whose starting files hold no `index.html` is a library to the `node-test` runner: its delivery is the whole suite and the
     report, with no page to serve.
   - The plan checks, the division, the mock worker and planner, governance, the CLI backend and `workflow.cpp` read the kit and the
     fixtures; the harness registry is asked only where the kit core is off. `kit_snapshot` (L2) is the one reader of the snapshot.
     `facts`, `claimsTask`, `knownGateKind` and `harnessNames` are gone from `harness.hpp`; `cppClaimsTask` and `pyClaimsTask` stay until step 9 (`test_platforms` holds them).
   - `test_project_kit`'s handoff case now expects the `plan-3` packet; `test_project` still expects `plan-2`.
   - `test_executors` runs a data-only kit (a user directory: no harness, no fixture) through the daemon with a scripted engine.
8. **Replay, rule decision, speed.** `kit replay` (recorded and observe modes); run it over the corpus of 7.4 (observe mode needs
   node and Chrome; one replay at a time, never during a real run); record the rule table and timings; set the chosen
   `testerRule` in the kits; delete `SUB0SQUAD_TESTER_GATE`; land the speed techniques of section 10 and re-measure against F1.
   Tests: `test_judge` replays the fixture slice under all rules; a reuse case and a stub-run case in `test_kit_gate`.
   **As built (step 8)**, where it differs from the text above:
   - The rule was `share-70` in every kit until loop core step 9 (now `intent`) ([tester rule record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)).
   - `SUB0SQUAD_TESTER_GATE` is gone from the kit core only: the harness gates read it until step 9 deletes them, so `justified` stays held
     by `test_platforms` there (its kit core run sets the kit's rule in the workflow's snapshot).
   - `kit replay` takes the old verdict from `gate.txt` alone. Recorded mode reads the gate's command records in the run store; attempts
     without a `gate.txt` are counted, not judged.
   - On a tester's run every `waitFor` is capped at 1 s, an explicit `timeout` too: the slow suites asked for 5 s.
   - The precheck stays one process per file: `node --check` costs about 10 ms here, and one process would reword what the mends read.
   - The kept C++ build is `nodes/<id>/ws/{tree,build}`: a mirror of the attempt's sources, so CMake is configured once; a removed source
     discards the build, and a second gate of the item at once builds in its own workspace.
   - The web developer median misses F1 ([tester rule record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)).
9. **Flip, delete, extend.** `kitCore` becomes the only path: remove the field and flag; planner writes only `plan-3`; `plan-2`
   refused with "plan-2 is retired: write plan-3 with \"kit\""; rewrite the 17 fixtures; delete every file and verb in section 12;
   `kit:integrate` in the processes; `--drive 1` replaces `SUB0SQUAD_WEB_DRIVE`; update [components.md](components.md), the status
   table row "Three project harnesses", [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md),
   [tool-box.md](tool-box.md). Then add `registry/kits/web/library@1/` **with no C++ change** and a scripted fixture with a
   `web/app@1` root and a `web/library@1` node that runs end to end with zero model calls. Grep guards in `test_kit`: no
   `"web-static"`, `"cpp-cmake"`, `"py-unittest"`, `findHarness`, `exitJson.find("\"code\":` in `src/`. Full tier green on Linux; Windows follows in its own session. Do not tag without the owner asking.
   **As built (step 9)**, where it differs from the text above:
   - Parity was green on the whole tier before its test was deleted. `test_kit_cases` keeps its scripted cases and assertions, run
     once; the scenarios, the end-to-end runs and the README path are held by `test_scenarios`, `test_e2e` and `test_readme`. The
     `<name>_kit` second runs are gone.
   - A verdict names a JavaScript failure by file and line, without the column the harness gate printed.
   - `gate_records` (L2) holds what the gates and agents both record (provenance, deliverables), moved out of `harness_common`.
   - A plan's kit is always checked against the workflow's snapshot, and a plan with no scaffold of its own starts from the default
     fixture's `stubs/`, and its workers are told of them by that fixture's `brief.md` after the kit's brief (`workerBrief`); the `cpp/app`
     and `py/app` briefs describe only what the kits ship ([prompt review](../proving/prompt-review.md)). `cpp/app` builds a program named `app`; `py/app` finds the package that has a `__main__.py`.
   - `blueprint NAME` stays: it prints a fixture's plan. `kit list` and `kit show ID` are added.
   - The scripted end to end proof of `web/library@1` is the fixture `text-stats-web`, in `test_kit_cases`: a `web/app@1` root with
     a library node, one injected defect, one retry, delivery checked, no model calls.
   - Recorded planner replies still in `plan-2` form are refused, as any `plan-2` is.

## 14. Risks for the implementer

- **The calculator moves out of the kits (step 2, 4.3).** Fixtures and `test_platforms` may assert `calc_cli` or `512`; they move with
  the fixture's given acceptance test, never back into a kit.
- **`node --test` and `NODE_OPTIONS`:** confirm on the installed Node that test subprocesses inherit `NODE_OPTIONS`; if not, pass
  `--import` in `execArgv` and say so here.
- **One browser per process** must not leak state between tests: a fresh browser context per `openPage`, closed in `page.close()`.
- **Reuse of observations** must key on content, never on paths or times; a flaky browser test reused once is acceptable only because
  the self-check and gate ran on identical bytes.
- **Host safety:** one build at a time at `-j2`; observe-mode replay starts browsers and compilers, so never during a real run; the
  shared engine on port 8092 is not touched by anything here.
- Not in this increment (found while measuring, owner to route): run 8's nine `llm-architect` jobs all failed in 0 s with "only http://
  URLs are supported" because the hosted adapter path was handed to a completion client; division and re-architecture never ran.
