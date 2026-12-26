#pragma once
/// @file base_product.hpp
/// A run that builds on an existing product (`--base DIR`): its sources and tests are copied into `<sandbox>/base/`, the plan supplies them to every workspace
/// as starting files, and the planner is shown the source of a module it is to change. The base's tests are renamed `base-*` so an item's own tests never
/// replace them: they stay as the regression checks of what was there.

#include "sub0squad/plan.hpp"

#include <expected>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Copies `from`'s `src/`, `index.html` and `tests/*.test.mjs` into `<sandbox>/base/`; returns the text to append to the request so that every role knows
/// what exists. An error when there is no source to build on.
[[nodiscard]] std::expected<std::string, std::string> stageBase(const std::filesystem::path& from, const std::filesystem::path& sandbox);

/// Makes the staged base files the plan's starting files (replacing a planner's stub of the same path). Nothing when the run has no base.
void seedPlanFromBase(Plan& plan, const std::filesystem::path& sandbox);

/// The module ids of the staged sources, as a design names them ("src/app-movement.js" is `app.movement`).
[[nodiscard]] std::set<std::string> baseModules(const std::filesystem::path& sandbox);

/// The paths of the staged files (`src/app-loop.js`, `index.html`, `tests/base-app-loop.test.mjs`).
[[nodiscard]] std::set<std::string> baseFiles(const std::filesystem::path& sandbox);

/// The functions a script offers, as `name(a, b)`: its exported functions and the methods of the objects its top-level factories return.
[[nodiscard]] std::vector<std::string> publicSignatures(std::string_view source);

/// A function an existing module offers that a plan's contract for that module no longer states with the same parameters (more may be added after them).
struct ChangedSignature
{
    std::string item, file, signature;
    [[nodiscard]] std::string toText() const;
};
[[nodiscard]] std::vector<ChangedSignature> changedSignatures(const Plan& plan);

/// What a reviewer is shown of the existing modules: each file's signatures, "" when the plan builds on nothing.
[[nodiscard]] std::string baseSignatures(const Plan& plan);

/// The staged source of `path` ("src/app-loop.js"), "" when the base has none.
[[nodiscard]] std::string baseSource(const std::filesystem::path& sandbox, const std::string& path);

}  // namespace sub0squad
