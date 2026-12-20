#include "sub0squad/orchestration_layer.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/node.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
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

/// The journal sequence at which this node's projection last changed.
std::optional<std::uint64_t> projectedSequence(const sub0canvas::StoredItem& item)
{
    std::optional<std::uint64_t> result;
    try {
        json::withObject(item.data, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "lastJournalSeq") continue;
                auto value = f.value().get_uint64();
                if (!value.error()) result = value.value();
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    return result;
}

bool hasLink(const sub0canvas::StoredItem* item, std::string_view kind, std::string_view targetKey)
{
    if (!item) return false;
    for (const auto& lk : item->links)
        if (lk.kind == kind && lk.key == targetKey) return true;
    return false;
}

/// Projects one node's status and planned ownership without recomputing the workflow's other statuses.
sub0canvas::LayerItem orchestrationItem(const WorkflowRecord& wf, const ItemStatus& status)
{
    sub0canvas::LayerItem item;
    item.layer = "orchestration";
    item.key = status.id;
    item.kind = status.status;
    item.title = status.id + ": " + status.title;
    const WorkItem* planned = wf.plan ? wf.plan->find(status.id) : nullptr;
    item.anchors = fileAnchorsFor(planned);
    std::string deps;
    if (planned)
        for (const auto& dep : planned->deps) deps += (deps.empty() ? "" : ", ") + dep;
    item.detail = "status " + status.status + "; attempts " + std::to_string(status.taskAttempts) +
                  (status.tier.empty() ? std::string{} : "; tier " + status.tier) +
                  (planned ? "; work " + std::string{toString(workOf(*planned))} : std::string{}) +
                  (deps.empty() ? std::string{} : "; after " + deps);
    return item;
}

}  // namespace

std::vector<sub0canvas::LayerItem> orchestrationItems(const WorkflowRecord& wf, const JobStore& jobs)
{
    std::vector<sub0canvas::LayerItem> out;
    for (const auto& status : itemStatuses(wf, jobs)) out.push_back(orchestrationItem(wf, status));
    return out;
}

std::vector<sub0canvas::ItemInput> orchestrationItemInputs(const WorkflowRecord& wf, const JobStore& jobs, std::uint64_t lastJournalSeq,
                                                         const sub0canvas::StoreState* previous)
{
    std::vector<sub0canvas::ItemInput> out;
    const auto statuses = itemStatuses(wf, jobs);
    std::map<std::string, std::vector<std::string>> itemJobs;
    for (const auto& job : jobs.jobs())
        if (job.spec.workflow == wf.id) itemJobs[job.spec.item].push_back(job.id);
    for (const auto& st : statuses) {
        const WorkItem* planned = wf.plan ? wf.plan->find(st.id) : nullptr;
        const auto& jobIds = itemJobs[st.id];

        sub0canvas::ItemInput ii;
        ii.item = orchestrationItem(wf, st);
        if (planned) {
            for (const auto& f : planned->files) {
                sub0canvas::DocumentAnchor da;
                da.document = wf.id;
                da.source.path = f;
                ii.sourceAnchors.push_back(std::move(da));
            }
        }
        const auto stamp = [&](std::uint64_t seq) {
            for (auto& anchor : ii.sourceAnchors) anchor.source.revision = "seq-" + std::to_string(seq);
            json::Writer w;
            w.beginObject()
                .kv("item", st.id)
                .kv("workflow", wf.id)
                .kv("status", st.status)
                .kv("attempts", st.taskAttempts).kv("rawAttempt", st.attempts).kv("voidedAttempts", st.voidedAttempts)
                .kv("tier", st.tier)
                .kv("work", planned ? std::string{toString(workOf(*planned))} : std::string{})
                .kv("revision", planned ? planned->rev : 0)
                .key("deps").beginArray();
            if (planned) for (const auto& d : planned->deps) w.str(d);
            w.endArray().key("files").beginArray();
            if (planned) for (const auto& f : planned->files) w.str(f);
            w.endArray().key("jobIds").beginArray();
            for (const auto& jid : jobIds) w.str(jid);
            w.endArray()
                .kv("lastJobId", jobIds.empty() ? std::string{} : jobIds.back())
                .kv("lastJournalSeq", static_cast<std::int64_t>(seq))
                .endObject();
            ii.data = w.take();
        };
        // The journal head advances for unrelated nodes as well. Preserve the previous node revision
        // if its projected content and job references have not changed.
        const auto* cur = previous ? previous->find(st.id) : nullptr;
        const auto previousSeq = cur ? projectedSequence(*cur) : std::nullopt;
        stamp(previousSeq.value_or(lastJournalSeq));
        if (previousSeq && !sameStoredItem(*previous, *cur, ii)) stamp(lastJournalSeq);
        out.push_back(std::move(ii));
    }
    return out;
}

