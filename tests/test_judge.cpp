// The judgement as a pure function (docs/architecture/kit-core.md section 7): the one TAP parser, every row of the order table, the
// recorded gates of one real-browser run (tests/data/gate-replay), and the old gate's own fixtures, judged with the meaning of its exit code.
#include "check.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/test_source.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <sstream>

using namespace sub0squad;

namespace {

std::string slurp(const std::filesystem::path& p)
{
    std::ifstream in(p, std::ios::binary);
    CHECK(in.good());
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::filesystem::path data(const std::string& rel) { return std::filesystem::path{SUB0SQUAD_TEST_DATA} / rel; }

/// A report of `total` top-level tests of which the first `failing` fail with `message`.
RunReport report(int total, int failing, const std::string& message = "1 !== 2")
{
    std::string tap = "TAP version 13\n";
    for (int i = 1; i <= total; ++i) {
        if (i > failing) tap += std::format("ok {} - t{}\n", i, i);
        else tap += std::format("not ok {} - t{}\n  ---\n  error: '{}'\n  expected: 2\n  actual: 1\n  location: '/ws/tests/a.test.mjs:{}:1'\n  ...\n", i, i, message, i);
    }
    tap += std::format("1..{}\n# tests {}\n# pass {}\n# fail {}\n", total, total, total - failing, failing);
    return parseTap(tap, "/ws");
}

GateObservation seenAs(Role role, RunReport run, int minTests = 1)
{
    GateObservation seen;
    seen.item = "item";
    seen.role = role;
    seen.minTests = minTests;
    seen.run = std::move(run);
    return seen;
}

Diagnostic found(std::string message, std::string file = "src/a.cpp", int line = 3, FailureClass cls = FailureClass::compileError)
{
    Diagnostic d;
    d.cls = cls;
    d.message = std::move(message);
    d.file = std::move(file);
    d.line = line;
    return d;
}

/// Judge, hold the invariants every verdict has (X1: a failing verdict says what and where, and one next step), and check its JSON round trip.
Verdict judged(const GateObservation& seen, const JudgeRules& rules = {})
{
    const Verdict v = judge(seen, rules);
    CHECK_EQ(v.rules, rules.id());
    CHECK_EQ(judge(seen, rules).forWorker, v.forWorker);   // pure
    if (v.outcome == Outcome::pass) {
        CHECK(v.forWorker.starts_with("GATE PASS: "));
        CHECK(v.findings.empty());
    } else {
        CHECK(!v.findings.empty());
        for (const auto& f : v.findings) CHECK(!f.message.empty() && !f.hint.empty());
        CHECK(v.forWorker.starts_with(v.outcome == Outcome::infra ? "GATE NOT RUN: " : "GATE FAIL: "));
        CHECK(v.forWorker.contains("\nNext: ") && v.forWorker.ends_with("\n"));
        CHECK((v.outcome == Outcome::infra) == (failureCategory(v.cls) == FailureCategory::harness));
    }
    const auto back = verdictFromJson(toJson(v));
    CHECK(back.has_value());
    if (back) {
        CHECK_EQ(toJson(*back), toJson(v));
        CHECK(back->outcome == v.outcome && back->findings.size() == v.findings.size());
    }
    return v;
}

void expect(const Verdict& v, FailureClass cls, const char* file, int line)
{
    if (v.outcome == Outcome::pass || v.cls != cls)
        std::fprintf(stderr, "%s:%d: expected %s, judged:\n%s", file, line, std::string{toString(cls)}.c_str(), v.forWorker.c_str());
    CHECK(v.outcome != Outcome::pass && v.cls == cls);
}
#define EXPECT_CLASS(v, cls) expect((v), FailureClass::cls, __FILE__, __LINE__)
#define EXPECT_PASS(v) do { const Verdict passed_ = (v); if (passed_.outcome != Outcome::pass) std::fprintf(stderr, "%s:%d: %s", __FILE__, __LINE__, passed_.forWorker.c_str()); CHECK(passed_.outcome == Outcome::pass); } while (0)

// ---- the parser ------------------------------------------------------------------------------------------------------------------

void parserReadsNode()
{
    const std::string tap = R"TAP(TAP version 13
# Subtest: suite
    # Subtest: a
    not ok 1 - a
      ---
      duration_ms: 0
      type: 'test'
      location: '/ws/tests/m.test.mjs:3:77'
      failureType: 'cancelledByParent'
      error: 'test did not finish before its parent and was cancelled'
      ...
    1..1
not ok 1 - suite
  ---
  duration_ms: 0.49
  type: 'suite'
  location: '/ws/tests/m.test.mjs:3:1'
  error: 'hook broke'
  ...
# Subtest: skipped one
ok 2 - skipped one # SKIP no
  ---
  duration_ms: 0.1
  type: 'test'
  ...
not ok 3 - todo one # TODO
  ---
  error: 'not yet'
  ...
# Subtest: parent
    # Subtest: kid \# 1
    ok 1 - kid \# 1
      ---
      duration_ms: 12.6
      ...
    # Subtest: kid 2
    not ok 2 - kid 2
      ---
      location: 'file:///ws/tests/m.test.mjs:6:74'
      error: |-
        Expected values to be strictly deep-equal:
        + actual - expected

          {
        +   a: 1,
      expected:
        a: 2
      actual:
        a: 1
        b:
          0: 1
      ...
    1..2
not ok 4 - parent
  ---
  error: '1 subtest failed'
  ...
# Subtest: empty suite
ok 5 - empty suite
  ---
  type: 'suite'
  ...
1..5
# tests 6
# pass 2
# fail 3
)TAP";
    const RunReport r = parseTap(tap, "/ws");
    CHECK(r.complete && r.loadErrors.empty() && !r.infra);
    CHECK_EQ(r.tests.size(), 8u);
    CHECK_EQ(r.leafCount(), 3);    // a, kid # 1, kid 2: suites, parents, skipped and todo do not count
    CHECK_EQ(r.leafFailed(), 2);   // a, kid 2
    CHECK_EQ(r.leaves().size(), 5u);
    const auto named = [&](const std::string& name) { return *std::ranges::find(r.tests, name, &TestResult::name); };
    CHECK_EQ(named("a").parent, std::string{"suite"});
    CHECK(named("a").message.starts_with("hook broke"));   // the reason, not only "cancelled"
    CHECK(!named("suite").leaf && !named("parent").leaf && !named("empty suite").leaf);
    CHECK_EQ(named("kid # 1").parent, std::string{"parent"});
    CHECK_EQ(named("kid # 1").took.count(), 13);
    CHECK_EQ(named("kid 2").file, std::string{"tests/m.test.mjs"});
    CHECK_EQ(named("kid 2").line, 6);
    CHECK_EQ(named("kid 2").number, 2);
    CHECK_EQ(named("kid 2").expected, std::string{"a: 2"});
    CHECK_EQ(named("kid 2").actual, std::string{"a: 1; b:; 0: 1"});
    CHECK_EQ(named("kid 2").message, std::string{"Expected values to be strictly deep-equal: | + actual - expected | { | +   a: 1,"});
    CHECK(named("skipped one").outcome == TestOutcome::skipped && named("todo one").outcome == TestOutcome::todo);
    CHECK_EQ(failingTestNames(r), (std::vector<std::string>{"parent > kid 2", "suite > a"}));

    // A hook that breaks a suite with no failed child is itself a failure.
    const RunReport hook = parseTap("not ok 1 - s\n  ---\n  type: 'suite'\n  error: 'after hook broke'\n  ...\n1..1\n# tests 0\n");
    CHECK_EQ(hook.leafFailed(), 1);

    // It round-trips.
    const auto back = runReportFromJson(toJson(r));
    CHECK(back.has_value());
    if (back) CHECK_EQ(toJson(*back), toJson(r));
    CHECK(!runReportFromJson("{}").has_value() && !runReportFromJson("no").has_value());
}

void parserReadsLoadFailures()
{
    const auto failedFile = [](const std::string& comments) {
        return "TAP version 13\n" + comments +
               "# Node.js v26.0.0\n# Subtest: tests/x.test.mjs\nnot ok 1 - tests/x.test.mjs\n  ---\n  type: 'test'\n  location: '/ws/tests/x.test.mjs:1:1'\n  exitCode: 1\n"
               "  signal: ~\n  error: 'test failed'\n  ...\n1..1\n# tests 1\n# pass 0\n# fail 1\n";
    };
    const RunReport missing = parseTap(failedFile("# file:///ws/tests/x.test.mjs:2\n# import { nope } from '../src/m.js';\n#          ^^^^\n"
                                                  "# SyntaxError: The requested module '../src/m.js' does not provide an export named 'nope'\n"
                                                  "#     at async ModuleJob.run (node:internal/modules/esm/module_job:561:5)\n"), "/ws");
    CHECK(missing.tests.empty());   // never counted as a test
    CHECK_EQ(missing.leafCount(), 0);
    CHECK_EQ(missing.loadErrors.size(), 1u);
    CHECK_EQ(missing.loadErrors[0].file, std::string{"tests/x.test.mjs"});
    CHECK_EQ(missing.loadErrors[0].line, 2);
    CHECK(missing.loadErrors[0].message.starts_with("SyntaxError: The requested module"));

    // The place is where the error is, not the test file that imported it.
    const RunReport thrown = parseTap(failedFile("# file:///ws/src/m.js:7\n# throw new Error('boom at top');\n#       ^\n# Error: boom at top\n"), "/ws");
    CHECK_EQ(thrown.loadErrors[0].file, std::string{"src/m.js"});
    CHECK_EQ(thrown.loadErrors[0].line, 7);
    CHECK_EQ(thrown.loadErrors[0].test, std::string{"tests/x.test.mjs"});
    CHECK_EQ(thrown.loadErrors[0].message, std::string{"Error: boom at top"});

    const RunReport noModule = parseTap(failedFile("# node:internal/modules/esm/resolve:241\n#     throw new ERR_MODULE_NOT_FOUND(\n#           ^\n"
                                                   "# Error [ERR_MODULE_NOT_FOUND]: Cannot find module '/ws/src/gone.js' imported from /ws/tests/x.test.mjs\n"
                                                   "#     at finalizeResolution (node:internal/modules/esm/resolve:241:11)\n#   url: 'file:///ws/src/gone.js'\n# }\n"), "/ws");
    CHECK_EQ(noModule.loadErrors[0].file, std::string{"tests/x.test.mjs"});
    CHECK(noModule.loadErrors[0].message.contains("Cannot find module"));

    const RunReport helper = parseTap(failedFile("# Error: S0Q-INFRA: no Chrome or Chromium found\n"), "/ws");
    CHECK(helper.infra.has_value());

    // Python: a file that fails while loading prints a traceback and no TAP.
    const RunReport python = parseTap("Traceback (most recent call last):\n  File \"/ws/tests/eval_test.py\", line 2, in <module>\n    from calc.engine import evaluate\n"
                                      "ImportError: cannot import name 'evaluate' from 'calc.engine'\n", "/ws");
    CHECK(!python.complete && python.tests.empty() && python.note.contains("cannot import name"));
    CHECK(!parseTap("").complete);
    // A crash after some results: what ran is kept, and the report is not complete.
    const RunReport crashed = parseTap("TAP version 13\nok 1 - one\n# Subtest: two\n");
    CHECK(!crashed.complete && crashed.tests.size() == 1 && crashed.slowest == "two");
}

void parserReadsOtherRunners()
{
    // The C++ runner: no column, an unquoted error on one line; a multi-line CHECK_EQ is laid out before it is clipped.
    const std::string want(200, 'a');
    const RunReport cpp = parseTap("TAP version 13\nnot ok 1 - screen\n  ---\n  error: CHECK_EQ failed: frame(1) is " + want + "\\nxx\\n but want is " + want +
                                   "\\nxy\\n\n  location: '/build/ws/tests/eval.test.cpp:51'\n  ...\nok 2 - other\n1..2\n# tests 2\n# pass 1\n# fail 1\n");
    CHECK_EQ(cpp.leafCount(), 2);
    CHECK_EQ(cpp.tests[0].file, std::string{"tests/eval.test.cpp"});   // without a root: from the last tests/
    CHECK_EQ(cpp.tests[0].line, 51);
    CHECK(cpp.tests[0].message.starts_with("CHECK_EQ failed\n  the code gave:\n"));
    CHECK(cpp.tests[0].message.contains("first difference: line 2, column 2"));
    // The Python runner: Class.method names, a workspace-relative location.
    const RunReport py = parseTap("TAP version 13\nnot ok 1 - Eval.test_add\n  ---\n  error: AssertionError: 1 != 2\n  expected: 2\n  actual: 1\n"
                                  "  location: 'tests/eval_test.py:9'\n  ...\n1..1\n# tests 1\n# pass 0\n# fail 1\n");
    CHECK_EQ(py.tests[0].name, std::string{"Eval.test_add"});
    CHECK_EQ(py.tests[0].expected, std::string{"2"});
    CHECK_EQ(py.tests[0].line, 9);
    // A Windows location.
    const RunReport windows = parseTap("not ok 1 - w\n  ---\n  location: 'D:\\\\a\\\\ws\\\\tests\\\\w.test.mjs:4:2'\n  ...\n", "D:\\a\\ws");
    CHECK_EQ(windows.tests[0].file, std::string{"tests/w.test.mjs"});
    // Values are clipped.
    const RunReport longText = parseTap("not ok 1 - l\n  ---\n  error: '" + std::string(900, 'e') + "'\n  actual: '" + std::string(900, 'v') + "'\n  ...\n");
    CHECK_EQ(longText.tests[0].message.size(), 300u);
    CHECK_EQ(longText.tests[0].actual.size(), 120u);
}

// ---- every row of the order table (7.1) -------------------------------------------------------------------------------------------

void everyRow()
{
    {   // 1: scope first, whatever else was seen
        GateObservation seen = seenAs(Role::code, report(3, 3));
        seen.scope = {found("'x.js' is outside the item's editable files (src/a.js...)", "x.js", 0, FailureClass::scopeViolation)};
        seen.unacceptedSections = {"evaluate"};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, scopeViolation);
        CHECK(v.forWorker.starts_with("GATE FAIL: 'x.js' is outside"));
        seen.scope = {found("expected file 'src/a.js' is missing or empty", "src/a.js", 0, FailureClass::formatError)};
        EXPECT_CLASS(judged(seen), formatError);
    }
    {   // 2: a section never accepted is the first cause of whatever failed; a gate that passes is not refused for it
        GateObservation seen = seenAs(Role::code, report(12, 1));
        seen.unacceptedSections = {"evaluate", "tokenize"};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, unacceptedSection);
        CHECK(v.forWorker.starts_with("GATE FAIL: FIRST CAUSE: never accepted: evaluate, tokenize (a stub stands in its place"));
        CHECK(v.forWorker.contains("1 of 12 tests failed") && v.findings.size() == 2);
        seen.run = report(3, 0);
        EXPECT_PASS(judged(seen));
    }
    {   // The page a browser helper names is kept whole beside a long failure, and only its errors are read as what went wrong. A stub it was served from an
        // item not built before this one is said to be one (calc-haiku-full-6: thirty attempts to make a stub page pass): by what the server
        // delivered, however the failure is worded (calc-haiku-full-8: the test's own assert hid the page).
        const std::string page = "the page: /index.html; page errors: none; console: a timeout, is not a function; scripts loaded: /src/app-main.js; #out holds \"timed out\"";
        const std::string wait = "not true within 5000 ms: " + std::string(600, 'x');
        const auto failedWith = [](const std::string& message) {
            return parseTap("not ok 1 - shows\n  ---\n  error: |-\n    " + message + "\n  location: '/ws/tests/a.test.mjs:1:1'\n  ...\n1..1\n# tests 1\n# pass 0\n# fail 1\n", "/ws");
        };
        GateObservation seen = seenAs(Role::code, failedWith(wait + "\n    " + page));
        CHECK(seen.run->tests.at(0).message.ends_with(" | " + page) && seen.run->tests.at(0).message.size() < 400 + page.size());
        CHECK(!judged(seen).forWorker.contains("scaffold's stub"));
        seen.files = {"src/mine.js"};
        seen.others = {{"index.html", "dev-app-page", true}, {"src/app-main.js", "dev-app-main", true}, {"src/app-mai", "dev-x", true}, {"src/other.js", "dev-other", true}, {"src/done.js", "dev-done"}};
        CHECK(!judged(seen).forWorker.contains("scaffold's stub"));   // the wording alone says nothing
        seen.run->served = {{"tests/a.test.mjs", {"index.html", "src/app-main.js", "src/done.js"}}, {"tests/b.test.mjs", {"src/other.js"}}};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, testFailure);
        CHECK(v.forWorker.contains(page) && v.forWorker.contains("The index.html these tests were served is still the scaffold's stub") && v.forWorker.contains("'dev-app-page' writes it"));
        CHECK(v.forWorker.contains("'dev-app-main' writes it") && !v.forWorker.contains("dev-other") && !v.forWorker.contains("dev-x"));
        // The test on its own opened that page and was given nothing of the item's: no work of its can pass it, and none is charged.
        const auto servedAlone = [&](std::vector<ServedPage> pages) {
            seen.run = failedWith("1 !== 2");
            seen.run->tests.at(0).served = std::move(pages);
            return judged(seen);
        };
        const Verdict stub = servedAlone({{"tests/a.test.mjs", {"index.html", "src/app-main.js"}}});
        EXPECT_CLASS(stub, outsideReach);
        CHECK(stub.outcome == Outcome::fail && !burnsTaskAttempt(stub.cls) && stub.outside && !stub.outside->shared);
        CHECK(stub.outside && stub.outside->files == std::vector<std::string>{"index.html"} && stub.outside->writers == std::vector<std::string>{"dev-app-page"});
        CHECK(stub.forWorker.contains("written by 'dev-app-page'") && stub.forWorker.contains("1 !== 2"));
        EXPECT_CLASS(servedAlone({{"tests/a.test.mjs", {"index.html", "src/mine.js"}}}), testFailure);                                              // it loads the item's code
        EXPECT_CLASS(servedAlone({{"tests/a.test.mjs", {"index.html"}}, {"tests/a.test.mjs", {"src/done.js"}}}), testFailure);                      // a page of the test's own
        EXPECT_CLASS(servedAlone({}), testFailure);
        seen.role = Role::tests;   // tests written first meet stubs: that is not the plan's fault
        seen.run->tests.at(0).served = {{"tests/a.test.mjs", {"index.html"}}};
        CHECK(!judged(seen).outside);
    }
    {   // A test that asks what nobody can do is its writer's to change, not the item's, when nothing else failed (calc-haiku-full-18: a comma typed into a number field).
        RunReport run = report(3, 1, "S0Q-MISUSE: page.fill: the number field #a keeps \"15\" of \"1,5\": no one can type that text into it");
        for (auto& t : run.tests) t.file = "tests/view.test.mjs";
        GateObservation seen = seenAs(Role::code, run);
        seen.files = {"src/view.js"};
        seen.others = {{"tests/view.test.mjs", "test-view"}};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, outsideReach);
        CHECK(!burnsTaskAttempt(v.cls) && v.outside && v.outside->check && v.outside->files == std::vector<std::string>{"tests/view.test.mjs"} && v.outside->writers == std::vector<std::string>{"test-view"});
        CHECK(v.forWorker.contains(" tests failed") && v.forWorker.contains("The tests have to change."));
        CHECK(v.outside && outsideReachFromJson(toJson(*v.outside)) == *v.outside);
        seen.others[0].writer.clear();   // nobody to send it to: as before
        CHECK(!judged(seen).outside);
        seen.others[0].writer = "test-view";
        seen.run->tests.front().outcome = TestOutcome::failed;   // another failure that may be the item's: as before
        seen.run->tests.front().message = "1 !== 2";
        CHECK(!judged(seen).outside);
    }
    {   // An error in a file the item does not write is the plan's when that file fails without the item too (calc-haiku-qt-2: 18 passes charged for a header the
        // scaffold included and nobody supplied).
        GateObservation seen = seenAs(Role::tests, RunReport{});
        seen.files = {"tests/calc_test.cpp"};
        seen.others = {{"src/panel.cpp", "dev-panel", true}, {"include/wiring.hpp", ""}, {"src/calc.cpp", "dev-calc", true}};
        seen.run->buildErrors = {found("panel.hpp: No such file or directory", "src/panel.cpp"), found("panel.hpp: No such file or directory", "include/wiring.hpp")};
        CHECK(errorsInOthers(seen) == (std::vector<std::string>{"src/panel.cpp", "include/wiring.hpp"}));
        EXPECT_CLASS(judged(seen), compileError);   // not shown to be broken by itself: a header of the item's may break it
        seen.others[0].broken = true;
        seen.others[0].uses = {"dev-calc"};
        seen.unacceptedSections = {"x"};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, outsideReach);
        CHECK(v.outside && v.outside->shared && v.outside->files == std::vector<std::string>{"src/panel.cpp"} && v.outside->uses == std::vector<std::string>{"dev-calc"});
        CHECK(v.forWorker.contains("panel.hpp: No such file or directory") && v.forWorker.contains("no attempt is charged"));
        seen.run->buildErrors.push_back(found("expected ';'", "tests/calc_test.cpp"));   // the item has an error of its own to mend
        CHECK(errorsInOthers(seen).empty());
        CHECK(!judged(seen).outside);
        seen.run->buildErrors.clear();
        CHECK(errorsInOthers(seen).empty());
    }
    {   // 3: an infrastructure fault is never a test failure, and never spends an attempt
        const Verdict v = judged(seenAs(Role::code, report(3, 1, "S0Q-INFRA: no Chrome or Chromium found")));
        EXPECT_CLASS(v, toolMissing);
        CHECK(v.outcome == Outcome::infra && !burnsTaskAttempt(v.cls) && !v.forWorker.contains("tests failed"));
        CHECK_EQ(v.findings[0].test, std::string{"t1"});
        EXPECT_CLASS(judged(seenAs(Role::tests, report(3, 1, "S0Q-INFRA: the browser did not start"))), harnessDefect);
        RunReport run;
        run.infra = found("cmake is not on this host", {}, 0, FailureClass::toolMissing);
        GateObservation seen = seenAs(Role::code, run);
        seen.unacceptedSections = {"evaluate"};
        EXPECT_CLASS(judged(seen), toolMissing);
        GateObservation probe;
        probe.precheck = {found("python3 is not on this host", {}, 0, FailureClass::toolMissing)};
        EXPECT_CLASS(judged(probe), toolMissing);
        EXPECT_CLASS(judged(GateObservation{}), harnessDefect);   // nothing observed at all
        JudgeRules odd;
        odd.testRule = "vibes";
        EXPECT_CLASS(judged(seenAs(Role::tests, report(3, 3)), odd), harnessDefect);
    }
    {   // 4: the precheck
        GateObservation seen;
        seen.precheck = {found("missing terminating \" character", "src/calc.cpp", 9), found("'evaluate' was not declared in this scope", "src/calc.cpp", 30)};
        const Verdict v = judged(seen);   // the FIRST error decides: an unterminated literal is not an interface gap
        EXPECT_CLASS(v, compileError);
        CHECK(v.forWorker.starts_with("GATE FAIL: does not compile: src/calc.cpp\n  src/calc.cpp:9: error: missing terminating"));
        CHECK(v.findings[0].file == "src/calc.cpp" && v.findings[0].line == 9);
        std::swap(seen.precheck[0], seen.precheck[1]);
        seen.importedNames = {"tests/eval.test.cpp imports evaluate from calc.hpp"};
        const Verdict gap = judged(seen);
        EXPECT_CLASS(gap, interfaceGap);
        CHECK(gap.forWorker.starts_with("GATE FAIL: INTERFACE MISMATCH: does not compile"));
        CHECK(gap.forWorker.contains("The tests need these names") && gap.forWorker.contains("imports evaluate from calc.hpp"));
    }
    {   // the entry's live page failing in the browser is said as that, not as a compile error
        GateObservation seen;
        seen.precheck = {found("unreachable/dead modules: src/a.js\nThe Chrome drive reports:\ndrive: errors: 0", "index.html", 0, FailureClass::testFailure)};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, testFailure);
        CHECK(v.forWorker.starts_with("GATE FAIL: the page fails in the browser: unreachable/dead modules: src/a.js\nThe Chrome drive") && !v.forWorker.contains("does not compile"));
        // with the count of its tests, by which the drafts of an item are ranked: none failed (calc-haiku-full-9: a draft that failed one was taken for better)
        seen.run = report(2, 0);
        const Verdict counted = judged(seen);
        CHECK(counted.forWorker.starts_with("GATE FAIL: 0 of 2 tests failed, but the page fails in the browser: unreachable") && (gateTestCounts(counted.forWorker) == std::pair{0, 2}));
    }
    {   // 5: a build that failed
        RunReport run;
        run.buildErrors = {found("undefined reference to `calc::evaluate()'", "tests/eval.test.cpp", 5)};
        EXPECT_CLASS(judged(seenAs(Role::code, run)), interfaceGap);
        run.buildErrors = {found("expected ';' before '}' token")};
        const Verdict v = judged(seenAs(Role::code, run));
        EXPECT_CLASS(v, compileError);
        CHECK(v.forWorker.starts_with("GATE FAIL: the build failed: src/a.cpp\n"));
    }
    {   // 6: a file that fails while loading is a load error, never "1 test"
        RunReport run;
        run.loadErrors = {found("Error: boom at top", "tests/x.test.mjs", 2, FailureClass::testFailure)};
        const Verdict tester = judged(seenAs(Role::tests, run, 3));
        EXPECT_CLASS(tester, formatError);
        CHECK(tester.forWorker.contains("tests/x.test.mjs:2: error: Error: boom at top") && !tester.forWorker.contains("test(s) ran"));
        EXPECT_CLASS(judged(seenAs(Role::code, run, 3)), testFailure);
        run.loadErrors = {found("SyntaxError: Unexpected end of input", "src/m.js", 2)};
        EXPECT_CLASS(judged(seenAs(Role::code, run)), compileError);
        run.loadErrors = {found("SyntaxError: The requested module '../src/m.js' does not provide an export named 'nope'", "tests/x.test.mjs", 2)};
        EXPECT_CLASS(judged(seenAs(Role::code, run)), interfaceGap);
        EXPECT_CLASS(judged(seenAs(Role::tests, run)), interfaceGap);   // a tester cannot add an export to a stub either
        run.loadErrors = {found("ImportError: cannot import name 'x'", "src/m.py", 2)};
        run.loadErrors[0].test = "tests/error_test.py";   // a file name that says "error" does not hide the gap
        EXPECT_CLASS(judged(seenAs(Role::code, run)), interfaceGap);
        // A report that never reached its summary.
        const Verdict crashed = judged(seenAs(Role::code, parseTap("Segmentation fault\n")));
        EXPECT_CLASS(crashed, testFailure);
        CHECK(crashed.forWorker.contains("ended before it reported a result") && crashed.forWorker.contains("Segmentation fault"));
        CHECK(!crashed.forWorker.contains("failed while loading"));
    }
    {   // 7: time ran out
        RunReport run = parseTap("TAP version 13\n# Subtest: waits for ever\n");
        run.timedOut = true;
        const Verdict v = judged(seenAs(Role::code, run));
        EXPECT_CLASS(v, testFailure);
        CHECK(v.forWorker.contains("time ran out in waits for ever") && v.forWorker.contains("loop or a wait that never ends"));
        CHECK_EQ(v.findings[0].test, std::string{"waits for ever"});
    }
    {   // 7: a suite whose tests kept finishing is too slow, not hung (emberwake dev-app-index: 31 of 35 browser tests in 110 s)
        RunReport run = report(31, 0);
        for (auto& t : run.tests) t.took = std::chrono::milliseconds{3400};
        run.took = std::chrono::milliseconds{109500};
        run.complete = false;
        run.timedOut = true;
        run.slowest = "app integration";
        GateObservation developer = seenAs(Role::code, run);
        developer.declaredTests = 35;
        const Verdict given = judged(developer);
        EXPECT_CLASS(given, testFailure);
        CHECK(given.forWorker.contains("31 of 35 tests ran in 110 s, about 3.4 s each") && given.forWorker.contains("raise a CONCERN"));
        CHECK(!given.forWorker.contains("loop or a wait that never ends"));
        const Verdict author = judged(seenAs(Role::tests, run));
        CHECK(author.forWorker.contains("31 tests ran in 110 s") && author.forWorker.contains("share it"));
        // A real hang: the same tests, and then nothing for longer than any test took.
        run.took = std::chrono::milliseconds{160000};
        const std::string hung = judged(seenAs(Role::code, run)).forWorker;
        CHECK(hung.contains("time ran out in app integration") && hung.contains("loop or a wait that never ends"));
        CHECK(hung.contains("measured: 31 test(s) had finished when the time ran out after 160 s"));
        RunReport building;
        building.timedOut = true;
        building.slowest = "the build";
        const std::string slow = judged(seenAs(Role::code, building)).forWorker;
        CHECK(slow.contains("the build did not finish") && !slow.contains("loop or a wait"));
        // A test that its own limit ended hung, however the rest went.
        run.took = std::chrono::milliseconds{109500};
        run.tests.front().outcome = TestOutcome::failed;
        run.tests.front().message = "test timed out after 30000ms";
        CHECK(judged(seenAs(Role::code, run)).forWorker.contains("loop or a wait that never ends"));
        CHECK_EQ(declaredTestCount("test('a', f);\n  it('b', f)\n  await t.test('c', f)\nsplit.test(x)\n// test('no')\ndef test_d():\n"), std::size_t{4});
    }
    {   // 8: fewer tests than required
        const Verdict tester = judged(seenAs(Role::tests, report(1, 1), 3));
        EXPECT_CLASS(tester, formatError);
        CHECK(tester.forWorker.starts_with("GATE FAIL: only 1 test(s) ran, at least 3 are required\nyou wrote: t1\n"));
        CHECK(tester.forWorker.contains("write 3 separate tests, one `test()` call"));
        EXPECT_CLASS(judged(seenAs(Role::code, report(2, 0), 3)), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::tests, report(1, 1, "ImportError: cannot import name x"), 3)), interfaceGap);
        JudgeRules none;
        none.defaultMinTests = 0;
        EXPECT_CLASS(judged(seenAs(Role::tests, report(0, 0), 0), none), formatError);   // no tests never passes
        JudgeRules three;
        three.defaultMinTests = 3;
        EXPECT_CLASS(judged(seenAs(Role::code, report(2, 0), 0), three), testFailure);   // the item gives none
        EXPECT_PASS(judged(seenAs(Role::code, report(2, 0), 2), three));
        // A parent with three subtests is three, unless the rules say only top-level tests count.
        const RunReport nested = parseTap("    ok 1 - a\n    ok 2 - b\n    ok 3 - c\nok 1 - parent\n1..1\n# tests 4\n");
        EXPECT_PASS(judged(seenAs(Role::code, nested, 3)));
        JudgeRules top;
        top.countSubtests = false;
        EXPECT_CLASS(judged(seenAs(Role::code, nested, 3), top), testFailure);
    }
    {   // 9: a tests node's tests are judged by what each says it is for (the only rule): with no intent a test is `new` and must fail by an assertion on the stub
        // some pass on the stub, enough fail there: accepted, the idle ones on record
        const Verdict partly = judged(seenAs(Role::tests, report(10, 6), 3));
        EXPECT_PASS(partly);
        CHECK_EQ(partly.unproven.size(), 4u);
        CHECK_EQ(partly.unproven[0], std::string{"t7"});
        CHECK_EQ(partly.forWorker, std::string{"GATE PASS: item attempt 1 (10 tests, 6 failing against stubs where expected, 4 unproven: they pass before the change)\nUnproven:\n- t7\n- t8\n- t9\n- t10\n"});
        // fewer fail there than the node's minimum: refused, naming the ones that prove nothing
        const Verdict refused = judged(seenAs(Role::tests, report(10, 2), 3));
        EXPECT_CLASS(refused, intentMismatch);
        CHECK(refused.forWorker.starts_with("GATE FAIL: 8 of 10 tests do not do what their intent says\n- t3: no comment says its intent, so it counts as `new`, but it passes on the stub"));
        CHECK(refused.forWorker.contains("`intent: guard: <reason>`") && refused.forWorker.contains("- t10: "));
        CHECK_EQ(refused.findings.size(), 8u);
        CHECK_EQ(refused.findings[0].test, std::string{"t3"});
        const Verdict accepted = judged(seenAs(Role::tests, report(10, 10)));
        EXPECT_PASS(accepted);
        CHECK_EQ(accepted.forWorker, std::string{"GATE PASS: item attempt 1 (10 tests, 10 failing against stubs where expected)\n"});
        // a suite that passes wholly on the stub is refused, a guard that says why lets a test stay
        EXPECT_CLASS(judged(seenAs(Role::tests, report(10, 0))), intentMismatch);
        GateObservation seen = seenAs(Role::tests, report(10, 5));
        seen.testSources = {"// intent: guard: a constant\ntest('t6', () => {});\n// intent: guard: shape\ntest('t7', f);\n\n// intent: guard: x\ntest('t8', f);\n"
                            "// intent: guard: y\ntest('t9', f);\n// intent: guard: z\ntest('t10', f);\n"};
        EXPECT_PASS(judged(seen));
        EXPECT_CLASS(judged(seenAs(Role::tests, report(2, 2), 3)), formatError);   // the minimum is checked before the intents
        CHECK(!describeRules(JudgeRules{}).contains("passes on stub:") && !describeRules(JudgeRules{}).contains("70 %"));
    }
    {   // 10 to 13: the developer's failures
        const auto after = [](RunReport run, std::vector<std::string> before, bool sameFiles) {
            GateObservation seen = seenAs(Role::code, std::move(run));
            seen.attempt = 2;
            seen.previous = GateObservation::Previous{std::move(before), sameFiles};
            return seen;
        };
        const std::vector<std::string> two = {"t2", "t1"};
        const Verdict again = judged(after(report(5, 2), two, false));
        EXPECT_CLASS(again, sameFailures);
        CHECK(again.forWorker.starts_with("GATE FAIL: 2 of 5 tests failed\n") && again.forWorker.contains("they may be wrong"));
        EXPECT_CLASS(judged(after(report(5, 2), {"t1", "t3"}, false)), testFailure);   // other tests
        EXPECT_CLASS(judged(after(report(4, 1), {"t1"}, false)), nearPass);            // too few tests to suspect them, but one failure of four is near
        EXPECT_CLASS(judged(after(report(5, 3), {"t1", "t2", "t3"}, false)), testFailure);   // too many of them failing
        EXPECT_CLASS(judged(after(report(16, 1), {"t1"}, true)), stuckNearPass);
        EXPECT_CLASS(judged(after(report(16, 1), {}, false)), nearPass);
        EXPECT_CLASS(judged(seenAs(Role::code, report(20, 3))), nearPass);
        EXPECT_CLASS(judged(seenAs(Role::code, report(20, 4))), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::code, report(9, 1))), nearPass);            // a small suite's one failure is repaired, not divided
        EXPECT_CLASS(judged(seenAs(Role::code, report(9, 2))), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::code, report(2, 1))), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::compose, report(20, 1))), nearPass);
        const Verdict plain = judged(seenAs(Role::code, report(9, 8)));
        CHECK(plain.forWorker.contains("FAIL 1 - t1: 1 !== 2\n  the test expected 2 but the code gave 1 (a.test.mjs:1)\n"));
        CHECK(plain.forWorker.contains("(and 2 more failing)") && !plain.forWorker.contains("FAIL 7 - "));
        CHECK_EQ(plain.findings.size(), 8u);   // the file holds every one
        CHECK(plain.findings[0].file == "tests/a.test.mjs" && plain.findings[0].line == 1 && plain.findings[0].expected == "2");
        {   // a helper called wrongly is the test's own fault, though against stubs a failure is what was expected
            const Verdict misused = judged(seenAs(Role::tests, report(3, 3, "Error: S0Q-MISUSE: add(tag, props) takes a tag first")));
            CHECK(misused.cls == FailureClass::formatError && misused.outcome != Outcome::pass);
        }
        {   // however many failed before it, and it says which test and where (calc-haiku-full-21: only the first six were read, so three passes were accepted)
            RunReport run = report(9, 9);
            run.tests.back().message = "S0Q-MISUSE: page.fill: no one can type that text into it";
            const Verdict misused = judged(seenAs(Role::tests, run));
            CHECK(misused.cls == FailureClass::formatError && misused.outcome != Outcome::pass);
            CHECK(misused.findings.size() == 1 && misused.findings[0].test == run.tests.back().name && misused.findings[0].file == "tests/a.test.mjs");
            CHECK(misused.forWorker.contains(run.tests.back().name) && !misused.forWorker.contains("t1:"));
        }
        {   // a method missing on a value of the test's own is a failing test; on something the tests import, a gap
            auto seen = seenAs(Role::code, report(20, 1, "TypeError: input.removeAttribute is not a function"));
            seen.importedNames = {"tests/a.test.mjs imports { wallpaper, showResult } from ../src/a.js"};
            CHECK(judged(seen).cls != FailureClass::interfaceGap);
            seen.run = report(20, 1, "TypeError: wallpaper.setPreset is not a function");
            CHECK(judged(seen).cls == FailureClass::interfaceGap);
        }
        const Verdict gap = judged(seenAs(Role::code, report(20, 1, "TypeError: wallpaper.setPreset is not a function")));
        EXPECT_CLASS(gap, interfaceGap);   // as before the kits: a missing name goes up a scope even in a near pass
    }
    {   // 14
        EXPECT_PASS(judged(seenAs(Role::code, report(3, 0))));
        EXPECT_PASS(judged(seenAs(Role::compose, report(3, 0))));
    }
}

