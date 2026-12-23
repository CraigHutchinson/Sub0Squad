#include "sub0squad/gate_records.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/node.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <print>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using files::copyTree;
using files::slurp;
using files::writeFile;

namespace {

/// Who built an accepted item (see provenanceMarkdown); "" when it is not accepted.
std::string builtBy(const fs::path& dir, const std::string& itemId)
{
    const std::string accepted = slurp(WorkflowLayout{dir}.nodeDir(itemId) / "accepted.json");
    if (accepted.empty()) return {};
    const auto at = accepted.find("\"attempt\":");
    const int attempt = at == std::string::npos ? 0 : std::atoi(accepted.c_str() + at + 10);
    const std::string agent = slurp(WorkflowLayout{dir}.passDir(itemId, attempt) / "agent.json");
    if (agent.empty()) return fs::exists(WorkflowLayout{dir}.passDir(itemId, attempt) / "fork.json") ? "model" : "parts";   // forked sections write fork.json; a coordinator has no agent step
    if (agent.find("\"tier\":\"frontier-stub\"") != std::string::npos) return "stub";
    if (agent.find("\"engine\":") != std::string::npos) return "model";
    return "mock";
}

/// True when the accepted attempt's agent sent its prompts off this machine (agent.json `offMachine`, GW8). A fork attempt says so in fork.json.
bool builtOffMachine(const fs::path& dir, const std::string& itemId)
{
    const std::string accepted = slurp(WorkflowLayout{dir}.nodeDir(itemId) / "accepted.json");
    const auto at = accepted.find("\"attempt\":");
    if (at == std::string::npos) return false;
    const fs::path attempt = WorkflowLayout{dir}.passDir(itemId, std::atoi(accepted.c_str() + at + 10));
    return slurp(attempt / "agent.json").find("\"offMachine\":true") != std::string::npos || slurp(attempt / "fork.json").find("\"offMachine\":true") != std::string::npos;
}

}  // namespace

std::string provenanceMarkdown(const Plan& plan, const fs::path& dir)
{
    std::string md = "\n## How each item was built\n\n| item | built by | attempt | checked by its gate |\n|---|---|---|---|\n";
    int model = 0, stub = 0, mock = 0, leaves = 0, offMachine = 0;
    for (const auto& it : plan.items) {
        const std::string by = builtBy(dir, it.id);
        if (builtOffMachine(dir, it.id)) ++offMachine;
        const std::string accepted = slurp(WorkflowLayout{dir}.nodeDir(it.id) / "accepted.json");
        const auto at = accepted.find("\"attempt\":");
        const auto ranAt = accepted.find("\"tests\":"), failAt = accepted.find("\"failing\":");
        const std::string checked = ranAt == std::string::npos ? std::string{"-"} :
            std::to_string(std::atoi(accepted.c_str() + ranAt + 8)) + " test(s), " + (failAt == std::string::npos ? std::string{"?"} : std::to_string(std::atoi(accepted.c_str() + failAt + 10))) + " failing";
        md += "| " + it.id + " | " + (by.empty() ? std::string{"(not accepted)"} : by) + " | " + (at == std::string::npos ? std::string{"-"} : std::to_string(std::atoi(accepted.c_str() + at + 10))) + " | " + checked + " |\n";
        if (by == "model") ++model; else if (by == "stub") ++stub; else if (by == "mock") ++mock;
        if (by == "model" || by == "stub" || by == "mock") ++leaves;
    }
    if (leaves == 0) md += "\nNo item was built by an agent.\n";
    else if (model == leaves) md += "\nEvery item was built by a model.\n";
    else md += "\n**" + std::to_string(model) + " of " + std::to_string(leaves) + " items were built by a model.** " + (stub ? std::to_string(stub) + " were written by the frontier STUB tier, which supplies the reference implementation: those passes say nothing about the model. " : std::string{}) +
               (mock ? std::to_string(mock) + " were written by the MOCK agent (reference templates, no model at all). " : std::string{}) + "\n";
    md += offMachine == 0 ? "\nNo prompt left this machine.\n"
                          : "\n**" + std::to_string(offMachine) + " item(s) were built by an engine whose prompts leave this machine.**\n";
    return md;
}

