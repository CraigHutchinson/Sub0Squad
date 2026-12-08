#pragma once
/// @file outline.hpp
/// Forwarding header: this part of the canvas tooling lives in the Sub0Canvas library (`sub0canvas/outline.hpp`, github.com/CraigHutchinson/Sub0Canvas),
/// pinned in cmake/dependencies.cmake. Its names are visible here as `sub0squad::` so callers need not change; new code may use `sub0canvas::`.
#include "sub0canvas/markers.hpp"
#include "sub0canvas/outline.hpp"
#include "sub0canvas/skeleton.hpp"

namespace sub0squad {
using namespace sub0canvas;
/// Whether the library reads the file at `path` as Python.
[[nodiscard]] inline bool pythonFile(const std::string& path) { return defaultLanguages().detect(path) == "python"; }
/// The outline a SYMBOL edit reads: the fold targets, nested in the file's marker regions.
[[nodiscard]] inline Outline symbolOutline(const std::string& path, const std::string& text)
{
    return nestInMarkerRegions(defaultLanguages().outline(path, text, OutlineDetail::foldTargets), text, path);
}
}