void rulesAreDescribed()
{
    {   // setting failing tests aside never leaves a statement unchecked
        const std::vector<std::string> sources{"// covers: a1\ntest(\"one\", () => {});\n// covers: a1, a2\ntest(\"two\", () => {});\n// covers: a3\ntest(\"three\", () => {});\n"};
        CHECK(onlyCoveredBy(sources, {"one"}).empty());
        CHECK_EQ(onlyCoveredBy(sources, {"two"}), (std::vector<std::string>{"a2"}));
        CHECK_EQ(onlyCoveredBy(sources, {"one", "two"}), (std::vector<std::string>{"a1", "a2"}));
    }
    const std::string text = describeRules(JudgeRules{});
    CHECK(text.starts_with("- Tester gate: ") && text.contains("\n- Developer gate: ") && text.ends_with("\n"));
    CHECK(text.contains("`intent: guard: <reason>`") && text.contains("One failing test of at least 3, or at most 15 % failing"));
    JudgeRules other;
    other.nearPassMinTests = 12;
    CHECK(describeRules(other).contains("of at least 12,"));
    CHECK(!verdictFromJson("{}").has_value());
    CHECK(!verdictFromJson(R"J({"schema":"verdict-1","outcome":"maybe"})J").has_value());
}

// ---- the recorded run (docs/architecture/kit-core.md 7.4) -------------------------------------------------------------------------

