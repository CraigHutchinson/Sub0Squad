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
#include <filesystem>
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
/// tester item owns those tests), a command-line program's `src/main.cpp` with no stub, a check
/// on a page that is written only after the item it is to grade (it goes to the page's own items), an acceptance line on what another item's test file holds
/// (`demandOnTests`: it goes to that item). Returns one sentence per mend made.
/// `kit` is the plan's root kit (its test suffix and plan rules); nullptr: the built-in kit the plan names.
[[nodiscard]] std::vector<std::string> mendPlan(Plan& plan, const KitManifest* kit = nullptr);

/// A code item whose contract says it uses a script another code item writes ("using the evaluator", "from './evaluator.js'") waits for that item: otherwise
/// its gate runs against the stub and fails whatever the worker writes. Adds the dependency where it makes no cycle, and describes each one added.
[[nodiscard]] std::vector<std::string> waitForNamedModules(Plan& plan);

/// The items `id` has yet to wait for because its accepted tests import what they write (`from '../src/tokenizer.js'` in `testSources`) or open a page they
/// write: a plan is made before its tests, so only the tests can say. Without the wait they load that item's stub and fail whatever the worker writes. Never
/// one that would make a cycle.
[[nodiscard]] std::vector<std::string> testImportWaits(const Plan& plan, const std::string& id, const std::vector<std::string>& testSources);

/// A page of the project that a test's text opens in the browser, and the byte offset it says so at.
struct OpenedPage
{
    std::string path;
    std::size_t at = 0;
    std::size_t length = 0;   ///< of the call as it is written (`openPage({ path: 'index.html' })`)
};
/// The project's pages `text` opens: `openPage()` and every form of it that names no page of the test's own (`{ path }`, `{ url }`, only a size or a variable: the default is
/// `index.html`), and `goto('/about.html')` after it. A `const` object literal passed by name is read as written there; any other variable is not resolved, nor is one where the text names a page to pass on. `file` says how to read `text`: as that test file's code
/// (a call in a comment or a string is none), or, "", as the words of a card.
[[nodiscard]] std::vector<OpenedPage> pagesOpened(const std::string& file, std::string_view text);

/// The item outside `id`'s dependency closure that writes `path`: a test of `id` that needs the file meets the stub of it, whatever `id` writes. nullptr when
/// `id` writes it itself, waits for its writer, or no item writes it. The one rule for what tests open, on a card (`mendPlan`) and in a test (the gate).
[[nodiscard]] const WorkItem* ownerOutside(const Plan& plan, const std::string& id, const std::string& path);

/// The tester item whose test file the acceptance line `line` of `id` is about ("tests/a.test.mjs checks the title is Home"), when `id` does not write that file:
/// nothing `id` may change can meet the line, and its reviewers hold it to it all the same (calc-haiku-qt-3). That the tests build or pass is what `id` is
/// graded by, and is none. nullptr when the line is not such a one. Kept to by `mendPlan` for a new plan and by the architect for a revised card.
[[nodiscard]] const WorkItem* demandOnTests(const Plan& plan, const std::string& id, std::string_view line);

/// The script `item` writes beside the page that its own card keeps the page from loading: the card names what `index.html` loads, all of it other items' scripts, never
/// says that this one is loaded or imported, and no other item that writes code waits for `item` or names the script or what it exports. The gate refuses such a script whatever the worker writes, and tests that use
/// it do not count (calc-haiku-full-9: 17 passes). "" when there is none, or the card does not say what the page loads.
[[nodiscard]] std::string unloadedScript(const Plan& plan, const WorkItem& item);
/// The sentence that refuses a card for it: what is wrong and that the page can load it. The caller adds what else its reader can do.
[[nodiscard]] std::string unloadedScriptText(const std::string& script, const std::string& item);

/// Why a tester's file can never pass: it opens a page of the project (`pagesOpened`) to grade an item, and the page is written only after that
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
/// the two sides disagree about the name, or nobody writes it. Only receivers that name a module of the plan count, so library calls are not reported; nor is
/// a file's name ("layout.hpp (", a bracket set apart is prose, not a call), a method of the kit's own platform or vendored files, or what the contract says
/// is not to be called.
///
/// Also the fields read from a shared record of constants (`TUNING.bankMax`, where one code item's stub exports `TUNING`) that the record's own card says
/// nowhere: its author writes the record from that card, so the reader gets nothing. `owner` is that item.
///
/// Read from prose, so it is advice: it never refuses a plan.
struct UnmetCall
{
    std::string item, module, name;
    std::string owner{};   ///< set for a field read: the item that writes the record `module`
    [[nodiscard]] std::string toText() const;
};
[[nodiscard]] std::vector<UnmetCall> unmetCalls(const Plan& plan);

