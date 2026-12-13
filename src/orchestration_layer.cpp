#include "sub0squad/orchestration_layer.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <fstream>
#include <string>

namespace sub0squad {

namespace {

std::vector<sub0canvas::Anchor> fileAnchorsFor(const WorkItem* planned)
{
    std::vector<sub0canvas::Anchor> out;
    if (!planned) return out;
    for (const auto& f : planned->files) {
        sub0canvas::Anchor a;
        a.path = f;
        a.confidence = sub0canvas::Anchor::Confidence::none;
        out.push_back(std::move(a));
    }
    return out;
}

std::vector<std::string> jobIdsForItem(const std::string& wfId, const std::string& itemId, const JobStore& jobs)
{
    std::vector<std::string> ids;
    for (const auto& j : jobs.jobs()) {
        if (j.spec.workflow == wfId && (itemId.empty() || j.spec.item == itemId)) ids.push_back(j.id);
    }
    return ids;
}

bool anchorEquals(const sub0canvas::Anchor& a, const sub0canvas::Anchor& b)
{
    return a.blockId == b.blockId && a.path == b.path && a.line == b.line && a.confidence == b.confidence && a.column == b.column &&
           a.endLine == b.endLine && a.endColumn == b.endColumn;
}

bool anchorsEqual(const std::vector<sub0canvas::Anchor>& a, const std::vector<sub0canvas::Anchor>& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!anchorEquals(a[i], b[i])) return false;
    return true;
}

bool sameStoredItem(const sub0canvas::StoreState& state, const sub0canvas::StoredItem& cur, const sub0canvas::ItemInput& next)
{
    if (cur.item.key != next.item.key || cur.item.kind != next.item.kind || cur.item.title != next.item.title ||
        cur.item.detail != next.item.detail || cur.data != next.data || !anchorsEqual(cur.item.anchors, next.item.anchors)) {
        return false;
    }
    const auto curSa = state.sourceAnchors(cur);
    if (curSa.size() != next.sourceAnchors.size()) return false;
    for (std::size_t i = 0; i < curSa.size(); ++i)
        if (!(curSa[i] == next.sourceAnchors[i])) return false;
    return true;
}

bool hasLink(const sub0canvas::StoredItem* item, std::string_view kind, std::string_view targetKey)
{
    if (!item) return false;
    for (const auto& lk : item->links)
        if (lk.kind == kind && lk.key == targetKey) return true;
    return false;
}

}  // namespace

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
        item.anchors = fileAnchorsFor(planned);
        std::string deps;
        if (planned)
            for (const auto& d : planned->deps) deps += (deps.empty() ? "" : ", ") + d;
        item.detail = "status " + it.status + "; attempts " + std::to_string(it.attempts) +
                      (it.tier.empty() ? std::string{} : "; tier " + it.tier) +
                      (planned && !planned->persona.empty() ? "; persona " + planned->persona : std::string{}) +
                      (deps.empty() ? std::string{} : "; after " + deps);
        out.push_back(std::move(item));
    }
    return out;
}

std::vector<sub0canvas::ItemInput> orchestrationItemInputs(const WorkflowRecord& wf, const JobStore& jobs, std::uint64_t lastJournalSeq)
{
    std::vector<sub0canvas::ItemInput> out;
    auto baseItems = orchestrationItems(wf, jobs);
    const auto statuses = itemStatuses(wf, jobs);
    for (std::size_t i = 0; i < baseItems.size(); ++i) {
        const auto& st = statuses[i];
        const WorkItem* planned = wf.plan ? wf.plan->find(st.id) : nullptr;
        const auto jobIds = jobIdsForItem(wf.id, st.id, jobs);

        sub0canvas::ItemInput ii;
        ii.item = std::move(baseItems[i]);
        if (planned) {
            for (const auto& f : planned->files) {
                sub0canvas::DocumentAnchor da;
                da.document = wf.id;
                da.source.path = f;
                da.source.revision = "seq-" + std::to_string(lastJournalSeq);
                ii.sourceAnchors.push_back(std::move(da));
            }
        }
        json::Writer w;
        w.beginObject()
            .kv("item", st.id)
            .kv("status", st.status)
            .kv("attempts", st.attempts)
            .kv("tier", st.tier)
            .kv("persona", planned ? planned->persona : std::string{})
            .key("deps").beginArray();
        if (planned) for (const auto& d : planned->deps) w.str(d);
        w.endArray().key("files").beginArray();
        if (planned) for (const auto& f : planned->files) w.str(f);
        w.endArray().key("jobIds").beginArray();
        for (const auto& jid : jobIds) w.str(jid);
        w.endArray()
            .kv("lastJobId", jobIds.empty() ? std::string{} : jobIds.back())
            .kv("lastJournalSeq", static_cast<std::int64_t>(lastJournalSeq))
            .endObject();
        ii.data = w.take();
        out.push_back(std::move(ii));
    }
    return out;
}