struct Recorded
{
    GateObservation seen;
    std::string oldGate;
};

Recorded recorded(const std::string& name, Role role, const std::string& testFile = {})
{
    Recorded r;
    r.seen.item = name.substr(0, name.rfind('-'));
    r.seen.attempt = name.back() - '0';
    r.seen.role = role;
    r.seen.minTests = 3;
    r.seen.run = parseTap(slurp(data("gate-replay/" + name + "/run.tap")), "/ws");
    if (!testFile.empty()) r.seen.testSources = {slurp(data("gate-replay/" + name + "/" + testFile))};
    r.oldGate = slurp(data("gate-replay/" + name + "/gate.txt"));
    return r;
}

void recordedRun()
{
    {   // the recorded suites under the one rule
        const JudgeRules rules;
        {   // one test() where three are needed, and the blank-canvas check misread
            const Recorded r = recorded("test-wallpaper-a1", Role::tests, "wallpaper.test.mjs");
            const Verdict v = judged(r.seen, rules);
            EXPECT_CLASS(v, formatError);
            CHECK(v.forWorker.starts_with("GATE FAIL: only 1 test(s) ran, at least 3 are required\n"));
            CHECK(v.forWorker.contains("you wrote: procedural wallpaper renders animated visuals on a canvas\n"));
            CHECK(v.forWorker.contains("the test expected 0 but the code gave 1 (wallpaper.test.mjs:7)"));
            CHECK(r.oldGate.starts_with("GATE FAIL: only 1 test(s) ran"));
        }
        {   // a suite of seven of which one rightly passes on the stub
            Recorded r = recorded("test-gta-game-a1", Role::tests, "gta-game.test.mjs");
            r.seen.ownTests = {"tests/gta-game.test.mjs"};
            {
                // as the model wrote it that test passes on the stub and says nothing of why: it is on record as proving nothing
                const Verdict plain = judged(r.seen, rules);
                EXPECT_PASS(plain);
                CHECK(plain.unproven.size() == 1 && plain.unproven[0].starts_with("destroy() cleans up canvas and resources"));
                // with the line the rule asks for it is accepted, with the line the recorded gate gave
                std::string source = r.seen.testSources.front();
                const auto at = source.find("  test('destroy() cleans up canvas");
                CHECK(at != std::string::npos);
                source.insert(at, "  // intent: guard: destroy() of a stub that created nothing is already a clean no-op\n");
                r.seen.testSources = {source};
                const Verdict annotated = judged(r.seen, rules);
                EXPECT_PASS(annotated);
                CHECK_EQ(annotated.forWorker, r.oldGate);
            }
        }
        {   // one failure of seven
            const Recorded r = recorded("dev-gta-game-a2", Role::code);
            const Verdict v = judged(r.seen, rules);
            EXPECT_CLASS(v, nearPass);
            CHECK(v.tests == 7 && v.failed == 1);
            CHECK(v.forWorker.starts_with("GATE FAIL: 1 of 7 tests failed\nFAIL 1 - loads without errors and renders a 3D city scene: Canvas should render non-blank 3D scene | 139 !== 0\n"));
            CHECK(v.forWorker.contains("the test expected 0 but the code gave 139 (gta-game.test.mjs:32)"));
            CHECK(v.findings[0].file == "tests/gta-game.test.mjs" && v.findings[0].line == 32 && v.findings[0].expected == "0" && v.findings[0].actual == "139");
            CHECK(r.oldGate.starts_with("GATE FAIL: 1 of 7 tests failed\n"));
        }
        {
            const Recorded r = recorded("dev-utility-apps-a1", Role::code);
            const Verdict v = judged(r.seen, rules);
            EXPECT_CLASS(v, nearPass);
            CHECK(v.tests == 3 && v.failed == 1);
            CHECK(v.forWorker.contains("FAIL 1 - File Manager renders with expandable folders: Clicking a .folder should expand it\n"));
            CHECK(r.oldGate.starts_with("GATE FAIL: 1 of 3 tests failed\n"));
        }
    }
}

