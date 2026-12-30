#pragma once
/// @file finding_route.hpp
/// Who may change what a finding is about. One holder: when two sides disagree and both are told, each takes the other's version and the fault stays
/// (tennis-haiku-full-2, plans 4 and 5). The other side is shown it as information, and is asked when the first returns it. Pure.

#include "sub0squad/plan_checks.hpp"

#include <cstddef>
#include <map>
#include <set>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct Finding;
/// What each item has accepted, by its id (item -> path -> text).
using AcceptedWork = std::map<std::string, std::map<std::string, std::string>>;

/// The modules the item of a finding names: those whose id (or slug, `.` as `-`) it says, and, when it names a parent module, every leaf under that parent. Empty
/// when it names nothing in the design.
[[nodiscard]] std::vector<std::size_t> leavesForFinding(const std::string& item, const std::vector<std::string>& leafIds);
/// The modules whose items (`dev-...`, `test-...`) `text` names in full.
[[nodiscard]] std::set<std::size_t> leavesNamed(const std::string& text, const std::vector<std::string>& leafIds);

/// Where a plan finding goes, by index into the modules of the design.
struct PlanRoute
{
    std::vector<std::size_t> holders;   ///< who can put it right, in the order they are asked; empty: no module's author can
    std::vector<std::size_t> beside;    ///< the others it names: told of it when they write for another reason
    bool together = false;              ///< it has no single owner (the brief, to which every card was written; a group of modules): all of `holders` answer at once
};
/// In order: the item it is filed on (several: one after another; a parent module: its leaves together); for one on the brief the modules it names, or all; else
/// the first module its text names.
[[nodiscard]] PlanRoute routeOf(const PlanFinding& finding, const std::vector<std::string>& modules);
/// The module of `modules` that writes a file, nullopt for a file none does.
using FileWriter = std::function<std::optional<std::size_t>(const std::string& path)>;
/// The same for what a check of the harness found, read from its data alone: the modules of its items (several: each of them has to change); for one with no item,
/// whoever writes a file it is over, one after another. Whoever else has an item or a file it is over is beside it. Nobody: it is the plan's own.
[[nodiscard]] PlanRoute routeOf(const PlanProblem& problem, const std::vector<std::string>& modules, const FileWriter& writerOf);
/// Whether, in a plan made by module, the harness itself sets what `rule` is about (ids, dependencies, tests, gates): no author can put it right.
[[nodiscard]] bool harnessSets(std::string_view rule);

/// Whose file `path` is when it is not `item`'s: the id of the item that writes it, or "" when none does (the plan's scaffold or given files). nullopt when
/// `item` writes it, or the plan has no such file (a symbol, a kit's file): nothing then says it is another's.
[[nodiscard]] std::optional<std::string> fileOwner(const Plan& plan, const WorkItem& item, std::string_view path);

/// Whose files a finding of `item`'s review needs changed when `item` may not change them: the id of the item that owns them, or "" when none does (the
/// plan's scaffold or given files); nullopt when the change is `item`'s own to make.
[[nodiscard]] std::optional<std::string> findingOwner(const Plan& plan, const WorkItem& item, const Finding& finding, const std::vector<std::string>& passing = {});

/// The item that can make a change to what `text` names as `#id`, `.class` or `name` in backticks: `node`, unless its files hold those only as a copy of what
/// one item it builds on wrote (a stylesheet repeated in a page), or do not hold them and one other item's do. `node` too when the names point two ways.
[[nodiscard]] std::string fixOwner(const Plan& plan, const AcceptedWork& accepted, const std::string& node, std::string_view text);

}  // namespace sub0squad
