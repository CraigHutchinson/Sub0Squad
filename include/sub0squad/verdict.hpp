#pragma once
/// @file verdict.hpp
/// The judgement of a gate as a pure function of what was observed (docs/architecture/kit-core.md section 7): no clock, no file,
/// no environment. The same observation and rules give the same verdict on every machine, so a recorded run can be judged again.

#include "sub0squad/kit.hpp"
#include "sub0squad/test_report.hpp"

#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Who wrote what is judged. A coordinator writes nothing and is judged as a developer.
enum class Role { developer, tester, coordinator };

/// What the judge reads. Built by the gate from files; built by a replay from recorded runs.
struct GateObservation
{
    /// The attempt before this one.
    struct Previous
    {
        std::vector<std::string> failingTests;  ///< failingTestNames() of its run
        bool sameFiles = false;                 ///< this attempt's files are byte for byte that attempt's
    };

    std::string item;                             ///< named in the pass line
    int attempt = 1;
    Role role = Role::developer;
    int minTests = 0;                             ///< 0: the item gives none (JudgeRules::defaultMinTests)
    std::vector<Diagnostic> scope;                ///< allowlist and missing-file findings (scopeViolation, formatError)
    std::vector<Diagnostic> precheck;             ///< compile findings from the runner's precheck
    std::optional<RunReport> run;                 ///< absent when scope or precheck failed
    std::vector<std::string> testSources;         ///< the tester's test files' text (the "passes on stub:" comments)
    std::vector<std::string> unacceptedSections;  ///< fork sections still stubbed
    std::optional<Previous> previous;             ///< for "same failures" and "stuck near pass"
    std::vector<std::string> importedNames;       ///< "tests/x imports {a, b} from '../src/y'", for interface findings
};

enum class Outcome { pass, fail, infra };

/// The judge's answer, serialized as `verdict-1`.
struct Verdict
{
    Outcome outcome = Outcome::fail;
    FailureClass cls = FailureClass::testFailure;  ///< meaningless when outcome == pass
    int tests = 0, failed = 0;                     ///< leaf counts
    std::vector<Diagnostic> findings;              ///< first cause first; forWorker shows the first few, the file holds all
    std::string forWorker;                         ///< the text `gate.txt` carries: the findings, then one next step
    std::string rules;                             ///< JudgeRules::id() that judged it
};

[[nodiscard]] Verdict judge(const GateObservation& seen, const JudgeRules& rules);

/// The failed leaf tests of a run, as `parent > name`, sorted and without repeats: what "the same tests fail again" compares.
[[nodiscard]] std::vector<std::string> failingTestNames(const RunReport& report);

/// Every failed leaf test of a run, unclipped and numbered as `FAIL n - name: message`, in the run's order (what `failures.txt` carries).
[[nodiscard]] std::string allFailuresText(const RunReport& report);

/// Tests failed and tests run, from a gate's text (`GATE FAIL: 2 of 22 tests failed`, `GATE PASS: ... (22 tests, ...`); {-1, -1} when it says neither (the
/// file did not build, or nothing ran). Only a number right after "GATE FAIL: " counts: a compiler error that happens to contain " of " (`binding reference of
/// type`) is not "0 failing", which once ranked a draft that did not compile as the best one to restart from.
[[nodiscard]] std::pair<int, int> gateTestCounts(const std::string& gateText);

/// A gate's text without the verdict's advice lines (`Next: ...`): what a reader may search for names of the code. The advice is prose, and its words
/// ("name", "run") are also names of functions.
[[nodiscard]] std::string withoutAdvice(const std::string& gateText);

/// The worker-facing gate rules ("- Tester gate: ...", "- Developer gate: ..."), rendered from the rules the judge applies.
[[nodiscard]] std::string describeRules(const JudgeRules& rules);

[[nodiscard]] std::string toJson(const Verdict& verdict);
[[nodiscard]] std::expected<Verdict, std::string> verdictFromJson(std::string_view text);

}  // namespace sub0squad