// ---- the old gate's fixtures: the judge's class is what the old exit code meant ----------------------------------------------------

/// The compiler findings of a recorded gate text (`  file:line:column: error: message`, or a linker's line).
std::vector<Diagnostic> compilerFindings(const std::string& gate)
{
    std::vector<Diagnostic> out;
    std::istringstream in(gate);
    for (std::string line; std::getline(in, line);) {
        if (const auto at = line.find("undefined reference to"); at != std::string::npos) { out.push_back(found(line.substr(at), {}, 0)); continue; }
        const auto error = line.find(": error: ");
        if (error == std::string::npos) continue;
        const std::string place = line.substr(2, error - 2);
        const auto column = place.rfind(':');
        const auto row = column == std::string::npos || column == 0 ? std::string::npos : place.rfind(':', column - 1);
        if (row == std::string::npos) continue;   // "collect2: error: ld returned 1" says nothing
        Diagnostic d = found(line.substr(error + 9), place.substr(0, row), std::stoi(place.substr(row + 1)));
        d.column = std::stoi(place.substr(column + 1));
        out.push_back(std::move(d));
    }
    return out;
}

/// The counts of a recorded "N of M tests failed" gate text.
GateObservation countsOf(const std::string& file)
{
    const std::string gate = slurp(data("mends/" + file));
    int failed = 0, total = 0;
    CHECK(std::sscanf(gate.c_str(), "GATE FAIL: %d of %d tests failed", &failed, &total) == 2);
    return seenAs(Role::code, report(total, failed, "unexpected exception: Unexpected characters"));
}

