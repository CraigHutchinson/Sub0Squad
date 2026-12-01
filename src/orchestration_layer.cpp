#include "sub0squad/orchestration_layer.hpp"

#include "sub0squad/event_log.hpp"

#include <string>

namespace sub0squad {

std::vector<sub0canvas::LayerItem> orchestrationItems(const WorkflowRecord& wf, const JobStore& jobs)
{
    std::vector<sub0canvas::LayerItem> out;
    for (const auto& it : itemStatuses(wf, jobs)) {
        sub0canvas::LayerItem item;
        item.layer = "orchestration";
        item.key = it.id;
        item.kind = it.status;
        item.title = it.id + ": " + it.title;
        const WorkItem* planned = wf.plan ? wf.plan->find(it.id) : nullptr;
        std::string deps;
        if (planned) for (const auto& d : planned->deps) deps += (deps.empty() ? "" : ", ") + d;
        item.detail = "status " + it.status + "; attempts " + std::to_string(it.attempts) + (it.tier.empty() ? std::string{} : "; tier " + it.tier) +
                      (planned && !planned->persona.empty() ? "; persona " + planned->persona : std::string{}) + (deps.empty() ? std::string{} : "; after " + deps);
        out.push_back(std::move(item));
    }
    return out;
}

long writeOrchestrationLayer(const std::filesystem::path& file, const WorkflowRecord& wf, const JobStore& jobs)
{
    FileEventLog log(file, wf.id, "daemon");
    if (log.size() == 0 && !std::filesystem::exists(file)) return -1;
    sub0canvas::StoreOptions options;
    options.writer = {"squad", "daemon"};
    options.sink = &log;
    sub0canvas::Store store(std::move(options));
    (void)store.putLayer("orchestration", "squad-daemon", orchestrationItems(wf, jobs));
    return static_cast<long>(log.size());
}

}  // namespace sub0squad