sub0canvas::ItemInput orchestrationRunItem(const WorkflowRecord& wf, const JobStore& jobs, std::uint64_t lastJournalSeq)
{
    const auto jobIds = jobIdsForItem(wf.id, "", jobs);
    const std::string stateStr{toString(wf.state)};
    const std::string label = !wf.spec.task.empty() ? wf.spec.task : wf.spec.taskText.substr(0, 60);

    sub0canvas::ItemInput ii;
    ii.item.layer = "runs";
    ii.item.key = wf.id;
    ii.item.kind = stateStr;
    ii.item.title = wf.id + (label.empty() ? std::string{} : ": " + label);
    ii.item.detail = "state " + stateStr + "; process " + wf.spec.process.name + (wf.note.empty() ? std::string{} : "; " + wf.note);

    json::Writer w;
    w.beginObject()
        .kv("workflow", wf.id)
        .kv("state", stateStr)
        .kv("task", wf.spec.task)
        .kv("agent", wf.spec.agent)
        .kv("executor", wf.spec.executor)
        .kv("process", wf.spec.process.name)
        .kv("sandboxDir", wf.spec.sandboxDir)
        .key("jobIds").beginArray();
    for (const auto& jid : jobIds) w.str(jid);
    w.endArray()
        .kv("itemCount", static_cast<int>(wf.plan ? wf.plan->items.size() : 0))
        .kv("lastJobId", jobIds.empty() ? std::string{} : jobIds.back())
        .kv("lastJournalSeq", static_cast<std::int64_t>(lastJournalSeq))
        .endObject();
    ii.data = w.take();
    return ii;
}

long syncOrchestrationStore(RunStoreWriter& writer, const WorkflowRecord& wf, const JobStore& jobs, std::uint64_t lastJournalSeq)
{
    const std::size_t beforeCount = writer.store().events().size();

    const sub0canvas::ItemInput runInput = orchestrationRunItem(wf, jobs, lastJournalSeq);
    {
        sub0canvas::Query rq;
        rq.layers.insert("runs");
        rq.hiddenTagPrefixes.clear();
        const auto curRuns = writer.store().items(rq);
        if (curRuns.size() != 1 || !sameStoredItem(writer.store().state(), *curRuns[0], runInput)) {
            (void)writer.putLayer("runs", "squad-daemon", std::vector<sub0canvas::ItemInput>{runInput});
        }
    }

    const auto itemInputs = orchestrationItemInputs(wf, jobs, lastJournalSeq);
    {
        sub0canvas::Query oq;
        oq.layers.insert("orchestration");
        oq.hiddenTagPrefixes.clear();
        const auto curItems = writer.store().items(oq);
        bool differs = curItems.size() != itemInputs.size();
        if (!differs) {
            for (std::size_t i = 0; i < curItems.size(); ++i) {
                if (!sameStoredItem(writer.store().state(), *curItems[i], itemInputs[i])) {
                    differs = true;
                    break;
                }
            }
        }
        if (differs && !(curItems.empty() && itemInputs.empty())) {
            (void)writer.putLayer("orchestration", "squad-daemon", itemInputs);
        }
    }

    for (const auto& ii : itemInputs) {
        const sub0canvas::StoredItem* node = writer.store().state().find(ii.item.key);
        if (!hasLink(node, "partOf", wf.id)) {
            (void)writer.link(ii.item.key, "partOf", wf.id, "squad-daemon");
        }
        const WorkItem* planned = wf.plan ? wf.plan->find(ii.item.key) : nullptr;
        if (!planned) continue;
        for (const auto& dep : planned->deps) {
            const sub0canvas::StoredItem* depNode = writer.store().state().find(dep);
            if (depNode && !hasLink(depNode, "blocks", ii.item.key)) {
                (void)writer.link(dep, "blocks", ii.item.key, "squad-daemon");
            }
        }
    }

    return static_cast<long>(writer.store().events().size() - beforeCount);
}

long writeOrchestrationLayer(const std::filesystem::path& file, const WorkflowRecord& wf, const JobStore& jobs, std::uint64_t lastJournalSeq)
{
    if (file.empty()) return -1;
    std::error_code ec;
    if (!file.parent_path().empty()) {
        std::filesystem::create_directories(file.parent_path(), ec);
        if (ec) return -1;
    }
    RunStoreWriter writer(file, wf.id, "daemon");
    (void)syncOrchestrationStore(writer, wf, jobs, lastJournalSeq);
    return static_cast<long>(writer.store().events().size());
}

std::vector<sub0canvas::LayerItem> readOrchestrationLayer(const std::filesystem::path& file)
{
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return {};

    if (file.filename() == "orchestration.ndjson" && std::filesystem::is_directory(file.parent_path() / "segments", ec)) {
        auto loaded = loadRunStore(file.parent_path());
        sub0canvas::Query query;
        query.layers.insert("orchestration");
        query.hiddenTagPrefixes.clear();
        std::vector<sub0canvas::LayerItem> out;
        for (const auto* held : loaded.store.items(query)) out.push_back(held->item);
        return out;
    }

    std::ifstream in(file, std::ios::binary);
    std::string line;
    if (!std::getline(in, line) || line.find("canvas-events-1") == std::string::npos) return {};
    std::vector<sub0canvas::Event> events;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (auto e = sub0canvas::parseEvent(line)) events.push_back(std::move(*e));
    }
    sub0canvas::StoreOptions opts;
    opts.registry = fullReducerRegistry();
    sub0canvas::Store store(std::move(opts));
    store.merge(std::move(events));
    sub0canvas::Query query;
    query.layers.insert("orchestration");
    query.hiddenTagPrefixes.clear();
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
