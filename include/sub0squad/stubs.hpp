#pragma once
/// @file stubs.hpp
/// The names a test or a module imports from the project and the stubs for those the contract promises and the file does not have yet, so that a test-first run
/// loads and fails instead of not loading (docs/sessions/canvas-view-adoption.md step 8). How an import is written and what a stub looks like are the kit's
/// data; what a file declares is the canvas's name query. One rule for every language.

#include "sub0squad/canvas.hpp"
#include "sub0squad/kit.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// One `import` in a file: the names, and the project paths the module could be at (the first that exists is meant).
struct ImportLine
{
    std::vector<std::string> names;
    std::vector<std::string> paths;
    std::string module;   ///< as written
};
/// The imports of `text`, a file at project path `path`, by the kit's `importPattern`; empty for a kit that states none.
[[nodiscard]] std::vector<ImportLine> importsOf(const KitManifest& kit, std::string_view path, const std::string& text);

/// The stubs to add to `source` (the file at `path`): for each of `names` that `contract` states and the file neither declares nor already writes, the kit's
/// `stubFunction`. Returns the text to append and lists the names in `added`.
[[nodiscard]] std::string promisedStubs(const KitManifest& kit, std::string_view path, std::string_view source, std::string_view contract,
                                        const std::vector<std::string>& names, std::vector<std::string>& added);

/// The harness's addition of `text` after the last line of `path` on `canvas`, as a transaction by `harness` (so the mend is in the log, not a rewrite of the
/// file). False when the canvas refused it.
[[nodiscard]] bool appendStubs(Canvas& canvas, const std::string& path, const std::string& text);

}  // namespace sub0squad
