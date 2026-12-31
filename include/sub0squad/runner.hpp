#pragma once
/// @file runner.hpp
/// A runner is one kind of check (docs/architecture/kit-core.md section 3.4): `node-test`, `ctest`, `unittest`. Built in, registered by the composition
/// root, stateless: every input is in the request, so the same runner serves every kit that names it. It starts programs (through runTree) and reports
/// what they did; it judges nothing and writes no verdict.
///
/// Each question has two answers. `check` and `execute` give what the programs wrote; `precheck` and `run` give the same as data (Diagnostic,
/// RunReport). The old harnesses word their messages from the first, kit_gate judges the second, and the programs are started in one place.

#include "sub0squad/surface.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/test_report.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

/// A workspace a runner works in: the root, and the directory for its own temporary files.
struct GateWorkspace
{
    std::filesystem::path root;
    std::filesystem::path scratch;  ///< empty: `<root>/.s0q`

    [[nodiscard]] std::filesystem::path scratchDir() const { return scratch.empty() ? root / ".s0q" : scratch; }
};

/// The scratch directory of a workspace while one piece of work uses it: made if it is not there, and removed again only if this object made it, so a
/// caller that holds one of its own keeps it across several runner calls.
class ScratchDir
{
public:
    explicit ScratchDir(const GateWorkspace& ws);
    ~ScratchDir();
    ScratchDir(const ScratchDir&) = delete;
    ScratchDir& operator=(const ScratchDir&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    bool made_ = false;
};

/// A directory of its own for a check that belongs to no attempt (a plan's scaffold, a page): under the job's run directory, else the state
/// directory, never the system's temporary one. It goes, with what was made on the way to it, when this object does.
class CheckDirectory
{
public:
    CheckDirectory();
    ~CheckDirectory();
    CheckDirectory(const CheckDirectory&) = delete;
    CheckDirectory& operator=(const CheckDirectory&) = delete;
    [[nodiscard]] const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::vector<std::filesystem::path> parents_;  ///< made for it, deepest first
};

/// What a runner is asked to do. A limit of zero means "only the deadline".
struct RunRequest
{
    const KitManifest* kit = nullptr;
    GateWorkspace ws;
    std::vector<std::string> tests;                 ///< workspace-relative test files
    std::filesystem::path keep{};                   ///< a directory kept between the attempts of one item, where a runner may keep what it can reuse (ctest: a
                                                    ///< mirror of the sources and their build, so CMake configures once); empty: nothing is kept
    Deadline deadline{std::chrono::hours(1)};       ///< all of the work; no program outlives it
    std::chrono::milliseconds perTest{30'000};      ///< one test (`ctest`: one test executable, the smallest thing that can be limited)
    std::chrono::milliseconds perStep{0};           ///< one build, or one run of the tests of a file or a suite
    std::chrono::milliseconds perCheck{0};          ///< one cheap check: the syntax of a file, a delivery check, a program's start
    bool network = false;                           ///< false: the network guard is installed (node-test)
    bool startProgram = true;                       ///< delivery: start the built program with no arguments (ctest)
    bool drive = false;                             ///< delivery: drive what the kit delivers to a person (surface.hpp) and report what was seen
    bool stubRun = false;                           ///< the tests run against stubs, where a wait is mostly for what never comes (node-test: shorter waits)
    std::string only{};                             ///< node-test: run only the tests of this name, so that one is seen apart from what others leave behind
    std::vector<AcceptanceRun> acceptance;          ///< delivery: runs of the program that must pass, after the tests
    std::function<void(std::string_view)> onPhase;  ///< told as delivery goes from one phase to the next; may be empty
    std::filesystem::path browserCoverage{};       ///< optional per-test record of modules exercised by Chrome
};

/// The per-test limit for a run that has `run` left: half of it, at most 30 s (docs/architecture/kit-core.md section 9), at least 1 s.
[[nodiscard]] std::chrono::milliseconds perTestLimit(const Deadline& run);
/// The deadline of one program of `req`: `limit` (zero: none), and never past the request's own.
[[nodiscard]] Deadline within(const RunRequest& req, std::chrono::milliseconds limit);
/// The program to start for the host tool `tool` (hostTool), or `name` when it is not found, so that starting it says what is missing.
[[nodiscard]] std::string programFor(std::string_view tool, std::string_view name);
/// Environment that makes a compiler keep its temporary files in `dir`.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> temporaryFilesIn(const std::filesystem::path& dir);
/// The files `tests/*<suffix>` under `root`, sorted, workspace-relative.
[[nodiscard]] std::vector<std::string> testFilesIn(const std::filesystem::path& root, std::string_view suffix);
/// The sum of the `# pass N` summary lines of TAP output.
[[nodiscard]] int passedInSummary(std::string_view output);

/// A compiler's output in brief: each `error:` line with the source line and caret under it, and each unresolved symbol, at most `maxErrors`
/// (runner_ctest.cpp).
[[nodiscard]] std::string compilerExcerpt(const std::string& output, int maxErrors);

/// What one cheap check found in one file.
struct CheckFault
{
    std::string file;                  ///< workspace-relative
    int script = 0;                    ///< a page: which inline script, from 1; else 0
    std::string output;                ///< everything the tool wrote
    std::string excerpt;               ///< the lines of it that say what is wrong
    std::vector<Diagnostic> findings;  ///< the same, located; never empty
};

/// One program a runner started for tests or a delivery check.
struct Program
{
    std::string name;                       ///< what it is: a test file, a test executable, "tests", "serve", "assemble", "drive", "start"
    std::string file;                       ///< the one test file it ran, when it ran one
    ProcResult proc;
    std::optional<Diagnostic> noReport;     ///< what to say when it gave no complete report and time had not run out
    /// The file of each test point of its TAP, in order, when the runner could learn them: node's TAP gives a location only for a test that failed, so a
    /// file whose tests all passed read as one where no test ran (calc-haiku-9). Given to parseTap.
    std::vector<std::string> pointFiles{};
    std::vector<ServedPage> served{};       ///< what the pages its tests opened were given
};

/// What a build and test run did.
struct Execution
{
    std::string buildLog;                   ///< why the build failed, as a worker reads it; empty when it did not
    std::vector<Diagnostic> buildErrors;    ///< the same, located
    bool buildTimedOut = false;
    std::vector<Program> programs;          ///< the tests, in the order run
    std::optional<Diagnostic> infra;        ///< a tool was missing, so this says nothing about the code
};

/// The report of an execution in the workspace `root`: every program's TAP parsed by parseTap and merged. A test whose TAP names no file is in the one its
/// program ran (calc-haiku-qt-3: 74 tests passed and every module read "no test ran"). A program that exited non-zero with no
/// failed test, or ended without a report, becomes a `loadErrors` entry.
[[nodiscard]] RunReport reportOf(const Execution& done, const std::filesystem::path& root);

/// One entry of `deliverables.json` (`deliverables-1`).
struct DeliverableEntry
{
    std::string id, kind, title, path, open, run;  ///< `run` may be empty
};

/// What delivery did: the entries and report sections that are the kit's own, and what each program wrote.
struct Delivery
{
    bool ok = false;
    std::string failed;                     ///< the step that stopped it: "build", "serve", "assemble", or a Program's name
    std::vector<Diagnostic> problems;
    std::vector<DeliverableEntry> items;    ///< only when ok
    std::string verification, runIt;        ///< report sections, markdown; only when ok
    std::string warning;                    ///< delivered all the same, for example a page that must be served
    std::string buildLog;                   ///< why the build failed
    std::filesystem::path executable;       ///< the program the build made (ctest); empty when the project has none
    std::vector<Program> programs;          ///< every program run, in order
    std::string capture;                    ///< what the started program printed
    std::string evidencePath{};             ///< optional product-relative evidence manifest covering the delivery bundle
    std::string driven;                     ///< what was seen when the page was driven
    int passed = 0;                         ///< tests passed
    bool sanitized = false;                 ///< built with AddressSanitizer and UBSan

