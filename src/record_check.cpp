#include "sub0squad/record_check.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0canvas/canvas_events.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/stance.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <set>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// The content id of each file an acceptance names.
std::map<std::string, std::string> acceptanceTexts(const std::string& json)
{
    std::map<std::string, std::string> out;
    try {
        json::withObject(json, [&](simdjson::ondemand::object& object) {
            for (auto f : object) {
                if (json::keyOf(f) != "files") continue;
                for (auto entry : f.value().get_array()) {
                    std::string path, id;
                    for (auto field : entry.get_object()) {
                        const std::string_view key = json::keyOf(field);
                        if (key == "path") path = json::toString(field.value());
                        else if (key == "textId") id = json::toString(field.value());
                    }
                    if (!path.empty()) out[path] = id;
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    return out;
}

void checkAccepted(const fs::path& dir, const std::string& node, std::vector<RecordFault>& out)
{
    const RunArtefacts record = RunArtefacts::load(dir, node);
    const auto acceptance = record.latest(artefact::acceptance, {node});
    const std::string marker = artefactPath(artefact::acceptance, {node});
    const std::string rel = WorkflowLayout::nodeRelPrefix(node);
    std::error_code ec;
    const bool marked = acceptance.has_value(), listed = fs::exists(acceptedList(dir, node), ec);
    const bool taken = !marked && !record.history(artefact::acceptance, {node}).empty();   // begun again: what it had accepted stands till the next
    if (marked != listed && !taken) out.push_back({marked ? marker : rel + "accepted.files", marked ? "an acceptance with no accepted files" : "accepted files with no acceptance"});
    if (!listed) return;
    std::map<std::string, std::vector<std::string>> logged;   // per path, the texts it was left at, in order
    const fs::path segment = RunStoreWriter::segmentPath(dir / "store", "accept-" + node);
    for (const sub0canvas::Event& e : loadRunStoreFiles({segment}).events)
        if (e.kind == sub0canvas::kCanvasEditKind)
            if (const auto edit = sub0canvas::parseCanvasEdit(e.payload)) logged[edit->path].push_back(edit->result);
    const ProjectTexts texts = acceptedTexts(dir, node);
    for (const auto& [path, text] : texts) {
        const auto& chain = logged[path];
        if (chain.empty() || chain.back() != sub0canvas::contentId(text)) out.push_back({rel + "accepted.files", "the accepted '" + path + "' is not the text its edit log ends in"});
    }
    if (marked)
        for (const auto& [path, id] : acceptanceTexts(acceptance->text))
            if (std::ranges::find(logged[path], id) == logged[path].end()) out.push_back({marker, "the acceptance names a text of '" + path + "' that was never accepted"});
}

}  // namespace

std::vector<RecordFault> checkRecord(const fs::path& dir)
{
    std::vector<RecordFault> out;
    std::error_code ec;
    const RunArtefacts record = RunArtefacts::load(dir);
    const auto checkCopy = [&](const ArtefactKind& kind, const ArtefactPlace& place) {
        const std::string path = artefactPath(kind, place);
        if (!fs::is_regular_file(dir / path, ec)) return;
        const auto latest = record.latest(kind, place);
        if (!latest) out.push_back({path, "written, but not in the record"});
        else if (latest->text != files::slurp(dir / path)) out.push_back({path, "differs from the record's " + latest->key});
    };
    std::vector<std::pair<std::string, fs::path>> nodes{{"", WorkflowLayout{dir}.nodeDir("")}};
    for (const auto& entry : fs::directory_iterator(WorkflowLayout{dir}.nodesDir(), ec))
        if (entry.is_directory(ec)) nodes.emplace_back(entry.path().filename().string(), entry.path());
    std::ranges::sort(nodes);
    std::set<std::string> concerns;
    {
        sub0canvas::Query q;
        q.layers.insert("concerns");
        for (const auto* item : loadRunStore(dir / "store").store.items(q)) concerns.insert(item->item.key);
    }
    for (const ArtefactKind& kind : artefact::all)
        if (kind.scope == ArtefactScope::workflow) checkCopy(kind, {});
    for (const auto& [node, at] : nodes) {
        std::vector<int> passes;
        for (const auto& entry : fs::directory_iterator(at, ec))
            if (const int pass = WorkflowLayout::passOfDirName(entry.path().filename().string()); pass > 0) passes.push_back(pass);
        std::ranges::sort(passes);
        for (const ArtefactKind& kind : artefact::all) {
            if (kind.scope == ArtefactScope::node) checkCopy(kind, {node, 0});
            else if (kind.scope == ArtefactScope::pass)
                for (const int pass : passes) checkCopy(kind, {node, pass});
        }
        if (node.empty()) continue;   // the root node's result is the product, not an accepted list
        checkAccepted(dir, node, out);
        for (const int pass : passes) {
            const std::string text = record.text(artefact::concerns, {node, pass});
            const std::size_t raised = recordedConcerns(text).size();
            for (std::size_t i = 0; i < raised; ++i)
                if (!concerns.contains(std::format("concern:{}:{}:{}", node, WorkflowLayout::passDirName(pass), i))) {
                    out.push_back({WorkflowLayout::passRelDir(node, pass) + "/concerns.md", "holds a concern the concerns layer does not"});
                    break;
                }
        }
    }
    return out;
}

bool reportRecordFaults(const fs::path& dir, const std::vector<RecordFault>& faults)
{
    std::vector<HarnessReport> reports;
    for (const RecordFault& f : faults) reports.push_back({"harness", "contradictory", f.path, f.text});
    return publishHarnessReports(dir, "check-record", {"harness", "check-record", ""}, reports);
}

}  // namespace sub0squad
