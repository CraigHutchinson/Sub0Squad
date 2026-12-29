#include "job_args.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/planner.hpp"

#include "planner_impl.hpp"

#include "agent_impl.hpp"
#include "model_calls.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/triage.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

using files::slurp;
using files::writeFile;

constexpr std::string_view kKitReadPath = "kit-catalogue";
constexpr std::string_view kKitDetailPath = "kit-catalogue/";

std::string plannerKitIndex(const KitCatalogue& kits, std::string_view request)
{
    return renderPrompt("planner/kit-index", {{"index", kitPlanningIndex(kits, request)}});
}

}  // namespace

namespace planning {

bool isKitRead(const ReadRequest& read)
{
    return read.path == kKitReadPath || read.path.starts_with(kKitDetailPath);
}

std::string readKitCatalogue(const KitCatalogue& kits, const ReadRequest& read)
{
    if (read.path.starts_with(kKitDetailPath)) {
        const auto* kit = kits.find(std::string_view{read.path}.substr(kKitDetailPath.size()));
        return kit ? answerRead(read, kitDetail(*kit)) : "No kit with that exact ID. Read kit-catalogue to list the IDs.\n";
    }
    const std::string_view action = read.symbol;
    const std::string heading = "=== Kit catalogue (" + (read.symbol.empty() ? std::string{"list"} : read.symbol) + ") ===\n";
    if (read.from != 0 || read.to != 0) return heading + "Use SYMBOL show ID or SYMBOL list with optional filters.\n";
    if (action.starts_with("show ")) {
        const auto* kit = kits.find(action.substr(5));
        return heading + (kit ? kitDetail(*kit) : "No kit with that exact ID. Read kit-catalogue to list the IDs.\n");
    }
    if (action.empty() || action == "list") return heading + kitIndexPage(kits.query());
    if (!action.starts_with("list ")) return heading + "Use SYMBOL show ID or SYMBOL list with optional filters.\n";
    KitQuery query;
    std::size_t page = 0;
    std::string_view filters = action.substr(5);
    while (!filters.empty()) {
        const auto end = filters.find(';');
        const auto filter = filters.substr(0, end);
        const auto eq = filter.find('=');
        const auto key = filter.substr(0, eq);
        const auto value = eq == filter.npos ? std::string_view{} : filter.substr(eq + 1);
        if (key == "page" && page == 0 && !value.empty()) {
            const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), page);
            if (ec != std::errc{} || ptr != value.data() + value.size() || page == 0) return heading + "Use page=N with N starting at 1.\n";
        } else if (!query.set(key, value)) {
            return heading + "Use task=, theme=, target=, runner=, query= or page= once each, separated by semicolons.\n";
        }
        if (end == filters.npos) break;
        filters.remove_prefix(end + 1);
    }
    return heading + kitIndexPage(kits.query(query), page == 0 ? 1 : page);
}

// A JSON text, tolerant of slips, laid out one element per line and indented: a line number then names a place, and a repair is an edit of a few lines.
std::string layoutJson(const std::string& s)
{
    std::string out;
    int depth = 0;
    bool inString = false;
    const auto newline = [&] { out += '\n'; out.append(static_cast<std::size_t>(std::max(depth, 0)) * 2, ' '); };
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (inString) {
            out += c;
            if (c == '\\' && i + 1 < s.size()) out += s[++i];
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') { inString = true; out += c; continue; }
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') continue;
        if (c == '{' || c == '[') {
            std::size_t j = i + 1;
            while (j < s.size() && (s[j] == ' ' || s[j] == '\n' || s[j] == '\t' || s[j] == '\r')) ++j;
            if (j < s.size() && (s[j] == '}' || s[j] == ']')) { out += c; out += s[j]; i = j; continue; }   // an empty object or list
            out += c; ++depth; newline();
        } else if (c == '}' || c == ']') { --depth; newline(); out += c; }
        else if (c == ',') { out += c; newline(); }
        else if (c == ':') out += ": ";
        else out += c;
    }
    return out;
}

std::string signatureList(std::string_view source)
{
    std::string out;
    for (const auto& one : publicSignatures(source)) out += (out.empty() ? "`" : ", `") + one + "`";
    return out;
}

// The current source of each existing module the plan changes: a reviewer traces the calls and names it has now.
std::string changedSources(const Plan& plan)
{
    std::string out;
    for (const auto& f : plan.base)
        if (std::ranges::any_of(plan.items, [&](const WorkItem& it) { return std::ranges::find(it.files, f.path) != it.files.end(); }))
            out += "\n=== " + f.path + " (current) ===\n" + f.content + "\n=== END ===\n";
    return out.empty() ? out : "\n# Current source of the modules the plan changes\n" + out;
}

