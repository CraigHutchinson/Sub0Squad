#pragma once
/// @file plan_scaffold.hpp
/// The plan-time check of the scaffold a PLAN carries (its own interface and stubs), before any worker starts, by the kit's plan rules (`planRules`):
/// "cpp-interface" compiles each stub and links them as the build does; "web-modules" checks the modules and the page (plan_checks.hpp) and that each
/// stub parses. A kit with no plan rules has nothing to check.

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

#include <string>

namespace sub0squad {

/// The problems a planner must fix, as its repair turn reads them; "" when the scaffold is sound. Works in a scratch directory of its own.
/// Nothing is found wrong where the kit's tools are missing: the gate says so before any worker is charged.
[[nodiscard]] std::string checkPlanScaffold(const KitManifest& kit, const Plan& plan);

}  // namespace sub0squad