    /// The program called `name`, or nullptr.
    [[nodiscard]] const Program* program(std::string_view name) const;
};

/// The acceptance runs of `req` over `program` (the words that start the delivered program; empty: there is none), after the tests. Each is recorded in
/// `delivery.programs`; a capture run fills `delivery.capture`. False, with `failed` and `problems` set, at the first that does not pass.
[[nodiscard]] bool runAcceptance(const RunRequest& req, std::vector<std::string> program, Delivery& delivery);

/// One kind of check.
class IRunner
{
public:
    virtual ~IRunner() = default;

    [[nodiscard]] virtual std::string_view id() const = 0;
    /// The host tools this runner itself needs, whatever a kit says.
    [[nodiscard]] virtual std::span<const std::string_view> tools() const = 0;
    /// Whether a previous observation can serve a fresh workspace with identical source bytes.
    [[nodiscard]] virtual bool reusesObservations() const { return true; }
    /// The cheapest check of those of `files` the runner can judge (parse a script, compile one unit). `partial`: a file still written in sections
    /// (unused-code warnings off).
    [[nodiscard]] virtual std::vector<CheckFault> check(const RunRequest& req, std::span<const std::string> files, bool partial) const = 0;
    /// The faults of a check as a worker reads them, in the language's own words, one passage per file.
    [[nodiscard]] virtual std::string faultText(std::span<const CheckFault> faults) const = 0;
    /// What faultText ends with when a commit is refused: that no test could run.
    [[nodiscard]] virtual std::string_view faultSummary() const = 0;
    /// Whether `units`, the source files of a plan's own stubs under `req.ws.root`, link into one program: "" when they do or when the language has no
    /// link step, else what the linker said, in brief.
    [[nodiscard]] virtual std::string linkFault(const RunRequest& req, std::span<const std::string> units) const { (void)req; (void)units; return {}; }
    /// Build what the tests need and run them.
    [[nodiscard]] virtual Execution execute(const RunRequest& req) const = 0;
    /// Integration: every test of `req.tests` over the merged project in `req.ws.root`, then the kit's delivery checks. Stops at the first failure.
    [[nodiscard]] virtual Delivery deliver(const RunRequest& req) const = 0;