// The tester of a changed module is shown the module as it is: it asserts what must be kept and cannot otherwise know it.
void showTestersTheSource(Plan& plan)
{
    for (const auto& dev : plan.items)
        for (const auto& file : dev.files) {
            if (std::ranges::find(plan.base, file, &PlanFile::path) == plan.base.end()) continue;
            for (auto& test : plan.items)
                if (std::ranges::find(dev.deps, test.id) != dev.deps.end() && workOf(test) == Work::tests && std::ranges::find(test.card.include, file) == test.card.include.end())
                    test.card.include.push_back(file);
        }
}

std::string existingSection(const Plan& plan)
{
    const std::string signatures = baseSignatures(plan);
    std::string out = signatures.empty() ? std::string{} : "\n# Existing modules (keep these signatures)\n" + signatures;
    if (const KitManifest* kit = builtinKits().find(plan.kit)) {   // or a review asks for a file that is already there, and a card writes it
        // What the harness fixes (module format, files, delivery): a reviewer not shown it imposed classic scripts against it (calc-haiku-full-1).
        out += kitBriefSection(*kit);
        // A kit's stub that a card writes (index.html) is that card's, not a supplied file: listed as supplied, the review ruled that no card may write it,
        // which no card could obey (calc-14).
        std::string supplied;
        for (const KitFile& f : kit->files)
            if (std::ranges::none_of(plan.items, [&](const WorkItem& item) { return std::ranges::find(item.files, f.path) != item.files.end(); }))
                supplied += (supplied.empty() ? "" : ", ") + f.path;
        if (!supplied.empty()) out += "\n# Files already supplied (no card writes them)\n" + supplied + "\n";
        // What they provide, read from their code: a reviewer asked to judge the calls a card makes on them sees them (calc-haiku-6: "I was not shown the
        // helper or server contents").
        if (const std::string view = suppliedView(*kit, SuppliedDetail::signatures, kSuppliedRoom); !view.empty()) out += view + (view.ends_with('\n') ? "" : "\n");
    }
    return out;
}

// Every module whose items a text names (`dev-app-loop`, `test-app-hud`).
std::set<std::size_t> leavesNamed(const std::string& text, const std::vector<std::string>& leafIds)
{
    static const std::regex item(R"(\b(?:dev|test)-[a-z0-9_-]*[a-z0-9])", std::regex::icase);
    std::set<std::size_t> out;
    for (std::sregex_iterator it(text.begin(), text.end(), item), end; it != end; ++it) {
        const std::string said = it->str();
        for (std::size_t i = 0; i < leafIds.size(); ++i) {
            std::string slug = leafIds[i];
            std::ranges::replace(slug, '.', '-');
            if (said == "dev-" + slug || said == "test-" + slug) out.insert(i);
        }
    }
    return out;
}

}  // namespace planning

using namespace planning;

std::vector<PlanFile> extractFileBlocks(const std::string& reply, std::string& rest, std::vector<std::string>* cut)
{
    // `=== FILE: path ===` ... `=== END FILE ===`: source code written as plain text, not as an escaped JSON string (a small model corrupts the escaping).
    std::vector<PlanFile> files;
    std::set<std::string> partial;   // the files whose block has no end
    rest.clear();
    std::size_t at = 0;
    const auto header = [&](std::size_t from) {   // at line start, or immediately after a closing JSON brace (`]}=== FILE: ... ===`)
        auto found = reply.find("=== FILE: ", from);
        while (found != std::string::npos && found != 0 && reply[found - 1] != '\n' && reply[found - 1] != '}') found = reply.find("=== FILE: ", found + 1);
        return found;
    };
    for (;;) {
        const auto open = header(at);
        if (open == std::string::npos) { rest += reply.substr(at); break; }
        rest += reply.substr(at, open - at);
        const auto lineEnd = reply.find('\n', open);
        const auto nameEnd = reply.find(" ===", open + 10);
        const auto bodyStart = nameEnd == std::string::npos || nameEnd > lineEnd ? std::string::npos : lineEnd;
        if (bodyStart == std::string::npos) { rest += reply.substr(open); break; }
        const auto close = reply.find("=== END FILE ===", bodyStart);
        // A header inside a body that has not ended: the reply was cut off there and continued with a block of its own.
        std::size_t restart = reply.find("\n=== FILE: ", bodyStart);
        while (restart != std::string::npos && !std::string_view{reply}.substr(restart + 1, reply.find('\n', restart + 1) - restart - 1).contains(" ===")) restart = reply.find("\n=== FILE: ", restart + 1);
        const bool ended = close != std::string::npos && close < restart;
        const std::size_t bodyEnd = ended ? close : restart == std::string::npos ? reply.size() : restart + 1;
        PlanFile file{reply.substr(open + 10, nameEnd - open - 10), reply.substr(bodyStart + 1, bodyEnd - bodyStart - 1)};
        const auto earlier = std::ranges::find(files, file.path, &PlanFile::path);
        if (earlier == files.end()) {
            if (!ended) partial.insert(file.path);
            files.push_back(std::move(file));
        } else if (ended || partial.contains(file.path)) {   // a whole file is never replaced by part of one
            if (ended) partial.erase(file.path);
            *earlier = std::move(file);
        }
        at = ended ? close + 16 : bodyEnd;
        if (at >= reply.size()) break;
    }
    if (cut) cut->assign(partial.begin(), partial.end());
    return files;
}

