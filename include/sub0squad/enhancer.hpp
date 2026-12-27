#pragma once
/// @file enhancer.hpp
/// Active fresh-context craft critique & enhancement runner (`sub0squad enhance`):
/// - When `--engine` is empty or `--polish none`, delegates to pure backlog draining (`runEnhance`).
/// - Otherwise inspects the validated product's screenshots (including burst contact sheets and multi-stage views),
///   drive telemetry, and `measure.json` with a fresh specialist critic using the kit's craft rubric, merges findings
///   with registered review/visual findings, applies worst-first node capping and progress-based stopping, and writes
///   `enhancement.json` + updates `report.md` (with Craft progression and What remains weak or unchecked).

#include <string>
#include <vector>

namespace sub0squad {

/// `sub0squad enhance --workflow-dir DIR [--engine PROFILE] [--request TEXT] [--scope-level LEVEL] [--polish LEVEL] [--rounds N] [--min-value N] [--max-nodes-per-round N] [--max-tokens N]`
[[nodiscard]] int runEnhancer(const std::vector<std::string>& args);

}  // namespace sub0squad
