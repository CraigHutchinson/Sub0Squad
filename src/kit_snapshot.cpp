#include "sub0squad/kit_snapshot.hpp"

#include <format>
#include <system_error>

namespace sub0squad {

namespace fs = std::filesystem;

bool kitCoreWorkflow(const std::filesystem::path& workflowDir)
{
    std::error_code ec;
    return !workflowDir.empty() && fs::is_directory(kitSnapshotDir(workflowDir), ec);
}

std::optional<KitManifest> planKit(const std::filesystem::path& workflowDir, const Plan& plan, const std::string& itemId)
{
    if (kitCoreWorkflow(workflowDir)) {
        auto kit = kitOfItem(workflowDir, plan, itemId);
        if (!kit) return std::nullopt;
        return std::move(*kit);
    }
    const WorkItem* item = itemId.empty() ? nullptr : plan.find(itemId);
    const KitManifest* kit = builtinKits().find(item ? plan.kitOf(*item) : plan.rootKit());
    if (!kit) return std::nullopt;
    return *kit;
}

std::filesystem::path kitSnapshotDir(const std::filesystem::path& workflowDir) { return workflowDir / "kits"; }

std::expected<std::vector<std::pair<std::string, std::string>>, std::string> snapshotKits(const KitCatalogue& kits, const std::filesystem::path& workflowDir)
{
    std::vector<std::pair<std::string, std::string>> taken;
    for (const KitManifest& kit : kits.all()) {
        const fs::path family = kitSnapshotDir(workflowDir) / kit.id.family;
        std::error_code ec;
        fs::create_directories(family, ec);
        if (auto written = writeKitDir(kit, family / std::format("{}@{}", kit.id.kind, kit.id.version)); !written) return std::unexpected(written.error());
        taken.emplace_back(kit.id.str(), kit.contentHash);
    }
    return taken;
}

std::expected<KitManifest, std::string> kitOfItem(const std::filesystem::path& workflowDir, const Plan& plan, const std::string& itemId)
{
    const WorkItem* item = itemId.empty() ? nullptr : plan.find(itemId);
    const std::string name = item ? plan.kitOf(*item) : plan.rootKit();
    const auto id = KitId::parse(name);
    if (!id) return std::unexpected("the plan names no kit: " + id.error());
    const fs::path dir = kitSnapshotDir(workflowDir) / id->family / std::format("{}@{}", id->kind, id->version);
    auto kit = readKitDir(dir);
    if (!kit) return std::unexpected("the workflow has no usable snapshot of the kit " + name + ": " + kit.error());
    if (kit->id != *id) return std::unexpected("the snapshot of " + name + " holds " + kit->id.str());
    return kit;
}

std::expected<void, std::string> validateAgainstSnapshot(const Plan& plan, const std::filesystem::path& workflowDir)
{
    const auto kits = KitCatalogue::readSnapshot(kitSnapshotDir(workflowDir));
    if (!kits) return std::unexpected(kits.error());
    return plan.validateKits(*kits);
}

}  // namespace sub0squad
