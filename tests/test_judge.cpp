// The judgement as a pure function (docs/architecture/kit-core.md section 7): the one TAP parser, every row of the order table, the
// recorded gates of one real-browser run (tests/data/gate-replay), and the old gate's own fixtures, judged with the meaning of its exit code.
#include "check.hpp"
#include "sub0squad/mends.hpp"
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
        GateObservation seen = seenAs(Role::developer, report(3, 3));
        seen.scope = {found("'x.js' is outside the item's editable files (src/a.js...)", "x.js", 0, FailureClass::scopeViolation)};
        seen.unacceptedSections = {"evaluate"};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, scopeViolation);
        CHECK(v.forWorker.starts_with("GATE FAIL: 'x.js' is outside"));
        seen.scope = {found("expected file 'src/a.js' is missing or empty", "src/a.js", 0, FailureClass::formatError)};
        EXPECT_CLASS(judged(seen), formatError);
    }
    {   // 2: a section never accepted is the first cause of whatever failed; a gate that passes is not refused for it
        GateObservation seen = seenAs(Role::developer, report(12, 1));
        seen.unacceptedSections = {"evaluate", "tokenize"};
        const Verdict v = judged(seen);
        EXPECT_CLASS(v, unacceptedSection);
        CHECK(v.forWorker.starts_with("GATE FAIL: FIRST CAUSE: never accepted: evaluate, tokenize (a stub stands in its place"));
        CHECK(v.forWorker.contains("1 of 12 tests failed") && v.findings.size() == 2);
        seen.run = report(3, 0);
        EXPECT_PASS(judged(seen));
    }
    {   // 3: an infrastructure fault is never a test failure, and never spends an attempt
        const Verdict v = judged(seenAs(Role::developer, report(3, 1, "S0Q-INFRA: no Chrome or Chromium found")));
        EXPECT_CLASS(v, toolMissing);
        CHECK(v.outcome == Outcome::infra && !burnsTaskAttempt(v.cls) && !v.forWorker.contains("tests failed"));
        CHECK_EQ(v.findings[0].test, std::string{"t1"});
        EXPECT_CLASS(judged(seenAs(Role::tester, report(3, 1, "S0Q-INFRA: the browser did not start"))), harnessDefect);
        RunReport run;
        run.infra = found("cmake is not on this host", {}, 0, FailureClass::toolMissing);
        GateObservation seen = seenAs(Role::developer, run);
        seen.unacceptedSections = {"evaluate"};
        EXPECT_CLASS(judged(seen), toolMissing);
        GateObservation probe;
        probe.precheck = {found("python3 is not on this host", {}, 0, FailureClass::toolMissing)};
        EXPECT_CLASS(judged(probe), toolMissing);
        EXPECT_CLASS(judged(GateObservation{}), harnessDefect);   // nothing observed at all
        JudgeRules odd;
        odd.testerRule = "vibes";
        EXPECT_CLASS(judged(seenAs(Role::tester, report(3, 3)), odd), harnessDefect);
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
    {   // 5: a build that failed
        RunReport run;
        run.buildErrors = {found("undefined reference to `calc::evaluate()'", "tests/eval.test.cpp", 5)};
        EXPECT_CLASS(judged(seenAs(Role::developer, run)), interfaceGap);
        run.buildErrors = {found("expected ';' before '}' token")};
        const Verdict v = judged(seenAs(Role::developer, run));
        EXPECT_CLASS(v, compileError);
        CHECK(v.forWorker.starts_with("GATE FAIL: the build failed: src/a.cpp\n"));
    }
    {   // 6: a file that fails while loading is a load error, never "1 test"
        RunReport run;
        run.loadErrors = {found("Error: boom at top", "tests/x.test.mjs", 2, FailureClass::testFailure)};
        const Verdict tester = judged(seenAs(Role::tester, run, 3));
        EXPECT_CLASS(tester, formatError);
        CHECK(tester.forWorker.contains("tests/x.test.mjs:2: error: Error: boom at top") && !tester.forWorker.contains("test(s) ran"));
        EXPECT_CLASS(judged(seenAs(Role::developer, run, 3)), testFailure);
        run.loadErrors = {found("SyntaxError: Unexpected end of input", "src/m.js", 2)};
        EXPECT_CLASS(judged(seenAs(Role::developer, run)), compileError);
        run.loadErrors = {found("SyntaxError: The requested module '../src/m.js' does not provide an export named 'nope'", "tests/x.test.mjs", 2)};
        EXPECT_CLASS(judged(seenAs(Role::developer, run)), interfaceGap);
        EXPECT_CLASS(judged(seenAs(Role::tester, run)), interfaceGap);   // a tester cannot add an export to a stub either
        run.loadErrors = {found("ImportError: cannot import name 'x'", "src/m.py", 2)};
        run.loadErrors[0].test = "tests/error_test.py";   // a file name that says "error" does not hide the gap
        EXPECT_CLASS(judged(seenAs(Role::developer, run)), interfaceGap);
        // A report that never reached its summary.
        const Verdict crashed = judged(seenAs(Role::developer, parseTap("Segmentation fault\n")));
        EXPECT_CLASS(crashed, testFailure);
        CHECK(crashed.forWorker.contains("ended before it reported a result") && crashed.forWorker.contains("Segmentation fault"));
    }
    {   // 7: time ran out
        RunReport run = parseTap("TAP version 13\n# Subtest: waits for ever\n");
        run.timedOut = true;
        const Verdict v = judged(seenAs(Role::developer, run));
        EXPECT_CLASS(v, testFailure);
        CHECK(v.forWorker.contains("time ran out in waits for ever") && v.forWorker.contains("loop or a wait that never ends"));
        CHECK_EQ(v.findings[0].test, std::string{"waits for ever"});
    }
    {   // 8: fewer tests than required
        const Verdict tester = judged(seenAs(Role::tester, report(1, 1), 3));
        EXPECT_CLASS(tester, formatError);
        CHECK(tester.forWorker.starts_with("GATE FAIL: only 1 test(s) ran, at least 3 are required\nyou wrote: t1\n"));
        CHECK(tester.forWorker.contains("write 3 separate tests, one `test()` call"));
        EXPECT_CLASS(judged(seenAs(Role::developer, report(2, 0), 3)), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::tester, report(1, 1, "ImportError: cannot import name x"), 3)), interfaceGap);
        JudgeRules none;
        none.defaultMinTests = 0;
        EXPECT_CLASS(judged(seenAs(Role::tester, report(0, 0), 0), none), formatError);   // no tests never passes
        JudgeRules three;
        three.defaultMinTests = 3;
        EXPECT_CLASS(judged(seenAs(Role::developer, report(2, 0), 0), three), testFailure);   // the item gives none
        EXPECT_PASS(judged(seenAs(Role::developer, report(2, 0), 2), three));
        // A parent with three subtests is three, unless the rules say only top-level tests count.
        const RunReport nested = parseTap("    ok 1 - a\n    ok 2 - b\n    ok 3 - c\nok 1 - parent\n1..1\n# tests 4\n");
        EXPECT_PASS(judged(seenAs(Role::developer, nested, 3)));
        JudgeRules top;
        top.countSubtests = false;
        EXPECT_CLASS(judged(seenAs(Role::developer, nested, 3), top), testFailure);
    }
    {   // 9: the tester rules
        const Verdict refused = judged(seenAs(Role::tester, report(10, 6)));
        EXPECT_CLASS(refused, testFailure);
        CHECK(refused.forWorker.starts_with("GATE FAIL: only 6 of 10 tests fail against the stub"));
        CHECK(refused.forWorker.contains("pass against the stub, so they would pass with nothing implemented: t7, t8, t9, t10"));
        CHECK(refused.forWorker.contains("CONCERN (missing)") && !refused.forWorker.contains("passes on stub:"));
        CHECK_EQ(refused.findings.size(), 4u);
        CHECK_EQ(refused.findings[0].test, std::string{"t7"});
        const Verdict accepted = judged(seenAs(Role::tester, report(10, 7)));
        EXPECT_PASS(accepted);
        CHECK_EQ(accepted.forWorker, std::string{"GATE PASS: item attempt 1 (10 tests, 7 failing against stubs where expected)\n"});

        JudgeRules justified;
        justified.testerRule = "justified";
        GateObservation seen = seenAs(Role::tester, report(10, 5));
        seen.testSources = {"// passes on stub: a constant\ntest('t6', () => {});\n// passes on stub: shape\ntest('t7', f);\n\n// passes on stub: x\ntest('t8', f);\n"
                            "// passes on stub: y\ntest('t9', f);\n// passes on stub: z\ntest('t10', f);\n"};
        EXPECT_PASS(judged(seen, justified));
        EXPECT_CLASS(judged(seen), testFailure);   // share-70 does not read the comments

        JudgeRules one;
        one.testerRule = "one-fails";
        const Verdict warned = judged(seenAs(Role::tester, report(10, 1)), one);
        EXPECT_PASS(warned);
        CHECK(warned.forWorker.starts_with("GATE PASS: item attempt 1 (10 tests, 1 failing against stubs where expected)\nWARNING: "));
        CHECK(warned.forWorker.contains("would pass with nothing implemented: t2, t3"));
        CHECK_EQ(judged(seenAs(Role::tester, report(10, 10)), one).forWorker,
                 std::string{"GATE PASS: item attempt 1 (10 tests, 10 failing against stubs where expected)\n"});
        const Verdict vacuousSuite = judged(seenAs(Role::tester, report(10, 0)), one);
        EXPECT_CLASS(vacuousSuite, testFailure);   // a suite that passes wholly on the stub is refused by every rule
        CHECK(vacuousSuite.forWorker.starts_with("GATE FAIL: only 0 of 10 tests fail against the stub"));
        for (const auto rule : kTesterRules) {
            JudgeRules each;
            each.testerRule = rule;
            EXPECT_CLASS(judged(seenAs(Role::tester, report(10, 0)), each), testFailure);
            EXPECT_CLASS(judged(seenAs(Role::tester, report(2, 2), 3), each), formatError);
        }
        CHECK(describeRules(one).contains("at least one must FAIL against the stubs"));
        seen.testSources = {"// passes on stub: a constant\ntest('t6', () => {});\ntest('t7', f);\n"};
        const Verdict unexplained = judged(seen, justified);
        EXPECT_CLASS(unexplained, testFailure);
        CHECK(unexplained.forWorker.contains("write `passes on stub: <reason>`"));
        CHECK_EQ(unexplained.findings[0].test, std::string{"t7"});
        EXPECT_PASS(judged(seenAs(Role::tester, report(10, 7)), justified));   // what share-70 accepts needs no comment
        GateObservation half = seenAs(Role::tester, report(10, 4));
        half.testSources = {"// passes on stub: a\ntest('t5', f);\n// passes on stub: a\ntest('t6', f);\n// passes on stub: a\ntest('t7', f);\n// passes on stub: a\n"
                            "test('t8', f);\n// passes on stub: a\ntest('t9', f);\n// passes on stub: a\ntest('t10', f);\n"};
        EXPECT_CLASS(judged(half, justified), testFailure);   // fewer than half fail
    }
    {   // 10 to 13: the developer's failures
        const auto after = [](RunReport run, std::vector<std::string> before, bool sameFiles) {
            GateObservation seen = seenAs(Role::developer, std::move(run));
            seen.attempt = 2;
            seen.previous = GateObservation::Previous{std::move(before), sameFiles};
            return seen;
        };
        const std::vector<std::string> two = {"t2", "t1"};
        const Verdict again = judged(after(report(5, 2), two, false));
        EXPECT_CLASS(again, sameFailures);
        CHECK(again.forWorker.starts_with("GATE FAIL: 2 of 5 tests failed\n") && again.forWorker.contains("they may be wrong"));
        EXPECT_CLASS(judged(after(report(5, 2), {"t1", "t3"}, false)), testFailure);   // other tests
        EXPECT_CLASS(judged(after(report(4, 1), {"t1"}, false)), testFailure);         // too few tests to suspect them
        EXPECT_CLASS(judged(after(report(5, 3), {"t1", "t2", "t3"}, false)), testFailure);   // too many of them failing
        EXPECT_CLASS(judged(after(report(16, 1), {"t1"}, true)), stuckNearPass);
        EXPECT_CLASS(judged(after(report(16, 1), {}, false)), nearPass);
        EXPECT_CLASS(judged(seenAs(Role::developer, report(20, 3))), nearPass);
        EXPECT_CLASS(judged(seenAs(Role::developer, report(20, 4))), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::developer, report(9, 1))), testFailure);
        EXPECT_CLASS(judged(seenAs(Role::coordinator, report(20, 1))), nearPass);
        const Verdict plain = judged(seenAs(Role::developer, report(9, 8)));
        CHECK(plain.forWorker.contains("FAIL 1 - t1: 1 !== 2\n  the test expected 2 but the code gave 1 (a.test.mjs:1)\n"));
        CHECK(plain.forWorker.contains("(and 2 more failing)") && !plain.forWorker.contains("FAIL 7 - "));
        CHECK_EQ(plain.findings.size(), 8u);   // the file holds every one
        CHECK(plain.findings[0].file == "tests/a.test.mjs" && plain.findings[0].line == 1 && plain.findings[0].expected == "2");
        const Verdict gap = judged(seenAs(Role::developer, report(20, 1, "TypeError: wallpaper.setPreset is not a function")));
        EXPECT_CLASS(gap, interfaceGap);   // as before the kits: a missing name goes up a scope even in a near pass
    }
    {   // 14
        EXPECT_PASS(judged(seenAs(Role::developer, report(3, 0))));
        EXPECT_PASS(judged(seenAs(Role::coordinator, report(3, 0))));
    }
}