    /// The tools of `kit.needs` and of this runner that the host lacks (`toolMissing`); empty when all are there.
    [[nodiscard]] std::vector<Diagnostic> probe(const KitManifest& kit) const;
    /// check(), as findings.
    [[nodiscard]] std::vector<Diagnostic> precheck(const RunRequest& req, std::span<const std::string> files, bool partial) const;
    /// What a commit check says about `faults`: faultText then faultSummary; "" when there are none.
    [[nodiscard]] std::string checkText(std::span<const CheckFault> faults) const;
    /// execute(), as a report.
    [[nodiscard]] RunReport run(const RunRequest& req) const;
};

/// Add a runner; a second one with a registered id is dropped. Start-up only, before threads.
void registerRunner(std::unique_ptr<IRunner> runner);
[[nodiscard]] const IRunner* findRunner(std::string_view id);
/// Register the built-in runners. Harmless to call again.
void registerBuiltinRunners();

[[nodiscard]] std::unique_ptr<IRunner> makeNodeRunner();      ///< runner_node.cpp

/// The fields a journey's `expect` may hold in the Node drive, each with its shape (`list`, `boolean`, `number`): the one statement of what the drive reads.
/// The drive refuses any other field or shape by name; validator/journey-steps.md names exactly these (test_runner_node holds the two together).
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& journeyExpectFields();
/// The same of the window drive (window_drive.cpp).
[[nodiscard]] const std::vector<std::pair<std::string, std::string>>& windowExpectFields();
/// One action a journey step may name, and the fields it needs, each with its shape: `string` (not empty), `number`, `array`, `value` (anything but null).
/// A field written `a|b` is any one of them.
struct JourneyAction
{
    std::string name;
    std::vector<std::pair<std::string, std::string>> needs;
};
/// The actions the drive of a surface does: the one statement of them. Both drives refuse a step by it, validation refuses to write one, and
/// validator/journey-steps.md names exactly these.
[[nodiscard]] const std::vector<JourneyAction>& journeyActions(Surface::Kind surface);
[[nodiscard]] std::unique_ptr<IRunner> makeCtestRunner();     ///< runner_ctest.cpp
[[nodiscard]] std::unique_ptr<IRunner> makeUnittestRunner();  ///< runner_unittest.cpp
[[nodiscard]] std::unique_ptr<IRunner> makeMeshRunner();      ///< runner_mesh.cpp

}  // namespace sub0squad
