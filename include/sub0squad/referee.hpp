#pragma once
/// @file referee.hpp
/// A check is on trial until some draft passes it. A test nobody has passed yet may be wrong itself, or follow a card line that cannot hold, and a worker
/// sent back to it spends pass after pass on code that was right. So the first time such a test fails, one judge reads it with both cards, the kit's facts,
/// the draft and what was observed, and rules what is at fault: the `product` (the worker is sent back, told why), the `test`, or the `card line`. A test or
/// a card line at fault is put right and the same draft judged again. A failing test that its author hands back unchanged is set aside: skipped, and
/// reported as a gap. A test is known by what it does, not by its title: `TestBlock::id`.
/// A test that passes is tried too when the draft's author and its reviewer both say that the card and the tests exclude each other: neither can settle that,
/// and a draft sent back for it comes back as it was. The same judge says which of the two holds.

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sub0squad {

struct ContractChange;

/// One failed test of a gate's `verdict.json`.
struct FailedTest
{
    std::string name, file;   ///< the test's name, and its file in the project
    int line = 0;
    std::string expected, actual, message;
};
[[nodiscard]] std::vector<FailedTest> failedTestsIn(std::string_view verdictJson);

/// `failedTestsIn`, as (file, name).
[[nodiscard]] std::vector<std::pair<std::string, std::string>> failingTestsIn(std::string_view verdictJson);

/// The two values are the same number to one part in a thousand million and written differently, and the assertion compared numbers (its message quotes no
/// text): a test that asks for more digits than arithmetic gives is wrong whatever the code, and needs nobody to say so.
[[nodiscard]] bool onlyRounding(const FailedTest& test);

/// The test asks what nobody can do, in the words of the helper that refused it (`kMisuseMarker`): no code under test can pass it.
[[nodiscard]] bool asksTheImpossible(const FailedTest& test);

/// Whether a gate's `verdict.json` is a near pass under `rules` (`JudgeRules::nearPass`): code that is repaired, not divided.
[[nodiscard]] bool mostlyPassing(std::string_view verdictJson, const JudgeRules& rules = {});

/// A test as its file declares it.
struct TestBlock
{
    std::string title;            ///< as written; a template literal keeps its `${...}`
    std::size_t from = 0, to = 0; ///< its first and last line, from 1
    std::string text;             ///< those lines
    std::string helpers;          ///< the file's own top-level statements it uses, directly or through one another
    std::string id;               ///< the content id of what it does: `text` and `helpers` without titles, comments or layout, so a renamed test is the same test
    bool skipped = false;
    bool skippable = false;       ///< a call with a plain title: one that is not can stand for several tests, or cannot be marked

    /// Whether it is the test a report calls `name`.
    [[nodiscard]] bool named(std::string_view name) const;
};

/// The tests `source` declares: a call that opens a line with a title and more (`test('..', ..)`, `it(..)`, a wrapper of the file's own), a `def test..`, a
/// `TEST(..)`. One declared in any other way is not found.
[[nodiscard]] std::vector<TestBlock> testsIn(std::string_view source);
/// The one a report calls `name`; a plain title before a template that could give it.
[[nodiscard]] std::optional<TestBlock> testNamed(std::string_view source, std::string_view name);

/// `source` with the test called `name` marked `.skip`; unchanged when there is none that can be.
[[nodiscard]] std::string skipTest(std::string_view source, std::string_view name);

/// `source` with the test called `name` replaced by `text`; unchanged when there is none.
[[nodiscard]] std::string replaceTest(std::string_view source, std::string_view name, std::string_view text);

/// A test the harness set aside: a known gap of the delivery.
struct SetAside
{
    std::string file, name, id;   ///< `id`: `TestBlock::id`
    int number = 0;               ///< what the gate called it in its report (`FAIL 19 - ..`), 0 when it did not say
    std::size_t from = 0, to = 0; ///< its lines
    std::string why;
    bool operator==(const SetAside&) const = default;

    /// Whether `text` is about this test: it gives its title, its number in the report, or a line of it. `ofItsFile`: a bare number means a test of its file.
    [[nodiscard]] bool meantBy(std::string_view text, bool ofItsFile) const;
};

/// `gaps.json`: the tests set aside at a pass.
[[nodiscard]] std::string setAsideJson(const std::vector<SetAside>& tests);
[[nodiscard]] std::vector<SetAside> setAsideIn(std::string_view json);

/// Sets `tests` (`setAsideJson`) of `testsItem` aside for a pass of `item`: each is skipped in the accepted tests, or in the pass's own when `item` writes them,
/// and added to the pass's `gaps.json`. What was done and what could not be, a line each.
[[nodiscard]] std::vector<std::string> applySetAside(const std::filesystem::path& workflowDir, const std::string& testsItem, const std::string& item, int pass, std::string_view tests);

/// Whether a test that was set aside is still skipped in the accepted tests; one that cannot be read is.
[[nodiscard]] bool stillAside(const std::filesystem::path& workflowDir, const Plan& plan, const SetAside& gap);

/// A failing test as the judge gets it.
struct TrialCase
{
    std::string testsItem;   ///< the item that writes it
    FailedTest failure;
    TestBlock test;
    int number = 0;          ///< what the gate called it in its report, 0 when it did not say
    std::string source;      ///< its whole file
    bool passes = false;     ///< it passes, and is said to exclude the card (`Trial::contradiction`)
};

/// What a judge ruled of one test.
struct TestRuling
{
    std::string testsItem, file, name, id;
    std::string ruling;                 ///< `product`, `test` or `card line`
    std::string quote, why;
    std::string test{}, amendedId{};    ///< the corrected test and its id; empty for `product`, and for a `card line` whose test holds as it is
    bool passes = false;                ///< `TrialCase::passes`: `product` then says that test and card hold together
    std::vector<std::string> amends{};  ///< the card edits (`<old> | <new>`) of a `card line`
    bool operator==(const TestRuling&) const = default;
};

/// `referee.json`: a judge's rulings.
struct Judgement
{
    std::vector<TestRuling> rulings;
    std::vector<std::string> settles{};   ///< the claims (`Trial::contradiction`) that these rulings put right
    /// The card edits of all the rulings, each once: two tests can fall to the same line.
    [[nodiscard]] std::vector<std::string> amends() const;
    bool operator==(const Judgement&) const = default;
};
[[nodiscard]] std::string toJson(const Judgement& judgement);
[[nodiscard]] std::expected<Judgement, std::string> judgementFromJson(std::string_view json);
/// Whether `change` is what the judge of pass `pass` of `item` amended on the cards, and nothing more: the tests they grade were ruled on with them.
[[nodiscard]] bool ruledOnTests(const std::filesystem::path& workflowDir, const std::string& item, int pass, const ContractChange& change);

/// What a judge's reply rules of each of `cases`, in their order: the ruling, or why there is none that holds. One that does not hold costs no other. A ruling
/// quotes words of `evidence` (the cards, the kit's facts, the request, what was observed, the modules the draft ran with); one that finds the test at fault
/// may quote that test. A test at fault comes with a corrected one that is another test, still asserts, and is not skipped. A card line at fault comes with the edit that puts it right, and with a corrected
/// test when the test changes with it: left out or given as it was, the test holds. The error is a reply that cannot be read at all.
[[nodiscard]] std::expected<std::vector<std::expected<TestRuling, std::string>>, std::string> rulingsFromReply(std::string_view reply, const std::vector<TrialCase>& cases,
                                                                                                             std::string_view evidence);

/// Puts the corrected tests of the judgement on a pass of `item` in the accepted tests of `testsItem`, or in the pass's own when `item` writes them. What was
/// done and what could not be, a line each.
[[nodiscard]] std::vector<std::string> applyRulings(const std::filesystem::path& workflowDir, const std::string& testsItem, const std::string& item, int pass);

/// How the failing tests of a node stand with whoever writes them, as the findings of the run say (finding_replay.hpp).
struct TestsStanding
{
    bool mayAsk = true;                        ///< their author may be asked about one of those failing now (it was not, or not on these grounds), or about what no gate has judged
    std::set<std::string> returned, aside;     ///< the tests (`TestBlock::id`) it was sent and handed over as they were, and those set aside
};

/// The tests on trial at one pass: the failing ones that no draft of the item has passed, or the passing ones said to exclude the card.
struct Trial
{
    std::vector<TrialCase> unjudged;                             ///< no judge has ruled on them
    std::vector<std::pair<std::string, SetAside>> aside;         ///< to set aside, with the item that writes each
    /// What the author (a `wrong` or `contradictory` concern) and the reviewer (a `wrong` finding traced to `contract`) say of the tests of a pass that passed
    /// its gate, by `fingerprintOf`; empty unless both do. `unjudged` then holds the tests they name, or whose code they quote.
    std::vector<std::string> contradiction{};
    std::set<std::string> settled{};                             ///< the claims a judge has put right, at this pass or before
};
/// The trial of `item` at `pass`: of the tests written for it, and of its own that ask the impossible (a failure of any other of its own is its work to do).
/// `standing`: one its author was sent back and handed over as it was is set aside, unless a judge held that the cards ask for it (`product`): then its author
/// and a judge agree on it, and the failure is the product's. So is one set aside before, one
/// that only asks for more digits than arithmetic gives, and one that asks the impossible, whatever was ruled of it, once a judge has read it or none will
/// (`noJudge`); its own author is told first. Never one that is the only cover of an obligation of the request (`R<n>`), or that cannot be skipped.
[[nodiscard]] Trial trialOf(const std::filesystem::path& workflowDir, const Plan& plan, const WorkItem& item, int pass, const TestsStanding& standing = {}, bool noJudge = false);

/// The tests `failed` at `pass` as they would be set aside, each with the item that writes it; nullopt when one cannot be (`trialOf`), whose failure stands.
[[nodiscard]] std::optional<std::vector<std::pair<std::string, SetAside>>> gapsOf(const std::filesystem::path& workflowDir, const Plan& plan, const WorkItem& item, int pass,
                                                                                 const std::string& why);

}  // namespace sub0squad