void rulesAreDescribed()
{
    const std::string share = describeRules(JudgeRules{});
    CHECK(share.starts_with("- Tester gate: ") && share.contains("\n- Developer gate: ") && share.ends_with("\n"));
    CHECK(share.contains("at least 70 % must FAIL") && share.contains("at least 10 tests and at most 15 % failing"));
    CHECK(!share.contains("passes on stub"));
    JudgeRules other;
    other.testerRule = "justified";
    other.nearPassMinTests = 12;
    CHECK(describeRules(other).contains("passes on stub: <reason>") && describeRules(other).contains("at least 12 tests"));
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
    for (const auto rule : kTesterRules) {   // the recorded suites are judged alike by every rule
        JudgeRules rules;
        rules.testerRule = rule;
        {   // one test() where three are needed, and the blank-canvas check misread
            const Recorded r = recorded("test-wallpaper-a1", Role::tester, "wallpaper.test.mjs");
            const Verdict v = judged(r.seen, rules);
            EXPECT_CLASS(v, formatError);
            CHECK(v.forWorker.starts_with("GATE FAIL: only 1 test(s) ran, at least 3 are required\n"));
            CHECK(v.forWorker.contains("you wrote: procedural wallpaper renders animated visuals on a canvas\n"));
            CHECK(v.forWorker.contains("the test expected 0 but the code gave 1 (wallpaper.test.mjs:7)"));
            CHECK(r.oldGate.starts_with("GATE FAIL: only 1 test(s) ran"));
        }
        {   // a suite of seven of which one rightly passes on the stub
            const Recorded r = recorded("test-gta-game-a1", Role::tester, "gta-game.test.mjs");
            const Verdict v = judged(r.seen, rules);
            EXPECT_PASS(v);
            // the same line as the recorded gate's; `one-fails` then names what passes against the stub
            if (rules.testerRule == "one-fails") CHECK(v.forWorker.starts_with(r.oldGate + "WARNING: "));
            else CHECK_EQ(v.forWorker, r.oldGate);
        }
        {   // one failure of seven
            const Recorded r = recorded("dev-gta-game-a2", Role::developer);
            const Verdict v = judged(r.seen, rules);
            EXPECT_CLASS(v, testFailure);
            CHECK(v.tests == 7 && v.failed == 1);
            CHECK(v.forWorker.starts_with("GATE FAIL: 1 of 7 tests failed\nFAIL 1 - loads without errors and renders a 3D city scene: Canvas should render non-blank 3D scene | 139 !== 0\n"));
            CHECK(v.forWorker.contains("the test expected 0 but the code gave 139 (gta-game.test.mjs:32)"));
            CHECK(v.findings[0].file == "tests/gta-game.test.mjs" && v.findings[0].line == 32 && v.findings[0].expected == "0" && v.findings[0].actual == "139");
            CHECK(r.oldGate.starts_with("GATE FAIL: 1 of 7 tests failed\n"));
        }
        {
            const Recorded r = recorded("dev-utility-apps-a1", Role::developer);
            const Verdict v = judged(r.seen, rules);
            EXPECT_CLASS(v, testFailure);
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
    return seenAs(Role::developer, report(total, failed, "unexpected exception: Unexpected characters"));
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
    EXPECT_CLASS(judged(seenAs(Role::developer, report(16, 1))), nearPass);
    GateObservation stuck = seenAs(Role::developer, report(16, 1));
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
        EXPECT_CLASS(judged(seenAs(Role::developer, run, 8)), interfaceGap);
    }
    // ... a tester's 4 of 12 failing on the stub (exit 1; with every passing test explained and half failing, 0 under `justified`).
    GateObservation vacuous = seenAs(Role::tester, report(12, 4));
    EXPECT_CLASS(judged(vacuous), testFailure);
    // ... and an edit outside the allowlist (exit 1).
    GateObservation stray;
    stray.scope = {found("'stray.txt' is outside the item's editable files (src/main.cpp...)", "stray.txt", 0, FailureClass::scopeViolation)};
    EXPECT_CLASS(judged(stray), scopeViolation);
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
    return finish();
}
