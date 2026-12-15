#pragma once
/// @file plan.hpp
/// `plan-2` and `plan-3`: the data a planner produces. A plan is validated as data and never executed on trust (DESIGN.md section 6 (archived: docs/ARCHIVE.md)).

#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

class KitCatalogue;

/// The kit a plan-2 project harness means ("web-static": "web/app@1"), "" for an unknown name. With legacyHarnessForKit, the only conversion between
/// the two spellings while both are read; it goes with plan-2 (docs/architecture/kit-core.md section 5).
[[nodiscard]] std::string_view kitForLegacyHarness(std::string_view harness);
/// The project harness that builds `kit` for the parts of the engine that are still harness-based, "" when there is none.
[[nodiscard]] std::string_view legacyHarnessForKit(std::string_view kit);
/// Every plan-2 harness name, in the order they are listed.
[[nodiscard]] std::vector<std::string_view> legacyHarnesses();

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

/// Declarative gate. A plan never carries commands: the harness maps a gate kind to what it runs.
struct GateSpec
{
    std::string kind;                ///< "" (legacy C++ gate) or "node-test"
    std::vector<std::string> tests;  ///< workspace-relative test files
    int minTests = 1;
    bool mustFailOnStub = false;     ///< tester gate: at least 70 % of the tests must FAIL against the harness stubs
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
    std::string persona = "developer";  ///< developer | tester (reviewer is reserved)
    WorkCard card{};
    GateSpec gate{};
    /// The part of its files this item owns, a dotted region name (docs/sessions/design-first.md 3.8); empty: the whole files. Two items may list one file only
    /// when both name regions and neither region holds the other, and only with SUB0SQUAD_CANVAS_TARGET=1: nothing merges their outputs yet.
    std::string region{};
    std::string kit{};               ///< plan-3: the kit of this item ("web/library@1"); empty: the plan's root kit
};

/// A file the PLAN supplies to every workspace: the project's own interface (a header, the stubs of what developers will write). The harness keeps the
/// build files and test helpers (CMakeLists.txt, tests/helpers/); the project's contract is the planner's to write (docs/CLEAN_SLATE.md).
struct PlanFile
{
    std::string path, content;
};

/// Something the request asks for that the project harness cannot build or check. The planner declares it instead of dropping or faking the feature.
struct PlanLimitation
{
    std::string need;      ///< the part of the request
    std::string missing;   ///< what the harness lacks
    std::string proposal;  ///< what would handle it
    bool blocking = false; ///< the feature cannot be delivered as asked: nothing is built until the owner answers
    std::string kit{};     ///< plan-3: the kit that lacks it
    std::string wants{};   ///< plan-3: the kit that would have it
};

struct Plan
{
    static constexpr int kCardBudgetTokens = 1500;  ///< the size a work card is refused over: what the check enforces and what the planner is told
    int schema = 2;                    ///< the form read, and written back: 2 ("plan-2", names a harness) or 3 ("plan-3", names kits)
    std::string task;
    std::string harness;               ///< project harness, "web-static" and the like; a plan-3 gets the one its root kit means
    std::string kit;                   ///< plan-3: the root kit ("web/app@1"); empty in a plan-2
    std::string project;               ///< project name
    std::string document = "exclusive"; ///< "exclusive" (default, disjoint files) | "shared" (one shared document with disjoint region claims)
    std::vector<WorkItem> items;
    std::vector<std::string> reasons;  ///< why the planner chose this split (or none), kept with the decision record
    std::vector<PlanFile> scaffold;    ///< the project's interface and stubs, written into every workspace over the harness's own defaults
    /// Acceptance tests the plan's AUTHOR supplies (the owner or an architect writing the plan by hand, `project plan --file`): files under `tests/`,
    /// written into every workspace and the integrated project, editable by no item, graded like a tester's. A model planner may not supply them: the
    /// squad's own tests come from tester items, never from the plan that is judged by them.
    std::vector<PlanFile> given;
    std::vector<PlanLimitation> limitations;  ///< put to the owner before the items run

    [[nodiscard]] std::string toJson() const;
    /// Parse and validate: unique ids, known deps, acyclic, disjoint relative files, at least one item (no upper limit), personas write only their own kind
    /// of file, cards within `cardBudgetTokens`. Accepts plan-2 and plan-3.
    [[nodiscard]] static std::expected<Plan, std::string> fromJson(std::string_view text, int cardBudgetTokens = kCardBudgetTokens);
    [[nodiscard]] const WorkItem* find(std::string_view id) const;
    /// The root kit: `kit`, else the one `harness` means.
    [[nodiscard]] std::string rootKit() const;
    /// The kit id of `item`: its own, else the root kit.
    [[nodiscard]] std::string kitOf(const WorkItem& item) const;
    /// The checks that need the kits: every kit installed; an item's kit is the root or one the root lists in `children`; a file belongs to items of
    /// one kit; a gate's test files end in their kit's `testSuffix`; the plan's scaffold never replaces a kit instrument.
    [[nodiscard]] std::expected<void, std::string> validateKits(const KitCatalogue& kits) const;
    /// Whether a workflow without the kit core can run this plan: its gates are a project harness's, and a kit that has none is refused.
    [[nodiscard]] std::expected<void, std::string> requireHarness() const;
    /// All structural checks (ids, dependencies, cycles, disjoint files, personas, cards, gates). `fromJson` runs this after parsing.
    [[nodiscard]] std::expected<void, std::string> validate(int cardBudgetTokens = kCardBudgetTokens) const;
    /// Divide and conquer: replace item `parentId` by the items of `fragment` (a self-contained plan). Fragment ids are prefixed with
    /// `parentId + "."`; fragment roots inherit the parent's dependencies; whatever depended on the parent now depends on the fragment's
    /// leaves; the fragment's files must cover the parent's; recursion is limited to `maxDepth` levels. The result is validated.
    [[nodiscard]] static std::expected<Plan, std::string> amended(const Plan& base, const std::string& parentId, const Plan& fragment, int maxDepth = 2, int cardBudgetTokens = kCardBudgetTokens);
};

}  // namespace sub0squad
