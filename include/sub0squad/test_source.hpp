#pragma once
/// @file test_source.hpp
/// The one reader of a test file: its tests, what each runs with (imports, helpers, hooks), and how a corrected test goes back into it. Read by layout, not by a
/// syntax tree: the canvas's tree names what a file declares, and a hook, a `let page;` or a `describe` body declares nothing. A statement ends where its
/// indentation closes, so a file that does not parse is still read.

#include "sub0squad/refusal.hpp"

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// A test as its file declares it.
struct TestBlock
{
    std::string title;            ///< as written; a template literal keeps its ``
    std::size_t from = 0, to = 0; ///< its first and last line, from 1
    std::string text;             ///< those lines
    std::string imports;          ///< the file's imports that it, or what it runs with, uses
    std::string helpers;          ///< what else of the file it runs with: the hooks in force (the file's, and those of each group around it) and the statements of the file or of those groups that it uses, directly or through one another
    std::string id;               ///< the content id of what it does: `text` and `helpers` without titles, comments or layout, so a renamed test is the same test
    bool skipped = false;
    bool skippable = false;       ///< a call with a plain title: one that is not can stand for several tests, or cannot be marked

    /// Whether it is the test a report calls `name`.
    [[nodiscard]] bool named(std::string_view name) const;
    /// All it runs with: `imports` and `helpers`.
    [[nodiscard]] std::string setup() const { return imports + helpers; }
};

/// The tests `source` declares: a call that opens a line with a title and more (`test('..', ..)`, `it(..)`, a wrapper of the file's own), a `def test..`, a
/// `TEST(..)`. One declared in any other way is not found.
[[nodiscard]] std::vector<TestBlock> testsIn(std::string_view source);
/// The one a report calls `name`; a plain title before a template that could give it.
[[nodiscard]] std::optional<TestBlock> testNamed(std::string_view source, std::string_view name);

/// `source` with the test called `name` marked `.skip`; unchanged when there is none that can be.
[[nodiscard]] std::string skipTest(std::string_view source, std::string_view name);

/// A corrected test: the test alone, and the statements around it that it was handed over with and runs with (imports, helpers, hooks), each at no indentation.
struct TestCorrection
{
    std::string test;
    std::vector<std::string> setup;
    bool operator==(const TestCorrection&) const = default;
};

/// What `given` corrects of `wrong`, a test of `source`: one test, alone or as a small file of its own, with its setup and the group around it. Setup that
/// `source` has already is left out, and a last line cut short of the one `wrong` closes with is completed. The error is why it is none, or `correctTest`'s.
[[nodiscard]] std::expected<TestCorrection, std::string> correctionIn(std::string_view given, std::string_view source, const TestBlock& wrong);

/// `source` with the test called `name` replaced and its setup made the file's, statement by statement and by name: what the file has already changes nothing; an
/// import, helper or hook of the same name or kind around the test is replaced; a new one is added. Made twice it changes nothing more. The error says
/// which statement has no one place in the file.
[[nodiscard]] std::expected<std::string, std::string> correctTest(std::string_view source, std::string_view name, const TestCorrection& correction);

/// Whether `text` checks anything, by the words of the test frameworks.
[[nodiscard]] bool assertsIn(std::string_view text);

/// Refusals (`skipped-step`) for tests that look up a DOM control and silently skip clicking or triggering it when nothing matches
/// (`if (btn) btn.click()` with no `else`, or `querySelector(...)?.click()`), letting the test continue and misattribute the failure.
[[nodiscard]] std::vector<Refusal> skippedStepRefusals(const std::string& path, std::string_view source);

/// "" or why `after` may not take the place of `before`, a file in which the test at line `corrected` (`TestBlock::from`) was put right: it declares other tests, or its
/// setup changes for a test that `mayChange` does not allow, or leaves one that checked something with nothing checked.
template <class MayChange>
[[nodiscard]] std::string setupProblem(std::string_view before, std::string_view after, std::size_t corrected, MayChange&& mayChange)
{
    const std::vector<TestBlock> was = testsIn(before), now = testsIn(after);
    if (was.size() != now.size()) return "with it the file declares " + std::to_string(now.size()) + " tests, not " + std::to_string(was.size());
    for (std::size_t i = 0; i < was.size(); ++i) {
        if (was[i].from == corrected || (was[i].id == now[i].id && was[i].imports == now[i].imports)) continue;
        if (!mayChange(was[i]))
            return "its imports, helpers or hooks change those that the test \"" + was[i].title + "\" runs with, which is not on trial: do it inside the corrected test, or in a helper of a new name";
        if ((assertsIn(was[i].helpers) && !assertsIn(now[i].helpers)) || (assertsIn(was[i].text + was[i].helpers) && !assertsIn(now[i].text + now[i].helpers)))
            return "with its helpers or hooks the test \"" + was[i].title + "\" checks less than it did";
    }
    return {};
}

}  // namespace sub0squad
