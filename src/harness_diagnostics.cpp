// Harness diagnostics, the developer option (include/sub0squad/harness_diagnostics.hpp).
#include "text_util.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/prompts.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <functional>
#include <map>
#include <mutex>
#include <print>
#include <set>
#include <tuple>
#include <utility>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kCategories[] = {"missing", "contradictory", "refused", "wasted", "other"};

/// Where the subject ends and the evidence starts: the first ` - ` (or an en or em dash between spaces).
[[nodiscard]] std::pair<std::string_view, std::string_view> splitSubject(std::string_view rest)
{
    std::size_t at = std::string_view::npos, width = 0;
    for (const std::string_view dash : {std::string_view{" - "}, std::string_view{" \u2013 "}, std::string_view{" \u2014 "}})
        if (const auto p = rest.find(dash); p != std::string_view::npos && p < at) { at = p; width = dash.size(); }
    if (at == std::string_view::npos) return {{}, text::trimmedBlock(rest)};
    return {text::trimmedBlock(rest.substr(0, at)), text::trimmedBlock(rest.substr(at + width))};
}

/// The files and items a report names (`src/app-page.js`, `index.html`, `dev-app-page`): what the harness itself has names for, so reports worded apart meet.
[[nodiscard]] std::set<std::string> namedThings(std::string_view text)
{
    std::set<std::string> out;
    const auto take = [&](std::string word) {
        while (!word.empty() && (word.back() == '.' || word.back() == '-' || word.back() == '/')) word.pop_back();
        while (!word.empty() && (word.front() == '.' || word.front() == '-' || word.front() == '/')) word.erase(0, 1);
        const auto slash = word.find('/');
        const bool path = slash != std::string::npos && slash > 0 && std::ranges::any_of(word, [](unsigned char c) { return std::isalpha(c); });
        const auto dot = word.rfind('.');
        static const std::set<std::string_view> kinds{"js", "mjs", "html", "css", "json", "md", "py", "cpp", "hpp", "h", "txt"};
        const bool file = dot != std::string::npos && dot > 0 && kinds.contains(std::string_view{word}.substr(dot + 1));
        const bool item = (word.starts_with("dev-") || word.starts_with("test-")) && word.size() > 5;
        if (path || file || item) out.insert(word);
    };
    std::string word;
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '/' || c == '*' || c == '-') { word += c; continue; }
        take(std::exchange(word, {}));
    }
    take(word);
    return out;
}

}  // namespace

std::string harnessGroupKey(const HarnessReport& r)
{
    // A subject that names one file or item is about that thing, however it is worded around it ("src/a.js stub", "FILE: src/a.js", "stub FILE block
    // src/a.js"): grouped by the name, so calc-haiku-full-1's 25 groups did not split one fault four ways.
    if (const auto names = namedThings(r.subject); names.size() == 1) {
        std::string name = *names.begin();
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));   // as the words are: one fault, written in either case
        return name;
    }
    const std::string_view from = r.subject.empty() ? std::string_view{r.text}.substr(0, 60) : std::string_view{r.subject};
    std::string key;
    for (const char c : from) {
        if (c == '`' || c == '"' || c == '\'') continue;
        if (std::isspace(static_cast<unsigned char>(c))) { if (!key.empty() && key.back() != ' ') key += ' '; continue; }
        key += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    while (!key.empty() && (key.back() == ' ' || key.back() == '.' || key.back() == ':')) key.pop_back();
    return key;
}

bool harnessDiagnosticsOn()
{
    const char* on = std::getenv(kHarnessDiagnosticsVariable);
    return on != nullptr && std::string_view{on} == "1";
}

std::string harnessDiagnosticsPrompt() { return renderPrompt("stance/harness-diagnostics"); }

std::vector<ChatMessage> withHarnessDiagnostics(std::vector<ChatMessage> messages)
{
    if (!harnessDiagnosticsOn()) return messages;
    const std::string paragraph = harnessDiagnosticsPrompt();
    const auto system = std::ranges::find_if(messages, [](const ChatMessage& m) { return m.role == "system"; });
    if (system == messages.end()) messages.insert(messages.begin(), ChatMessage{"system", paragraph});
    else if (!system->content.contains(paragraph)) system->content += (system->content.empty() || system->content.ends_with('\n') ? "\n" : "\n\n") + paragraph;
    return messages;
}

