#include "sub0squad/item_checks.hpp"

#include "sub0squad/kit_gate.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/paths.hpp"
#include "file_util.hpp"

#include <algorithm>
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

GateVerdict ItemChecks::judgedNow(const GateVerdict& said, const std::map<std::string, std::string>& draft, int attempt) const
{
    const WorkItem* item = plan_.find(item_);
    if (said.current() || !canGate() || !item || item->files.empty()) return said;
    if (!std::ranges::all_of(item->files, [&](const std::string& file) { return draft.contains(file) && !draft.at(file).empty(); })) return said;
    const std::filesystem::path out = WorkflowLayout{dir_}.passDir(item_, attempt) / "out";
    (void)sub0platform::removeTree(out);
    for (const auto& file : item->files)
        if (!files::writeFile(out / file, draft.at(file))) return said;
    GateRequest req;
    req.workflowDir = dir_;
    req.itemId = item_;
    req.attempt = attempt;
    req.publish = false;
    if (runGate(req).verdict.outcome == Outcome::infra) return said;
    const GateVerdict now = ItemVerdicts{dir_, item_}.at(attempt);
    return now.pass != 0 && now.current() ? now : said;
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
    if (!kit_) return {};
    auto files = sub0squad::startingFiles(*kit_, plan_);
    if (auto mount = resolveParts(dir_, plan_, PartAction::verify, {}, item_)) files.merge(mount->sources);
    return files;
}

std::string ItemChecks::brief(SuppliedSeen seen) const
{
    return kit_ ? workerBrief(*kit_, plan_, seen) : std::string{};
}

std::size_t ItemChecks::scaffoldBytes() const { return kit_ ? bytesOf(sub0squad::startingFiles(*kit_, Plan{})) : 0; }

std::vector<ContractFunction> ItemChecks::contract(const std::string& path) const { return contractIn(startingFiles(), path); }

}  // namespace sub0squad