void oldFixtures()
{
    // Compile and link failures: exit 1, or 6 when a name is missing between modules. The verdict's text still matches the same mend.
    const struct { const char* file; FailureClass cls; } compiles[] = {
        {"never-defined.txt", FailureClass::compileError},       {"unused-but-set.txt", FailureClass::compileError},
        {"undefined-reference.txt", FailureClass::interfaceGap}, {"undefined-member.txt", FailureClass::interfaceGap},
    };
    for (const auto& c : compiles) {
        const std::string gate = slurp(data(std::string{"mends/"} + c.file));
        GateObservation seen;
        seen.precheck = compilerFindings(gate);
        CHECK(!seen.precheck.empty());
        const Verdict v = judged(seen);
        CHECK(v.cls == c.cls);
        const auto was = matchMend(builtinMends(), gate);
        const auto now = matchMend(builtinMends(), v.forWorker);
        CHECK(was.has_value() && now.has_value());
        if (was && now) CHECK(now->name == was->name && now->symbol == was->symbol);
    }
    // Counts: 2 of 22 (near-pass.txt) was a near pass (exit 3), 4 of 17 (tests-failed.txt) an ordinary failure (exit 1).
    EXPECT_CLASS(judged(countsOf("tests-failed.txt")), testFailure);
    EXPECT_CLASS(judged(countsOf("near-pass.txt")), nearPass);
    // test_nearpass: 1 of 16 (exit 3), and the same files again (exit 7).
    EXPECT_CLASS(judged(seenAs(Role::code, report(16, 1))), nearPass);
    GateObservation stuck = seenAs(Role::code, report(16, 1));
    stuck.previous = GateObservation::Previous{{"t1"}, true};
    EXPECT_CLASS(judged(stuck), stuckNearPass);
    // test_thrash: a section never accepted, and the build fails on the code it left unused (exit 8).
    GateObservation thrash;
    thrash.precheck = {found("'double f()' defined but not used [-Werror=unused-function]", "src/calc.cpp", 4)};
    thrash.unacceptedSections = {"evaluate"};
    EXPECT_CLASS(judged(thrash), unacceptedSection);
    // test_platforms: the web and Python interface gaps (exit 6) reach the judge as a file that fails to load.
    for (const char* error : {"SyntaxError: The requested module '../src/calc.js' does not provide an export named 'evaluate'",
                              "ImportError: cannot import name 'evaluate' from 'calc.engine'"}) {
        RunReport run;
        run.loadErrors = {found(error, "tests/eval.test.mjs", 2)};
        EXPECT_CLASS(judged(seenAs(Role::code, run, 8)), interfaceGap);
    }
    // ... a tester's 4 of 12 failing on the stub: refused when the node needs more than four that fail, else accepted with the eight on record.
    GateObservation vacuous = seenAs(Role::tests, report(12, 4), 6);
    EXPECT_CLASS(judged(vacuous), intentMismatch);
    vacuous.minTests = 4;
    CHECK_EQ(judged(vacuous).unproven.size(), 8u);
    // ... and an edit outside the allowlist (exit 1).
    GateObservation stray;
    stray.scope = {found("'stray.txt' is outside the item's editable files (src/main.cpp...)", "stray.txt", 0, FailureClass::scopeViolation)};
    EXPECT_CLASS(judged(stray), scopeViolation);
}


