#pragma once
/// @file plan_checks.hpp
/// The mechanical checks of a plan a MODEL wrote (docs/proving/experiments.md). `Plan::validate` says whether a plan is well formed; these say whether it is
/// one the squad can succeed with, from the failures the first campaign found: tests nobody checked, a contract with no examples, an item with no
/// acceptance, a developer who is not held to any tests, a scaffold that does not carry the project's own stubs. Each problem is one plain sentence that the
/// planner is shown on its repair turn, so it says what to change.

#include "sub0squad/design.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/refusal.hpp"

#include <cstddef>
#include <optional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace sub0squad {

/// The fewest worked examples a contract must carry for an item that has tests (the tester's literals and the developer's code are both checked against them).
inline constexpr int kMinWorkedExamples = 3;

/// The slips a plan can be mended from without asking the model again (each costs a repair turn, and on a slow engine a turn is half an hour): a gate that
/// is not strict enough or asks for more tests than the examples can give, a developer not tied to the tester whose tests it is graded by (when exactly one
/// tester item owns those tests), a command-line program's `src/main.cpp` with no stub. Returns one sentence per mend made.
/// `kit` is the plan's root kit (its test suffix and plan rules); nullptr: the built-in kit the plan names.
[[nodiscard]] std::vector<std::string> mendPlan(Plan& plan, const KitManifest* kit = nullptr);

/// A code item whose contract says it uses a script another code item writes ("using the evaluator", "from './evaluator.js'") waits for that item: otherwise
/// its gate runs against the stub and fails whatever the worker writes. Adds the dependency where it makes no cycle, and describes each one added.
[[nodiscard]] std::vector<std::string> waitForNamedModules(Plan& plan);

/// The items `id` has yet to wait for because its accepted tests import what they write (`from '../src/tokenizer.js'` in `testSources`): a plan is made before
/// its tests, so only the tests can say. Without the wait they load that item's stub and fail whatever the worker writes. Never one that would make a cycle.
[[nodiscard]] std::vector<std::string> testImportWaits(const Plan& plan, const std::string& id, const std::vector<std::string>& testSources);

/// Why a tester's file can never pass: it opens the project's page (`openPage()`, no page of its own) to grade an item, and the page is written only after that
/// item is done (rule `page-later`), or it reads the page's HTML into a document of its own (rule `page-copy`, row 187). nullopt when it can. Seen on a hosted
/// run: a keyboard module's tests drove the placeholder page until its passes were spent.
[[nodiscard]] std::optional<Refusal> unpassablePageTest(const Plan& plan, const std::string& testFile, std::string_view source);

/// Problems with `plan`, empty when it passes. Pure: no files, no engine. `kit` as for mendPlan.
[[nodiscard]] std::vector<std::string> checkPlan(const Plan& plan, const KitManifest* kit = nullptr);

/// The "web-modules" rules that need no program (the syntax of the stubs is plan_scaffold.hpp's): a stub for every script a developer writes, an item that
/// writes the page, and a dependency wherever an item loads another's file. One line per problem; "" when there is none.
[[nodiscard]] std::string checkWebModules(const Plan& plan);

/// Deterministic static checks on web ESM scaffolds: every relative `import` resolves to a scaffold file, every named imported symbol is exported by the target
/// scaffold, the importing developer item depends on the target's owner, and local HTML `<script type="module" src="...">` paths resolve to scaffold files.
[[nodiscard]] std::vector<std::string> checkWebScaffoldImports(const Plan& plan);

/// Calls a developer's contract makes on another module (`boss.activate()`, "calls ai.getStates") that neither the item nor anything it depends on names:
/// the two sides disagree about the name, or nobody writes it. Only receivers that name a module of the plan count, so library calls are not reported.
struct UnmetCall
{
    std::string item, module, name;
    [[nodiscard]] std::string toText() const;
};
[[nodiscard]] std::vector<UnmetCall> unmetCalls(const Plan& plan);

/// A call a developer's contract makes on a module it does not depend on, where exactly one item of that module declares it: the dependency is added, where
/// it makes no cycle. Describes each one added.
[[nodiscard]] std::vector<std::string> waitForCalledModules(Plan& plan);

/// A plan made from a module design (design.hpp) has, for every leaf, the items `test-<leaf>` and `dev-<leaf>`, the leaf's dots written as `-` (a dot in an
/// item id means a division). One sentence per leaf that lacks one.
[[nodiscard]] std::vector<std::string> checkPlanCoversDesign(const Plan& plan, const DesignProjection& design);

/// The existing sources a reviewer says must change and no item writes ("no item edits `src/x.js`", the phrase the reviewer is told to use): each needs an owner.
/// The harness's own `gate.minTests`, which no model is asked for: a tester's gate asks for at least 3 tests, and no gate for more than its card's
/// worked examples can give. Each lowering of a count already there is appended to `mends`.
void deriveGateCounts(Plan& plan, std::vector<std::string>* mends = nullptr);

