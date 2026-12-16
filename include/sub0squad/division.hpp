#pragma once
/// @file division.hpp
/// Harness-side completion of a division written by a small model (WORK_GRAPH.md section 22 (archived: docs/archive.md)).

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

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
