#pragma once
/// @file plan.hpp
/// `plan-3` and `plan-4`: the data a planner produces. A plan is validated as data and never executed on trust (DESIGN.md section 6 (archived: docs/ARCHIVE.md)).
/// `plan-4` (docs/architecture/loop-core.md section 5.3) is `plan-3` without `persona` (a node's work is derived from its files, node.hpp) and with a contract
/// revision, constraints, an optional budget and narrowing per node, and acceptance and constraints at the root. Both are read; `Plan::schema` says which one a
/// plan is and `toJson` writes that one, so a plan-3 keeps its bytes. plan-3 is retired in step 9 of the design.

#include <cstdint>
#include <expected>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

class KitCatalogue;

/// The whole input of one small item (SQUAD_UX_AND_HARNESS.md section 3 (archived: docs/ARCHIVE.md)).
struct WorkCard
{
    std::string context;                  ///< one or two sentences: why this item exists
    std::string contract;                 ///< the interface, as code or a table
    std::vector<std::string> acceptance;  ///< observable checks
    std::vector<std::string> include;     ///< files from accepted dependency outputs to inline (size capped)
    std::vector<std::string> notes;
    /// Worked examples of the contract, one per line (`2 + 3 * 4 = 14`): checkable facts the planner commits to, shown to the tester AND the developer
    /// (docs/CLEAN_SLATE.md section 3). A real project's author can write them, which a reference implementation is not.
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

/// One unit of delegated work.
struct WorkItem
{
    std::string id;                  ///< short, [a-z0-9_-]
    std::string title;
    std::string goal;
    std::vector<std::string> files;  ///< the editable-file allowlist, relative paths; disjoint across items
    std::vector<std::string> deps;   ///< items that must be accepted first
    int complexity = 1;              ///< planner's estimate 1..5 (input to the decision policy)
    /// developer | tester | integrator. In a plan-3 the planner's word (it must agree with the files); in a plan-4 it is DERIVED from the files when the plan is read
    /// (code, tests, compose; a `mixed` node is a developer's) and never written. Until step 9 of the design the engine still reads it; new code asks `workOf`.
    std::string persona = "developer";
    WorkCard card{};
    GateSpec gate{};
    /// The part of its files this item owns, a dotted region name (docs/sessions/design-first.md 3.8); empty: the whole files. Two items may list one file only
    /// when both name regions and neither region holds the other, and only with SUB0SQUAD_CANVAS_TARGET=1: nothing merges their outputs yet.
    std::string region{};
    std::string kit{};               ///< the kit of this item ("web/library@1"); empty: the plan's root kit
    // plan-4 (a plan-3 holds the defaults):
    int rev = 1;                              ///< the revision of this node's contract; only `reviseContract` raises it (a revision of the whole item, journalled)
    std::vector<std::string> constraints{};    ///< this node's own; its effective ones are its own plus every ancestor's (`constraintsOf`)
    NodeBudget budget{};                      ///< a limit of its own, never wider than the division gives
    std::map<std::string, std::string> narrow{};   ///< process-2 parameters this node narrows (`critique.reviewer`, `critique.panel`, `critique.scope`, `delegate.maxDepth`)
};

/// A file the PLAN supplies to every workspace: the project's own interface (a header, the stubs of what developers will write). The kit keeps the
/// build files and test helpers (CMakeLists.txt, tests/helpers/); the project's contract is the planner's to write (docs/CLEAN_SLATE.md).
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

struct Plan
{
    static constexpr int kCardBudgetTokens = 1500;  ///< the size a work card is refused over: what the check enforces and what the planner is told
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
    std::vector<PlanLimitation> limitations;  ///< put to the owner before the items run
    int schema = 3;                    ///< 3 or 4: which format this plan is read from and written as
    std::vector<std::string> acceptance{};  ///< plan-4: what the whole request must satisfy, as observable statements (root clauses R1, R2, ...)
    std::vector<std::string> constraints{};  ///< plan-4: what every node must respect

    [[nodiscard]] std::string toJson() const;
    /// Parse and validate: unique ids, known deps, acyclic, disjoint relative files, at least one item (no upper limit), personas write only their own kind
    /// of file (a plan-3) or no persona at all (a plan-4: refused naming the replacement), cards within `cardBudgetTokens`. A plan-2 is refused.
    [[nodiscard]] static std::expected<Plan, std::string> fromJson(std::string_view text, int cardBudgetTokens = kCardBudgetTokens);
    [[nodiscard]] const WorkItem* find(std::string_view id) const;
    /// Ids of every item `id` depends on, directly or not.
    [[nodiscard]] std::set<std::string> dependencyClosure(const std::string& id) const;
    /// The kit id of `item`: its own, else the root kit.
    [[nodiscard]] std::string kitOf(const WorkItem& item) const;
    /// The checks that need the kits: every kit installed; an item's kit is the root or one the root lists in `children`; a file belongs to items of
    /// one kit; a gate's test files end in their kit's `testSuffix`; the plan's scaffold never replaces a kit instrument.
    [[nodiscard]] std::expected<void, std::string> validateKits(const KitCatalogue& kits) const;
    /// All structural checks (ids, dependencies, cycles, disjoint files, personas, cards, gates). `fromJson` runs this after parsing.
    [[nodiscard]] std::expected<void, std::string> validate(int cardBudgetTokens = kCardBudgetTokens) const;
    /// Divide and conquer: replace item `parentId` by the items of `fragment` (a self-contained plan). Fragment ids are prefixed with
    /// `parentId + "."`; fragment roots inherit the parent's dependencies; whatever depended on the parent now depends on the fragment's
    /// leaves; the fragment's files must cover the parent's; recursion is limited to `maxDepth` levels. The result is validated.
    [[nodiscard]] static std::expected<Plan, std::string> amended(const Plan& base, const std::string& parentId, const Plan& fragment, int maxDepth = 2, int cardBudgetTokens = kCardBudgetTokens);
};

}  // namespace sub0squad