/// A call a developer's contract makes on a module it does not depend on, where exactly one item of that module declares it: the dependency is added, where
/// it makes no cycle. Describes each one added.
[[nodiscard]] std::vector<std::string> waitForCalledModules(Plan& plan);

/// A plan made from a module design (design.hpp) has, for every module it has built, the items `test-<id>` and `dev-<id>`, the id's dots written as `-` (a dot in
/// an item id means a division). One sentence per module that lacks one.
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
    std::vector<std::string> replaces{};   ///< the edits of the design brief it asks for, each the `<old> | <new>` of its `REPLACE` lines (brief_amend.hpp)
    std::string outcome{};                 ///< what became of them
    std::string id{};                      ///< `F<n>`, its name in every round it is open (`nameFindings`)
    /// The finding as the author of a card is told it: by its id, with what the design brief says since.
    [[nodiscard]] std::string told() const { return (id.empty() ? "" : id + " ") + "[" + category + "] " + text + (outcome.empty() ? "" : " (" + outcome + ")"); }
    [[nodiscard]] bool blocks() const { return severity == "blocking"; }
    [[nodiscard]] bool needsWork() const { return severity == "blocking" || severity == "major"; }
    /// It says that an item cannot pass its gate: no attempt at that item can succeed, whatever weight the reviewer gave it.
    [[nodiscard]] bool saysGateCannotPass() const;
    /// What a plan may not go to the workers with: a blocking finding, or a major one that says an item cannot pass its gate.
    [[nodiscard]] bool stops() const { return blocks() || (needsWork() && saysGateCannotPass()); }
};

/// Whether a finding is about the design brief: its item says so, whatever its category, or its category does.
[[nodiscard]] bool onBrief(const PlanFinding& finding);

/// What a plan review finding asks is bound by the harness's own rules (the kit's module format, its files, the parse checks of a card), which no reviewer
/// can change: a finding whose revision every module it went to had refused twice for one reason, cards that stood before it, asks for what the harness
/// refuses. It is overruled: from then on a finding of that category about that item and the same matter (`sameMatter`) is marked `overruled`, which neither
/// blocks nor needs work, so it is not sent again and does not hold the plan (calc-haiku-full-1: "classic scripts with no export" against the stub check, five
/// rounds, no plan). Another finding about that item is judged as any other.
struct Overruled
{
    PlanFinding finding;
    std::string why;   ///< the refusal
};

/// What a module's author says it needs and was not given: a `MISSING | <module id> | <what>` line of its reply.
struct MissingValue
{
    std::string module, what;
};
[[nodiscard]] std::vector<MissingValue> missingIn(std::string_view reply);

/// The `DISPUTE | <finding> | <why>` lines of a module author's revision, each as "<finding>: <why>": what it says is wrong with the review, for the reviewer.
[[nodiscard]] std::vector<std::string> disputesIn(std::string_view reply);

/// Marks each finding of `findings` that says again what is in `overruled` as `overruled`, saying why in its text. Returns how many.
std::size_t overrule(std::vector<PlanFinding>& findings, const std::vector<Overruled>& overruled);

/// The findings of `routes` (each with the modules it was sent to) that every one of their modules' revisions was refused for (`refused`: module ->
/// the refusal), added to `overruled`; each with the refusal.
std::vector<std::pair<const PlanFinding*, std::string>> overruledBy(const std::vector<std::pair<const PlanFinding*, std::set<std::size_t>>>& routes,
                                                                   const std::map<std::size_t, std::string>& refused, std::vector<Overruled>& overruled);

/// Whether a contract declares any function (`name(`): a module whose contract declares none has nothing to export.
[[nodiscard]] bool declaresFunctions(std::string_view contract);

/// Proximity / closeness match of a candidate module name (or `dev-`/`test-` item slug) against existing `leafIds`.
struct ModuleProximity
{
    std::string existingId;   ///< closest existing module id in `leafIds` ("" when none is close)
    std::size_t index = 0;    ///< index in `leafIds` when `!existingId.empty()`
    bool sameModule = false;  ///< separator/case-folded match, singular/plural stem match, or 1-edit typo on suffix >= 5 chars
    int distance = 0;         ///< suffix edit distance (0 for normalized/stem match; 1..2 for typo/close match)
    std::string hint;         ///< human-readable proximity hint when close (`sameModule` or near match)
};
[[nodiscard]] ModuleProximity matchModuleProximity(std::string_view candidate, const std::vector<std::string>& leafIds);

/// The new modules an `unowned:` blocking finding asks for: each `dev-app-<name>` it names that no module of `leafIds` has, as the module's id.
[[nodiscard]] std::vector<std::string> unownedNewModules(const PlanFinding& finding, const std::vector<std::string>& leafIds);

/// A `PRIOR | <id> | resolved|withdrawn|open | <why>` line of a review: what the reviewer says of a finding that was open when it was asked. `resolved`: the
/// plan no longer has the defect; `withdrawn`: it was none, or asks for what nobody may change.
struct PriorAnswer
{
    std::string id, state, why;
    [[nodiscard]] bool closes() const { return state != "open"; }
};