std::string extractJsonObject(const std::string& reply)
{
    const auto first = reply.find('{');
    const auto last = reply.rfind('}');
    if (first == std::string::npos || last == std::string::npos || last < first) return {};
    return reply.substr(first, last - first + 1);
}

std::string repairJson(const std::string& reply)
{
    const auto first = reply.find('{');
    if (first == std::string::npos) return {};
    std::string out;
    std::vector<char> stack;
    bool inString = false;
    const auto stripTrailingComma = [&]() {
        std::size_t end = out.size();
        while (end > 0 && (out[end - 1] == ' ' || out[end - 1] == '\n' || out[end - 1] == '\t' || out[end - 1] == '\r')) --end;
        if (end > 0 && out[end - 1] == ',') out.erase(end - 1, 1);
    };
    for (std::size_t i = first; i < reply.size(); ++i) {
        const char c = reply[i];
        if (inString) {
            if (c == '\\' && i + 1 < reply.size()) { out += c; out += reply[++i]; continue; }
            if (c == '\n') { out += "\\n"; continue; }
            if (c == '"') {   // a quote closes the string only before , : ] } or the end; any other quote is part of the text
                std::size_t j = i + 1;
                while (j < reply.size() && (reply[j] == ' ' || reply[j] == '\n' || reply[j] == '\t' || reply[j] == '\r')) ++j;
                bool closes = j >= reply.size() || reply[j] == ':' || reply[j] == ']' || reply[j] == '}';
                if (!closes && reply[j] == ',') {   // a comma closes the string only when a JSON value or key follows it: `run("ARG1", ...)` is text
                    std::size_t k = j + 1;
                    while (k < reply.size() && (reply[k] == ' ' || reply[k] == '\n' || reply[k] == '\t' || reply[k] == '\r')) ++k;
                    closes = k >= reply.size() || std::string("\"{[-0123456789tfn]}").find(reply[k]) != std::string::npos;
                    if (closes && !stack.empty() && stack.back() == '{' && k < reply.size() && reply[k] == '"') {   // in an object a value is followed by a KEY: a string and then a colon
                        std::size_t e = k + 1;
                        while (e < reply.size() && reply[e] != '"' && reply[e] != '\n') e += reply[e] == '\\' ? 2 : 1;
                        std::size_t after = e + 1;
                        while (after < reply.size() && (reply[after] == ' ' || reply[after] == '\n' || reply[after] == '\t')) ++after;
                        closes = after < reply.size() && reply[after] == ':';
                    }
                }
                if (closes) { inString = false; out += c; } else out += "\\\"";
                continue;
            }
            out += c;
            continue;
        }
        if (c == '"') { inString = true; out += c; continue; }
        if (c == '{' || c == '[') { stack.push_back(c); out += c; continue; }
        if (c == '}' || c == ']') {
            const char want = c == '}' ? '{' : '[';
            if (std::find(stack.begin(), stack.end(), want) == stack.end()) continue;   // a closer nothing opened
            while (stack.back() != want) { stripTrailingComma(); out += stack.back() == '{' ? '}' : ']'; stack.pop_back(); }   // a closer a level too early: close what is open
            stack.pop_back();
            stripTrailingComma();
            out += c;
            if (stack.empty()) return out;   // the object is complete; whatever follows is not part of it
            continue;
        }
        out += c;
    }
    if (inString) out += '"';
    while (!stack.empty()) { out += stack.back() == '{' ? '}' : ']'; stack.pop_back(); }
    return out;
}

std::string prosePlannerPrompt(int slots, const KitCatalogue& kits, std::string_view discoveryRequest)
{
    std::string projects;
    for (const KitManifest& kit : kits.all()) projects += "- " + kit.id.str() + ": " + kit.description + "\n";
    const bool discovery = !discoveryRequest.empty();
    return renderPrompt("planner/prose", {{"discovery", discovery}, {"kitIndex", discovery ? plannerKitIndex(kits, discoveryRequest) : std::string{}}, {"projects", projects},
                                          {"oneSlot", slots == 1}, {"slots", slots > 1 ? std::to_string(slots) : std::string{}}});
}

