#pragma once
/// @file verdict.hpp
/// The judgement of a gate as a pure function of what was observed (docs/architecture/kit-core.md section 7): no clock, no file,
/// no environment. The same observation and rules give the same verdict on every machine, so a recorded run can be judged again.

#include "sub0squad/kit.hpp"
#include "sub0squad/refusal.hpp"
#include "sub0squad/test_report.hpp"

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What the node writes, as `Work` says it (node.hpp): a `code` node is judged on every test passing, a `tests` node on the intent of its tests, a `compose` node
/// writes nothing and is judged as `code` over its children's work.
enum class Role { code, tests, compose };

/// What a test says it is for (docs/architecture/loop-core.md section 5.7), written in a comment on one of the three lines above its declaration:
/// `// intent: guard: the stub already returns an empty list   covers: a2`. `unstated` is no `intent:` at all.
enum class IntentKind { unstated, fresh, preserve, fix, guard };
[[nodiscard]] std::string_view toString(IntentKind kind);   ///< `new` for `fresh`: the word a file uses

struct TestIntent
{
    IntentKind kind = IntentKind::unstated;
    std::string reason;                ///< a `guard`'s: why the test rightly passes before the change
    std::vector<std::string> covers;   ///< statement ids (`a2`, `R1`) the test is evidence for
    std::string problem;               ///< "" or what is wrong with the comment: an unknown word, a guard with no reason, a `covers:` entry that is no id
};

/// The intents the test files declare, by test name (a runner's `Class.method` is looked up as `method`). A test with no `intent:` and no `covers:` comment, and a
/// test whose declaration is not found, has no entry. The one reader of these comments.
/// The acceptance statements that no test of `sources` covers except those named: setting these tests aside would leave the statement unchecked.
[[nodiscard]] std::vector<std::string> onlyCoveredBy(const std::vector<std::string>& sources, const std::vector<std::string>& names);

[[nodiscard]] std::map<std::string, TestIntent> intentsOf(const std::vector<std::string>& sources, const std::vector<std::string>& names);

/// A file of the plan that the item at the gate does not write, as it stood in the gate's workspace.
struct OtherFile
{
    std::string path;
    std::string writer;    ///< the item that writes it; "" when none does (the plan's scaffold or given files)
    bool stub = false;     ///< the scaffold's stub of it stood there: its writer is not built before this item
    bool broken = false;   ///< it fails the runner's own check without this item's work and uses none of it (kit_gate.cpp looks when the errors point at it)
    std::vector<std::string> uses = {};   ///< of a broken file: the items whose files it uses, which may be able to mend it
};

/// Why no change to an item's own files can pass its gate (class `outsideReach`): what is at fault is the plan's scaffold, a missing edge, or a check that
/// asks what nobody can do.
struct OutsideReach
{
    std::vector<std::string> files;     ///< the files at fault
    std::vector<std::string> writers;   ///< of each of `files`, the item that writes it; "" when none does
    std::vector<std::string> uses;      ///< the items whose files those use: what they write may mend them
    bool shared = false;                ///< they break the build, which every item that has not built their writers compiles too
    std::string why;                    ///< in one sentence
    bool check = false;                 ///< `files` are test files that cannot pass as written: their writers are to change them
    bool operator==(const OutsideReach&) const = default;
};
[[nodiscard]] std::string toJson(const OutsideReach& outside);
/// nullopt when `text` is not that object.
[[nodiscard]] std::optional<OutsideReach> outsideReachFromJson(std::string_view text);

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
    Role role = Role::code;
    int minTests = 0;                             ///< 0: the item gives none (JudgeRules::defaultMinTests)
    std::vector<Diagnostic> scope;                ///< allowlist and missing-file findings (scopeViolation, formatError)
    std::vector<Diagnostic> precheck;             ///< compile findings from the runner's precheck
    std::optional<RunReport> run;                 ///< absent when scope or precheck failed
    /// The test-intent rule's baseline (a node that wrote tests and code): the same tests run before the change. Absent for a tester (its `run` is its baseline) and
    /// for a node that wrote no test.
    std::optional<RunReport> baseline;
    std::vector<std::string> ownTests;            ///< the test files this node itself wrote in this pass: the tests the test-intent rule judges (a tester with none named: all; a developer with none is judged as ever)
    std::vector<std::string> statementIds;        ///< the node's acceptance statements (`a1`..), for the evidence a verdict carries
    std::vector<std::string> lastPassing;         ///< names of the tests that passed in the node's last accepted verdict: one that still passes before the change and states no intent is `preserve`
    std::vector<std::string> testSources;         ///< the gate's test files' text (the "passes on stub:" and `intent:` comments)
    std::size_t declaredTests = 0;                ///< tests the gate's test files declare, counted from their text; 0: unknown
    std::vector<std::string> unacceptedSections;  ///< fork sections still stubbed
    std::optional<Previous> previous;             ///< for "same failures" and "stuck near pass"
    std::vector<std::string> importedNames;       ///< "tests/x imports {a, b} from '../src/y'", for interface findings
    std::vector<std::string> files;               ///< the item's own files
    std::vector<OtherFile> others;                ///< the plan's other files
    /// The static rule this pass's refusal puts on trial (refusal.hpp): the verdict carries it for the owner to judge.
    std::optional<RuleOnTrial> onTrial;
};

enum class Outcome { pass, fail, infra };