std::vector<HarnessReport> parseHarnessReports(std::string_view block)
{
    std::vector<HarnessReport> out;
    for (std::size_t at = 0; at < block.size();) {
        const std::size_t end = std::min(block.find('\n', at), block.size());
        std::string_view line = text::trimmedBlock(block.substr(at, end - at));
        at = end + 1;
        while (line.starts_with("- ") || line.starts_with("* ")) line = text::trimmedBlock(line.substr(2));   // a list the model made of its lines
        if (line.empty()) continue;
        std::string category;
        if (const auto colon = line.find(':'); colon != std::string_view::npos) {
            std::string word{text::trimmedBlock(line.substr(0, colon))};
            std::ranges::transform(word, word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (std::ranges::find(kCategories, word) != std::end(kCategories)) { category = word; line = line.substr(colon + 1); }
        }
        if (category.empty() && !out.empty()) { out.back().text += (out.back().text.empty() ? "" : " ") + std::string{line}; continue; }
        const auto [subject, text] = splitSubject(line);
        out.push_back({"model", category.empty() ? "other" : category, std::string{subject}, std::string{text}});
    }
    return out;
}

std::vector<HarnessReport> takeHarnessReports(std::string& reply)
{
    std::vector<HarnessReport> out;
    for (const Concern& c : takeConcernsOf(reply, kHarnessConcernKind))
        for (HarnessReport& r : parseHarnessReports(c.text)) out.push_back(std::move(r));
    return out;
}

std::vector<HarnessReport> takeHarnessConcerns(std::vector<Concern>& concerns)
{
    std::vector<HarnessReport> out;
    std::erase_if(concerns, [&](const Concern& c) {
        if (c.kind != kHarnessConcernKind) return false;
        for (HarnessReport& r : parseHarnessReports(c.text)) out.push_back(std::move(r));
        return true;
    });
    return out;
}

bool publishHarnessReports(RunStoreWriter& writer, const fs::path& workflowDir, const HarnessCallSite& site, const std::vector<HarnessReport>& reports)
{
    if (reports.empty()) return true;
    const fs::path storeDir = workflowDir / "store";
    const std::string& actor = writer.writer().writer;
    bool ok = true;
    for (const HarnessReport& r : reports) {
        const std::string group = harnessGroupKey(r);
        // One item per report of a call: the same words said twice in one call are one item, and a job run again over the same reply changes nothing.
        const std::string key = std::string{kHarnessLayer} + "/" + actor + "/" + sub0canvas::contentId(site.call + "\n" + r.category + "\n" + group + "\n" + r.text).substr(0, 16);
        sub0canvas::ItemInput in;
        in.item.layer = kHarnessLayer;
        in.item.kind = r.category;
        in.item.title = r.category + ": " + (r.subject.empty() ? std::string{"(nothing named)"} : r.subject);
        in.item.detail = r.text;
        in.item.key = key;
        json::Writer w;   // the store takes a JSON object: the evidence is the run's body it names
        w.beginObject().kv("schema", "harness-report-1").kv("source", r.source).kv("category", r.category).kv("subject", r.subject).kv("group", group)
            .kv("role", site.role).kv("call", site.call).kv("engine", site.engine).kv("bodyId", storeBody(storeDir, r.text))
            .kv("bytes", static_cast<std::int64_t>(r.text.size())).endObject();
        in.data = w.take();
        if (const auto put = writer.putItem(kHarnessLayer, actor, in); !put) {
            std::println(stderr, "harness diagnostics: the run store refused a report: {}", put.error());
            ok = false;
        }
    }
    static std::mutex oneAtATime;   // the sections of a fork report at once, each with its own writer, and share this file
    const std::scoped_lock lock(oneAtATime);
    const auto md = sub0platform::writeFileAtomic(workflowDir / "harness-diagnostics.md", harnessDiagnosticsMarkdown(harnessReportGroups(workflowDir)));
    return ok && md.has_value();
}

bool publishHarnessReports(const fs::path& workflowDir, const std::string& actor, const HarnessCallSite& site, const std::vector<HarnessReport>& reports)
{
    if (reports.empty()) return true;
    const fs::path storeDir = workflowDir / "store";
    RunStoreWriter writer(RunStoreWriter::segmentPath(storeDir, actor), workflowDir.filename().string(), actor);
    return publishHarnessReports(writer, workflowDir, site, reports);
}

namespace {
std::mutex ownReports;   // one writer writes a segment at a time: this process's, for this call of the role
}  // namespace

void recordOverLimit(const fs::path& workflowDir, const std::string& role, const std::string& call, const std::vector<Plan::OverLimit>& over)
{
    if (over.empty()) return;
    std::vector<HarnessReport> reports;
    for (const Plan::OverLimit& one : over) reports.push_back({"harness", "over-limit", one.subject, one.text + ": taken as it is"});
    const std::scoped_lock lock(ownReports);
    if (!publishHarnessReports(workflowDir, "over-limit-" + role + "-" + call, {role, call, ""}, reports))
        for (const HarnessReport& one : reports) std::println(stderr, "{}: not recorded: {}: {}", role, one.subject, one.text);
}

bool recordDropped(const fs::path& workflowDir, const std::string& role, const std::string& call, const std::string& subject, const std::string& text)
{
    const std::scoped_lock lock(ownReports);
    const bool kept = publishHarnessReports(workflowDir, "dropped-" + role + "-" + call, {role, call, ""}, {{"harness", "dropped", subject, text}});
    if (!kept) std::println(stderr, "{}: left out and not recorded: {}: {}", role, subject, text);
    return kept;
}

std::vector<HarnessReportGroup> harnessReportGroups(const fs::path& workflowDir)
{
    struct Building { HarnessReportGroup group; std::set<std::string> calls, texts; std::size_t first = 0; };
    std::map<std::tuple<std::string, std::string, std::string>, Building> groups;
    std::error_code ec;
    if (!fs::is_directory(workflowDir / "store", ec)) return {};
    const LoadedRunStore loaded = loadRunStore(workflowDir / "store");
    sub0canvas::Query q;
    q.layers.insert(kHarnessLayer);
    std::vector<const sub0canvas::StoredItem*> items = loaded.store.items(q);
    std::ranges::sort(items, [](const auto* a, const auto* b) {   // the order they were said, as near as the stamps tell it
        return std::tie(a->created.time, a->created.lamport, a->created.writer) < std::tie(b->created.time, b->created.lamport, b->created.writer);
    });
    std::size_t order = 0;
    for (const sub0canvas::StoredItem* it : items) {
        HarnessReport r;
        r.category = it->item.kind;
        r.text = it->item.detail;
        std::string role, call, group;
        try {
            json::withObject(it->data, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string_view k = f.unescaped_key();
                    auto v = f.value();
                    if (k == "source") r.source = json::toString(v);
                    else if (k == "subject") r.subject = json::toString(v);
                    else if (k == "group") group = json::toString(v);
                    else if (k == "role") role = json::toString(v);
                    else if (k == "call") call = json::toString(v);
                }
            });
        } catch (const simdjson::simdjson_error&) {
            continue;
        }
        if (!r.subject.empty()) group = harnessGroupKey(r);   // read again, so a store written before a change of the key groups the same way
        Building& b = groups[{r.source, r.category, group}];
        if (b.calls.empty()) { b.group.source = r.source; b.group.category = r.category; b.group.subject = r.subject; b.first = order++; }
        if (b.calls.insert(it->source + "\n" + call).second) ++b.group.calls;
        if (!role.empty()) b.group.roles.insert(role);
        if (!r.text.empty() && b.texts.insert(r.text).second) {
            b.group.texts.push_back(r.text);
            b.group.saidBy.push_back(call);
        }
    }
    std::vector<std::pair<std::size_t, HarnessReportGroup>> out;
    for (auto& [key, b] : groups) out.emplace_back(b.first, std::move(b.group));
    std::ranges::sort(out, [](const auto& a, const auto& b) { return a.second.calls != b.second.calls ? a.second.calls > b.second.calls : a.first < b.first; });
    std::vector<HarnessReportGroup> groupsOut;
    for (auto& [first, g] : out) groupsOut.push_back(std::move(g));
    return groupsOut;
}

