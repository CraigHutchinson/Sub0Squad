// The commands that read one workflow's run store and its working copies without a daemon: the bundle to hand on, the items
// and accepted work any reader asks for (validation/run_record.py is the Python tools' way to them), and the check that the two agree.
#include "cli_impl.hpp"

#include "json_util.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/record_check.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_store.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <optional>
#include <print>
#include <sstream>
#include <string>
#include <vector>

namespace sub0squad::cli {

namespace fs = std::filesystem;

namespace {

/// The directory of the workflow `target` names: an id of this installation, or a workflow's directory (a recorded run).
std::expected<fs::path, std::string> workflowDirOf(const RuntimePaths& paths, const std::string& target)
{
    std::error_code ec;
    if (const fs::path dir = paths.workflowsDir() / target; !target.empty() && fs::is_directory(dir, ec)) return fs::weakly_canonical(dir, ec);
    if (fs::is_directory(target, ec)) return fs::weakly_canonical(target, ec);
    return std::unexpected("workflow '" + target + "' not found");
}

/// The node an item of the store is about, as its data names it (`item`, or `node`); "" when it names none.
std::string itemNodeOf(const sub0canvas::StoredItem& stored)
{
    std::string node;
    if (stored.data.empty()) return node;
    try {
        json::withObject(stored.data, [&](simdjson::ondemand::object& object) {
            for (auto field : object)
                if (const std::string_view key = json::keyOf(field); key == "item" || key == "node") node = json::toString(field.value());
        });
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    return node;
}

}  // namespace

int cmdBundle(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target, scope = "plan", outFile;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a{argv[i]};
        if (a == "--scope" && i + 1 < argc) scope = argv[++i];
        else if (a == "--out" && i + 1 < argc) outFile = argv[++i];
        else if (!a.starts_with("--") && target.empty()) target = std::string{a};
        else { std::println(stderr, "project bundle: unknown option '{}'", argv[i]); return 2; }
    }
    if (target.empty()) { std::println(stderr, "usage: sub0squad project bundle WF [--scope plan|node:ID|product|all] [--out FILE]"); return 2; }

    const auto found = workflowDirOf(paths, target);
    if (!found) { std::println(stderr, "project bundle: {}", found.error()); return 2; }
    const fs::path& wfDir = *found;
    std::error_code ec;
    const WorkflowLayout layout{wfDir};
    const bool wantPlan = (scope == "plan" || scope == "all");
    const bool wantProduct = (scope == "product" || scope == "all");
    const bool wantNode = scope.starts_with("node:");
    const std::string nodeId = wantNode ? scope.substr(5) : "";
    if (!wantPlan && !wantProduct && !wantNode) {
        std::println(stderr, "project bundle: invalid --scope '{}' (expected plan, node:<id>, product, or all)", scope);
        return 2;
    }

    std::ostringstream out;
    out << "# Workflow Bundle: " << fs::weakly_canonical(wfDir, ec).filename().string() << " (scope=" << scope << ")\n\n";

    const auto appendText = [&](const std::string& heading, const std::string& text, const std::string& fence) {
        if (text.empty()) return;
        out << "## " << heading << "\n\n";
        if (!fence.empty()) out << "```" << fence << "\n" << text << (text.back() == '\n' ? "" : "\n") << "```\n\n";
        else out << text << (text.back() == '\n' ? "\n" : "\n\n");
    };
    const auto appendFile = [&](const std::string& heading, const fs::path& p, const std::string& fence) {
        if (fs::is_regular_file(p, ec)) appendText(heading, slurpFile(p.string()), fence);
    };

    const fs::path storeDir = wfDir / "store";
    const bool hasStore = fs::is_directory(storeDir, ec);
    std::optional<LoadedRunStore> loaded;
    if (hasStore) loaded = loadRunStore(storeDir);