/// "" or how `cardText` contradicts a worked example: the same call (`f(1)`) given another value than the example gives it. The examples stay on a rewritten
/// card and the work is checked against them.
[[nodiscard]] std::string contradictedExample(std::string_view cardText, const std::vector<std::string>& examples);

/// Whether the request names the function of `signature` (`name(`, `` `name` ``, or a compound name such as `startWave` as a word).
[[nodiscard]] bool requestNames(std::string_view request, std::string_view signature);

[[nodiscard]] std::vector<std::string> unownedExistingFiles(const Plan& plan, std::string_view finding);

/// One FINDING line of a plan review.
struct PlanFinding
{
    std::string category, item, severity, text;
    std::vector<std::string> replaces{};   ///< the edits of the design brief it asks for, each the `<old> | <new>` of a `REPLACE` line under it (brief_amend.hpp)
    std::string outcome{};                 ///< what became of them
    /// The finding as the author of a card is told it: with what the design brief says since.
    [[nodiscard]] std::string told() const { return "[" + category + "] " + text + (outcome.empty() ? "" : " (" + outcome + ")"); }
    [[nodiscard]] bool blocks() const { return severity == "blocking"; }
    [[nodiscard]] bool needsWork() const { return severity == "blocking" || severity == "major"; }
};

/// What a plan review finding asks is bound by the harness's own rules (the kit's module format, its files, the parse checks of a card), which no reviewer
/// can change: a finding whose revision every module it went to had refused twice for one reason, cards that stood before it, asks for what the harness
/// refuses. It is overruled: from then on a finding of that category about that item is marked `overruled`, which neither blocks nor needs work, so it
/// is not sent again and does not hold the plan (calc-haiku-full-1: "classic scripts with no export" against the stub check, five rounds, no plan).
/// The key of a finding for that: its category and item.
[[nodiscard]] std::string overruleKey(const PlanFinding& finding);

/// The `DISPUTE | <finding> | <why>` lines of a module author's revision, each as "<finding>: <why>": what it says is wrong with the review, for the reviewer.
[[nodiscard]] std::vector<std::string> disputesIn(std::string_view reply);

/// Marks each finding of `findings` whose key is in `overruled` (key -> the refusal) as `overruled`, saying why in its text. Returns how many.
std::size_t overrule(std::vector<PlanFinding>& findings, const std::map<std::string, std::string>& overruled);

/// The findings of `routes` (each with the modules it was sent to) that every one of their modules' revisions was refused for (`refused`: module ->
/// the refusal), added to `overruled`; each with the refusal.
std::vector<std::pair<const PlanFinding*, std::string>> overruledBy(const std::vector<std::pair<const PlanFinding*, std::set<std::size_t>>>& routes,
                                                                   const std::map<std::size_t, std::string>& refused, std::map<std::string, std::string>& overruled);

/// Whether a contract declares any function (`name(`): a module whose contract declares none has nothing to export.
[[nodiscard]] bool declaresFunctions(std::string_view contract);

/// The new modules an `unowned:` blocking finding asks for: each `dev-app-<name>` it names that no module of `leafIds` has, as the module's id.
[[nodiscard]] std::vector<std::string> unownedNewModules(const PlanFinding& finding, const std::vector<std::string>& leafIds);

/// What a plan reviewer's reply says. `verdict` is worked out from the findings, not taken on trust: any blocking or major finding is "revise" whatever the
/// reply ends with; a reply without a VERDICT line and without such a finding was cut off before it judged and is "none".
struct PlanReply
{
    std::string verdict = "none";
    std::vector<PlanFinding> findings;
    std::vector<std::string> dropped;   ///< `FINDING` lines that could not be read (not five parts, or no known severity), and `REPLACE` lines that are not two parts under one
};
[[nodiscard]] PlanReply readPlanReply(std::string_view reply);

/// The names a finding is about (what it quotes in backticks, without argument lists), lower case.
[[nodiscard]] std::set<std::string> findingNames(std::string_view text);
/// Two findings are about the same disagreement: they quote mostly the same names, at least two of them.
[[nodiscard]] bool sameTopic(const std::set<std::string>& a, const std::set<std::string>& b);

/// Faults of a scaffold that have only one right answer, put right without asking a model: a code item that imports a file another code item writes waits
/// for it (where that makes no cycle), and a name its owner's contract states but its stub does not export is added to the stub. Describes each mend.
/// The stubs are added as transactions on `transactions` when it is given, so a caller can log them.
[[nodiscard]] std::vector<std::string> mendScaffoldImports(Plan& plan, Canvas* transactions = nullptr);

/// Test-first: a tester item is built before the code it grades. A finding that asks `test-x` to wait for `dev-x` can only make a cycle, so it is no finding.
[[nodiscard]] bool asksTesterToAwaitItsCode(const PlanFinding& finding);


}  // namespace sub0squad