// ---- the test-intent rule (docs/architecture/loop-core.md section 5.7) ------------------------------------------------------------

/// One test of a hand-built run.
struct Spec
{
    std::string name;
    bool passes = false;
    std::string message = "1 !== 2";
    std::string file = "tests/a.test.mjs";
    bool skipped = false;
};

/// A report of `specs`, each with the location of its file.
RunReport suiteOf(const std::vector<Spec>& specs)
{
    std::string tap = "TAP version 13\n";
    int n = 0, ran = 0, failed = 0;
    for (const auto& t : specs) {
        ++n;
        const std::string where = std::format("  location: '/ws/{}:{}:1'\n", t.file, n);
        if (t.skipped) tap += std::format("ok {} - {} # SKIP not yet\n  ---\n{}  ...\n", n, t.name, where);
        else if (t.passes) { tap += std::format("ok {} - {}\n  ---\n{}  ...\n", n, t.name, where); ++ran; }
        else { tap += std::format("not ok {} - {}\n  ---\n  error: '{}'\n  expected: 2\n  actual: 1\n{}  ...\n", n, t.name, t.message, where); ++ran; ++failed; }
    }
    tap += std::format("1..{}\n# tests {}\n# pass {}\n# fail {}\n", n, ran, ran - failed, failed);
    return parseTap(tap, "/ws");
}

/// `count` tests t1..tN of which the first `failing` fail.
std::vector<Spec> tests(int count, int failing)
{
    std::vector<Spec> out;
    for (int i = 1; i <= count; ++i) out.push_back({std::format("t{}", i), i > failing});
    return out;
}

/// The text of a test file that declares each test under the comment lines given for it ("" for none).
std::string sourceOf(const std::vector<std::pair<std::string, std::string>>& declared)
{
    std::string out;
    for (const auto& [name, comment] : declared) out += (comment.empty() ? "" : comment + "\n") + std::format("test('{}', () => {{}});\n", name);
    return out;
}

JudgeRules intentRules()
{
    JudgeRules rules;
    return rules;
}

/// What the gate gives the judge: `own` are the files this node wrote (none: it wrote no test).
GateObservation intentSeen(Role role, RunReport run, const std::vector<std::pair<std::string, std::string>>& declared, std::vector<std::string> own = {"tests/a.test.mjs"})
{
    GateObservation seen = seenAs(role, std::move(run));
    seen.ownTests = std::move(own);
    seen.testSources = {sourceOf(declared)};
    return seen;
}

void intentComments()
{
    const std::string source =
        "// intent: guard: the stub already returns an empty list   covers: a2\ntest('empty', f);\n"
        "/* intent: fix */\ntest('fixed', f);\n"
        "# intent: preserve covers: a1, R3\n    def test_kept(self):\n"
        "// intent: new\n// covers: a4\ntest('two lines', f);\n"
        "// intent: fix\n\ntest('after a blank', f);\n"
        "// intent: fix\n// b\n// c\n// d\ntest('long comment', f);\n"
        "// intent: fix\nconst x = 1;\ntest('apart', f);\n"
        "test('bare', f);\n"
        "// intent: guard\ntest('no reason', f);\n"
        "// intent: maybe\ntest('unknown', f);\n"
        "// covers: a1, banana\ntest('bad id', f);\n"
        "// intent: fix\ntest('t10', f);\ntest('t1', f);\n"
        "test('in the body', async () => {\n  // intent: guard: empty on a stub too\n  f();\n});\n"
        "// intent: fix\ntest(\n  'on the next line', f);\n"
        "# intent: fix\n@skipIf(x)\ndef decorated(self):\n"
        "# intent: fix\n    def test_add(self):\n";
    const auto intents = intentsOf({source}, {"empty", "fixed", "test_kept", "two lines", "after a blank", "long comment", "in the body", "on the next line", "decorated", "apart", "bare", "no reason", "unknown", "bad id", "t1",
                                              "Eval.test_add", "missing"});
    CHECK_EQ(intents.size(), std::size_t{13});
    const auto at = [&](const char* name) { return intents.at(name); };
    CHECK(at("empty").kind == IntentKind::guard && at("empty").reason == "the stub already returns an empty list" && at("empty").covers == std::vector<std::string>{"a2"});
    CHECK(at("empty").problem.empty());
    CHECK(at("fixed").kind == IntentKind::fix && at("fixed").covers.empty());
    CHECK(at("test_kept").kind == IntentKind::preserve && (at("test_kept").covers == std::vector<std::string>{"a1", "R3"}));
    CHECK(at("two lines").kind == IntentKind::fresh && at("two lines").covers == std::vector<std::string>{"a4"});
    CHECK(at("after a blank").kind == IntentKind::fix);   // blank lines between the comment and the test do not matter
    CHECK(at("Eval.test_add").kind == IntentKind::fix);   // a runner's `Class.method` is the method the source declares
    // where models write it: the whole block above, a decorator between, a title on its own line, the first lines of the body (calc-haiku-12)
    CHECK(at("long comment").kind == IntentKind::fix && at("decorated").kind == IntentKind::fix && at("on the next line").kind == IntentKind::fix);
    CHECK(at("in the body").kind == IntentKind::guard && at("in the body").reason == "empty on a stub too");
    for (const char* none : {"apart", "bare", "t1", "missing"}) CHECK(!intents.contains(none));   // a line of code ends the comment
    CHECK(at("no reason").problem.contains("`intent: guard: <reason>`"));
    CHECK(at("unknown").problem.contains("`intent: maybe` is not an intent"));
    CHECK(at("bad id").problem.contains("`covers: banana`"));
    CHECK_EQ(std::string{toString(IntentKind::fresh)} + std::string{toString(IntentKind::guard)}, std::string{"newguard"});
}