    if (wantPlan) {
        const RunArtefacts record = RunArtefacts::load(wfDir, {});
        appendText("Design Brief (`design-brief.md`)", record.text(artefact::designBrief, {}), "");
        appendText("Design (`design.md`)", record.text(artefact::design, {}), "");
        appendText("Held plan: the best one reviewed (`plan.candidate.json`)", record.text(artefact::planCandidate, {}), "json");
        appendText("Plan Review (`plan-review.json`)", record.text(artefact::planReview, {}), "json");
        if (loaded) {
            sub0canvas::Query pq;
            pq.layers.insert("planning");
            const auto planItems = loaded->store.items(pq);
            if (!planItems.empty()) {
                out << "## Canvas `planning` Layer (" << planItems.size() << " item(s))\n\n";
                for (const auto* it : planItems) {
                    out << "- `" << it->item.key << "` (" << it->item.kind << "): " << it->item.title << "\n";
                }
                out << "\n";
            }
            sub0canvas::Query iq;
            iq.layers.insert("issues");
            const auto issueItems = loaded->store.items(iq);
            if (!issueItems.empty()) {
                out << "## Canvas `issues` Layer (" << issueItems.size() << " item(s))\n\n";
                for (const auto* it : issueItems) {
                    out << "- [" << sub0canvas::stateName(it->state) << "] `" << it->item.key << "`: " << it->item.title;
                    if (!it->item.detail.empty()) out << " — " << it->item.detail;
                    out << "\n";
                }
                out << "\n";
            }
            sub0canvas::Query hq;   // the developer option's reports about the harness itself (harness_diagnostics.hpp), with a run that had it on
            hq.layers.insert("harness");
            const auto harnessItems = loaded->store.items(hq);
            if (!harnessItems.empty()) {
                out << "## Canvas `harness` Layer (" << harnessItems.size() << " report(s); grouped in `harness-diagnostics.md`)\n\n";
                for (const auto* it : harnessItems) out << "- `" << it->item.key << "` (" << it->source << "): " << it->item.title << " — " << it->item.detail << "\n";
                out << "\n";
            }
        }
        appendText("Plan (`plan.json`)", readArtefact(wfDir, artefact::plan, {}), "json");
    }

    if (wantNode) {
        const std::string planText = readArtefact(wfDir, artefact::plan, {});
        if (auto p = Plan::fromJson(planText)) {
            for (const auto& item : p->items) {
                if (item.id != nodeId) continue;
                out << "## Node `" << item.id << "`\n\n";
                out << "- Title: " << item.title << "\n";
                out << "- Goal: " << item.goal << "\n";
                if (!item.card.contract.empty()) out << "\n### Contract\n\n" << item.card.contract << "\n\n";
                if (!item.card.acceptance.empty()) {
                    out << "### Acceptance\n\n";
                    for (const auto& a : item.card.acceptance) out << "- " << a << "\n";
                    out << "\n";
                }
                break;
            }
        }
        for (const auto& [path, text] : acceptedTexts(wfDir, nodeId)) appendText("Accepted `" + path + "`", text, "");
        if (loaded) {
            sub0canvas::Query iq;
            iq.layers.insert("issues");
            for (const auto* it : loaded->store.items(iq)) {
                if (itemNodeOf(*it) == nodeId) {
                    out << "- issue [" << sub0canvas::stateName(it->state) << "] `" << it->item.key << "`: " << it->item.detail << "\n";
                }
            }
            out << "\n";
        }
    }

    if (wantProduct) {
        const fs::path prodDir = layout.productDir();
        if (fs::is_directory(prodDir, ec)) {
            std::vector<fs::path> files;
            for (const auto& e : fs::recursive_directory_iterator(prodDir, ec))
                if (e.is_regular_file(ec)) files.push_back(e.path());
            std::sort(files.begin(), files.end());
            out << "## Product Files (" << files.size() << ")\n\n";
            for (const auto& f : files) {
                const std::string rel = fs::relative(f, prodDir, ec).generic_string();
                appendFile("`" + rel + "`", f, "");
            }
        }
        appendFile("Integration Report (`report.md`)", wfDir / "report.md", "");
    }

