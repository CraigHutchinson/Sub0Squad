// The commands that read one workflow's run store and its working copies without a daemon: the bundle to hand on, and the check that the two agree.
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
        appendFile("Design Brief (`design-brief.md`)", wfDir / "design-brief.md", "");
        appendFile("Design (`design.md`)", wfDir / "design.md", "");
        appendFile("Held plan: the best one reviewed (`plan.candidate.json`)", wfDir / "plan.candidate.json", "json");
        appendFile("Plan Review (`plan-review.json`)", wfDir / "plan-review.json", "json");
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
    std::string result = out.str();
    const std::string wfHere = fs::weakly_canonical(wfDir, ec).generic_string();
    const char* home = std::getenv("HOME");
    for (const auto& [place, word] : {std::pair<std::string, std::string_view>{wfHere + "/", ""}, {wfHere, "."}, {home && std::string_view{home}.size() > 1 ? home : "", "~"}})
        for (std::size_t at = 0; !place.empty() && (at = result.find(place, at)) != std::string::npos; at += word.size()) result.replace(at, place.size(), word);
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
