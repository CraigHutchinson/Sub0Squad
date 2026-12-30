#pragma once
/// @file division.hpp
/// Harness-side completion of a division written by a small model (WORK_GRAPH.md section 22 (archived: docs/archive.md)).

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/review.hpp"

#include <expected>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// A common slip: the architect writes the tests of a part (tests/lexer.test.mjs) and the parts that use it, and forgets the part that implements it
/// (src/lexer.js). For each file of `parent` that no part delivers and whose tests are in the division, add a developer part graded by those tests, and
/// make the developer parts that waited on the tests wait for it too. Returns a description of each part added.
/// `kit` is the parent item's kit (test suffix, style, runner); nullptr: the built-in kit the fragment names.
[[nodiscard]] std::vector<std::string> completeDivision(Plan& fragment, const WorkItem& parent, const KitManifest* kit = nullptr);

/// The contract a test card carries: the developer card's, said to be `developer`'s, which writes its files, so that an instruction in it ("Write index.html
/// only") is never read as the test author's, who writes `testFile` alone.
[[nodiscard]] std::string testsContract(const WorkItem& developer, const std::string& testFile);
/// Whether `test`'s card carries a contract `testsContract` wrote for `developer`, as that contract is now or as it was before a revision.
[[nodiscard]] bool carriesContractOf(const WorkItem& test, const WorkItem& developer);

/// `plan` with `change` made to its item `node`: the one way a contract changes, for the daemon and for whoever checks a revision before it is taken. The item
/// takes the fields and the next revision (`revisedItem`), and every card takes the amended lines. The tests the item is graded by carry its contract, so their
/// cards carry the new one, and when what is asked of the item changed (its goal, contract, acceptance or examples) they take the next revision too, which
/// reopens them: tests written to a contract that is no longer in force fail right work. Not with `testsRuled`: a judge that amended a line both cards state has
/// ruled on the tests themselves. Refused with the reason of `revisedItem`; the caller validates the plan.
[[nodiscard]] std::expected<Plan, std::string> revisedPlan(const Plan& plan, std::string_view node, const ContractChange& change, bool testsRuled = false);

/// The test paths visible to an architect choosing a flexible division: originally reachable, same-kit, accepted dependency files and immutable given tests,
/// pinned to their owner, contract revision, accepted pass and content. The architect records this JSON alongside the proposed fragment.
[[nodiscard]] std::expected<std::string, std::string> divisionTestEvidence(const Plan& plan, const std::string& parentId, const std::filesystem::path& workflowDir);

/// Merge an opt-in division only if each child's gate is gradeable by its own, a reachable part's, or a still-current pinned test. The coordinator keeps the
/// parent-wide gate. The daemon also supplies the ids the loop currently considers accepted, closing the gap between disk provenance and journal staleness.
[[nodiscard]] std::expected<Plan, std::string> amendFlexibleDivision(const Plan& base, const std::string& parentId, const Plan& fragment,
    const std::filesystem::path& workflowDir, std::string_view evidence, const std::set<std::string>* acceptedOwners = nullptr);

/// What a JavaScript module exports, read from its text.
struct ModuleExports
{
    bool isDefault = false;
    std::set<std::string> named;
};
/// Modules by path in the project (`src/controller.js`).
using ModuleMap = std::map<std::string, ModuleExports>;

[[nodiscard]] ModuleExports exportsOfModule(std::string_view source);

/// The import statement a module's users write, one line each: what an architect, who sees only the failing item's card, is told of the code already accepted.
[[nodiscard]] std::string importLines(const ModuleMap& modules);

/// The imports `text` asks of a module that does not provide them, each with the line that would work: a name in braces the module does not export, or a default
/// import of a module that has none (`import x from`, or `x from` where x is exported by name). Empty when every one is provided.
[[nodiscard]] std::string wrongImports(std::string_view text, const ModuleMap& modules);

}  // namespace sub0squad