void intentRule()
{
    const JudgeRules rules = intentRules();
    const auto refusedWith = [&](const Verdict& v, const std::string& part) {
        EXPECT_CLASS(v, intentMismatch);
        CHECK(failureCategory(v.cls) == FailureCategory::task && burnsTaskAttempt(v.cls));
        if (!v.forWorker.contains(part)) std::fprintf(stderr, "expected \"%s\" in:\n%s", part.c_str(), v.forWorker.c_str());
        CHECK(v.forWorker.contains(part));
    };

    {   // a tests node: against the stub, a test with no intent is `new` and must fail by an assertion
        EXPECT_PASS(judged(intentSeen(Role::tests, suiteOf(tests(10, 10)), {}), rules));
        GateObservation vacuous = intentSeen(Role::tests, suiteOf(tests(10, 7)), {});
        vacuous.minTests = 3;
        CHECK_EQ(judged(vacuous, rules).unproven.size(), std::size_t{3});
        // a statement covered only by tests that pass there is not shown, however many others fail
        GateObservation hollow = vacuous;
        hollow.testSources = {sourceOf({{"t1", "// covers: a1"}, {"t8", "// covers: a2"}})};
        refusedWith(judged(hollow, rules), "no test covering a2 fails there");
        vacuous.minTests = 8;
        const Verdict v = judged(vacuous, rules);
        refusedWith(v, "GATE FAIL: 3 of 10 tests do not do what their intent says\n- t8: no comment says its intent, so it counts as `new`, but it passes on the stub, so it does not test the new behaviour\n");
        CHECK(v.forWorker.contains("- t10: ") && v.forWorker.contains("\nNext: make each test do what its intent says"));
        CHECK_EQ(v.findings.size(), std::size_t{3});
        CHECK(v.findings[0].test == "t8" && v.findings[0].file == "tests/a.test.mjs" && v.findings[0].line == 8);
        CHECK(v.findings[0].hint.contains("a `new` test must fail before the change; if it rightly passes, write `intent: guard: <reason>`"));
        CHECK_EQ(v.failed, 7);
        CHECK_EQ(v.rules, rules.id());

        // each passing test says why, and the suite is accepted with the line it always had
        GateObservation guarded = vacuous;
        guarded.testSources = {sourceOf({{"t8", "// intent: guard: the stub is already empty"}, {"t9", "# intent: preserve"}, {"t10", "/* intent: guard: a constant */"}})};
        const Verdict ok = judged(guarded, rules);
        EXPECT_PASS(ok);
        CHECK_EQ(ok.forWorker, std::string{"GATE PASS: item attempt 1 (10 tests, 7 failing against stubs where expected)\n"});
    }
    {   // every intent against every outcome on the stub: `fix` and `new` fail by an assertion, `preserve` passes, `guard` is either
        const std::vector<Spec> run = {{"fails", false}, {"passes", true}, {"crashes", false, "test timed out after 5000 ms"}, {"cut", false, "Segmentation fault"}};
        const auto judgedAs = [&](const char* intent) {
            std::vector<std::pair<std::string, std::string>> declared;
            for (const auto& t : run) declared.emplace_back(t.name, std::string{"// intent: "} + intent);
            GateObservation seen = intentSeen(Role::tests, suiteOf(run), declared);
            seen.minTests = 4;
            return judged(seen, rules);
        };
        const Verdict fresh = judgedAs("new");
        refusedWith(fresh, "3 of 4 tests do not do what their intent says\n- passes: `intent: new` but it passes on the stub");
        CHECK(fresh.forWorker.contains("- crashes: `intent: new` but it fails on the stub by a crash or a time limit, not by an assertion"));
        CHECK(fresh.forWorker.contains("- cut: `intent: new` but it fails on the stub by a crash or a time limit"));
        refusedWith(judgedAs("fix"), "- passes: `intent: fix` but it passes on the stub");
        const Verdict kept = judgedAs("preserve");
        refusedWith(kept, "- fails: `intent: preserve` but it fails on the stub\n- crashes: `intent: preserve` but it fails on the stub");
        CHECK(kept.findings[0].hint.contains("write `intent: new`"));
        EXPECT_PASS(judgedAs("guard: whatever the stub does"));
    }
    {   // an intent that is not one is a mismatch that says so, and a guard needs its reason
        GateObservation seen = intentSeen(Role::tests, suiteOf(tests(3, 3)), {{"t1", "// intent: guard"}, {"t2", "// intent: maybe"}, {"t3", "// covers: a1, banana"}});
        const Verdict v = judged(seen, rules);
        refusedWith(v, "3 of 3 tests do not do what their intent says\n- t1: a `guard` says why the test rightly passes");
        CHECK(v.forWorker.contains("- t2: `intent: maybe` is not an intent") && v.forWorker.contains("- t3: `covers: banana` is not a statement id"));
        CHECK(v.findings[0].hint.contains("`intent: new`, `preserve`, `fix` or `guard: <reason>`"));
    }
    {   // a skipped or todo test did not run: it counts neither way; the files that are not this node's are not its tests
        std::vector<Spec> run = tests(4, 4);
        run[1].skipped = true;
        run.push_back({"given", true, "", "tests/given.test.mjs"});
        GateObservation seen = intentSeen(Role::tests, suiteOf(run), {});
        EXPECT_PASS(judged(seen, rules));
        CHECK_EQ(judge(seen, rules).tests, 4);
        seen.ownTests = {"tests/a.test.mjs", "tests/given.test.mjs"};
        seen.minTests = 4;
        refusedWith(judged(seen, rules), "- given: no comment says its intent, so it counts as `new`, but it passes on the stub");
    }
    {   // row 6 and row 8 come first, as for every tester rule
        EXPECT_CLASS(judged(seenAs(Role::tests, report(1, 1), 3), rules), formatError);
        RunReport loading;
        loading.loadErrors = {found("Error: boom at top", "tests/x.test.mjs", 2, FailureClass::testFailure)};
        EXPECT_CLASS(judged(intentSeen(Role::tests, loading, {}), rules), formatError);
    }
    {   // a node that wrote no test of its own is judged as a developer: every test passes
        GateObservation seen = intentSeen(Role::code, suiteOf(tests(3, 1)), {}, {});
        EXPECT_CLASS(judged(seen, rules), nearPass);
        seen.run = suiteOf(tests(3, 0));
        EXPECT_PASS(judged(seen, rules));
        EXPECT_PASS(judged(seenAs(Role::compose, report(3, 0)), rules));
    }
    {   // a node that wrote tests and code: its tests judged on the baseline run, then everything on the run after
        const auto before = [](std::vector<Spec> run) { return std::optional<RunReport>{suiteOf(run)}; };
        const auto mixed = [&](std::vector<Spec> after, std::optional<RunReport> base, const std::vector<std::pair<std::string, std::string>>& declared) {
            GateObservation seen = intentSeen(Role::code, suiteOf(after), declared);
            seen.baseline = std::move(base);
            return seen;
        };
        const std::vector<Spec> allPass = {{"t1", true}, {"t2", true}};
        EXPECT_PASS(judged(mixed(allPass, before({{"t1", false}, {"t2", false}}), {}), rules));   // new: fails before, passes after

        const auto needingBoth = [&](GateObservation seen) {   // the node asks for two tests that fail before the change
            seen.minTests = 2;
            return seen;
        };
        CHECK_EQ(judged(mixed(allPass, before({{"t1", false}, {"t2", true}}), {}), rules).unproven.size(), std::size_t{1});
        refusedWith(judged(needingBoth(mixed(allPass, before({{"t1", false}, {"t2", true}}), {})), rules), "1 of 2 tests do not do what their intent says\n- t2: no comment says its intent, so it counts as `new`, but it passes on the baseline");
        refusedWith(judged(mixed(allPass, before({{"t1", false}, {"t2", false, "test timed out after 3000 ms"}}), {}), rules), "- t2: no comment says its intent, so it counts as `new`, but it fails on the baseline by a crash");
        RunReport dead;   // the test file does not load before the change
        dead.loadErrors = {found("SyntaxError: x", "tests/a.test.mjs", 1, FailureClass::testFailure)};
        refusedWith(judged(mixed(allPass, dead, {}), rules), "- t1: no comment says its intent, so it counts as `new`, but it did not run on the baseline (its file failed to load or to build there)");
        refusedWith(judged(mixed(allPass, std::nullopt, {}), rules), "did not run on the baseline");
        EXPECT_PASS(judged(mixed(allPass, dead, {{"t1", "// intent: guard: loads only with the code"}, {"t2", "// intent: guard: the same"}}), rules));

        // guard: either before; preserve: passing before; fix: failing before
        const auto declared = std::vector<std::pair<std::string, std::string>>{{"t1", "// intent: guard: constant"}, {"t2", "// intent: preserve"}};
        EXPECT_PASS(judged(mixed(allPass, before({{"t1", false}, {"t2", true}}), declared), rules));
        refusedWith(judged(mixed(allPass, before({{"t1", true}, {"t2", false}}), declared), rules), "- t2: `intent: preserve` but it fails on the baseline");
        EXPECT_PASS(judged(mixed(allPass, before({{"t1", false}, {"t2", false}}), {{"t1", "// intent: fix"}, {"t2", "// intent: fix"}}), rules));

        // no intent said, and the test passed in the last accepted verdict: it is kept while it still passes, and a new test once it is made to fail; a
        // `preserve` is only ever what a comment says (calc-haiku-full-4)
        GateObservation again = mixed(allPass, before({{"t1", true}, {"t2", false}}), {});
        again.lastPassing = {"t1"};
        EXPECT_PASS(judged(again, rules));
        again.baseline = suiteOf({{"t1", false}, {"t2", false}});
        EXPECT_PASS(judged(again, rules));
        GateObservation revised = intentSeen(Role::tests, suiteOf({{"origin", false}, {"t2", false}}), {});   // a tester told to make `origin` fail on the stub
        revised.lastPassing = {"origin"};
        EXPECT_PASS(judged(revised, rules));
        revised.testSources = {sourceOf({{"origin", "// intent: preserve"}})};
        refusedWith(judged(revised, rules), "- origin: `intent: preserve` but it fails on the stub");

        // a test of a file that is not this node's, and one that was skipped before, are not judged
        std::vector<Spec> run = {{"t1", true}, {"theirs", true, "", "tests/other.test.mjs"}};
        EXPECT_PASS(judged(mixed(run, before({{"t1", false}, {"theirs", true, "", "tests/other.test.mjs"}}), {}), rules));
        Spec skipped{"t2", false};
        skipped.skipped = true;
        EXPECT_PASS(judged(mixed(allPass, before({{"t1", false}, skipped}), {}), rules));

        // after the change a test still fails, but each does what it says: the developer's rows decide
        const Verdict broken = judged(mixed({{"t1", true}, {"t2", false}}, before({{"t1", false}, {"t2", false}}), {}), rules);
        EXPECT_CLASS(broken, testFailure);
        CHECK(broken.forWorker.starts_with("GATE FAIL: 1 of 2 tests failed\n"));
        // a test that does not do what it says is named before the code that fails, whatever the run after says
        EXPECT_CLASS(judged(needingBoth(mixed({{"t1", true}, {"t2", false}}, before({{"t1", true}, {"t2", false}}), {})), rules), intentMismatch);

        // the baseline's own infrastructure fault is the harness's, never the worker's
        RunReport broke;
        broke.infra = found("node is not on this host", {}, 0, FailureClass::toolMissing);
        const Verdict infra = judged(mixed(allPass, broke, {}), rules);
        EXPECT_CLASS(infra, toolMissing);
        CHECK(infra.outcome == Outcome::infra);
        EXPECT_CLASS(judged(mixed(allPass, before({{"t1", false}, {"t2", false, "S0Q-INFRA: no Chrome or Chromium found"}}), {}), rules), toolMissing);
    }
    {
        CHECK(describeRules(rules).contains("`intent: guard: <reason>`") && describeRules(rules).contains("`covers: a1, a2`"));
        CHECK(describeRules(rules).contains("judged by their intent there"));
        CHECK(describeRules(rules).starts_with("- Tester gate: ") && describeRules(rules).contains("\n- Developer gate: ") && describeRules(rules).ends_with("\n"));
    }
}

