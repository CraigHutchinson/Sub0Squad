#include "sub0squad/recall.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/paths.hpp"

#include "json_util.hpp"
#include "sub0squad/run_store.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <tuple>

namespace fs = std::filesystem;

namespace sub0squad {

namespace {

std::string lower(std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }

std::vector<std::string> words(const std::string& q)
{
    std::vector<std::string> w;
    std::string cur;
    for (char c : q + " ") {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-') cur += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else { if (cur.size() >= 3) w.push_back(cur); cur.clear(); }
    }
    return w;
}

const char* kindOf(const std::string& name)
{
    if (name == "conversation.md") return "conversation";
    if (name == "prompt.txt") return "prompt";
    if (name.rfind("reply", 0) == 0) return "reply";
    if (name.rfind("briefing-", 0) == 0) return "briefing";
    if (name == "size.json") return "sizing";
    if (name == "report.md") return "report";
    return nullptr;
}

struct ControlMeta
{
    std::string part, section, verdict, reason;
    std::string promptId, thinkingId, answerId, verdictId, attemptedId;
    int attempt = 0, turn = 0;
};

ControlMeta parseControlMeta(std::string_view data)
{
    ControlMeta m;
    if (data.empty()) return m;
    try {
        json::withObject(data, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = json::keyOf(f);
                auto v = f.value();
                if (k == "part") m.part = json::toString(v);
                else if (k == "section") m.section = json::toString(v);
                else if (k == "attempt") m.attempt = static_cast<int>(v.get_int64());
                else if (k == "turn") m.turn = static_cast<int>(v.get_int64());
                else if (k == "verdict") m.verdict = json::toString(v);
                else if (k == "reason") m.reason = json::toString(v);
                else if (k == "promptTextId") m.promptId = json::toString(v);
                else if (k == "thinkingTextId") m.thinkingId = json::toString(v);
                else if (k == "answerTextId") m.answerId = json::toString(v);
                else if (k == "verdictTextId") m.verdictId = json::toString(v);
                else if (k == "attemptedTextId") m.attemptedId = json::toString(v);
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    return m;
}

void scoreLines(std::istream& in, const std::string& path, const std::string& kind,
                const std::vector<std::string>& ws, int need, std::vector<RecallHit>& hits)
{
    int n = 0;
    for (std::string line; std::getline(in, line);) {
        ++n;
        const std::string l = lower(line);
        int score = 0;
        for (const auto& w : ws) if (l.find(w) != std::string::npos) ++score;
        if (score < need) continue;
        const auto b = line.find_first_not_of(" \t");
        std::string text = b == std::string::npos ? std::string{} : line.substr(b);
        if (text.size() > 220) text = text.substr(0, 219) + "…";
        hits.push_back({path, kind, n, score, text});
    }
}

}  // namespace

std::vector<RecallHit> recallSearch(const fs::path& sandbox, const std::string& query, int limit, const std::string& item)
{
    std::vector<RecallHit> hits;
    const auto ws = words(query);
    if (ws.empty()) return hits;
    const int need = std::max<int>(1, static_cast<int>((ws.size() + 1) / 2));
    std::error_code ec;
    const fs::path storeDir = sandbox / "store";
    if (fs::is_directory(storeDir, ec)) {
        const LoadedRunStore loaded = loadRunStore(storeDir);
        sub0canvas::Query q;
        q.layers.insert("control");
        for (const auto* st : loaded.store.items(q)) {
            const ControlMeta m = parseControlMeta(st->data);
            if (!item.empty() && m.part != item) continue;
            const std::string hitKind = st->item.kind == "verdict" ? "verdict" : st->item.kind == "refused-edit" ? "refusal" : "conversation";
            const std::string hitPath = "store/" + st->item.key;
            std::string body;
            auto appendBody = [&](const std::string& id, const char* label) {
                if (id.empty()) return;
                if (auto t = readBody(storeDir, id); t && !t->empty()) {
                    if (label && *label) body += std::string{label} + "\n";
                    body += *t;
                    if (!t->empty() && t->back() != '\n') body.push_back('\n');
                }
            };
            appendBody(m.promptId, "");
            appendBody(m.thinkingId, "Reasoning:");
            appendBody(m.answerId, "Answer:");
            appendBody(m.verdictId, "");
            if (m.verdictId.empty() && !m.verdict.empty()) body += m.verdict + "\n";
            appendBody(m.attemptedId, "");
            if (!m.reason.empty()) body += m.reason + "\n";
            if (!st->item.title.empty()) body += st->item.title + "\n";
            if (!st->item.detail.empty() && st->item.detail != m.verdict && st->item.detail != m.reason) body += st->item.detail + "\n";
            std::istringstream ss(body);
            scoreLines(ss, hitPath, hitKind, ws, need, hits);
        }
    }
    std::map<std::string, ItemVerdicts> verdicts;   // by item: a line of a verdict the tests have outlived says so
    for (const ArtefactRevision& held : RunArtefacts::load(sandbox).everything(artefact::gateText)) {
        if (!item.empty() && !held.key.starts_with(std::format("{}/{}/", artefact::gateText.layer, item))) continue;
        std::istringstream in(held.text);
        const auto judged = verdicts.try_emplace(held.place.node, sandbox, held.place.node).first;
        scoreLines(in, "store/" + held.key, judged->second.at(held.place.pass).current() ? "gate" : "superseded gate", ws, need, hits);
    }
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(sandbox, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec) && (name == "ws" || name == "out" || name == "accepted" || name == WorkflowLayout::productDirName() || name == "node_modules" || name == "store")) { it.disable_recursion_pending(); continue; }
        if (!it->is_regular_file(ec) || !kindOf(name) || it->file_size(ec) > 600000) continue;
        const std::string rel = fs::relative(it->path(), sandbox, ec).generic_string();
        if (!item.empty() && rel.rfind(WorkflowLayout::nodeRelPrefix(item), 0) != 0) continue;
        files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& f : files) {
        std::ifstream in(f);
        const std::string rel = fs::relative(f, sandbox, ec).generic_string();
        scoreLines(in, rel, kindOf(f.filename().string()), ws, need, hits);
    }
    std::stable_sort(hits.begin(), hits.end(), [](const RecallHit& a, const RecallHit& b) { return a.score > b.score; });
    if (limit > 0 && static_cast<int>(hits.size()) > limit) hits.resize(static_cast<std::size_t>(limit));
    return hits;
}

std::string recallLastConversation(const fs::path& sandbox, const std::string& item, std::size_t maxChars, int attempt)
{
    std::error_code ec;
    const fs::path storeDir = sandbox / "store";
    if (fs::is_directory(storeDir, ec)) {
        const LoadedRunStore loaded = loadRunStore(storeDir);
        sub0canvas::Query q;
        q.layers.insert("control");
        struct Entry { int attempt; int turn; int order; std::string key; std::string kind; ControlMeta meta; };
        std::vector<Entry> entries;
        int bestAttempt = attempt > 0 ? attempt : 0;
        for (const auto* st : loaded.store.items(q)) {
            ControlMeta m = parseControlMeta(st->data);
            if (m.part != item || m.attempt < 1) continue;
            if (attempt <= 0) bestAttempt = std::max(bestAttempt, m.attempt);
            const int order = st->item.kind == "transcript" ? 0 : st->item.kind == "refused-edit" ? 1 : 2;
            entries.push_back({m.attempt, m.turn, order, st->item.key, st->item.kind, std::move(m)});
        }
        if (bestAttempt > 0) {
            std::erase_if(entries, [&](const Entry& e) { return e.attempt != bestAttempt; });
            if (!entries.empty()) {
                std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
                    return std::tie(a.turn, a.meta.section, a.order, a.key) < std::tie(b.turn, b.meta.section, b.order, b.key);
                });
                std::string out = "# Conversation of " + item + ", attempt " + std::to_string(bestAttempt) + "\n";
                for (const auto& e : entries) {
                    const std::string sec = e.meta.section.empty() ? "" : " [" + e.meta.section + "]";
                    if (e.kind == "transcript") {
                        out += "\n## Turn " + std::to_string(e.turn) + sec + "\n";
                        if (!e.meta.promptId.empty())
                            if (auto p = readBody(storeDir, e.meta.promptId)) out += "\n### Sent\n" + *p + "\n";
                        if (!e.meta.thinkingId.empty())
                            if (auto r = readBody(storeDir, e.meta.thinkingId)) out += "\n### Reasoning\n" + *r + "\n";
                        if (!e.meta.answerId.empty())
                            if (auto a = readBody(storeDir, e.meta.answerId)) out += "\n### Answer\n" + *a + "\n";
                    } else if (e.kind == "verdict") {
                        std::string v = !e.meta.verdictId.empty() ? readBody(storeDir, e.meta.verdictId).value_or(e.meta.verdict) : e.meta.verdict;
                        if (!v.empty()) out += "\n### Verdict, turn " + std::to_string(e.turn) + sec + "\n" + v + "\n";
                    } else if (e.kind == "refused-edit") {
                        out += "\n### Refusal, turn " + std::to_string(e.turn) + sec + "\n" + e.meta.reason + "\n";
                    }
                }
                return out.size() <= maxChars ? out : "[... earlier turns left out]\n" + out.substr(out.size() - maxChars);
            }
        }
    }
    int best = attempt > 0 ? attempt : 0;
    if (best <= 0) {
        for (const auto& e : fs::directory_iterator(WorkflowLayout{sandbox}.nodeDir(item), ec)) {
            const std::string n = e.path().filename().string();
            const int a = WorkflowLayout::passOfDirName(n);
            if (a > 0 && fs::exists(e.path() / "conversation.md", ec)) best = std::max(best, a);
        }
    }
    if (!best) return {};
    std::ifstream in(WorkflowLayout{sandbox}.passDir(item, best) / "conversation.md");
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string t = ss.str();
    return t.size() <= maxChars ? t : "[... earlier turns left out]\n" + t.substr(t.size() - maxChars);
}

}  // namespace sub0squad
