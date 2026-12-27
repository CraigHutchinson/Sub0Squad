#pragma once
/// @file plan_scaffold.hpp
/// The plan-time check of the scaffold a PLAN carries (its own interface and stubs), before any worker starts, by the kit's plan rules (`planRules`):
/// "cpp-interface" compiles each stub and links them as the build does; "web-modules" checks the modules and the page (plan_checks.hpp) and that each
/// stub parses. A kit with no plan rules has nothing to check.

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

#include <expected>
#include <string>

namespace sub0squad {

/// The problems a planner must fix, as its repair turn reads them; "" when the scaffold is sound. Works in a scratch directory of its own.
/// Nothing is found wrong where the kit's tools are missing: the gate says so before any worker is charged.
[[nodiscard]] std::string checkPlanScaffold(const KitManifest& kit, const Plan& plan);

/// Whether a run may start from `plan`: it is well formed, `kits` can gate it and its scaffold is sound (`checkPlanScaffold`). The one rule for a plan from
/// any source, authored, supplied or revised: every worker starts from the scaffold, so one that is broken fails every item, whatever is written
/// (calc-haiku-qt-2: a stub that included a header the plan had lost).
[[nodiscard]] std::expected<void, std::string> canRun(const Plan& plan, const KitCatalogue& kits);

}  // namespace sub0squad
