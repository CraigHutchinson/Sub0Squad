#pragma once
/// @file kit_snapshot.hpp
/// The kits of one workflow (docs/architecture/kit-core.md section 5): the snapshot taken at submit under the kit core, the only kits its gates read, and
/// the one answer to "which kit is this plan's", which every layer above asks instead of the harness registry.

#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sub0squad {

/// `<workflow>/kits`.
[[nodiscard]] std::filesystem::path kitSnapshotDir(const std::filesystem::path& workflowDir);
/// Whether the workflow at `workflowDir` was submitted under the kit core: it holds a kit snapshot (nothing else writes one). An empty path: no.
[[nodiscard]] bool kitCoreWorkflow(const std::filesystem::path& workflowDir);
/// Write every kit of `kits` to the workflow's snapshot; returns `{id, contentHash}` of each.
[[nodiscard]] std::expected<std::vector<std::pair<std::string, std::string>>, std::string> snapshotKits(const KitCatalogue& kits,
                                                                                                        const std::filesystem::path& workflowDir);
/// The kit an item is judged by (its own, else the plan's root kit), from the snapshot; `itemId` empty: the root kit.
[[nodiscard]] std::expected<KitManifest, std::string> kitOfItem(const std::filesystem::path& workflowDir, const Plan& plan, const std::string& itemId);
/// The same for a workflow on either path: from the snapshot under the kit core, else the built-in kit the plan names (a plan-2 by its harness).
/// nullopt when there is none.
[[nodiscard]] std::optional<KitManifest> planKit(const std::filesystem::path& workflowDir, const Plan& plan, const std::string& itemId = {});
/// Plan::validateKits against the workflow's snapshot.
[[nodiscard]] std::expected<void, std::string> validateAgainstSnapshot(const Plan& plan, const std::filesystem::path& workflowDir);

}  // namespace sub0squad