std::string plannerSystemPrompt(int slots, const std::string& stance, const KitCatalogue& kits, std::string_view discoveryRequest)
{
    const bool discovery = !discoveryRequest.empty();
    std::string kitsText;
    if (!discovery)
        for (const KitManifest& kit : kits.all()) kitsText += describeKit(kit);
    return renderPrompt("planner/system", {{"specialist", stance == "specialist"}, {"discovery", discovery}, {"kits", kitsText},
                                           {"kitIndex", discovery ? plannerKitIndex(kits, discoveryRequest) : std::string{}},
                                           {"slots", slots > 0 ? std::to_string(slots) : std::string{}}, {"oneSlot", slots == 1},
                                           {"cardBudget", std::to_string(Plan::kCardBudgetTokens)}});
}

bool hollowAcceptance(const std::vector<std::string>& acceptance)
{
    return std::ranges::all_of(acceptance, [](const std::string& line) {
        std::string s;
        for (const char ch : line) s += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const bool aboutTests = s.find("test") != std::string::npos && (s.find("pass") != std::string::npos || s.find("green") != std::string::npos);
        return aboutTests && s.find(" and ") == std::string::npos;
    });
}

std::string planCheckSubject(const std::string& line)
{
    static const std::regex first(R"(^(?:tester |developer )?item '([^']+)')"), bracketed(R"(\(item '([^']+)'\))");
    std::smatch m;
    if (std::regex_search(line, m, first) || std::regex_search(line, m, bracketed)) return m[1].str();
    return {};
}

std::vector<std::size_t> leavesForFinding(const std::string& item, const std::vector<std::string>& leafIds)
{
    const auto slug = [](const std::string& id) {
        std::string s = id;
        for (char& ch : s) ch = ch == '.' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    };
    std::string wanted = slug(item);
    std::erase_if(wanted, [](char ch) { return ch == '`' || ch == '*' || ch == '"' || ch == '\''; });   // a model often quotes the name
    // Whole names only: `dev-app-ui-theme` is that module and not `app.ui` too.
    std::vector<std::string> said;
    std::string word;
    for (const char ch : wanted + " ") {
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_') { word += ch; continue; }
        while (!word.empty() && word.back() == '-') word.pop_back();
        for (const std::string_view role : {"dev-", "test-"})
            if (word.starts_with(role)) { word.erase(0, role.size()); break; }
        if (!word.empty()) said.push_back(word);
        word.clear();
    }
    std::vector<std::size_t> named, under;
    for (std::size_t i = 0; i < leafIds.size(); ++i) {
        const std::string leaf = slug(leafIds[i]);
        if (std::ranges::find(said, leaf) != said.end()) named.push_back(i);
        else if (std::ranges::any_of(said, [&](const std::string& name) { return leaf.starts_with(name + "-"); })) under.push_back(i);
    }
    if (!named.empty()) return named;
    if (!under.empty()) return under;
    // Proximity fallback: route separator/plural/1-edit aliases (e.g. `dev-app-ai-pilot` -> `app.aiPilot`, `dev-app-enemies` -> `app.enemy`).
    for (const std::string& w : said)
        if (const ModuleProximity p = matchModuleProximity(w, leafIds); p.sameModule && !std::ranges::contains(named, p.index))
            named.push_back(p.index);
    return named;
}