std::vector<sub0canvas::ItemInput> concernItemInputs(const WorkflowRecord& wf)
{
    namespace fs = std::filesystem;
    constexpr std::size_t kDetail = 400;
    std::vector<sub0canvas::ItemInput> out;
    const fs::path root{wf.spec.sandboxDir};
    if (wf.spec.sandboxDir.empty()) return out;
    const auto clip = [](std::string s) {
        if (s.size() <= kDetail) return s;
        std::size_t n = kDetail;
        while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;   // never inside a UTF-8 sequence
        return s.substr(0, n) + "…";
    };
    const auto slurpFile = [](const fs::path& p) {
        std::ifstream in(p, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    };
    const auto add = [&](std::string key, std::string kind, std::string title, std::string detail, std::string item, std::string attempt, std::string who) {
        sub0canvas::ItemInput ii;
        ii.item.layer = "concerns";
        ii.item.key = std::move(key);
        ii.item.kind = std::move(kind);
        ii.item.title = std::move(title);
        ii.item.detail = clip(std::move(detail));
        json::Writer w;
        w.beginObject().kv("item", item).kv("attempt", attempt).kv("raisedBy", who).endObject();
        ii.data = w.take();
        out.push_back(std::move(ii));
    };

    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& itemDir : fs::directory_iterator(WorkflowLayout{root}.nodesDir(), ec)) {
        if (!itemDir.is_directory(ec)) continue;
        for (const auto& attemptDir : fs::directory_iterator(itemDir.path(), ec))
            if (WorkflowLayout::isPassDirName(attemptDir.path().filename().string()) && fs::is_regular_file(attemptDir.path() / "concerns.md", ec))
                files.push_back(attemptDir.path() / "concerns.md");
    }
    std::ranges::sort(files);
    for (const auto& file : files) {
        const std::string attempt = file.parent_path().filename().string();
        const std::string itemId = file.parent_path().parent_path().filename().string();
        const std::string text = slurpFile(file);
        // Each concern is `## CONCERN: <kind>  (<who>, turn <n>)` then its body (recordConcerns, stance.cpp).
        std::size_t pos = 0, index = 0;
        while ((pos = text.find("## CONCERN: ", pos)) != std::string::npos) {
            const std::size_t headEnd = std::min(text.find('\n', pos), text.size());
            const std::size_t next = text.find("\n## CONCERN: ", headEnd);
            const std::string head = text.substr(pos + 12, headEnd - pos - 12);
            std::string body = text.substr(std::min(headEnd + 1, text.size()), (next == std::string::npos ? text.size() : next) - std::min(headEnd + 1, text.size()));
            while (!body.empty() && (body.back() == '\n' || body.back() == ' ')) body.pop_back();
            while (!body.empty() && body.front() == '\n') body.erase(body.begin());
            std::string kind = head, who;
            if (const auto open = head.find("  ("); open != std::string::npos) {
                kind = head.substr(0, open);
                who = head.substr(open + 3, head.size() - open - 3);
                if (!who.empty() && who.back() == ')') who.pop_back();
            }
            add(std::format("concern:{}:{}:{}", itemId, attempt, index), "concern", itemId + ": " + kind, std::move(body), itemId, attempt, who);
            ++index;
            pos = headEnd;
        }
    }

    const std::string notes = slurpFile(root / "design-deficiencies.txt");
    std::size_t start = 0, index = 0;
    while (start < notes.size()) {
        const std::size_t eol = std::min(notes.find('\n', start), notes.size());
        const std::string line = notes.substr(start, eol - start);
        start = eol + 1;
        if (line.empty()) continue;
        const auto colon = line.find(':');
        const std::string module = colon == std::string::npos ? std::string{} : line.substr(0, colon);
        add(std::format("deficiency:{}", index++), "deficiency", module.empty() ? line : "design " + module,
            colon == std::string::npos ? line : line.substr(colon + 1 + (colon + 1 < line.size() && line[colon + 1] == ' ' ? 1 : 0)), module, "", "designer");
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
    ii.item.detail = "state " + stateStr + "; process " + wf.spec.processName() + (wf.note.empty() ? std::string{} : "; " + wf.note);

    json::Writer w;
    w.beginObject()
        .kv("workflow", wf.id)
        .kv("state", stateStr)
        .kv("task", wf.spec.task)
        .kv("agent", wf.spec.agent)
        .kv("executor", wf.spec.executor)
        .kv("process", wf.spec.processName())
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

    const auto itemInputs = orchestrationItemInputs(wf, jobs, lastJournalSeq, &writer.store().state());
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

    const auto concernInputs = concernItemInputs(wf);
    {
        sub0canvas::Query cq;
        cq.layers.insert("concerns");
        cq.hiddenTagPrefixes.clear();
        const auto curConcerns = writer.store().items(cq);
        bool differs = curConcerns.size() != concernInputs.size();
        for (std::size_t i = 0; !differs && i < curConcerns.size(); ++i)
            differs = !sameStoredItem(writer.store().state(), *curConcerns[i], concernInputs[i]);
        if (differs && !(curConcerns.empty() && concernInputs.empty())) (void)writer.putLayer("concerns", "squad-daemon", concernInputs);
    }
    for (const auto& ci : concernInputs) {
        // `about` points a concern or deficiency at the work item it concerns, when the graph holds that item.
        std::string target;
        try {
            json::withObject(ci.data, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) if (json::keyOf(f) == "item") target = json::toString(f.value());
            });
        } catch (const simdjson::simdjson_error&) {}
        if (target.empty() || !writer.store().state().find(target)) continue;
        if (!hasLink(writer.store().state().find(ci.item.key), "about", target)) (void)writer.link(ci.item.key, "about", target, "squad-daemon");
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
