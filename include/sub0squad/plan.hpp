#pragma once
/// @file plan.hpp
/// `plan-4`: the data a planner produces. A plan is validated as data and never executed on trust (DESIGN.md section 6 (archived: docs/archive.md)).
/// `plan-4` (docs/architecture/loop-core.md section 5.3) states no kind of worker (a node's work is derived from its files, node.hpp) and has a contract revision,
/// constraints, an optional budget and narrowing per node, and acceptance and constraints at the root. It is the only plan format: a plan-3 is refused.

#include <cstdint>
#include <expected>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

class KitCatalogue;

/// The whole input of one small item (SQUAD_UX_AND_HARNESS.md section 3 (archived: docs/archive.md)).
struct WorkCard
{
    std::string context;                  ///< one or two sentences: why this item exists
    std::string contract;                 ///< the interface, as code or a table
    std::vector<std::string> acceptance;  ///< observable checks
    std::vector<std::string> include;     ///< files from accepted dependency outputs to inline (size capped)
    std::vector<std::string> notes;
    /// Worked examples of the contract, one per line (`2 + 3 * 4 = 14`): checkable facts the planner commits to, shown to the tester AND the developer
    /// (docs/proving/experiments.md). A real project's author can write them, which a reference implementation is not.
    std::vector<std::string> examples;
    [[nodiscard]] int estimatedTokens() const;  ///< length/4 over every field
};

/// What a node may spend of its own, at most (`plan-4`): the division's share is the other limit and the smaller one holds (docs/architecture/loop-core.md C2). 0: no limit of its own.
struct NodeBudget
{
    int passes = 0;
    std::int64_t tokens = 0;
    double costUnits = 0;
    int wallSeconds = 0;
    [[nodiscard]] bool any() const { return passes || tokens || costUnits > 0 || wallSeconds; }
    bool operator==(const NodeBudget&) const = default;
};

/// True for a path under `tests/`: the files a tester writes and a developer never does. The one rule every plan check and `workOf` (node.hpp) read.
[[nodiscard]] bool isTestPath(std::string_view path);

/// Declarative gate. A plan never carries commands: the item's kit says what runs, and a tester's item is judged as one.
struct GateSpec
{
    std::vector<std::string> tests;  ///< workspace-relative test files
    int minTests = 1;
};

/// A consumer's decision about one module. Reuse pins an immutable in-house revision.
struct PartUse
{
    std::string module, origin, decision, ref, sha256, contract, reason, test;
    std::vector<std::string> examples, rejected;
    std::string outputRef{}, migration{}; ///< A proposed release. The worker cannot publish it.
    bool operator==(const PartUse&) const = default;
};
/// The same decisions in the plan and the module author's revision packet.
[[nodiscard]] std::string partUsesJson(const std::vector<PartUse>& choices);

/// One unit of delegated work.
struct WorkItem
{
    std::string id;                  ///< short, [a-z0-9_-]
    std::string title;
    std::string goal;
    std::vector<std::string> files;  ///< the editable-file allowlist, relative paths; disjoint across items
    std::vector<std::string> deps;   ///< items that must be accepted first
    int complexity = 1;              ///< planner's estimate 1..5 (input to the decision policy)
    WorkCard card{};
    GateSpec gate{};
    /// The part of its files this item owns, a dotted region name (docs/sessions/design-first.md 3.8); empty: the whole files. Two items may list one file only
    /// when both name regions and neither region holds the other, and only with SUB0SQUAD_CANVAS_TARGET=1: nothing merges their outputs yet.
    std::string region{};
    std::string kit{};               ///< the kit of this item ("web/library@1"); empty: the plan's root kit
    int rev = 1;                              ///< the revision of this node's contract; only `reviseContract` raises it (a revision of the whole item, journalled)
    std::vector<std::string> constraints{};    ///< this node's own; its effective ones are its own plus every ancestor's (`constraintsOf`)
    NodeBudget budget{};                      ///< a limit of its own, never wider than the division gives
    std::vector<PartUse> parts{};             ///< read-only imports and proposed outputs
};

/// A file the PLAN supplies to every workspace: the project's own interface (a header, the stubs of what developers will write). The kit keeps the
/// build files and test helpers (CMakeLists.txt, tests/helpers/); the project's contract is the planner's to write (docs/proving/experiments.md).
struct PlanFile
{
    std::string path, content;
};

/// Something the request asks for that the kit cannot build or check. The planner declares it instead of dropping or faking the feature.
struct PlanLimitation
{
    std::string need;      ///< the part of the request
    std::string missing;   ///< what the kit lacks
    std::string proposal;  ///< what would handle it
    bool blocking = false; ///< the feature cannot be delivered as asked: nothing is built until the owner answers
    std::string kit{};     ///< the kit that lacks it
    std::string wants{};   ///< the kit that would have it
};

/// Something a check of the harness finds wrong with a plan, as data: whoever sends it on reads whose it is here, and nobody reads it back out of the text.
struct PlanProblem
{
    std::string rule;                 ///< the check, by its name: one word, the same whatever it was found in
    std::vector<std::string> items{};   ///< the items whose cards have to change; empty: it is the plan's, or that of whoever writes a file of `over`
    std::vector<std::string> over{};    ///< what it is over besides: the other items, the files and the names
    std::string text;                 ///< the sentence whoever puts it right is shown

    /// What it is known by from one plan to the next: the rule, on the same items, over the same things.
    [[nodiscard]] std::string key() const;
    friend bool operator==(const PlanProblem&, const PlanProblem&) = default;
};
using PlanProblems = std::vector<PlanProblem>;
/// The sentences, a line each.
[[nodiscard]] std::string toText(const PlanProblems& problems);

