#pragma once
/// @file test_report.hpp
/// What a runner saw, and the one TAP parser for every runner (docs/architecture/kit-core.md). Pure: text in, data out.

#include "sub0squad/failure_class.hpp"

#include <chrono>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// One located finding a worker can act on.
struct Diagnostic
{
    FailureClass cls = FailureClass::testFailure;
    std::string file;
    int line = 0, column = 0;
    std::string test;     ///< the test's name, when the finding is a test
    std::string message, expected, actual;
    std::string hint;     ///< one next step in plain words
};

/// How one test ended.
enum class TestOutcome { passed, failed, skipped, todo };

/// How the last line of a browser helper's failure begins (tests/helpers/browser.mjs, `pageLine`): the address, `page errors: `, the console, the scripts loaded
/// and what the elements it is about hold. A test's message keeps the line whole, after the lines the failure itself takes.
inline constexpr std::string_view kPageLine = "the page: ";

/// What one page a test opened was given from the workspace, as the helper's server recorded it (tests/helpers/browser.mjs, `S0Q_SERVED`).
struct ServedPage
{
    std::string test;                       ///< the test file that opened it
    std::vector<std::string> files;         ///< the workspace files it was given, in order; a page of the test's own (`html`) is no file and not among them
    bool operator==(const ServedPage&) const = default;
};

/// One test as the runner reported it, leaf or parent.
struct TestResult
{
    std::string name, parent;               ///< parent: "" for a top-level test
    int number = 0;                         ///< the runner's number among its siblings (`not ok 3 - name`)
    bool leaf = true;                       ///< no subtests, or a parent that failed of its own (a hook); a suite is never a leaf
    TestOutcome outcome = TestOutcome::passed;
    std::string message, expected, actual;  ///< the assertion's own text and values, clipped to 300 / 120 characters (a line diff: 2000; its page line, `kPageLine`, is kept beside it)
    std::string file;                       ///< workspace-relative, from the runner's location
    int line = 0;
    std::chrono::milliseconds took{};
    bool infra = false;                     ///< the failure message starts with "S0Q-INFRA:" (a helper's infrastructure fault)
    std::vector<ServedPage> served;         ///< a failed test's own pages, known when it was run by itself (kit_gate.cpp); else only the run's are
};

/// What one run of a runner saw. Plain data: written to and read from `observation.json`, so a judgement can be replayed.
struct RunReport
{
    std::vector<TestResult> tests;          ///< every test, leaves and parents, in report order
    std::vector<Diagnostic> loadErrors;     ///< a test file that failed before any test ran (import, syntax, top-level throw)
    std::vector<Diagnostic> buildErrors;    ///< a build that failed (C++), with located diagnostics
    std::optional<Diagnostic> infra;        ///< the run could not happen (tool missing, browser failed to start)
    bool complete = true;                   ///< the report reached its own summary; false after a crash, a kill or no output
    std::string note;                       ///< the end of the raw output of an incomplete report
    bool timedOut = false;
    std::string slowest;                    ///< the test running when time ran out, if known
    std::vector<ServedPage> served;         ///< every page the run opened
    std::string rawId;                      ///< content id of the raw output in the run store's bodies
    std::chrono::milliseconds took{};

    [[nodiscard]] int leafCount() const;    ///< leaf tests that ran (passed or failed); skipped and todo tests did not
    [[nodiscard]] int leafFailed() const;
    [[nodiscard]] std::vector<const TestResult*> leaves() const;  ///< every leaf, whatever its outcome
};

/// Parse TAP 13/14 as written by `node --test --test-reporter=tap`, the C++ kit's `tests/helpers/main.cpp` and the Python kit's
/// `tests/helpers/tap.py`: nesting by indentation, YAML diagnostic blocks. A test file that fails while loading becomes a `loadErrors`
/// entry, not a test. Locations are made relative to `root` (the workspace the run used); without it, to the last `tests/` or `src/`.
/// The caller sets `timedOut`, `rawId` and `took`. `pointFiles`, when given, is the file of each test point in order (`Program::pointFiles`): a test
/// with no location of its own is in that file.
[[nodiscard]] RunReport parseTap(std::string_view output, std::string_view root = {}, std::span<const std::string> pointFiles = {});

[[nodiscard]] std::string toJson(const RunReport& report);
[[nodiscard]] std::expected<RunReport, std::string> runReportFromJson(std::string_view text);

/// What a run did with the test file `file`, in a few words: how many of its tests passed or failed, that it did not load, or that it did not run.
[[nodiscard]] std::string testFileReading(const RunReport& run, const std::string& file);

}  // namespace sub0squad
