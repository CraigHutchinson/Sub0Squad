#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/part_workflow.hpp"

#include <format>
#include <system_error>

namespace sub0squad {

namespace fs = std::filesystem;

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
    const std::string name = item ? plan.kitOf(*item) : plan.kit;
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
    if (const auto ok = plan.validateKits(*kits); !ok) return std::unexpected(ok.error().text);
    if (const auto checked = resolveParts(workflowDir, plan); !checked) return std::unexpected(checked.error());
    return {};
}

}  // namespace sub0squad