/// What a verdict says about the node's acceptance statements: the ones a passing test covers.
void statementsAreEvidenced()
{
    const std::vector<std::pair<std::string, std::string>> declared = {{"t1", "// covers: a1"}, {"t2", "// intent: preserve covers: a1, a2"}, {"t3", ""}, {"t4", "// covers: a3"}};
    GateObservation seen = intentSeen(Role::code, suiteOf({{"t1", true}, {"t2", true}, {"t3", true}, {"t4", false}}), declared, {});
    seen.statementIds = {"a1", "a2", "a3"};
    const Verdict failing = judged(seen, JudgeRules{});   // t4 fails: a3 is not met
    CHECK((failing.statements == std::vector<StatementEvidence>{{"a1", {"t1", "t2"}}, {"a2", {"t2"}}}));
    CHECK((failing.passing == std::vector<std::string>{"t1", "t2", "t3"}));
    seen.run = suiteOf({{"t1", true}, {"t2", true}, {"t3", true}, {"t4", true}});
    const Verdict v = judged(seen, JudgeRules{});
    EXPECT_PASS(v);
    CHECK((v.statements == std::vector<StatementEvidence>{{"a1", {"t1", "t2"}}, {"a2", {"t2"}}, {"a3", {"t4"}}}));
    const auto back = verdictFromJson(toJson(v));
    CHECK(back.has_value() && back->statements == v.statements && back->passing == v.passing);
    CHECK(toJson(v).contains("\"statements\":[{\"id\":\"a1\",\"tests\":[\"t1\",\"t2\"]}") && toJson(v).contains("\"passing\":[\"t1\",\"t2\",\"t3\",\"t4\"]"));

    // none for a tester (a test that passes on the stub is a guard, not evidence), for a precheck that failed, or for a node with no statements
    GateObservation tester = seen;
    tester.role = Role::tests;
    tester.run = suiteOf({{"t1", false}, {"t2", true}, {"t3", false}, {"t4", false}});
    const Verdict stub = judged(tester, JudgeRules{});
    CHECK(stub.statements.empty() && stub.passing.empty());
    // its suite is named by how each test came out there, for whoever reviews it (calc-haiku-12: three reviews could cite nothing), and survives the file
    CHECK((stub.failsBefore == std::vector<std::string>{"t1", "t3", "t4"} && stub.passesBefore == std::vector<std::string>{"t2"}));
    const auto kept = verdictFromJson(toJson(stub));
    CHECK(kept.has_value() && kept->failsBefore == stub.failsBefore && kept->passesBefore == stub.passesBefore && kept->unproven == stub.unproven);
    CHECK(v.failsBefore.empty() && v.passesBefore.empty());
    GateObservation none = seen;
    none.statementIds.clear();
    const Verdict plain = judged(none, JudgeRules{});
    CHECK(plain.statements.empty() && plain.passing.empty());
    CHECK(!toJson(plain).contains("statements") && !toJson(plain).contains("passing"));
    GateObservation broken = seen;
    broken.precheck = {found("missing terminating \" character", "src/a.js", 1)};
    CHECK(judged(broken, JudgeRules{}).statements.empty());
}

/// Row 75, the gate's first cause (kit_gate.cpp and verdict.cpp read it): the sections a fork never accepted and the `-Wunused` errors that are only their consequence.
void firstCauseIsTheUnwrittenSection()
{
    const std::string forkJson = slurp(data("mends/run-v12-fork.json")), gate = slurp(data("mends/run-v12-gate.txt"));
    CHECK_EQ(unacceptedSections(forkJson), std::string("evaluate"));
    CHECK(unacceptedSections("{\"passed\":true,\"failure\":\"\"}").empty() && unacceptedSections("").empty());
    CHECK(unacceptedSections("{\"failure\":\"sections-missing\",\"error\":\"sections never accepted: a, b::c\"}") == "a, b::c");
    const auto would = matchMend(builtinMends(), gate);
    CHECK(would && would->name == "unused-entity" && would->symbol == "hasDot");
    CHECK(isUnusedConsequence(firstErrorLine(gate)));
    CHECK(isUnusedConsequence("src/calc.cpp:269:15: error: 'double calc::parsePrimary(int)' defined but not used [-Werror=unused-function]"));
    CHECK(!isUnusedConsequence("src/calc.cpp:9:1: error: expected ';' before '}' token"));
}

/// Phase 1.1: tester stub gate must reject broken imports and syntax errors instead of accepting them as stub failures.
void stubRejectsBrokenTests()
{
    for (const std::string msg : {
             "Cannot find module '/src/app-court.js' imported from /ws/tests/court.test.mjs",
             "ERR_MODULE_NOT_FOUND: Cannot find package 'foo'",
             "SyntaxError: Unexpected reserved word 'await'",
         }) {
        const Verdict v = judged(intentSeen(Role::tests, report(2, 2, msg), {}), JudgeRules{});
        EXPECT_CLASS(v, intentMismatch);
    }
}

/// A test that no program can pass is refused at the tests gate (calc-haiku-full-12: `OK6 is not defined`, accepted and then three passes of its developer).
void impossibleTestsAreRefused()
{
    const auto run = [](const std::string& message, const std::string& source) {
        GateObservation seen = seenAs(Role::tests, report(3, 3, message));
        seen.testSources = {source};
        return judged(seen);
    };
    const std::string uses = "import { pick } from '../src/pick.js';\ntest('t1', () => { pick(field(OK6)); });\n";
    const Verdict undefined = run("OK6 is not defined", uses);
    EXPECT_CLASS(undefined, formatError);
    CHECK(undefined.forWorker.contains("uses `OK6`, which its file never defines or imports"));
    EXPECT_CLASS(run("ReferenceError: OK6 is not defined", uses), formatError);
    EXPECT_CLASS(run("NameError: name 'OK6' is not defined", "def test_t1():\n    pick(OK6)\n"), formatError);
    // Bound somewhere, never used by the test's code, said by the page, or maybe defined by an import: none of them is judged.
    for (const std::string& source : {std::string{"const OK6 = ok(6);\n"} + uses, std::string{"let a = 1, OK6;\n"} + uses, std::string{"const { OK6 } = make();\n"} + uses,
                                      std::string{"import { OK6 } from './fixtures.js';\n"} + uses, std::string{"const f = (x, OK6) => x;\n"} + uses,
                                      std::string{"for (const [k, OK6] of all) {}\n"} + uses, std::string{"import '../src/globals.js';\n"} + uses,
                                      std::string{"test('t1', () => { pick('OK6'); });  // OK6\n"}})
        CHECK(run("OK6 is not defined", source).outcome == Outcome::pass);
    CHECK(run("page.evaluate: ReferenceError: OK6 is not defined", uses).outcome == Outcome::pass);

    for (const char* itself : {"assert.notEqual(x, x);", "assert.notStrictEqual(a.b[0], a.b[0], 'differ');", "self.assertNotEqual(y, y)"}) {
        const Verdict v = run("1 !== 2", std::string{"test('t1', () => { "} + itself + " });\n");
        EXPECT_CLASS(v, formatError);
        CHECK(v.forWorker.contains("compares an expression with itself"));
    }
    for (const char* holds : {"assert.notEqual(next(), next());", "assert.notEqual(x, y);", "assert.notEqual(x, x.y);", "assert.equal(x, x);", "const s = 'notEqual(x, x)';"})
        CHECK(run("1 !== 2", std::string{"test('t1', () => { "} + holds + " });\n").outcome == Outcome::pass);
}

void skippedStepsAreRefused()
{
    // Emberwake's restart test: looks up restartBtn, clicks only `if (restartBtn)`, and asserts score === 0 without failing on missing button.
    const std::string emberwakeRestart =
        "it('pause sets phase to paused, resume returns to playing, restart resets score', async () => {\n"
        "  const menuContainer = document.getElementById('menu-container');\n"
        "  const resumeBtn = menuContainer.querySelector('[data-action=\"resume\"]');\n"
        "  if (resumeBtn) {\n"
        "    resumeBtn.click();\n"
        "  } else {\n"
        "    document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' }));\n"
        "  }\n"
        "  const restartBtn = menuContainer.querySelector('[data-action=\"restart\"]') ||\n"
        "    Array.from(menuContainer.querySelectorAll('button')).find(b => b.textContent.includes('restart'));\n"
        "  if (restartBtn) {\n"
        "    restartBtn.click();\n"
        "  }\n"
        "  assert.equal(gameState.score, 0);\n"
        "});\n";
    const auto found = skippedStepRefusals("tests/app-index.test.mjs", emberwakeRestart);
    CHECK_EQ(found.size(), std::size_t{1});
    if (!found.empty()) {
        CHECK(found[0].rule == "skipped-step" && found[0].match.contains("restartBtn") && !found[0].match.contains("resumeBtn"));
    }

    // Optional chaining directly on a DOM lookup or DOM variable without asserting it exists is also refused.
    const std::string optChain =
        "test('clicks button', () => {\n"
        "  document.querySelector('#go')?.click();\n"
        "  const startBtn = document.getElementById('start');\n"
        "  startBtn?.click();\n"
        "  assert.ok(true);\n"
        "});\n";
    CHECK_EQ(skippedStepRefusals("tests/a.test.mjs", optChain).size(), std::size_t{2});

    // When the element is asserted to exist or has an `else` fallback, it is NOT refused.
    const std::string safe =
        "test('asserts button before clicking', () => {\n"
        "  const restartBtn = document.querySelector('[data-action=\"restart\"]');\n"
        "  assert.ok(restartBtn, 'restart button must exist');\n"
        "  if (restartBtn) { restartBtn.click(); }\n"
        "  assert.equal(gameState.score, 0);\n"
        "});\n";
    CHECK(skippedStepRefusals("tests/safe.test.mjs", safe).empty());
}

}  // namespace

int main()
{
    parserReadsNode();
    parserReadsLoadFailures();
    parserReadsOtherRunners();
    everyRow();
    rulesAreDescribed();
    recordedRun();
    oldFixtures();
    intentComments();
    intentRule();
    statementsAreEvidenced();
    firstCauseIsTheUnwrittenSection();
    stubRejectsBrokenTests();
    impossibleTestsAreRefused();
    skippedStepsAreRefused();
    return finish();
}