    // A bundle is made to be handed on: the texts in it (a report, a gate's findings) name files from the workflow's directory, never this machine's.
    const std::string result = withoutMachinePaths(out.str(), wfDir);
    if (!outFile.empty()) {
        std::ofstream ofs(outFile, std::ios::binary | std::ios::trunc);
        if (!ofs) { std::println(stderr, "project bundle: cannot write '{}'", outFile); return 1; }
        ofs.write(result.data(), static_cast<std::streamsize>(result.size()));
        std::println("wrote bundle ({} bytes) to {}", result.size(), outFile);
    } else {
        std::fwrite(result.data(), 1, result.size(), stdout);
    }
    return 0;
}

namespace {

/// One item as every reader outside the program sees it: what the store holds of it, its data as written, and with `texts` the bodies it names.
void writeItem(json::Writer& w, const sub0canvas::Store& store, const sub0canvas::StoredItem& it, const std::vector<std::pair<std::string, std::string>>* texts)
{
    w.beginObject().kv("key", it.item.key).kv("layer", it.item.layer).kv("kind", it.item.kind).kv("title", it.item.title).kv("detail", it.item.detail)
        .kv("state", sub0canvas::stateName(it.state)).kv("source", it.source).kv("node", itemNodeOf(it)).kv("writer", it.updated.writer.writer).kv("time", it.updated.time);
    if (it.lastTransition) w.key("transition").beginObject().kv("actor", it.lastTransition->actor).kv("reason", it.lastTransition->reason).endObject();
    w.key("tags").beginArray();
    for (const auto& tag : it.tags) w.str(tag);
    w.endArray().key("links").beginArray();
    for (const auto& link : it.links) w.beginObject().kv("kind", link.kind).kv("key", link.key).endObject();
    w.endArray().key("linkedFrom").beginArray();
    for (const auto& back : store.linksTo(it.item.key)) w.beginObject().kv("kind", back.kind).kv("key", back.fromKey).endObject();
    w.endArray();
    if (!it.data.empty()) w.kvRaw("data", it.data);
    if (texts) {
        w.key("texts").beginObject();
        for (const auto& [field, text] : *texts) w.kv(field, text);
        w.endObject();
    }
    w.endObject();
}

/// The bodies an item's data names, by field: `bodyId`, and the `...TextId` ones a transcript has.
std::vector<std::pair<std::string, std::string>> itemTexts(const fs::path& workflowDir, const sub0canvas::StoredItem& it)
{
    std::vector<std::pair<std::string, std::string>> out;
    if (it.data.empty()) return out;
    try {
        json::withObject(it.data, [&](simdjson::ondemand::object& object) {
            for (auto field : object) {
                const std::string key{json::keyOf(field)};
                if (key != "bodyId" && !key.ends_with("TextId")) continue;
                if (auto text = readBody(workflowDir / "store", json::toString(field.value()))) out.emplace_back(key, std::move(*text));
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    return out;
}

/// Said of a run from before the record, whose store holds none of what its roles handed each other: an empty answer would read as "nothing was found".
constexpr const char* kNoRecord = "this run is from before its artefacts were recorded as items: its plan, gate findings and reviews are files in its directory (`project bundle` shows its plan)";

}  // namespace

int cmdItems(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target, node;
    bool jsonOut = false, texts = false, all = false, anyNode = true;
    sub0canvas::Query q;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a{argv[i]};
        const bool more = i + 1 < argc;
        if (a == "--layer" && more) q.layers.insert(argv[++i]);
        else if (a == "--kind" && more) q.kinds.insert(argv[++i]);
        else if (a == "--state" && more) q.states.insert(argv[++i]);
        else if (a == "--find" && more) q.text = argv[++i];
        else if (a == "--node" && more) { node = argv[++i]; anyNode = false; }
        else if (a == "--private") all = true;
        else if (a == "--texts") texts = true;
        else if (a == "--json") jsonOut = true;
        else if (!a.starts_with("--") && target.empty()) target = a;
        else { std::println(stderr, "project items: unknown option '{}'", a); return 2; }
    }
    if (target.empty()) { std::println(stderr, "usage: sub0squad project items WF [--layer L]... [--kind K]... [--node ID] [--state S]... [--find TEXT] [--private] [--texts] [--json]"); return 2; }
    const auto dir = workflowDirOf(paths, target);
    if (!dir) { std::println(stderr, "project items: {}", dir.error()); return 2; }
    const LoadedRunStore loaded = loadRunStore(*dir / "store");
    sub0canvas::Query every = q;
    every.hiddenTagPrefixes.clear();
    const auto wanted = [&](const sub0canvas::Query& query) {
        auto items = loaded.store.items(query);
        if (!anyNode) std::erase_if(items, [&](const auto* it) { return itemNodeOf(*it) != node; });
        return items;
    };
    const auto items = wanted(all ? every : q);
    const std::size_t hidden = wanted(every).size() - items.size();
    if (jsonOut) {
        json::Writer w;
        w.beginObject().kv("workflow", dir->filename().string()).kvBool("recorded", hasRecord(*dir)).kv("hidden", static_cast<std::int64_t>(hidden)).key("items").beginArray();
        for (const auto* it : items) {
            const auto held = texts ? itemTexts(*dir, *it) : std::vector<std::pair<std::string, std::string>>{};
            writeItem(w, loaded.store, *it, texts ? &held : nullptr);
        }
        w.endArray().endObject();
        std::println("{}", w.take());
        return 0;
    }
    for (const auto* it : items) {
        std::println("{:<9} {}  {}", sub0canvas::stateName(it->state), it->item.key, it->item.title);
        if (texts) for (const auto& [field, text] : itemTexts(*dir, *it)) std::println("{}", text);
    }
    if (!hasRecord(*dir)) std::println(stderr, "{}", kNoRecord);
    if (hidden > 0) std::println(stderr, "{} item(s) are private to this machine (--private shows them)", hidden);
    return 0;
}

int cmdShow(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target, key;
    bool jsonOut = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a{argv[i]};
        if (a == "--json") jsonOut = true;
        else if (!a.starts_with("--") && target.empty()) target = a;
        else if (!a.starts_with("--") && key.empty()) key = a;
        else { std::println(stderr, "project show: unknown option '{}'", a); return 2; }
    }
    if (key.empty()) { std::println(stderr, "usage: sub0squad project show WF KEY [--json]"); return 2; }
    const auto dir = workflowDirOf(paths, target);
    if (!dir) { std::println(stderr, "project show: {}", dir.error()); return 2; }
    const LoadedRunStore loaded = loadRunStore(*dir / "store");
    const auto* it = loaded.store.item(key);
    if (!it) {
        std::println(stderr, "project show: the run has no item '{}' (`project items {}`)", key, target);
        if (!hasRecord(*dir)) std::println(stderr, "{}", kNoRecord);
        return 1;
    }
    const auto texts = itemTexts(*dir, *it);
    if (jsonOut) {
        json::Writer w;
        writeItem(w, loaded.store, *it, &texts);
        std::println("{}", w.take());
        return 0;
    }
    std::println("{} [{}] by {} at {}", it->item.key, sub0canvas::stateName(it->state), it->updated.writer.writer, it->updated.time);
    std::println("{}", it->item.title);
    if (it->lastTransition) std::println("{}: {}", it->lastTransition->actor, it->lastTransition->reason);
    for (const auto& link : it->links) std::println("  {} {}", link.kind, link.key);
    for (const auto& back : loaded.store.linksTo(key)) std::println("  {} of {}", back.kind, back.fromKey);
    for (const auto& [field, text] : texts) std::println("\n{}", text);
    if (texts.empty() && !it->item.detail.empty()) std::println("\n{}", it->item.detail);
    return 0;
}

int cmdAccepted(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target, only;
    bool jsonOut = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a{argv[i]};
        if (a == "--json") jsonOut = true;
        else if (!a.starts_with("--") && target.empty()) target = a;
        else if (!a.starts_with("--") && only.empty()) only = a;
        else { std::println(stderr, "project accepted: unknown option '{}'", a); return 2; }
    }
    if (target.empty()) { std::println(stderr, "usage: sub0squad project accepted WF [NODE] [--json]"); return 2; }
    const auto dir = workflowDirOf(paths, target);
    if (!dir) { std::println(stderr, "project accepted: {}", dir.error()); return 2; }
    std::error_code ec;
    std::vector<std::string> nodes;
    for (const auto& entry : fs::directory_iterator(WorkflowLayout{*dir}.nodesDir(), ec))
        if (const std::string id = entry.path().filename().string(); entry.is_directory(ec) && (only.empty() || only == id) && hasAccepted(*dir, id)) nodes.push_back(id);
    std::ranges::sort(nodes);
    json::Writer w;
    w.beginObject().kv("workflow", dir->filename().string()).key("nodes").beginObject();
    for (const std::string& id : nodes) {
        w.key(id).beginObject();
        for (const auto& [path, text] : acceptedTexts(*dir, id)) {
            if (jsonOut) w.kv(path, text);
            else std::println("{}\t{}\t{} bytes", id, path, text.size());
        }
        w.endObject();
    }
    w.endObject().endObject();
    if (jsonOut) std::println("{}", w.take());
    return 0;
}

int cmdCheckRecord(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target;
    bool report = false, jsonOut = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view a{argv[i]};
        if (a == "--report") report = true;
        else if (a == "--json") jsonOut = true;
        else if (!a.starts_with("--") && target.empty()) target = a;
        else { std::println(stderr, "project check-record: unknown option '{}'", a); return 2; }
    }
    if (target.empty()) { std::println(stderr, "usage: sub0squad project check-record WF [--report] [--json]"); return 2; }
    const auto dir = workflowDirOf(paths, target);
    if (!dir) { std::println(stderr, "project check-record: {}", dir.error()); return 2; }
    const auto faults = checkRecord(*dir);
    if (jsonOut) {
        json::Writer w;
        w.beginObject().kvBool("ok", faults.empty()).key("faults").beginArray();
        for (const RecordFault& f : faults) w.beginObject().kv("path", f.path).kv("text", f.text).endObject();
        w.endArray().endObject();
        std::println("{}", w.take());
    } else {
        for (const RecordFault& f : faults) std::println("{}: {}", f.path, f.text);
        if (faults.empty()) std::println("the run's files and its record agree");
    }
    if (report && !reportRecordFaults(*dir, faults)) { std::println(stderr, "project check-record: the run store refused the report"); return 1; }
    return faults.empty() ? 0 : 1;
}

}  // namespace sub0squad::cli