struct Plan
{
    static constexpr int kCardBudgetTokens = 1500;  ///< base card size gate for leaf/small items; scales smoothly with fan-in and project size up to 2x
    static constexpr std::size_t kMaxStatements = 128;   ///< the most acceptance statements (or constraints) a list holds
    static constexpr std::size_t kStatementBytes = 400;  ///< the longest one, in bytes
    /// Both sizes are estimates an author cannot measure while it writes, so what passes one by no more than a tenth is taken and listed by `overLimit`: a call to
    /// have a few bytes cut costs more than they do (20 refusals of the ten Haiku runs of 2026-12-29 were by 8 % or less). Authors are told the limit alone.
    [[nodiscard]] static constexpr std::size_t mostTaken(std::size_t limit) { return limit + limit / 10; }
    /// Scaled per-item card token budget: keeps `base` for small/leaf items (<= 3 deps, <= 6 modules),
    /// while loosening smoothly for high-fan-in coordinators and larger projects up to `2 * base`.
    [[nodiscard]] static int scaledCardBudget(int base, std::size_t depCount, std::size_t moduleCount = 0);
    /// The card budget of `item` in this plan: `base` scaled by what it (for a test, its developer too) waits for and by the modules there are.
    [[nodiscard]] int cardBudgetOf(const WorkItem& item, int base = kCardBudgetTokens) const;
    /// The tokens of `item`'s card that are its own to cut. The contract and the examples the harness copied into a test's card from its developer's
    /// (division.hpp, `testsContract`) are counted once, there: a test's author told to cut them has nothing to cut (tennis-haiku-full-2: five refusals).
    [[nodiscard]] int ownCardTokens(const WorkItem& item) const;
    /// What of this plan is past a stated limit, taken or not.
    struct OverLimit { std::string subject, text; };   ///< the item (or "plan"), and by how much what of it is over
    [[nodiscard]] std::vector<OverLimit> overLimit(int cardBudgetTokens = kCardBudgetTokens) const;
    std::string task;
    std::string kit;                   ///< the root kit ("web/app@1")
    std::string project;               ///< project name
    std::string document = "exclusive"; ///< "exclusive" (default, disjoint files) | "shared" (one shared document with disjoint region claims)
    std::vector<WorkItem> items;
    std::vector<std::string> reasons;  ///< why the planner chose this split (or none), kept with the decision record
    std::vector<PlanFile> scaffold;    ///< the project's interface and stubs, written into every workspace over the kit's own files
    /// Acceptance tests the plan's AUTHOR supplies (the owner or an architect writing the plan by hand, `project plan --file`): files under `tests/`,
    /// written into every workspace and the integrated project, editable by no item, graded like a tester's. A model planner may not supply them: the
    /// squad's own tests come from tester items, never from the plan that is judged by them.
    std::vector<PlanFile> given;
    std::vector<PlanFile> base;   ///< the files of the product this run builds on (`--base`): every workspace starts from them; no stub rule judges them
    std::vector<PlanLimitation> limitations;  ///< put to the owner before the items run
    std::vector<std::string> acceptance{};  ///< what the whole request must satisfy, as observable statements (root clauses R1, R2, ...)
    std::vector<std::string> constraints{};  ///< what every node must respect

    [[nodiscard]] std::string toJson() const;
    /// Parse and validate: unique ids, known deps, acyclic, disjoint relative files, at least one item (no upper limit), cards within `cardBudgetTokens`. A plan-3 (or plan-2) is refused: write plan-4.
    [[nodiscard]] static std::expected<Plan, std::string> fromJson(std::string_view text, int cardBudgetTokens = kCardBudgetTokens);
    /// The plan a text describes, not yet checked as a whole (`fromJson` is this and then `validate`): for a part of a plan whose ids, files and dependencies the
    /// caller sets itself before it checks them.
    [[nodiscard]] static std::expected<Plan, std::string> read(std::string_view text);
    [[nodiscard]] const WorkItem* find(std::string_view id) const;
    /// Ids of every item `id` depends on, directly or not.
    [[nodiscard]] std::set<std::string> dependencyClosure(const std::string& id) const;
    /// The kit id of `item`: its own, else the root kit.
    [[nodiscard]] std::string kitOf(const WorkItem& item) const;
    /// The checks that need the kits: every kit installed; an item's kit is the root or one the root lists in `children`; a file belongs to items of
    /// one kit; a gate's test files end in their kit's `testSuffix`; the plan's scaffold never replaces a kit instrument.
    [[nodiscard]] std::expected<void, PlanProblem> validateKits(const KitCatalogue& kits) const;
    /// All structural checks (ids, dependencies, cycles, disjoint files, cards, gates): the first that fails; a card's size names every card
    /// over it. `fromJson` runs this after parsing.
    [[nodiscard]] std::expected<void, PlanProblem> validate(int cardBudgetTokens = kCardBudgetTokens) const;
    /// Divide and conquer: replace item `parentId` by the items of `fragment` (a self-contained plan). Fragment ids are prefixed with
    /// `parentId + "."`; fragment roots inherit the parent's dependencies; whatever depended on the parent now depends on the fragment's
    /// leaves; the fragment's files must cover the parent's; the depth limit is the ladder's (`delegate.maxDepth`). The result is validated.
    [[nodiscard]] static std::expected<Plan, std::string> amended(const Plan& base, const std::string& parentId, const Plan& fragment, int cardBudgetTokens = kCardBudgetTokens);
};

}  // namespace sub0squad
