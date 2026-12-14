#include "sub0squad/item_checks.hpp"

#include "sub0squad/harness_common.hpp"
#include "sub0squad/kit_gate.hpp"

#include <system_error>
#include <utility>

namespace sub0squad {

namespace {

[[nodiscard]] std::size_t bytesOf(const std::map<std::string, std::string>& files)
{
    std::size_t bytes = 0;
    for (const auto& [path, content] : files) bytes += content.size();
    return bytes;
}

}  // namespace

bool kitCoreWorkflow(const std::filesystem::path& workflowDir)
{
    std::error_code ec;
    return std::filesystem::is_directory(kitSnapshotDir(workflowDir), ec);
}

ItemChecks::ItemChecks(std::filesystem::path workflowDir, Plan plan, std::string itemId)
    : dir_(std::move(workflowDir)), plan_(std::move(plan)), item_(std::move(itemId)), kitCore_(kitCoreWorkflow(dir_))
{
    if (!kitCore_) harness_ = findHarness(plan_.harness);
    else if (auto kit = kitOfItem(dir_, plan_, item_)) kit_ = std::move(*kit);
}

bool ItemChecks::canGate() const { return kitCore_ || (harness_ && harness_->gate); }

int ItemChecks::gate(int attempt) const
{
    const std::vector<std::string> args = {"--workflow-dir", dir_.string(), "--item", item_, "--attempt", std::to_string(attempt), "--no-publish", "1"};
    if (kitCore_) return runKitGate(args);
    return harness_ && harness_->gate ? harness_->gate(args) : 1;
}

std::string ItemChecks::precheck(int attempt, const std::filesystem::path& files, bool partial) const
{
    if (kitCore_) {
        GateRequest req;
        req.workflowDir = dir_;
        req.itemId = item_;
        req.attempt = attempt;
        req.candidateDir = files;
        req.partial = partial;
        return runPrecheckText(req);
    }
    if (!harness_ || !harness_->precheck) return {};
    return harness_->precheck({"--workflow-dir", dir_.string(), "--item", item_, "--attempt", std::to_string(attempt), "--files-dir", files.string(), "--partial", partial ? "1" : "0"});
}

std::map<std::string, std::string> ItemChecks::startingFiles() const
{
    if (!kitCore_) return sub0squad::startingFiles(harness_, plan_);
    return kit_ ? sub0squad::startingFiles(*kit_, plan_) : std::map<std::string, std::string>{};
}

std::string ItemChecks::brief() const
{
    // A plan that carries its own interface is told what the platform provides without any project's files named.
    const bool ownInterface = !plan_.scaffold.empty();
    if (kitCore_) {
        if (!kit_) return {};
        return ownInterface && !kit_->ownScaffoldBrief.empty() ? kit_->ownScaffoldBrief : kit_->brief;
    }
    if (!harness_) return {};
    if (ownInterface && harness_->ownScaffoldBrief) return harness_->ownScaffoldBrief();
    return harness_->brief ? harness_->brief() : std::string{};
}

std::size_t ItemChecks::scaffoldBytes() const
{
    if (kitCore_) return kit_ ? bytesOf(sub0squad::startingFiles(*kit_, Plan{})) : 0;
    return harness_ && harness_->scaffoldBytes ? harness_->scaffoldBytes() : 0;
}

std::vector<ContractFunction> ItemChecks::contract(const std::string& path) const
{
    return kitCore_ ? contractIn(startingFiles(), path) : contractOf(harness_, &plan_, path);
}

}  // namespace sub0squad