/// What a plan reviewer's reply says. `verdict` is worked out from the findings, not taken on trust: any blocking or major finding is "revise" whatever the
/// reply ends with; a reply without a VERDICT line and without such a finding was cut off before it judged and is "none".
/// A `FINDING` line with a column missing or a severity of its own making is still judged: by the severity wherever it stands, else as `major`.
/// A `REPLACE` line belongs to the finding on the brief it stands next to: the one above it, else the one below, which some reviewers write after its edits
/// (calc-haiku-full-6: the edit went to a card's finding, and the brief gained a rule that pointed at nothing).
struct PlanReply
{
    std::string verdict = "none";
    bool concluded = false;   ///< it gave a `VERDICT:` line
    bool whole = true;        ///< false: continued past its limit (`verdictStands`), so what it found counts and what it did not find does not
    std::vector<PlanFinding> findings{};   ///< one whose text begins with the id of an earlier finding (`F3: `) is that finding in other words
    std::vector<std::string> dropped{};    ///< `FINDING` lines that name nothing to judge, `REPLACE` lines that are not two parts next to a finding, `PRIOR` lines that answer nothing
    std::vector<PriorAnswer> answers{};
};
[[nodiscard]] PlanReply readPlanReply(std::string_view reply);
/// Gives each finding of `reply` its id: that of the finding of `asked` (what was open when the review was asked) it is, by the id it names or by being about the
/// same item and matter, else the next after `lastId`. One of `asked` that the reply answers `open` without writing it again is a finding of it too, so the
/// verdict counts it.
void nameFindings(PlanReply& reply, const std::vector<PlanFinding>& asked, int& lastId);

/// The names a finding is about (what it quotes in backticks, without argument lists), lower case.
[[nodiscard]] std::set<std::string> findingNames(std::string_view text);
/// Two findings are about the same disagreement: they quote mostly the same names, at least two of them.
[[nodiscard]] bool sameTopic(const std::set<std::string>& a, const std::set<std::string>& b);
/// Whether what `finding` says of `judged` was already so in `earlier`: it quotes the cards (in backticks or double quotes), and each card that holds a quote
/// held it then too. A review that did not say it of `earlier` missed it. False when it quotes no card, or quotes words written since: what it is about may be new.
[[nodiscard]] bool standsIn(const PlanFinding& finding, const Plan& judged, const Plan& earlier);
/// The findings that need work after a review: what it says (`now`, of the plan `judged`, named by `nameFindings`), and of `before` (what was open on the plan
/// `earlier`) each one nothing closed. The reviewer's answer closes one (one part of a sliced review that says it is open outweighs another that does not); so do
/// an edit it asked for, an overruling, and its author's dispute (`disputes`, a line `- <item>: <finding>: <why>` each) when the reviewer, told so, did not say
/// it again. One the reviewer did not answer, or calls minor, stays open only while its own card holds every word it quoted from it, or is as it was: a rewritten card keeps names a
/// finding quotes long after the defect is gone (tennis-haiku-full-2: 10 of 18 open findings).
[[nodiscard]] std::vector<PlanFinding> stillOpen(const std::vector<PlanFinding>& before, const PlanReply& now, const Plan& judged, const Plan& earlier,
                                                 const std::vector<Overruled>& overruled, std::string_view disputes);
/// Two texts are about the same thing: they quote the same names (an item's id only says who is told), or quote none and use mostly the same words.
[[nodiscard]] bool sameMatter(const std::string& a, const std::string& b);

/// What `plan`, an earlier round's taken back, takes of `later`, the plan its round's `findings` were said of: the items that share a test file, together, when
/// a later round changed them, each kept its contract, files, dependencies, gate and stubs, and no blocking or major finding names one (by id, module or
/// file). Nothing when such a finding names none. Returns the ids taken.
[[nodiscard]] std::vector<std::string> carryUnfaulted(Plan& plan, const Plan& later, const std::vector<PlanFinding>& findings);

/// Faults of a scaffold that have only one right answer, put right without asking a model: a code item that imports a file another code item writes waits
/// for it (where that makes no cycle), and a name its owner's contract states but its stub does not export is added to the stub. Describes each mend.
/// The stubs are added as transactions on `transactions` when it is given, so a caller can log them.
[[nodiscard]] std::vector<std::string> mendScaffoldImports(Plan& plan, Canvas* transactions = nullptr);

/// Those of `files` that the file `path` of `root` uses, itself or through one it uses, nearest first: the ones it names (`#include "x.hpp"`, `from './x.js'`).
[[nodiscard]] std::vector<std::string> filesUsed(const std::filesystem::path& root, const std::string& path, const std::vector<std::string>& files);

}  // namespace sub0squad
