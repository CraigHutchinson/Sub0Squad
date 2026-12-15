#include "sub0squad/verdict.hpp"

#include "report_json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <sstream>

namespace sub0squad {

namespace {

constexpr std::size_t kShownFindings = 12, kShownFailures = 6, kShownBytes = 1300, kNamed = 12;
constexpr int kStubFailPercent = 70;   // the "share-70" rule's share

/// Whether the line above the test called `name` says why it passes on the stub.
[[nodiscard]] bool passOnStubExplained(const std::vector<std::string>& sources, const std::string& name)
{
    // A runner may report `Class.method`; the source declares the method alone. A JavaScript title has spaces and stays whole.
    const auto dot = name.contains(' ') ? std::string::npos : name.rfind('.');
    const std::string declared = dot == std::string::npos ? name : name.substr(dot + 1);
    for (const auto& source : sources) {
        std::istringstream in(source);
        std::string previous;
        for (std::string line; std::getline(in, line);) {
            if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
            // the name must end where it is written, so `test_case_1` does not claim `test_case_10`
            const auto at = line.find(declared);
            const auto after = at == std::string::npos ? std::string::npos : at + declared.size();
            const bool whole = at != std::string::npos && (after >= line.size() || (!std::isalnum(static_cast<unsigned char>(line[after])) && line[after] != '_'));
            const bool declares = whole && (line.contains("test(") || line.contains("it(") || line.contains("def " + declared) || line.contains("TEST"));
            if (declares && previous.contains("passes on stub:")) return true;
            previous = line;
        }
    }
    return false;
}

/// Whether the FIRST error says that a module does not provide what another needs. Only the first counts: after a syntax error a compiler
/// reports undeclared names that are its own confusion, not a gap between modules.
[[nodiscard]] bool namesMissingSymbol(const std::string& text)
{
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::ranges::transform(line, line.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (!line.contains("error") && !line.contains("undefined reference")) continue;
        for (const std::string_view sign : {"does not provide an export named", "cannot import name", "undefined reference to", "is not a member of", "no member named",
                                            "was not declared in this scope", "has no attribute", "is not a function", "is not exported", "no module named"})
            if (line.contains(sign)) return true;
        return false;
    }
    return false;
}

/// `  file:line:column: error: message`, the shape every compiler finding is shown in (the mends table reads it).
[[nodiscard]] std::string located(const Diagnostic& d)
{
    std::string at = d.file;
    if (d.line) at += std::format(":{}", d.line);
    if (d.line && d.column) at += std::format(":{}", d.column);
    const bool says = d.message.contains("error:") || d.message.contains("undefined reference");
    return std::format("  {}{}{}{}\n", at, at.empty() ? "" : ": ", says ? "" : "error: ", d.message);
}

[[nodiscard]] std::string locatedList(const std::vector<Diagnostic>& list)
{
    std::string out;
    for (std::size_t i = 0; i < list.size() && i < kShownFindings; ++i) out += located(list[i]);
    if (list.size() > kShownFindings) out += std::format("  (and {} more)\n", list.size() - kShownFindings);
    return out;
}

/// One failed test as a worker reads it.
[[nodiscard]] std::string failText(const TestResult& t)
{
    const std::string name = std::format("{} - {}", t.number, t.name);
    if (t.message.starts_with("CHECK_EQ failed\n")) return std::format("FAIL {}: {}", name, t.message);   // the line diff says it all
    std::string out = std::format("FAIL {}{}{}\n", name, t.message.empty() ? "" : ": ", t.message);
    if (!t.expected.empty() || !t.actual.empty()) {
        std::string where;
        if (!t.file.empty()) where = std::format(" ({}:{})", t.file.substr(t.file.rfind('/') + 1), t.line);
        out += std::format("  the test expected {} but the code gave {}{}\n", t.expected, t.actual, where);
    }
    return out;
}

[[nodiscard]] std::vector<const TestResult*> failedLeaves(const RunReport& run)
{
    std::vector<const TestResult*> out;
    for (const auto* t : run.leaves())
        if (t->outcome == TestOutcome::failed) out.push_back(t);
    return out;
}

[[nodiscard]] std::string failuresText(const RunReport& run)
{
    const auto failed = failedLeaves(run);
    std::string out;
    std::size_t shown = 0;
    for (; shown < failed.size() && shown < kShownFailures && out.size() <= kShownBytes; ++shown) out += failText(*failed[shown]);
    if (shown < failed.size()) out += std::format("(and {} more failing)\n", failed.size() - shown);
    return out;
}

[[nodiscard]] Diagnostic testFinding(const TestResult& t, FailureClass cls)
{
    Diagnostic d;
    d.cls = cls;
    d.test = t.name;
    d.file = t.file;
    d.line = t.line;
    d.message = t.message.empty() ? std::string{"the test failed"} : t.message;
    d.expected = t.expected;
    d.actual = t.actual;
    d.hint = "make this test pass";
    return d;
}

/// The names of the top-level or leaf tests that ran, as the minimum counts them.
[[nodiscard]] std::vector<std::string> counted(const RunReport& run, const JudgeRules& rules)
{
    std::vector<std::string> names;
    for (const auto& t : run.tests) {
        const bool ran = t.outcome == TestOutcome::passed || t.outcome == TestOutcome::failed;
        if (ran && (rules.countSubtests ? t.leaf : t.parent.empty())) names.push_back(t.name);
    }
    return names;
}

[[nodiscard]] std::string listed(const std::vector<std::string>& names)
{
    std::string out;
    for (std::size_t i = 0; i < names.size() && i < kNamed; ++i) out += (i ? ", " : "") + names[i];
    if (names.size() > kNamed) out += std::format(" (and {} more)", names.size() - kNamed);
    return out;
}

/// Set the failing verdict's class and text, and put `findings` (the first cause) before what is there.
void refuse(Verdict& v, FailureClass cls, std::vector<Diagnostic> findings, const std::string& headline, const std::string& body, const std::string& next)
{
    v.outcome = failureCategory(cls) == FailureCategory::harness ? Outcome::infra : Outcome::fail;
    v.cls = cls;
    for (auto& f : findings) {
        f.cls = cls;
        if (f.hint.empty()) f.hint = next;
    }
    v.findings.insert(v.findings.begin(), findings.begin(), findings.end());
    std::string text = std::format("GATE {}: {}\n{}", v.outcome == Outcome::infra ? "NOT RUN" : "FAIL", headline, body);
    if (!text.ends_with('\n')) text += '\n';
    v.forWorker = std::format("{}Next: {}\n", text, next);
}

/// A missing name between modules is not a bug in one file: say which names the tests need, so the ladder goes up a scope.
void refuseGap(Verdict& v, const GateObservation& seen, std::vector<Diagnostic> findings, const std::string& why)
{
    std::string body;
    if (!seen.importedNames.empty()) {
        body = "The tests need these names from the module (provide exactly these, with these spellings):\n";
        for (const auto& line : seen.importedNames) body += line + (line.ends_with('\n') ? "" : "\n");
    }
    refuse(v, FailureClass::interfaceGap, std::move(findings), "INTERFACE MISMATCH: " + why, body, "provide exactly the names the tests import, with these spellings.");
}

void refuseCompile(Verdict& v, const GateObservation& seen, const std::vector<Diagnostic>& errors, std::string_view what)
{
    const std::string list = locatedList(errors);
    if (namesMissingSymbol(list)) return refuseGap(v, seen, errors, std::format("{}:\n{}", what, list));
    const std::string& file = errors.front().file;
    refuse(v, FailureClass::compileError, errors, std::format("{}{}{}", what, file.empty() ? "" : ": ", file), list,
           "fix the first error above; the later ones may follow from it.");
}

void refuseInfra(Verdict& v, Diagnostic fault)
{
    if (failureCategory(fault.cls) != FailureCategory::harness)
        fault.cls = fault.message.starts_with("S0Q-INFRA: no ") ? FailureClass::toolMissing : FailureClass::harnessDefect;
    const FailureClass cls = fault.cls;
    const std::string message = fault.message;
    refuse(v, cls, {std::move(fault)}, std::format("the gate could not run, and this is not the worker's fault: {}", message), {},
           "provide the tool or repair the harness, then run the gate again; no code needs to change.");
}

/// A test file (or build of one) that never ran: row 6.
void refuseLoad(Verdict& v, const GateObservation& seen, const RunReport& run)
{
    std::vector<Diagnostic> errors = run.loadErrors;
    if (errors.empty()) {   // the report ends without a summary: a crash, or a runner that printed nothing
        Diagnostic d;
        d.message = run.note.empty() ? std::string{"the test run ended before it reported a result"}
                                     : std::format("the test run ended before it reported a result; it printed:\n{}", run.note);
        d.test = run.slowest;
        errors.push_back(std::move(d));
    }
    std::string list;
    for (std::size_t i = 0; i < errors.size() && i < kShownFindings; ++i) {
        const Diagnostic& d = errors[i];
        list += std::format("{}{}", d.test.empty() || d.test == d.file ? "" : std::format("  while loading {}:\n", d.test), located(d));
    }
    // The findings alone are searched: the "while loading" lines carry file names, which may themselves say "error".
    if (namesMissingSymbol(locatedList(errors))) return refuseGap(v, seen, errors, std::format("a file failed while loading:\n{}", list));
    const bool syntax = errors.front().message.contains("SyntaxError");
    const FailureClass cls = seen.role == Role::tester ? FailureClass::formatError : syntax ? FailureClass::compileError : FailureClass::testFailure;
    refuse(v, cls, errors, "a file failed while loading, so its tests did not run (this is not a test count)", list,
           "make the file load: fix the first error above.");
}

/// Rows 3 to 13: what a run says about the code. `warning` is what a passing verdict says besides its pass line.
void judgeRun(Verdict& v, const GateObservation& seen, const JudgeRules& rules, std::string& warning)
{
    const RunReport& run = *seen.run;
    std::vector<Diagnostic> failures;
    for (const auto* t : failedLeaves(run)) failures.push_back(testFinding(*t, FailureClass::testFailure));
    // A tester's tests are meant to fail against the stubs: their failures are findings only when something else refuses the suite.
    if (seen.role != Role::tester) v.findings = failures;

    if (!run.buildErrors.empty()) return refuseCompile(v, seen, run.buildErrors, "the build failed");
    if (!run.loadErrors.empty() || (!run.complete && !run.timedOut)) return refuseLoad(v, seen, run);
    if (run.timedOut) {
        Diagnostic d;
        d.test = run.slowest;
        d.message = run.slowest.empty() ? std::string{"tests timed out"} : std::format("tests timed out: time ran out in {}", run.slowest);
        const std::string headline = d.message;
        return refuse(v, FailureClass::testFailure, {std::move(d)}, headline, failuresText(run), "look for a loop or a wait that never ends.");
    }

    const std::vector<std::string> names = counted(run, rules);
    const int required = std::max(seen.minTests > 0 ? seen.minTests : rules.defaultMinTests, 1);   // no tests never passes
    const int ran = static_cast<int>(names.size());
    const int total = run.leafCount(), failed = run.leafFailed();
    if (ran < required) {
        const std::string headline = std::format("only {} test(s) ran, at least {} are required", ran, required);
        const std::string failures = failuresText(run);
        const std::string body = (names.empty() ? std::string{} : std::format("you wrote: {}\n", listed(names))) + failures;
        std::vector<Diagnostic> found(1);
        found[0].message = headline;
        if (!run.tests.empty()) { found[0].test = run.tests.front().name; found[0].file = run.tests.front().file; found[0].line = run.tests.front().line; }
        if (namesMissingSymbol(failures)) return refuseGap(v, seen, std::move(found), std::format("{}\n{}", headline, body));
        return refuse(v, seen.role == Role::tester ? FailureClass::formatError : FailureClass::testFailure, std::move(found), headline, body,
                      std::format("write {} separate tests, one `test()` call (or test function) for each behaviour.", required));
    }

    if (seen.role == Role::tester) {
        std::vector<std::string> passing, unexplained;
        std::vector<const TestResult*> vacuous;
        const bool justified = rules.testerRule == "justified";
        for (const auto* t : run.leaves()) {
            if (t->outcome != TestOutcome::passed) continue;
            passing.push_back(t->name);
            if (justified && passOnStubExplained(seen.testSources, t->name)) continue;
            unexplained.push_back(t->name);
            vacuous.push_back(t);
        }
        const bool oneFails = rules.testerRule == "one-fails";
        if (oneFails && failed > 0) {
            if (!passing.empty()) warning = std::format("WARNING: these pass against the stub, so they would pass with nothing implemented: {}\n", listed(passing));
            return;
        }
        const bool share = failed * 100 >= total * kStubFailPercent;
        const bool excused = justified && unexplained.empty() && !passing.empty() && failed * 2 >= total;
        if (!oneFails && (share || excused)) return;
        const std::string headline = std::format("only {} of {} tests fail against the stub: they do not exercise the contract", failed, total);
        std::string body = passing.empty() ? std::string{} : std::format("These pass against the stub, so they would pass with nothing implemented: {}\n", listed(passing));
        if (justified)
            body += "A test that rightly passes on the stub may stay: write `passes on stub: <reason>` in a comment on the line above it. At least half the tests must still fail.\n";
        std::vector<Diagnostic> found(1);
        found[0].message = headline;
        if (!vacuous.empty()) { found[0].test = vacuous.front()->name; found[0].file = vacuous.front()->file; found[0].line = vacuous.front()->line; }
        for (std::size_t i = 1; i < vacuous.size(); ++i) {
            Diagnostic d;
            d.test = vacuous[i]->name;
            d.file = vacuous[i]->file;
            d.line = vacuous[i]->line;
            d.message = "passes against the stub";
            found.push_back(std::move(d));
        }
        return refuse(v, FailureClass::testFailure, std::move(found), headline, body,
                      "make these tests check what the stub cannot give. Where the contract gives no way to observe a fact, do not invent a rule so that a "
                      "test fails: raise a CONCERN (missing) that says what a test would need.");
    }

    if (failed == 0) return;
    const std::string headline = std::format("{} of {} tests failed", failed, total);
    const std::string body = failuresText(run);
    v.findings.clear();   // the failures are the first cause
    if (namesMissingSymbol(std::format("{}\n{}", headline, body))) return refuseGap(v, seen, std::move(failures), std::format("{}\n{}", headline, body));

    const bool nearPass = total >= rules.nearPassMinTests && failed * 100 <= total * rules.nearPassMaxFailPercent;
    if (seen.previous) {
        const auto now = failingTestNames(run);
        std::vector<std::string> before = seen.previous->failingTests;
        std::ranges::sort(before);
        // The same few tests fail after a repair: the tests are suspect. Not when the FILES are the same too: the same failure of the same code says
        // nothing new about the tests.
        if (!seen.previous->sameFiles && now == before && total >= rules.sameFailuresMinTests && failed * 100 <= total * rules.sameFailuresMaxFailPercent)
            return refuse(v, FailureClass::sameFailures, std::move(failures), headline, body + "The same tests fail again: they may be wrong.\n",
                          "if the code is right, raise a CONCERN that says which test is wrong and why.");
        // A STUCK near pass: the files are the previous attempt's, so the repair changed nothing that stands.
        if (seen.previous->sameFiles && nearPass)
            return refuse(v, FailureClass::stuckNearPass, std::move(failures), headline, body, "change the code the first failure above runs: the last repair changed nothing.");
    }
    if (nearPass) return refuse(v, FailureClass::nearPass, std::move(failures), headline, body, "repair only what these failures name; the rest passes.");
    refuse(v, FailureClass::testFailure, std::move(failures), headline, body, "fix the first failure above, then the next.");
}

[[nodiscard]] std::string_view nameOf(Outcome outcome)
{
    switch (outcome) {
    case Outcome::pass: return "pass";
    case Outcome::fail: return "fail";
    case Outcome::infra: return "infra";
    }
    return "fail";
}

}  // namespace

std::string allFailuresText(const RunReport& report)
{
    std::string out;
    for (const auto* t : failedLeaves(report)) out += failText(*t);
    return out;
}

std::vector<std::string> failingTestNames(const RunReport& report)
{
    std::vector<std::string> names;
    for (const auto* t : failedLeaves(report)) names.push_back(t->parent.empty() ? t->name : std::format("{} > {}", t->parent, t->name));
    std::ranges::sort(names);
    const auto repeats = std::ranges::unique(names);
    names.erase(repeats.begin(), repeats.end());
    return names;
}

std::pair<int, int> gateTestCounts(const std::string& gateText)
{
    if (gateText.starts_with("GATE FAIL: ") && gateText.size() > 11 && std::isdigit(static_cast<unsigned char>(gateText[11]))) {
        const auto of = gateText.find(" of ", 11);
        if (of != std::string::npos && gateText.find(" tests failed", of) != std::string::npos) return {std::atoi(gateText.c_str() + 11), std::atoi(gateText.c_str() + of + 4)};
    }
    if (gateText.starts_with("GATE PASS: ")) if (const auto open = gateText.find('('); open != std::string::npos) return {0, std::atoi(gateText.c_str() + open + 1)};
    return {-1, -1};
}

std::string withoutAdvice(const std::string& gateText)
{
    std::string out;
    std::istringstream lines(gateText);
    for (std::string line; std::getline(lines, line);)
        if (!line.starts_with("Next: ")) out += line + "\n";
    return out;
}

std::string describeRules(const JudgeRules& rules)
{
    const std::string count = rules.countSubtests ? "subtests count one each" : "only top-level tests count";
    const std::string stub = rules.testerRule == "one-fails"
        ? std::string{"at least one must FAIL against the stubs (a test that passes against a stub checks nothing: it is accepted, and named as a warning)"}
        : rules.testerRule == "justified"
        ? std::format("at least {} % must FAIL against the stubs, or at least half when every test that passes against them says why in a "
                      "`passes on stub: <reason>` comment on the line above it", kStubFailPercent)
        : std::format("at least {} % must FAIL against the stubs (a test that passes against a stub checks nothing)", kStubFailPercent);
    return std::format("- Tester gate: the tests must load, number at least the item's minimum ({}), and {}. A file that fails while loading is a load error, "
                       "never a test.\n"
                       "- Developer gate: every test of the item's test files must pass. A failure with at least {} tests and at most {} % failing is a near "
                       "pass and is repaired rather than divided; the same tests failing again, with at least {} tests and at most {} % failing, sends the tests "
                       "back to the tester.\n",
                       count, stub, rules.nearPassMinTests, rules.nearPassMaxFailPercent, rules.sameFailuresMinTests, rules.sameFailuresMaxFailPercent);
}

Verdict judge(const GateObservation& seen, const JudgeRules& rules)
{
    Verdict v;
    v.rules = rules.id();
    if (seen.run) {
        v.tests = seen.run->leafCount();
        v.failed = seen.run->leafFailed();
    }
    const auto fault = [&](std::string message) {
        Diagnostic d;
        d.cls = FailureClass::harnessDefect;
        d.message = std::move(message);
        refuseInfra(v, std::move(d));
        return v;
    };
    if (std::ranges::find(kTesterRules, rules.testerRule) == kTesterRules.end()) return fault(std::format("unknown tester rule '{}'", rules.testerRule));

    if (!seen.scope.empty()) {   // row 1
        std::string body;
        for (std::size_t i = 1; i < seen.scope.size() && i < kShownFindings; ++i) body += seen.scope[i].message + "\n";
        const Diagnostic& first = seen.scope.front();
        refuse(v, first.cls, {}, first.message, body, "change only the item's own files, and write every one of them.");
        v.findings = seen.scope;
        for (auto& f : v.findings)
            if (f.hint.empty()) f.hint = "change only the item's own files, and write every one of them";
        return v;
    }

    // Row 3, before anything that would blame the worker.
    if (seen.run && seen.run->infra) { refuseInfra(v, *seen.run->infra); return v; }
    for (const auto& d : seen.precheck)
        if (failureCategory(d.cls) == FailureCategory::harness) { refuseInfra(v, d); return v; }
    if (seen.run)
        for (const auto& t : seen.run->tests)
            if (t.infra) {
                Diagnostic d = testFinding(t, FailureClass::testFailure);
                d.hint.clear();
                refuseInfra(v, std::move(d));
                return v;
            }

    std::string warning;
    if (!seen.precheck.empty()) refuseCompile(v, seen, seen.precheck, "does not compile");
    else if (seen.run) judgeRun(v, seen, rules, warning);
    else return fault("the gate observed no test run");

    if (v.forWorker.empty()) {   // nothing refused it
        v.outcome = Outcome::pass;
        v.findings.clear();
        v.forWorker = std::format("GATE PASS: {} attempt {} ({} tests, {} failing against stubs where expected)\n{}", seen.item, seen.attempt, v.tests, v.failed, warning);
        return v;
    }

    // Row 2: a section that was never accepted stands as a stub, so it is the FIRST cause of whatever failed.
    if (!seen.unacceptedSections.empty()) {
        std::string sections;
        for (const auto& s : seen.unacceptedSections) sections += (sections.empty() ? "" : ", ") + s;
        Diagnostic d;
        d.cls = FailureClass::unacceptedSection;
        d.message = std::format("never accepted: {}", sections);
        d.hint = "write the section(s) that were never accepted";
        v.cls = FailureClass::unacceptedSection;
        v.findings.insert(v.findings.begin(), std::move(d));
        const std::string_view head = "GATE FAIL: ";
        v.forWorker.insert(head.size(), std::format("FIRST CAUSE: never accepted: {} (a stub stands in its place; errors about unused code below are consequences)\n", sections));
    }
    return v;
}

std::string toJson(const Verdict& verdict)
{
    const bool passed = verdict.outcome == Outcome::pass;
    json::Writer w;
    w.beginObject().kv("schema", "verdict-1").kv("rules", verdict.rules).kv("outcome", nameOf(verdict.outcome));
    if (!passed) w.kv("class", toString(verdict.cls)).kv("category", toString(failureCategory(verdict.cls)));
    w.kvBool("burnsAttempt", !passed && burnsTaskAttempt(verdict.cls)).kv("tests", verdict.tests).kv("failed", verdict.failed).key("findings").beginArray();
    for (const auto& d : verdict.findings) json::writeDiagnostic(w, d);
    w.endArray().kv("forWorker", verdict.forWorker).endObject();
    return w.take();
}

std::expected<Verdict, std::string> verdictFromJson(std::string_view text)
{
    Verdict v;
    std::string schema, outcome, cls;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {   // unknown fields are the gate's context (item, attempt, kit ...): read by whoever needs them
                const std::string key{json::keyOf(f)};
                if (key == "schema") schema = json::toString(f.value());
                else if (key == "rules") v.rules = json::toString(f.value());
                else if (key == "outcome") outcome = json::toString(f.value());
                else if (key == "class") cls = json::toString(f.value());
                else if (key == "tests") v.tests = static_cast<int>(f.value().get_int64());
                else if (key == "failed") v.failed = static_cast<int>(f.value().get_int64());
                else if (key == "forWorker") v.forWorker = json::toString(f.value());
                else if (key == "findings") { for (auto entry : f.value().get_array()) v.findings.push_back(json::readDiagnostic(entry.get_object())); }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::format("the verdict is not valid JSON of the expected shape: {}", e.what()));
    }
    if (schema != "verdict-1") return std::unexpected(std::format("unsupported verdict schema '{}'", schema));
    if (outcome == "pass") v.outcome = Outcome::pass;
    else if (outcome == "fail") v.outcome = Outcome::fail;
    else if (outcome == "infra") v.outcome = Outcome::infra;
    else return std::unexpected(std::format("unknown verdict outcome '{}'", outcome));
    if (v.outcome != Outcome::pass) {
        const auto parsed = parseFailureClass(cls);
        if (!parsed) return std::unexpected(std::format("unknown failure class '{}'", cls));
        v.cls = *parsed;
    }
    return v;
}

}  // namespace sub0squad
