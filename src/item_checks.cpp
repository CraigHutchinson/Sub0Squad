#include "sub0squad/item_checks.hpp"

#include "sub0squad/kit_gate.hpp"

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

ItemChecks::ItemChecks(std::filesystem::path workflowDir, Plan plan, std::string itemId)
    : dir_(std::move(workflowDir)), plan_(std::move(plan)), item_(std::move(itemId))
{
    if (auto kit = kitOfItem(dir_, plan_, item_)) kit_ = std::move(*kit);
}

bool ItemChecks::canGate() const { return kit_.has_value(); }

int ItemChecks::gate(int attempt) const
{
    return runKitGate({"--workflow-dir", dir_.string(), "--item", item_, "--attempt", std::to_string(attempt), "--no-publish", "1"});
}

std::string ItemChecks::precheck(int attempt, const std::filesystem::path& files, bool partial) const
{
    GateRequest req;
    req.workflowDir = dir_;
    req.itemId = item_;
    req.attempt = attempt;
    req.candidateDir = files;
    req.partial = partial;
    return runPrecheckText(req);
}

std::map<std::string, std::string> ItemChecks::startingFiles() const
{
    return kit_ ? sub0squad::startingFiles(*kit_, plan_) : std::map<std::string, std::string>{};
}

std::string ItemChecks::brief() const
{
    if (!kit_) return {};
    // A plan that carries its own interface is told what the platform provides without any project's files named.
    return !plan_.scaffold.empty() && !kit_->ownScaffoldBrief.empty() ? kit_->ownScaffoldBrief : kit_->brief;
}

std::size_t ItemChecks::scaffoldBytes() const { return kit_ ? bytesOf(sub0squad::startingFiles(*kit_, Plan{})) : 0; }

std::vector<ContractFunction> ItemChecks::contract(const std::string& path) const { return contractIn(startingFiles(), path); }

}  // namespace sub0squad