std::string harnessDiagnosticsMarkdown(const std::vector<HarnessReportGroup>& groups)
{
    int reports = 0;
    for (const auto& g : groups) reports += g.calls;
    std::string md = "# Harness diagnostics\n\n"
                     "What the models of this run reported about the harness itself, and what the harness noticed about its own calls (the developer option "
                     "`--harness-diagnostics`), read from the run store's `harness` layer. It is data for whoever builds the harness: no model reads it, and nothing "
                     "in it changed a verdict, a revision or a count. Each report is what its call saw when it was made, and names that call: a later step "
                     "may have answered it.\n\n" +
                     std::format("{} report(s) from calls, in {} group(s), the most reported first.\n", reports, groups.size());
    // The groups are by the words a call chose; the files and items they name are the harness's own, so several groups about one fault meet here.
    struct Named { std::string name; int reports = 0; std::vector<int> groups; };
    std::vector<Named> named;
    for (std::size_t i = 0; i < groups.size(); ++i) {
        std::string all = groups[i].subject;
        for (const std::string& text : groups[i].texts) all += "\n" + text;
        for (const std::string& name : namedThings(all)) {
            auto at = std::ranges::find(named, name, &Named::name);
            if (at == named.end()) at = named.insert(named.end(), Named{name, 0, {}});
            at->reports += groups[i].calls;
            at->groups.push_back(static_cast<int>(i) + 1);
        }
    }
    std::erase_if(named, [](const Named& x) { return x.groups.size() < 2; });
    std::ranges::stable_sort(named, std::greater{}, &Named::reports);
    if (!named.empty()) {
        md += "\nNamed in more than one group (report count; group numbers):\n\n";
        for (const Named& x : named) {
            std::string at;
            for (const int g : x.groups) at += (at.empty() ? "" : ", ") + std::to_string(g);
            md += std::format("- `{}`: {}; {}\n", x.name, x.reports, at);
        }
    }
    int n = 0;
    for (const auto& g : groups) {
        std::string roles;
        for (const auto& r : g.roles) roles += (roles.empty() ? "" : ", ") + r;
        md += std::format("\n## {}. {}: {}{}\n\n{} call(s){}{}\n\n", ++n, g.category, g.subject.empty() ? std::string{"(nothing named)"} : g.subject,
                          g.source == "harness" ? "  (noticed by the harness)" : "", g.calls, roles.empty() ? "" : "; ", roles);
        for (std::size_t i = 0; i < g.texts.size(); ++i)   // each distinct wording once, with the call that gave it
            md += "- " + g.texts[i] + (i < g.saidBy.size() && !g.saidBy[i].empty() ? " (`" + g.saidBy[i] + "`)" : std::string{}) + "\n";
    }
    return md;
}

}  // namespace sub0squad