std::optional<MendMatch> gateMend(const fs::path& dir, const fs::path& attemptDir, const WorkItem& item, const std::string& msg, const ContractOfFile& contract)
{
    std::vector<Mend> table = builtinMends();
    if (const std::string own = slurp(dir / "mends.json"); !own.empty()) { if (auto extra = parseMends(own)) table = mergedMends(std::move(table), *extra); else std::println("note: {} is ignored: {}", (dir / "mends.json").string(), extra.error()); }
    const auto leafOf = [](const std::string& n) { const auto c = n.find_last_of(":."); return c == std::string::npos ? n : n.substr(c + 1); };
    // Table order; the first mend whose pattern matches the first error AND whose requirement holds (two mends may share a pattern: an undefined
    // reference is a contract function, or a member the file's own class declares).
    std::optional<MendMatch> m;
    for (const Mend& candidate : table) {
        m = matchMend({candidate}, msg);
        if (!m) continue;
        bool holds = false;
        // The gate clips long output lines, and a long workspace path can cut the line INSIDE the name (`calc::ev`): a name that ends where the line
        // ends is a prefix, and it holds when exactly one candidate begins with it.
        const bool cut = m->error.size() >= m->symbol.size() && m->error.compare(m->error.size() - m->symbol.size(), m->symbol.size(), m->symbol) == 0;
        if (m->requires_ == "contract") {
            int candidates = 0;
            std::string full, file;
            for (const auto& f : item.files) for (const auto& c : undefinedContract(slurp(attemptDir / "out" / f), f, contract(f))) {   // only one the file does NOT define can be the missing one
                const std::string qualified = c.scope.empty() ? c.name : c.scope + "::" + c.name;
                if (m->symbol == qualified || m->symbol == c.name || (cut && (qualified.rfind(m->symbol, 0) == 0 || c.name.rfind(m->symbol, 0) == 0))) { ++candidates; full = qualified; file = f; }
            }
            if (candidates == 1) { holds = true; m->file = file; m->symbol = full; }
        } else if (m->requires_ == "declared") {
            const auto endsWith = [](const std::string& s, const std::string& tail) { return s == tail || (s.size() > tail.size() + 2 && s.compare(s.size() - tail.size() - 2, 2, "::") == 0 && s.compare(s.size() - tail.size(), tail.size(), tail) == 0); };
            for (const auto& f : item.files) for (const auto& member : undefinedMembers(slurp(attemptDir / "out" / f), f)) {
                const std::string full = (member.scope.empty() ? std::string{} : member.scope + "::") + member.qualified();
                if (holds || !(endsWith(full, m->symbol) || endsWith(m->symbol, member.qualified()) || (cut && full.rfind(m->symbol, 0) == 0))) continue;
                holds = true; m->file = f; m->symbol = full;
            }
        } else if (m->requires_ == "prototype") {
            for (const auto& f : item.files) if (!prototypeOf(slurp(attemptDir / "out" / f), leafOf(m->symbol)).empty()) { holds = true; m->file = f; }
        } else if (m->requires_ == "location" && m->line > 0) {
            for (const auto& f : item.files) if (m->file == f || (m->file.size() > f.size() && m->file.compare(m->file.size() - f.size() - 1, f.size() + 1, "/" + f) == 0)) { holds = true; m->file = f; }
        }
        if (holds) break;
        m.reset();
    }
    return m;
}

std::string suiteRatchet(const fs::path& dir, const std::string& itemId, const std::vector<std::string>& passed, bool keep)
{
    const fs::path suite = WorkflowLayout{dir}.nodeDir(itemId) / "suite.txt";
    const auto names = [](const std::string& text) {
        std::set<std::string> out;
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            while (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) out.insert(line);
        }
        return out;
    };
    std::set<std::string> ran;
    for (std::string name : passed) {   // a runner's own line ends are not part of a name
        while (!name.empty() && name.back() == '\r') name.pop_back();
        ran.insert(std::move(name));
    }
    const std::set<std::string> removed = names(slurp(WorkflowLayout{dir}.nodeDir(itemId) / "suite-removals.txt"));
    std::string missing;
    for (const std::string& name : names(slurp(suite)))
        if (!ran.count(name) && !removed.count(name)) missing += (missing.empty() ? "" : "; ") + name;
    if (!missing.empty() || !keep) return missing;
    std::string kept;
    for (const std::string& name : ran) kept += name + "\n";
    writeFile(suite, kept);
    return {};
}

