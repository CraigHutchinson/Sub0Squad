#include "sub0squad/orchestration_layer.hpp"

#include "json_util.hpp"
#include "sub0squad/event_log.hpp"

#include <fstream>
#include <sstream>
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
    // Built in memory first: the portal polls status every few seconds, and a file truncated and rewritten on every poll would flicker under a viewer that follows
    // it. It is written only when its text differs from what is there.
    FileEventLog log({}, wf.id, "daemon");
    sub0canvas::StoreOptions options;
    options.writer = {"squad", "daemon"};
    options.sink = &log;
    sub0canvas::Store store(std::move(options));
    (void)store.putLayer("orchestration", "squad-daemon", orchestrationItems(wf, jobs));
    std::string text = FileEventLog::header(wf.id, "daemon");
    for (const auto& e : log.since(0)) text += sub0canvas::eventJson(e) + '\n';
    {
        std::ifstream in(file, std::ios::binary);
        std::stringstream held;
        held << in.rdbuf();
        if (in.is_open() && held.str() == text) return static_cast<long>(log.size());
    }
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return -1;
    out << text;
    return static_cast<long>(log.size());
}

std::vector<sub0canvas::LayerItem> readOrchestrationLayer(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::string line;
    if (!std::getline(in, line) || line.find("canvas-events-1") == std::string::npos) return {};
    std::vector<sub0canvas::Event> events;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (auto e = sub0canvas::parseEvent(line)) events.push_back(std::move(*e));
    }
    sub0canvas::Store store;
    store.merge(std::move(events));
    sub0canvas::Query query;
    query.layers.insert("orchestration");
    std::vector<sub0canvas::LayerItem> out;
    for (const auto* held : store.items(query)) out.push_back(held->item);
    return out;
}

std::string orchestrationJson(const std::filesystem::path& file)
{
    std::error_code ec;
    json::Writer w;
    w.beginObject().kvBool("present", std::filesystem::exists(file, ec)).key("items").beginArray();
    for (const auto& item : readOrchestrationLayer(file))
        w.beginObject().kv("key", item.key).kv("kind", item.kind).kv("title", item.title).kv("detail", item.detail).endObject();
    w.endArray().endObject();
    return w.take();
}

}  // namespace sub0squad