/// A statement of the node that passing tests cover (`covers:`): what the acceptance floor calls "met by a passing test".
struct StatementEvidence
{
    std::string id;
    std::vector<std::string> tests;   ///< the names of the passing tests that cover it
    bool operator==(const StatementEvidence&) const = default;
};

/// The judge's answer, serialized as `verdict-1`.
struct Verdict
{
    Outcome outcome = Outcome::fail;
    FailureClass cls = FailureClass::testFailure;  ///< meaningless when outcome == pass
    int tests = 0, failed = 0;                     ///< leaf counts
    std::vector<Diagnostic> findings;              ///< first cause first; forWorker shows the first few, the file holds all
    std::string forWorker;                         ///< the text `gate.txt` carries: the findings, then one next step
    std::string rules;                             ///< JudgeRules::id() that judged it
    /// Filled for a node that has acceptance statements and was run after its change (not a tester's stub run): the statements a passing test covers, and the names
    /// of every test that passed. Both stay out of the file when empty, so a node with no statements has the verdict it always had.
    std::vector<StatementEvidence> statements;
    std::vector<std::string> passing;
    std::vector<std::string> unproven;   ///< `new` tests that pass before the change: accepted, and on record as proving nothing
    /// A tester's accepted suite by name, as each test came out on the stubs: failing (as a new test must) or passing (a guard, a kept test or an unproven one).
    /// What a review of the tests cites; never evidence that a statement is met by code.
    std::vector<std::string> failsBefore, passesBefore;
    std::optional<RuleOnTrial> onTrial;  ///< the rule its refusal puts on trial (GateObservation::onTrial): the refusal stands until the owner judges the rule
    std::optional<OutsideReach> outside; ///< with class `outsideReach`: what is at fault
};

[[nodiscard]] Verdict judge(const GateObservation& seen, const JudgeRules& rules);

/// How many tests a test file's text declares: the lines that begin a `test(`, `it(`, `TEST_CASE(` or `def test_`. A table of tests made in a loop counts
/// once, so this is a floor and no more.
[[nodiscard]] std::size_t declaredTestCount(const std::string& source);

/// The files of `seen.others` that hold every located error of a check, build or load that failed; empty when one is anywhere else (the item's own file, a
/// kit's, the toolchain's) or none is located. Where an error stands is not proof of whose it is (an item's header breaks who includes it): `broken` is.
[[nodiscard]] std::vector<std::string> errorsInOthers(const GateObservation& seen);

/// The failed leaf tests of a run, as `parent > name`, sorted and without repeats: what "the same tests fail again" compares.
[[nodiscard]] std::vector<std::string> failingTestNames(const RunReport& report);

/// Every failed leaf test of a run, unclipped and numbered as `FAIL n - name: message`, in the run's order (what `failures.txt` carries).
[[nodiscard]] std::string allFailuresText(const RunReport& report);

/// Tests failed and tests run, from a gate's text (`GATE FAIL: 2 of 22 tests failed`, `GATE PASS: ... (22 tests, ...`); {-1, -1} when it says neither (the
/// file did not build, or nothing ran). Only a number right after "GATE FAIL: " counts: a compiler error that happens to contain " of " (`binding reference of
/// type`) is not "0 failing", which once ranked a draft that did not compile as the best one to restart from.
[[nodiscard]] std::pair<int, int> gateTestCounts(const std::string& gateText);

/// The sections a fork attempt never accepted, from its `fork.json` (`"failure":"sections-missing"`), as the comma-separated list the fork wrote; ""
/// when every section was accepted or the text is not such a record. Their stubs stand in the file, so every error about unused code is a CONSEQUENCE
/// (the gate's first cause, catalogue row 75).
[[nodiscard]] std::string unacceptedSections(const std::string& forkJson);
/// Whether a first error is of the `-Wunused-*` class (set but not used, defined but not used, unused variable, parameter or function).
[[nodiscard]] bool isUnusedConsequence(const std::string& firstError);

/// A gate's text without the verdict's advice lines (`Next: ...`): what a reader may search for names of the code. The advice is prose, and its words
/// ("name", "run") are also names of functions.
[[nodiscard]] std::string withoutAdvice(const std::string& gateText);

/// The worker-facing gate rules ("- Tester gate: ...", "- Developer gate: ...", "- Every gate: ..."), rendered from the rules the judge applies.
[[nodiscard]] std::string describeRules(const JudgeRules& rules);

/// The test rule as a model that writes or judges tests is told it, its one statement: a test of new behaviour fails against the stubs the way the kit's
/// language says (`stubFailure`), and one that rightly passes there carries the rule's guard marker behind the kit's `lineComment`. No kit or part text
/// restates it (`test_kit`). Empty for a kit whose tests hold no comment (a mesh contract is JSON).
[[nodiscard]] std::string describeTestRule(const KitManifest& kit);

/// What the kit fixes, for a role that writes, repairs or judges its items' work: the kit's brief, then the test rule.
[[nodiscard]] std::string kitBrief(const KitManifest& kit);

/// `text`, then `more` on a line of its own; `text` as it is when there is no more.
[[nodiscard]] std::string onNextLine(std::string text, std::string_view more);

[[nodiscard]] std::string toJson(const Verdict& verdict);
[[nodiscard]] std::expected<Verdict, std::string> verdictFromJson(std::string_view text);

}  // namespace sub0squad
