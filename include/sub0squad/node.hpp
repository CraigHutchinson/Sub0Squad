#pragma once
/// @file node.hpp
/// The nodes of the loop and their contracts (docs/architecture/loop-core.md sections 4.1, 5.3 and 5.10), as pure functions of a plan and of the journal's
/// contract revisions. The root node is the workflow (id `""`, shown as `root`); a plan item's id is its node id; a node's parent is its id up to the last `.`.
/// A node's WORK is derived from its files, which replaces the persona. A contract changes only by a revision, and a node's staleness is a function of the
/// revisions and of the journal position of the author job that produced its accepted output: nothing is stored.

#include "sub0squad/loop_process.hpp"
#include "sub0squad/plan.hpp"

#include <cstdint>
#include <expected>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// What a node writes: `tests` (every file is under `tests/`), `code` (none is), `mixed` (both: plan-4 only) or `compose` (no files: a branch).
enum class Work { code, tests, mixed, compose };
[[nodiscard]] std::string_view toString(Work work);
/// A node's work from its files. (The design wrote `workOf(item, testSuffix)`: the kit's suffix names which tests a gate runs, not who may write under
/// `tests/`, and a plan must be checkable without kits, so the rule is the one plan validation has always had: a test file is a file under `tests/`.)
[[nodiscard]] Work workOf(const WorkItem& item);
/// True for the work that writes implementation files: `code` and `mixed` (what the old words called a developer). A `tests` node writes only tests, a `compose` node
/// nothing.
[[nodiscard]] bool writesCode(Work work);
/// The key a node's engine is routed and laddered by (`WorkflowSpec::route`, the roles of a `ladder-1`): `test-author` for a node that writes only tests, `author`
/// otherwise (a `compose` node's author jobs are its division's and its mends').
[[nodiscard]] std::string_view engineRoleOf(Work work);
/// The word the old engine's decision records, briefings, run-store entries and prompts carry for `work` (`tests`: tester, `compose`: integrator, `code` and `mixed`:
/// developer), so that goldens and recorded data do not move. Deleted in step 9 of the design, when those carry the work kind itself.
[[nodiscard]] std::string_view workWord(Work work);

/// The parent's id: the id up to the last `.`; "" for a top-level item and for the root.
[[nodiscard]] std::string parentOf(std::string_view id);
/// 0 for the root, otherwise the number of dots plus one: "a" is 1, "a.b" is 2.
[[nodiscard]] int depthOf(std::string_view id);
/// The direct children of `id` in plan order (`""`: the top-level items). A divided item stays in the plan as the coordinator of its parts, so it is
/// both a child of its own parent and the parent of `id + ".*"`.
[[nodiscard]] std::vector<const WorkItem*> childrenOf(const Plan& plan, std::string_view id);
/// The ancestors of `id`, nearest first, ending with the root ("").
[[nodiscard]] std::vector<std::string> ancestorsOf(std::string_view id);

/// The ids of a node's acceptance statements: `a1`, `a2`, ... by position in `card.acceptance`. A revision that inserts one renumbers the ones after it.
[[nodiscard]] std::vector<std::string> statementIds(const WorkItem& item);
/// The ids of the root's clauses: `R1`, `R2`, ... by position in `Plan::acceptance`. They are the namespace a finding's `trace` uses for the whole request, so a trace
/// names its target without saying which node's `a1` it means (the design said `a1` for both).
[[nodiscard]] std::vector<std::string> rootClauseIds(const Plan& plan);
/// A node's effective constraints: the plan's, each ancestor's from the outermost, then its own, without repeats. A revision may add, never remove.
[[nodiscard]] std::vector<std::string> constraintsOf(const Plan& plan, std::string_view id);

/// "" or why `key` is not a parameter a node may narrow or `value` is not a setting of it. Narrowable: `critique.reviewer` (`none`, `independent`), `critique.panel`
/// (1, 2), `critique.scope` (`off`, `echo`, `reviewed`) and `delegate.maxDepth` (1 to 8). A budget is the item's own `budget`, not a narrow key.
[[nodiscard]] std::string narrowKeyProblem(std::string_view key, std::string_view value);
/// "" or why `revised` widens `before` (budget, constraints, narrow keys) or is not a revision of it (the id, files, dependencies, kit and region stay; the revision
/// number is `before.rev + 1`). `mayNarrow` is the process's `child.mayNarrow`: a narrow key's block (`critique`, `delegate`) and the item's `budget` need to be in it.
[[nodiscard]] std::string narrowingProblem(const WorkItem& before, const WorkItem& revised, const std::vector<std::string>& mayNarrow);
/// "" or the first node whose `narrow` or `budget` the process does not allow, or does not narrow: a narrow key outside `process.mayNarrow`, a value wider than the
/// nearest ancestor's (else the process's), a `delegate` key under a process that delegates nothing, an own budget when `budget` is not narrowable.
[[nodiscard]] std::string planNarrowingProblem(const Plan& plan, const LoopProcess& process);

/// A change to one field of a contract, as a script or a parent writes it: `values` holds the text (one value), the number as text, or the list.
struct FieldChange
{
    std::vector<std::string> values;
    bool list = false;
    bool operator==(const FieldChange&) const = default;
};
/// The fields a revision may change: `title`, `goal`, `complexity`, `card.context`, `card.contract`, `card.acceptance`, `card.notes`, `card.examples`,
/// `constraints` (appended to, never replaced: a revision may add, not remove), `gate.tests` and `gate.minTests`.
[[nodiscard]] std::vector<std::string> revisablePaths();
/// `text`, `number` or `list` for a revisable path, "" for any other.
[[nodiscard]] std::string_view revisableKind(std::string_view path);
/// `before` with the changes made and `rev` raised by one: the one way a contract changes (D1). Refuses a path that is not revisable and a value of the wrong
/// kind or out of range. The result is a candidate: the caller checks it with `narrowingProblem` and puts it in a plan that validates.
[[nodiscard]] std::expected<WorkItem, std::string> revisedItem(const WorkItem& before, const std::map<std::string, FieldChange>& changes);

/// One contract revision as the journal has it (`workflowContractRevised`): the node (`""`: the root), the new revision, why, who, and the journal sequence.
struct ContractRevision
{
    std::string node;
    int rev = 1;
    std::string reason, by;
    std::uint64_t seq = 0;
    bool operator==(const ContractRevision&) const = default;
};
/// The revision of `node`'s contract in force at journal sequence `seq` (1 when it was never revised up to then).
[[nodiscard]] int revisionAt(std::span<const ContractRevision> revisions, std::string_view node, std::uint64_t seq);

/// What a changed contract does to a node whose output was accepted.
enum class Staleness
{
    fresh,    ///< nothing it consumed has changed since
    reopen,   ///< its OWN contract was revised: it works again, the revision is its feedback
    stale     ///< a contract it consumed was revised (a dependency's or an ancestor's): it re-runs its gate on its accepted output and reopens only if that fails
};
/// `acceptedSeq` is the journal sequence of the submission of the author job whose output was accepted (what that job consumed is what was in force then). A node
/// consumed its own contract, every ancestor's (constraints, acceptance) and its direct dependencies'. Own beats consumed.
[[nodiscard]] Staleness stalenessOf(const Plan& plan, std::span<const ContractRevision> revisions, std::string_view node, std::uint64_t acceptedSeq);

}  // namespace sub0squad