static int llmPlanner(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string request = jobArg(args, "request");
    const int maxTurns = std::atoi(jobArg(args, "max-turns", "32").c_str());   // generous runaway failsafe; stagnation stops stuck loops early
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "3300").c_str());   // one engine call; a small model on a CPU writes a plan at a few tokens a second
    const int maxTokensArg = std::atoi(jobArg(args, "max-tokens", "0").c_str());
    const int wallSec = std::atoi(jobArg(args, "wall", "7000").c_str());
    // The parallelism bar (owner: iterate the plan until the nodes can keep the slots busy): a plan that passes every check but whose expected speedup on the
    // engine's slots (plan-lint's Monte Carlo over unknown item sizes) is below this goes back to the planner like any other problem. 0 = no bar.
    const double minSpeedup = std::atof(jobArg(args, "min-speedup", "0").c_str());
    std::string bestPlanJson, bestLintText;
    double bestSpeedup = -1, lastSpeedup = 0;
    bool barMet = minSpeedup <= 0;           // the whole job: no turn is started that cannot finish inside it
    const auto started = std::chrono::steady_clock::now();
    if (dir.empty() || request.empty()) { std::println(stderr, "llm-planner: --workflow-dir and --request are required"); return 64; }
    const std::string stance = jobArg(args, "stance", "baseline");   // stance.hpp: an arm of docs/proving/experiments.md E1 for the planner
    if (!isKnownStance(stance)) { std::println(stderr, "llm-planner: --stance must be baseline or specialist"); return 64; }
    // The planner offers, and the plan is held to, the kits of the workflow's snapshot.
    const auto read = KitCatalogue::readSnapshot(kitSnapshotDir(dir));
    if (!read) { std::println(stderr, "llm-planner: {}", read.error()); return 1; }
    const KitCatalogue& kits = *read;
    const auto rootKit = [&](const Plan& plan) { return kits.find(plan.kit); };   // nullptr: the checks take the built-in kit
    // Whether the snapshot's kits can gate the plan at all.
    const auto runnable = [&](const Plan& plan) { return plan.validateKits(kits); };
    const auto scaffoldProblems = [&](const Plan& plan) -> std::string {
        const KitManifest* kit = rootKit(plan);
        return kit ? checkPlanScaffold(*kit, plan) : std::string{};
    };
    // A plan the owner supplied (`do --plan-file`): not re-planned. It still goes through the mends and the plan's checks, so a plan from any source is held to the same bar.
    if (fs::exists(dir / "plan.supplied")) {
        auto supplied = Plan::fromJson(slurp(dir / "plan.json"));
        if (!supplied) { std::println(stderr, "llm-planner: the supplied plan is refused: {}", supplied.error()); return 1; }
        const std::vector<std::string> suppliedMends = mendPlan(*supplied, rootKit(*supplied));
        for (const auto& m : suppliedMends) std::println(stderr, "llm-planner: supplied plan mended: {}", m);
        for (const auto& problem : checkPlan(*supplied, rootKit(*supplied))) std::println(stderr, "llm-planner: supplied plan: {}", problem);
        if (const auto ok = canRun(*supplied, kits); !ok) { std::println(stderr, "llm-planner: the supplied plan is refused: {}", ok.error()); return 1; }
        if (const auto written = writeArtefact(dir, artefact::plan, {}, supplied->toJson(), "planner"); !written) { std::println(stderr, "llm-planner: {}", written.error()); return 1; }
        {   // the record the portal reads: no turns, and what was mended on the way in
            json::Writer w;
            w.beginObject().kv("schema", "planner-1").kv("request", request).kvBool("valid", true).kv("turns", static_cast<std::int64_t>(0)).kvBool("supplied", true).key("mends").beginArray();
            for (const auto& m : suppliedMends) w.beginObject().kv("turn", static_cast<std::int64_t>(0)).kv("text", m).endObject();
            w.endArray().endObject();
            writeFile(dir / "planner.json", w.take() + "\n");
        }
        std::println("using the supplied plan: {} item(s)", supplied->items.size());
        return 0;
    }
    auto engine = EngineProfile::parse(jobArg(args, "engine"));
    if (!engine) { std::println(stderr, "llm-planner: {}", engine.error()); return 64; }
    agent::ModelCalls model(dir, "planner");
    const fs::path& storeDir = model.storeDir();
    RunStoreWriter* const runStore = model.store();
    int callSeq = 0;
    // READ requests (the repair prompt offers them): answered from the plan document as it stands, and a reply that only reads is not a turn. The read allowance,
    // a cost guard, is as many free reads as the run has turns; past it a reply that only reads is a turn like any other.
    const std::string_view discoveryRequest = std::ranges::find(args, "--kit-discovery") != args.end() ? std::string_view{request} : std::string_view{};
    const std::size_t readRoom = windowRoom(std::max(engine->contextTokens, 4096), 4);
    const auto appendReadAnswer = [&](const ReadRequest& read, std::string answer, std::string& accumulated, std::size_t earlier = 0) {
        if (answer.size() + accumulated.size() + earlier <= readRoom) {
            accumulated += answer;
            return true;
        }
        accumulated += "=== " + read.path + ": read exceeds the remaining room. Use a narrower lookup or return the plan. ===\n";
        return false;
    };
    int freeReads = 0;
    bool readAllowanceSpent = false;
    std::string readAnswers;   ///< what was read since the last turn: no history is carried, so each repair prompt holds all of it
    std::vector<std::pair<int, ReplyBudget>> budgets;   ///< by turn (0: the prose step): kept in planner.json, so a cut reply can be traced to its limit
    const auto budgetFor = [&](int turn, const std::vector<ChatMessage>& asked) {
        budgets.push_back({turn, longReplyBudget(*engine, asked, maxTokensArg)});
        return budgets.back().second.tokens;
    };

    // What the owner settled when the planning stage asked (clarify): the platform and the executor are data in the sandbox.
    std::string answers = readArtefact(dir, artefact::brief, {});
    std::string user = "Request: " + request + "\n";
    if (!answers.empty()) user += "\nThe owner's answers to the planning questions (settled; follow them):\n" + answers + "\n";
    // Two disciplines, two steps (docs/proving/experiments.md): the planning lead writes the plan in PROSE, a formatter turns the prose into the plan form. The
    // prose is kept on disk (planner/prose.md): it is the layer a formatting or a building problem is raised to.
    std::string prose;
    std::string proseReads;
    if (std::find(args.begin(), args.end(), "--prose") != args.end()) {
        events::progress(0, 1, "writing the plan in prose");
        const auto capacity = engineSlots(*engine);
        const int configured = std::atoi(jobArg(args, "slots", std::to_string(engine->maxConcurrent)).c_str());
        const int available = capacity ? std::min(configured, capacity->total) : configured;
        const std::string proseSystem = prosePlannerPrompt(std::max(1, available), kits, discoveryRequest);
        for (int call = 0; ; ++call) {
            const int left = wallSec - static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count());
            if (left <= 0) { std::println(stderr, "llm-planner: wall budget spent during the prose step"); return 1; }
            std::string prompt = user + "\nWrite the plan in prose.\n" + proseReads;
            if (!discoveryRequest.empty() && freeReads >= maxTurns)
                prompt += "\nThe catalogue read allowance is spent. Return the prose plan now.\n";
            const std::vector<ChatMessage> proseMessages = {{"system", proseSystem}, {"user", std::move(prompt)}};
            const int proseBudget = budgetFor(0, proseMessages);
            const std::string key = "call/planner/a1/prose/t" + std::to_string(call);
            auto lead = model.ask(*engine, proseMessages, {key, "planner prose", "planner", "prose", "planner", 1, call}, proseBudget, std::min(timeoutSec, left));
            if (!lead) { std::println(stderr, "llm-planner: the prose step failed: {}", lead.error()); return 2; }
            if (!discoveryRequest.empty()) recordCall(dir / "planner", 0, engine->name, *lead);
            auto reads = discoveryRequest.empty() ? std::vector<ReadRequest>{} : parseReadRequests(lead->content);
            if (reads.empty() || lead->content.contains("PROJECT:") ||
                !std::ranges::all_of(reads, isKitRead)) {
                prose = std::move(lead->content);
                break;
            }
            if (freeReads >= maxTurns) { std::println(stderr, "llm-planner: catalogue read allowance spent during the prose step"); return 1; }
            ++freeReads;
            for (const auto& read : reads)
                if (!appendReadAnswer(read, readKitCatalogue(kits, read), proseReads)) break;
        }
        writeFile(dir / "planner" / "prose.md", prose + "\n");
        if (prose.size() < 200) { std::println(stderr, "llm-planner: the prose plan is too short ({} characters)", prose.size()); return 1; }
        user += "\nThe planning lead has decided the split, the contracts and the examples, in prose, below. Turn them into the plan form: keep every decision, example and name, and invent nothing.\n\n--- the lead's plan ---\n" + prose + "\n--- end ---\n";
        if (!proseReads.empty()) user += "\nThe planning lead inspected these kits in the workflow snapshot:\n" + proseReads;
    }
    const bool planReviewEnabled = std::find(args.begin(), args.end(), "--plan-review") != args.end();
    const std::string planReviewStrictness = jobArg(args, "plan-review-strictness", "standard");   // standard | strict
    const bool planReviewStrict = (planReviewStrictness == "strict");
    const bool planPolishFlag = std::find(args.begin(), args.end(), "--plan-polish") != args.end();
    const ScopeLevel scope = scopeLevel(jobArg(args, "scope-level"));
    const int planPolishRounds = std::min(scope.planPolishRounds, std::max(0, std::atoi(jobArg(args, "plan-polish-rounds", planPolishFlag ? "2" : "0").c_str())));
    const bool planPolishEnabled = planPolishRounds > 0;
    const int maxPlanReviews = std::max(1, std::atoi(jobArg(args, "max-plan-reviews", "6").c_str()));   // runaway failsafe; stops early on accept or repeated findings
    const std::string reviewEngineArg = jobArg(args, "review-engine");
    std::vector<PlanReviewRound> planReviewRounds;
    EngineProfile reviewEngineBase = *engine;
    if (!reviewEngineArg.empty()) {
        auto parsed = EngineProfile::parse(reviewEngineArg);
        if (!parsed) { std::println(stderr, "llm-planner: --review-engine: {}", parsed.error()); return 64; }
        reviewEngineBase = std::move(*parsed);
    }
    /// `plan-review.json`: every round so far, as the portal and the plan benchmark read it.
    const auto writePlanReview = [&](const std::string& planKey) {
        json::Writer rw;
        rw.beginObject().kv("schema", "plan-review-1").key("rounds").beginArray();
        for (const auto& rd : planReviewRounds) {
            rw.beginObject().kv("round", static_cast<std::int64_t>(rd.round)).kv("turn", static_cast<std::int64_t>(rd.turn))
                .kv("verdict", rd.verdict);
            if (!rd.planKey.empty()) rw.kv("planKey", rd.planKey);
            if (rd.polish) rw.kvBool("polish", true);
            if (!rd.dropped.empty()) {
                rw.key("dropped").beginArray();
                for (const auto& line : rd.dropped) rw.str(line);
                rw.endArray();
            }
            if (!rd.answers.empty()) {
                rw.key("answers").beginArray();
                for (const auto& answer : rd.answers) rw.beginObject().kv("id", answer.id).kv("state", answer.state).kv("why", answer.why).endObject();
                rw.endArray();
            }
            rw.key("findings").beginArray();
            for (const auto& f : rd.findings) {
                rw.beginObject();
                if (!f.id.empty()) rw.kv("id", f.id);
                rw.kv("category", f.category).kv("item", f.item).kv("severity", f.severity).kv("text", f.text);
                if (!f.replaces.empty()) {
                    rw.key("replaces").beginArray();
                    for (const auto& edit : f.replaces) rw.str(edit);
                    rw.endArray();
                }
                if (!f.outcome.empty()) rw.kv("outcome", f.outcome);
                rw.endObject();
            }
            rw.endArray().endObject();
        }
        rw.endArray().endObject();
        for (const auto& line : planReviewRounds.empty() ? std::vector<std::string>{} : planReviewRounds.back().dropped)
            std::println(stderr, "llm-planner: plan-review: a finding line could not be read and is not judged: {}", line);
        (void)keepArtefact(dir, artefact::planReview, {}, rw.take() + "\n", "plan-reviewer", planKey);
    };
    int planReviewsDone = 0;
    bool unmetCallsShown = false;
    std::string designBriefText = readArtefact(dir, artefact::designBrief, {});
    // The plan review writes what it settles into the brief and the design. A planning job repeating one that lost a call starts from those it was given, or none of
    // the cards and replies already paid for would answer its requests.
    std::string designDocText = readArtefact(dir, artefact::design, {});
    const auto asGiven = [&](std::string& text, const ArtefactKind& kind, const std::string& name) {
        const fs::path given = dir / "planner" / (name + "-as-given.md"), left = dir / "planner" / (name + "-as-left.md");
        if (model.resuming() && fs::exists(left) && fs::exists(given) && slurp(left) == text) {
            text = slurp(given);
            (void)keepArtefact(dir, kind, {}, text, "planner");
        }
        if (!text.empty()) writeFile(given, text);
    };
    asGiven(designBriefText, artefact::designBrief, "brief");
    asGiven(designDocText, artefact::design, "design");
    // A module design (--design, written by an earlier stage): the planner is told what it has built and the plan is held to them.
    std::optional<DesignProjection> design;
    if (std::find(args.begin(), args.end(), "--design") != args.end()) {
        auto projected = projectDesign(designDocText, {}, baseModules(dir));
        if (!projected) { std::println(stderr, "llm-planner: design.md: {}", projected.error()); return 1; }
        design = std::move(*projected);
        if (!designBriefText.empty()) {
            user += "\nDesign brief (obligations, end-to-end flows, shared conventions and premortem risks — every contract and example must honour these):\n" + designBriefText + "\n";
        }
        user += "\nThe module design is settled. Write a tester item and a developer item for EVERY module below, in this order, with ids test-<id> and dev-<id> where <id> is the module's name with each dot written as '-':\n";
        for (const auto& m : design->modules) {
            user += "- " + m.id + (m.provides.empty() ? std::string{} : ": provides " + m.provides) + "\n";
            if (!m.needs.empty()) {
                user += "    needs: ";
                for (std::size_t i = 0; i < m.needs.size(); ++i) user += (i ? ", " : "") + m.needs[i];
                user += "\n";
            }
            for (const auto& o : m.observable) user += "    observable: " + o + "\n";
        }
    }
    user += "\nWrite the plan.";

    const int configuredSlots = std::atoi(jobArg(args, "slots", std::to_string(engine->maxConcurrent)).c_str());
    const auto capacity = engineSlots(*engine);
    const int slots = std::max(1, capacity ? std::min(configuredSlots, capacity->total) : configuredSlots);   // only llama-server reports its slots
    // The bar the plan is held to is never one these slots cannot reach: no speedup beats the slot count, a perfect fill needs sizes nobody knows, and on one
    // slot there is none.
    const double bar = slots < 2 ? 0.0 : std::min(minSpeedup, 0.75 * slots);
    barMet = bar <= 0;
    const std::string systemPrompt = plannerSystemPrompt(slots, stance, kits, discoveryRequest);
    std::vector<ChatMessage> messages = {{"system", systemPrompt}, {"user", user}};
    std::string lintText, barWaived;                          ///< why a plan under the bar was taken anyway (serialByNature)
    std::vector<std::vector<std::string>> problemsByTurn;
    std::vector<std::string> kindByTurn;                       ///< how each turn's reply was taken: "plan" (a first or whole plan), "edit" (edits to the document), "unreadable"
    std::vector<std::pair<int, std::string>> mendsMade;        ///< the mechanical mends, by turn: shown by the portal, and the evidence of what the model did not have to fix
    const auto record = [&](bool valid, int turns) {
        json::Writer w;
        w.beginObject().kv("schema", "planner-1").kv("request", request).kvBool("valid", valid).kv("turns", static_cast<std::int64_t>(turns))
            .kv("promptTokens", static_cast<std::int64_t>(model.promptTokens())).kv("completionTokens", static_cast<std::int64_t>(model.completionTokens())).key("problems").beginArray();
        for (const auto& turn : problemsByTurn) { w.beginArray(); for (const auto& p : turn) w.str(p); w.endArray(); }
        w.endArray().key("kinds").beginArray();
        for (const auto& k : kindByTurn) w.str(k);
        w.endArray().key("mends").beginArray();
        for (const auto& m : mendsMade) w.beginObject().kv("turn", static_cast<std::int64_t>(m.first)).kv("text", m.second).endObject();
        w.endArray().key("budgets").beginArray();
        for (const auto& [turn, b] : budgets)
            w.beginObject().kv("turn", static_cast<std::int64_t>(turn)).kv("replyTokens", static_cast<std::int64_t>(b.tokens)).kv("boundBy", b.boundBy).kv("ctx", static_cast<std::int64_t>(engine->contextTokens))
                .kv("promptEstimate", static_cast<std::int64_t>(b.promptEstimate)).kv("margin", static_cast<std::int64_t>(b.margin)).kv("engineReply", static_cast<std::int64_t>(engine->replyTokens))
                .kv("runMaxTokens", static_cast<std::int64_t>(maxTokensArg)).kv("reasoning", engine->reasoningBudget).endObject();
        w.endArray().kv("reads", static_cast<std::int64_t>(freeReads)).kvBool("readAllowanceSpent", readAllowanceSpent).kvBool("prose", !prose.empty()).kv("slots", static_cast<std::int64_t>(slots)).kv("minSpeedup", minSpeedup).kv("bar", bar).kv("speedup", lastSpeedup).kvBool("barMet", barMet).kv("barWaived", barWaived).kv("lint", lintText).endObject();
        writeFile(dir / "planner.json", w.take() + "\n");
    };

    PlanningRun run{.args = args,
                    .dir = dir,
                    .request = request,
                    .maxTurns = maxTurns,
                    .timeoutSec = timeoutSec,
                    .maxTokensArg = maxTokensArg,
                    .wallSec = wallSec,
                    .minSpeedup = minSpeedup,
                    .bestPlanJson = bestPlanJson,
                    .bestLintText = bestLintText,
                    .bestSpeedup = bestSpeedup,
                    .lastSpeedup = lastSpeedup,
                    .barMet = barMet,
                    .started = started,
                    .kits = kits,
                    .engine = &*engine,
                    .model = model,
                    .storeDir = storeDir,
                    .runStore = runStore,
                    .callSeq = callSeq,
                    .discoveryRequest = discoveryRequest,
                    .freeReads = freeReads,
                    .readAllowanceSpent = readAllowanceSpent,
                    .readAnswers = readAnswers,
                    .proseReads = proseReads,
                    .user = user,
                    .planReviewEnabled = planReviewEnabled,
                    .planReviewStrict = planReviewStrict,
                    .scope = scope,
                    .planPolishRounds = planPolishRounds,
                    .planPolishEnabled = planPolishEnabled,
                    .maxPlanReviews = maxPlanReviews,
                    .reviewEngineBase = reviewEngineBase,
                    .planReviewRounds = planReviewRounds,
                    .planReviewsDone = planReviewsDone,
                    .unmetCallsShown = unmetCallsShown,
                    .designBriefText = designBriefText,
                    .designDocText = designDocText,
                    .design = design,
                    .slots = slots,
                    .bar = bar,
                    .systemPrompt = systemPrompt,
                    .messages = messages,
                    .lintText = lintText,
                    .barWaived = barWaived,
                    .problemsByTurn = problemsByTurn,
                    .kindByTurn = kindByTurn,
                    .mendsMade = mendsMade,
                    .rootKit = rootKit,
                    .runnable = runnable,
                    .scaffoldProblems = scaffoldProblems,
                    .writePlanReview = writePlanReview,
                    .record = record,
                    .budgetFor = budgetFor,
                    .appendReadAnswer = appendReadAnswer};
    const bool perModule = std::find(args.begin(), args.end(), "--per-module") != args.end();
    return perModule && design && !design->modules.empty() ? planPerModule(run) : planAsDocument(run);
}

int runLlmPlanner(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmPlanner(args); });
}

}  // namespace sub0squad