std::expected<void, std::string> publishAccepted(const Plan& plan, const WorkItem& item, int attempt, const fs::path& dir, int tests, int failing,
                     const std::vector<std::pair<std::string, std::string>>& extra)
{
    const fs::path attemptDir = WorkflowLayout{dir}.passDir(item.id, attempt);
    const bool coordinator = workOf(item) == Work::compose;
    const bool revisionOnly = (plan.document == "shared" && !item.region.empty());
    const fs::path accDir = WorkflowLayout{dir}.acceptedDir(item.id);
    std::error_code ec;
    // Made beside the old one and swapped in: a copy that fails part way leaves the version accepted before as it was.
    const fs::path staged = accDir.string() + ".new";
    fs::remove_all(staged, ec);
    if (coordinator || revisionOnly) fs::create_directories(staged, ec);
    else if (auto copied = copyTree(attemptDir / "out", staged); !copied) return copied;
    fs::remove_all(accDir, ec);
    fs::create_directories(staged, ec);   // an attempt that wrote nothing is accepted as nothing
    fs::rename(staged, accDir, ec);
    if (ec) return std::unexpected("cannot store the accepted files of '" + item.id + "': " + ec.message());
    // What the acceptance says about itself (GW26 item 1) plus content-addressed file provenance (traceability-f1.md)
    // and K3 revision-based acceptance (`{revision, region, document}`) for shared-document region items.
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::map<std::string, int> fileRevs;
    if (const std::string canvasMeta = slurp(attemptDir / "canvas.json"); !canvasMeta.empty()) {
        try {
            json::withObject(canvasMeta, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    if (json::keyOf(f) != "files") continue;
                    for (auto rf : f.value().get_object())
                        fileRevs[std::string{json::keyOf(rf)}] = static_cast<int>(rf.value().get_int64());
                }
            });
        } catch (const simdjson::simdjson_error&) {}
    }
    int maxRev = 0;
    for (const auto& [p, r] : fileRevs) maxRev = std::max(maxRev, r);
    json::Writer aw;
    aw.beginObject().kv("item", item.id).kv("attempt", attempt).kv("revision", maxRev).kv("acceptedAtMs", static_cast<std::int64_t>(nowMs))
        .kv("document", plan.document);
    if (!item.region.empty()) aw.kv("region", item.region);
    for (const auto& [key, value] : extra) aw.kv(key, value);
    aw.kv("tests", tests).kv("failing", failing).kv("minTests", item.gate.minTests)
        .key("testFiles").beginArray();
    for (const auto& t : item.gate.tests) aw.str(t);
    aw.endArray().kv("notChecked", workOf(item) == Work::tests
        ? "that the implementation passes these tests (this is a tester's item)"
        : "the integrated whole: this item's own tests only, in a workspace of its accepted dependencies")
        .key("files").beginArray();
    if (!coordinator && !revisionOnly) {
        std::vector<std::string> accFiles;
        for (const auto& f : item.files) if (fs::is_regular_file(accDir / f, ec)) accFiles.push_back(f);
        std::sort(accFiles.begin(), accFiles.end());
        for (const auto& f : accFiles) {
            aw.beginObject().kv("path", f).kv("textId", sub0canvas::contentId(slurp(accDir / f)));
            if (auto itRev = fileRevs.find(f); itRev != fileRevs.end()) aw.kv("revision", itRev->second);
            aw.endObject();
        }
    }
    aw.endArray().endObject();
    writeFile(WorkflowLayout{dir}.nodeDir(item.id) / "accepted.json", aw.take());
    return {};
}

std::map<std::string, AcceptedFile> acceptedFiles(const Plan& plan, const std::filesystem::path& workflowDir, const std::set<std::string>* only)
{
    namespace fs = std::filesystem;
    std::map<std::string, AcceptedFile> out;
    for (const auto& item : plan.items) {
        if (only && !only->contains(item.id)) continue;
        const fs::path accepted = WorkflowLayout{workflowDir}.acceptedDir(item.id);
        std::error_code ec;
        for (fs::recursive_directory_iterator it(accepted, ec), last; !ec && it != last; it.increment(ec))
            if (it->is_regular_file(ec)) out[it->path().lexically_relative(accepted).generic_string()] = {it->path(), item.id};
    }
    return out;
}

}  // namespace sub0squad
