#pragma once
/// @file finding_route.hpp
/// Who may change what a finding is about. One holder: when two sides disagree and both are told, each takes the other's version and the fault stays
/// (tennis-haiku-full-2, plans 4 and 5). The other side is shown it as information, and is asked when the first returns it. Pure.

#include "sub0squad/plan_checks.hpp"

#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace sub0squad {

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

}  // namespace sub0squad
