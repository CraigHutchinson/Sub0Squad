#pragma once
/// @file part_check.hpp
/// Prove a retained ES module in its own kit workspace.
#include "sub0squad/part_workflow.hpp"

namespace sub0squad {
/// Run the producer gate in a temporary directory and return the proven release, or throw on refusal.
[[nodiscard]] PartPackage checkLibraryPart(const std::filesystem::path& root, const PartPackage& draft, const PartMount& mount);
} // namespace sub0squad
