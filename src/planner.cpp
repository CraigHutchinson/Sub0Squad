#include "sub0squad/design.hpp"
#include "sub0squad/planner.hpp"

#include "agent_impl.hpp"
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

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

using files::slurp;
using files::writeFile;
std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i) if (a[i] == "--" + key) return a[i + 1];
    return d;
}

constexpr std::string_view kKitReadPath = "kit-catalogue";
constexpr std::string_view kKitDetailPath = "kit-catalogue/";

bool isKitRead(const ReadRequest& read)
{
    return read.path == kKitReadPath || read.path.starts_with(kKitDetailPath);
}

std::string plannerKitIndex(const KitCatalogue& kits, std::string_view request)
{
    return renderPrompt("planner/kit-index", {{"index", kitPlanningIndex(kits, request)}});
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

}  // namespace

std::vector<PlanFile> extractFileBlocks(const std::string& reply, std::string& rest)
{
    // `=== FILE: path ===` ... `=== END FILE ===`: source code written as plain text, not as an escaped JSON string (a small model corrupts the escaping).
    std::vector<PlanFile> files;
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
        const std::string body = reply.substr(bodyStart + 1, (close == std::string::npos ? reply.size() : close) - bodyStart - 1);
        files.push_back({reply.substr(open + 10, nameEnd - open - 10), body});
        if (close == std::string::npos) break;
        at = close + 16;
    }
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
            while (stack.back() != want) { out += stack.back() == '{' ? '}' : ']'; stack.pop_back(); }   // a closer a level too early: close what is open
            stack.pop_back();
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

// A JSON text, tolerant of slips, laid out one element per line and indented: a line number then names a place, and a repair is an edit of a few lines.
static std::string layoutJson(const std::string& s)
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

// What one planner call may write, derived from the engine and the run (docs/sessions/unified-workflow.md 7.1): the smallest of what the window has left after
// the prompt and a margin, the engine's own reply limit and the run's --max-tokens. No constant of the harness limits how detailed a plan may be. The prompt is
// not counted by the engine before the call, so it is estimated high (3 characters a token).
struct ReplyBudget
{
    int tokens = 0, promptEstimate = 0, margin = 0;
    const char* boundBy = "window";
};

ReplyBudget replyBudget(const EngineProfile& engine, const std::vector<ChatMessage>& messages, int runCap)
{
    constexpr int kLeastMargin = 256, kLeastReply = 256;   // under this a call is not worth making; the engine says what does not fit
    std::size_t chars = 0;
    for (const auto& m : messages) chars += m.content.size();
    ReplyBudget b;
    b.promptEstimate = static_cast<int>(chars / 3);
    b.margin = std::max(kLeastMargin, engine.contextTokens / 32);
    b.tokens = std::max(kLeastReply, engine.contextTokens - b.promptEstimate - b.margin);
    if (engine.replyTokens > 0 && engine.replyTokens < b.tokens) { b.tokens = engine.replyTokens; b.boundBy = "reply"; }
    if (runCap > 0 && runCap < b.tokens) { b.tokens = runCap; b.boundBy = "run"; }
    return b;
}

std::string signatureList(std::string_view source)
{
    std::string out;
    for (const auto& one : publicSignatures(source)) out += (out.empty() ? "`" : ", `") + one + "`";
    return out;
}

/// The section a plan reviewer reads about the modules that exist, "" for a new product.
// A review reasons before it answers, so its reply needs more room than a card's: the run's cap is for cards.
int reviewCap(int runCap) { return runCap > 0 ? std::max(runCap, 48000) : 0; }

// The current source of each existing module the plan changes: a reviewer traces the calls and names it has now.
std::string changedSources(const Plan& plan)
{
    std::string out;
    for (const auto& f : plan.base)
        if (std::ranges::any_of(plan.items, [&](const WorkItem& it) { return std::ranges::find(it.files, f.path) != it.files.end(); }))
            out += "\n=== " + f.path + " (current) ===\n" + f.content.substr(0, 12000) + "\n=== END ===\n";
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
        std::string supplied;
        for (const KitFile& f : kit->files) supplied += (supplied.empty() ? "" : ", ") + f.path;
        if (!supplied.empty()) out += "\n# Files already supplied (no card writes them)\n" + supplied + "\n";
    }
    return out;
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

std::vector<std::size_t> leavesForFinding(const std::string& item, const std::vector<std::string>& leafIds);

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

std::vector<std::size_t> leavesForFinding(const std::string& item, const std::vector<std::string>& leafIds)
{
    const auto slug = [](const std::string& id) {
        std::string s = id;
        for (char& ch : s) ch = ch == '.' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    };
    std::string wanted = slug(item);
    std::erase_if(wanted, [](char ch) { return ch == '`' || ch == '*' || ch == '"' || ch == '\''; });   // a model often quotes the name
    std::vector<std::size_t> named, under;
    for (std::size_t i = 0; i < leafIds.size(); ++i) {
        const std::string leaf = slug(leafIds[i]);
        if (item.find(leafIds[i]) != std::string::npos || wanted.find(leaf) != std::string::npos) named.push_back(i);
        else if (!wanted.empty() && leaf.starts_with(wanted + "-")) under.push_back(i);
    }
    return named.empty() ? under : named;
}

int runLlmPlanner(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = arg(args, "workflow-dir");
    const std::string request = arg(args, "request");
    const int maxTurns = std::atoi(arg(args, "max-turns", "32").c_str());   // generous runaway failsafe; stagnation stops stuck loops early
    const int timeoutSec = std::atoi(arg(args, "timeout", "3300").c_str());   // one engine call; a small model on a CPU writes a plan at a few tokens a second
    const int maxTokensArg = std::atoi(arg(args, "max-tokens", "0").c_str());
    const int wallSec = std::atoi(arg(args, "wall", "7000").c_str());
    // The parallelism bar (owner: iterate the plan until the nodes can keep the slots busy): a plan that passes every check but whose expected speedup on the
    // engine's slots (plan-lint's Monte Carlo over unknown item sizes) is below this goes back to the planner like any other problem. 0 = no bar.
    const double minSpeedup = std::atof(arg(args, "min-speedup", "0").c_str());
    std::string bestPlanJson, bestLintText;
    double bestSpeedup = -1, lastSpeedup = 0;
    bool barMet = minSpeedup <= 0;           // the whole job: no turn is started that cannot finish inside it
    const auto started = std::chrono::steady_clock::now();
    if (dir.empty() || request.empty()) { std::fprintf(stderr, "llm-planner: --workflow-dir and --request are required\n"); return 64; }
    const std::string stance = arg(args, "stance", "baseline");   // stance.hpp: an arm of docs/proving/experiments.md E1 for the planner
    if (!isKnownStance(stance)) { std::fprintf(stderr, "llm-planner: --stance must be baseline or specialist\n"); return 64; }
    // The planner offers, and the plan is held to, the kits of the workflow's snapshot.
    const auto read = KitCatalogue::readSnapshot(kitSnapshotDir(dir));
    if (!read) { std::fprintf(stderr, "llm-planner: %s\n", read.error().c_str()); return 1; }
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
        if (!supplied) { std::fprintf(stderr, "llm-planner: the supplied plan is refused: %s\n", supplied.error().c_str()); return 1; }
        const std::vector<std::string> suppliedMends = mendPlan(*supplied, rootKit(*supplied));
        for (const auto& m : suppliedMends) std::fprintf(stderr, "llm-planner: supplied plan mended: %s\n", m.c_str());
        for (const auto& problem : checkPlan(*supplied, rootKit(*supplied))) std::fprintf(stderr, "llm-planner: supplied plan: %s\n", problem.c_str());
        auto ok = supplied->validate();
        if (ok) ok = runnable(*supplied);
        if (!ok) { std::fprintf(stderr, "llm-planner: the supplied plan is refused: %s\n", ok.error().c_str()); return 1; }
        if (const std::string bad = scaffoldProblems(*supplied); !bad.empty()) { std::fprintf(stderr, "llm-planner: the supplied plan is refused: %s\n", bad.c_str()); return 1; }
        if (!writeFile(dir / "plan.json", supplied->toJson())) return 1;
        {   // the record the portal reads: no turns, and what was mended on the way in
            json::Writer w;
            w.beginObject().kv("schema", "planner-1").kv("request", request).kvBool("valid", true).kv("turns", static_cast<std::int64_t>(0)).kvBool("supplied", true).key("mends").beginArray();
            for (const auto& m : suppliedMends) w.beginObject().kv("turn", static_cast<std::int64_t>(0)).kv("text", m).endObject();
            w.endArray().endObject();
            writeFile(dir / "planner.json", w.take() + "\n");
        }
        std::printf("using the supplied plan: %zu item(s)\n", supplied->items.size());
        return 0;
    }
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) { std::fprintf(stderr, "llm-planner: %s\n", engine.error().c_str()); return 64; }
    const fs::path storeDir = dir / "store";
    const std::string docName = dir.filename().string();
    std::unique_ptr<RunStoreWriter> runStore;
    runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, "planner"), docName, "planner");
    int callSeq = 0;
    // READ requests (the repair prompt offers them): answered from the plan document as it stands, and a reply that only reads is not a turn. The read allowance,
    // a cost guard, is as many free reads as the run has turns; past it a reply that only reads is a turn like any other.
    const std::string_view discoveryRequest = std::ranges::find(args, "--kit-discovery") != args.end() ? std::string_view{request} : std::string_view{};
    const std::size_t readRoom = static_cast<std::size_t>(std::max(engine->contextTokens, 4096)) * 3 / 4;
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
        budgets.push_back({turn, replyBudget(*engine, asked, maxTokensArg)});
        return budgets.back().second.tokens;
    };

    // What the owner settled when the planning stage asked (clarify): the platform and the executor are data in the sandbox.
    std::string answers = slurp(dir / "brief.json");
    std::string user = "Request: " + request + "\n";
    if (!answers.empty()) user += "\nThe owner's answers to the planning questions (settled; follow them):\n" + answers + "\n";
    // Two disciplines, two steps (docs/proving/experiments.md): the planning lead writes the plan in PROSE, a formatter turns the prose into the plan form. The
    // prose is kept on disk (planner/prose.md): it is the layer a formatting or a building problem is raised to.
    std::string prose;
    std::string proseReads;
    long promptTokens = 0, completionTokens = 0;
    if (std::find(args.begin(), args.end(), "--prose") != args.end()) {
        events::progress(0, 1, "writing the plan in prose");
        const auto capacity = engineSlots(*engine);
        const int configured = std::atoi(arg(args, "slots", std::to_string(engine->maxConcurrent)).c_str());
        const int available = capacity ? std::min(configured, capacity->total) : configured;
        const std::string proseSystem = prosePlannerPrompt(std::max(1, available), kits, discoveryRequest);
        for (int call = 0; ; ++call) {
            const int left = wallSec - static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count());
            if (left <= 0) { std::fprintf(stderr, "llm-planner: wall budget spent during the prose step\n"); return 1; }
            std::string prompt = user + "\nWrite the plan in prose.\n" + proseReads;
            if (!discoveryRequest.empty() && freeReads >= maxTurns)
                prompt += "\nThe catalogue read allowance is spent. Return the prose plan now.\n";
            const std::vector<ChatMessage> proseMessages = {{"system", proseSystem}, {"user", std::move(prompt)}};
            const int proseBudget = budgetFor(0, proseMessages);
            const std::string key = "call/planner/a1/prose/t" + std::to_string(call);
            std::unique_ptr<LiveFeedWriter> proseFeed;
            if (runStore) proseFeed = std::make_unique<LiveFeedWriter>(storeDir, key, "planner prose", "control/" + key, proseBudget);
            auto lead = chatCompleteMessages(*engine, proseMessages, proseBudget, std::min(timeoutSec, left), proseFeed ? proseFeed->deltaSink() : DeltaSink{});
            if (proseFeed) proseFeed->finish(docName, "control", key, lead ? lead->promptTokens + lead->completionTokens : 0);
            if (!lead) { std::fprintf(stderr, "llm-planner: the prose step failed: %s\n", lead.error().c_str()); return 2; }
            agent::recordTurnInStore(runStore.get(), storeDir,
                                     {docName, "planner", "prose", "", "planner", 1, call, *engine, engine->seed,
                                      agent::formatMessagesForStore(proseMessages), *lead, lead->finishReason, ""});
            if (!discoveryRequest.empty()) {
                recordCall(dir / "planner", 0, engine->name, *lead);
                promptTokens += lead->promptTokens;
                completionTokens += lead->completionTokens;
            }
            auto reads = discoveryRequest.empty() ? std::vector<ReadRequest>{} : parseReadRequests(lead->content);
            if (reads.empty() || lead->content.contains("PROJECT:") ||
                !std::ranges::all_of(reads, isKitRead)) {
                prose = std::move(lead->content);
                break;
            }
            if (freeReads >= maxTurns) { std::fprintf(stderr, "llm-planner: catalogue read allowance spent during the prose step\n"); return 1; }
            ++freeReads;
            for (const auto& read : reads)
                if (!appendReadAnswer(read, readKitCatalogue(kits, read), proseReads)) break;
        }
        writeFile(dir / "planner" / "prose.md", prose + "\n");
        if (prose.size() < 200) { std::fprintf(stderr, "llm-planner: the prose plan is too short (%zu characters)\n", prose.size()); return 1; }
        user += "\nThe planning lead has decided the split, the contracts and the examples, in prose, below. Turn them into the plan form: keep every decision, example and name, and invent nothing.\n\n--- the lead's plan ---\n" + prose + "\n--- end ---\n";
        if (!proseReads.empty()) user += "\nThe planning lead inspected these kits in the workflow snapshot:\n" + proseReads;
    }
    const bool planReviewEnabled = std::find(args.begin(), args.end(), "--plan-review") != args.end();
    const std::string planReviewStrictness = arg(args, "plan-review-strictness", "standard");   // standard | strict
    const bool planReviewStrict = (planReviewStrictness == "strict");
    const bool planPolishFlag = std::find(args.begin(), args.end(), "--plan-polish") != args.end();
    const ScopeLevel scope = scopeLevel(arg(args, "scope-level"));
    const int planPolishRounds = std::min(scope.planPolishRounds, std::max(0, std::atoi(arg(args, "plan-polish-rounds", planPolishFlag ? "2" : "0").c_str())));
    const bool planPolishEnabled = planPolishRounds > 0;
    const int maxPlanReviews = std::max(1, std::atoi(arg(args, "max-plan-reviews", "6").c_str()));   // runaway failsafe; stops early on accept or repeated findings
    const std::string reviewEngineArg = arg(args, "review-engine");
    using PlanReviewFinding = PlanFinding;
    struct PlanReviewRound { int round = 0, turn = 0; std::string verdict, raw; std::vector<PlanReviewFinding> findings; };
    std::vector<PlanReviewRound> planReviewRounds;
    int planReviewsDone = 0;
    bool unmetCallsShown = false;
    std::string designBriefText;
    if (fs::exists(dir / "design-brief.md")) designBriefText = slurp(dir / "design-brief.md");
    std::string designDocText;
    if (fs::exists(dir / "design.md")) designDocText = slurp(dir / "design.md");
    // A module design (--design, written by an earlier stage): the planner is told its leaves and the plan is held to them.
    std::optional<DesignProjection> design;
    if (std::find(args.begin(), args.end(), "--design") != args.end()) {
        auto projected = projectDesign(designDocText, {}, baseModules(dir));
        if (!projected) { std::fprintf(stderr, "llm-planner: design.md: %s\n", projected.error().c_str()); return 1; }
        design = std::move(*projected);
        if (!designBriefText.empty()) {
            user += "\nDesign brief (obligations, end-to-end flows, shared conventions and premortem risks — every contract and example must honour these):\n" + designBriefText + "\n";
        }
        user += "\nThe module design is settled. Write a tester item and a developer item for EVERY module below, in this order, with ids test-<id> and dev-<id> where <id> is the module's name with each dot written as '-':\n";
        for (const auto& m : design->leaves) {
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

    const int configuredSlots = std::atoi(arg(args, "slots", std::to_string(engine->maxConcurrent)).c_str());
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
        // The ledger reads these when the job ends: without them a planner job that ran for minutes counted 0 tokens (GW3).
        events::metric("tokens.in", static_cast<double>(promptTokens));
        events::metric("tokens.out", static_cast<double>(completionTokens));
        json::Writer w;
        w.beginObject().kv("schema", "planner-1").kv("request", request).kvBool("valid", valid).kv("turns", static_cast<std::int64_t>(turns))
            .kv("promptTokens", static_cast<std::int64_t>(promptTokens)).kv("completionTokens", static_cast<std::int64_t>(completionTokens)).key("problems").beginArray();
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

    const bool perModule = std::find(args.begin(), args.end(), "--per-module") != args.end();
    if (perModule && design && !design->leaves.empty()) {
        std::string kitId = arg(args, "kit");
        if (kitId.empty()) {
            // Prefer the Designer's reasoned kit choice from design-brief.md (`Kit: <id>`).
            const std::string briefForKit = files::slurp(dir / "design-brief.md");
            std::istringstream bin(briefForKit);
            for (std::string line; std::getline(bin, line);) {
                const auto b = line.find_first_not_of(" \t`*-");
                if (b == std::string::npos) continue;
                line.erase(0, b);
                if (line.starts_with("Kit:") || line.starts_with("kit:")) {
                    std::string cand = line.substr(4);
                    const auto cb = cand.find_first_not_of(" \t`");
                    if (cb != std::string::npos) {
                        const auto ce = cand.find_first_of(" \t\r\n`,;()", cb);
                        cand = cand.substr(cb, ce == std::string::npos ? std::string::npos : ce - cb);
                        if (kits.find(cand)) { kitId = cand; break; }
                    }
                }
            }
            if (kitId.empty()) {
                const TriageResult tr = triage(request, kits);
                if (tr.projectType != "unknown" && kits.find(tr.projectType)) kitId = tr.projectType;
                else if (kits.find("web/app@1")) kitId = "web/app@1";
                else if (!kits.all().empty()) kitId = kits.all().front().id.str();
            }
        }
        const KitManifest* kitPtr = kits.find(kitId);
        const std::string testSuffix = kitPtr && !kitPtr->testSuffix.empty() ? kitPtr->testSuffix : ".test.mjs";
        const bool isWebApp = kitPtr && kitPtr->planRules == "web-modules";
        const auto slugOf = [](const std::string& id) {
            std::string s = id;
            for (char& ch : s) ch = ch == '.' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return s;
        };
        const auto canonicalSrc = [&](const std::string& slug) -> std::string {
            if (kitId == "3d/mesh@1") return "src/asset.mesh.json";
            if (kitId.starts_with("py/")) return "src/" + slug + ".py";
            if (kitId.starts_with("cpp/")) return "src/" + slug + ".cpp";
            return "src/" + slug + ".js";
        };
        std::string moduleIndex;
        for (const auto& m : design->leaves) {
            const std::string slug = slugOf(m.id);
            moduleIndex += "- " + m.id + " (`dev-" + slug + "`, file: `" + canonicalSrc(slug) + "`)";
            if (!m.provides.empty()) moduleIndex += ": " + m.provides;
            moduleIndex += "\n";
        }
        const std::string modSysPrompt = renderPrompt("planner/module-card-system", {{"cardBudget", std::to_string(Plan::kCardBudgetTokens)}});
        struct ModuleCards { WorkItem testItem, devItem; std::vector<PlanFile> stubs; };
        std::vector<ModuleCards> authored(design->leaves.size());
        const std::size_t entryLeaf = design->leaves.size() - 1;   // the design's last module assembles the rest; one added later for an unowned file does not
        std::mutex sharedMu;
        int totalCalls = 0;

        const auto authorOne = [&](std::size_t idx, const std::vector<std::string>& reviewNotes) -> bool {
            const DesignModule& m = design->leaves[idx];
            const std::string slug = slugOf(m.id);
            const std::string testId = "test-" + slug;
            const std::string devId = "dev-" + slug;
            const std::string testFile = "tests/" + slug + testSuffix;
            const std::string srcFile = canonicalSrc(slug);
            const bool isEntry = isWebApp && (idx == entryLeaf);
            std::vector<std::string> testDeps;
            std::vector<std::string> reqDeps{testId};
            for (const auto& n : m.needs) {
                for (const auto& other : design->leaves) {
                    if (other.id == n || (other.id.size() > n.size() && other.id.starts_with(n + "."))) {
                        const std::string depDev = "dev-" + slugOf(other.id);
                        if (depDev != devId && std::ranges::find(reqDeps, depDev) == reqDeps.end()) {
                            reqDeps.push_back(depDev);
                            testDeps.push_back(depDev);
                        }
                    }
                }
            }
            // The web app entry item (owns index.html and wires the whole runtime) must test and build after all non-dependent sibling modules.
            if (isEntry) {
                for (const auto& other : design->leaves) {
                    if (other.id == m.id) continue;
                    const bool needsMe = std::ranges::any_of(other.needs, [&](const std::string& n) {
                        return m.id == n || (m.id.size() > n.size() && m.id.starts_with(n + "."));
                    });
                    if (needsMe) continue;
                    const std::string depDev = "dev-" + slugOf(other.id);
                    if (std::ranges::find(reqDeps, depDev) == reqDeps.end()) {
                        reqDeps.push_back(depDev);
                        testDeps.push_back(depDev);
                    }
                }
            }
            std::string depsStr, testDepsStr;
            for (std::size_t i = 0; i < reqDeps.size(); ++i) depsStr += (i ? ", " : "") + reqDeps[i];
            for (std::size_t i = 0; i < testDeps.size(); ++i) testDepsStr += (i ? ", " : "") + testDeps[i];
            std::string mUser = "# Request\n" + request + "\n";
            if (!designBriefText.empty()) mUser += "\n# Design Brief\n" + designBriefText + "\n";
            mUser += "\n# All Modules\n" + moduleIndex;
            mUser += "\n# Target Module: " + m.id + "\n";
            if (const std::string existing = baseSource(dir, canonicalSrc(slugOf(m.id))); !existing.empty())
                mUser += "\n" + renderPrompt("planner/existing-module", {{"path", canonicalSrc(slugOf(m.id))}, {"source", existing.substr(0, 12000)}, {"signatures", signatureList(existing)}}) + "\n";
            if (!m.prose.empty()) mUser += m.prose + "\n";
            if (!m.provides.empty()) mUser += "Provides: " + m.provides + "\n";
            for (const auto& o : m.observable) mUser += "Observable: " + o + "\n";
            if (!m.check.empty()) mUser += "Check: " + m.check + "\n";
            mUser += "\nKit: " + kitId + "\nTest id: " + testId + "\nDev id: " + devId + "\nTest file: " + testFile + "\nSource file: " + srcFile + "\nTest deps: " + (testDepsStr.empty() ? "(none)" : testDepsStr) + "\nDev deps: " + depsStr + "\n";
            if (kitPtr && !kitPtr->planBrief.empty()) mUser += "Kit brief: " + kitPtr->planBrief + "\n";
            if (isEntry) mUser += "Entry: include index.html in files and stub it. If everything this module does lives in the page, index.html is its only file: write no script nothing imports.\n";
            if (!reviewNotes.empty()) {   // a revision amends its own earlier cards; authored afresh it repeats what the design says and drops the finding
                std::string previous, findings;
                {
                    std::scoped_lock lk(sharedMu);
                    for (const WorkItem* item : {&authored[idx].testItem, &authored[idx].devItem}) {
                        if (item->id.empty()) continue;
                        previous += "## " + item->id + "\ncontract: " + item->card.contract + "\n";
                        for (const auto& a : item->card.acceptance) previous += "acceptance: " + a + "\n";
                    }
                }
                for (const auto& note : reviewNotes) findings += "- " + note + "\n";
                // The author is answerable for agreeing with the cards around it, so it is shown them: what it calls, what calls it and what the findings name.
                std::vector<std::string> leafIds;
                for (const auto& leaf : design->leaves) leafIds.push_back(leaf.id);
                std::set<std::size_t> around = leavesNamed(findings, leafIds);
                for (std::size_t j = 0; j < design->leaves.size(); ++j)
                    if (std::ranges::find(m.needs, design->leaves[j].id) != m.needs.end() || std::ranges::find(design->leaves[j].needs, m.id) != design->leaves[j].needs.end()) around.insert(j);
                around.erase(idx);
                {
                    std::scoped_lock lk(sharedMu);
                    std::string others;
                    for (const std::size_t j : around) {
                        const WorkItem& other = authored[j].devItem;
                        if (other.id.empty()) continue;
                        others += "## " + other.id + "\n" + other.card.contract.substr(0, 3000) + (other.card.contract.size() > 3000 ? " [cut: " + std::to_string(other.card.contract.size() - 3000) + " more characters not shown]" : "") + "\n";
                    }
                    if (!others.empty()) mUser += "\n# Contracts you must agree with\n" + others;
                }
                mUser += "\n" + renderPrompt("planner/revision", {{"previous", previous}, {"findings", findings}}) + "\n";
            }
            std::string err, prevErr;
            int sameErrCount = 0;
            for (int attempt = 1; attempt <= 6; ++attempt) {
                std::string curUser = mUser;
                if (!err.empty()) curUser += "\nFix error: " + err + "\n";
                const std::vector<ChatMessage> msgs{{"system", modSysPrompt}, {"user", curUser}};
                const ReplyBudget b = replyBudget(*engine, msgs, maxTokensArg);
                int callNum = 0;
                { std::scoped_lock lk(sharedMu); callNum = ++totalCalls; }
                const std::string cid = "call/planner/mod-" + slug + "/a" + std::to_string(attempt);
                std::unique_ptr<LiveFeedWriter> feed;
                { std::scoped_lock lk(sharedMu); if (runStore) feed = std::make_unique<LiveFeedWriter>(storeDir, cid, "planner " + m.id, "control/" + cid, b.tokens); }
                const auto reply = chatCompleteMessages(*engine, msgs, b.tokens, timeoutSec, feed ? feed->deltaSink() : DeltaSink{});
                {
                    std::scoped_lock lk(sharedMu);
                    if (feed) feed->finish(docName, "control", cid, reply ? reply->promptTokens + reply->completionTokens : 0);
                    if (reply) {
                        promptTokens += reply->promptTokens;
                        completionTokens += reply->completionTokens;
                        agent::recordTurnInStore(runStore.get(), storeDir,
                                                 {docName, "planner", m.id, "", "planner", attempt, callNum, *engine, engine->seed,
                                                  agent::formatMessagesForStore(msgs), *reply, reply->finishReason, ""});
                    }
                }
                const auto failAttempt = [&](const std::string& reason) {
                    if (reason == prevErr) ++sameErrCount; else { prevErr = reason; sameErrCount = 1; }
                    err = reason;
                };
                if (!reply) { failAttempt(reply.error()); if (sameErrCount >= 2) break; continue; }
                std::string withoutBlocks;
                auto stubs = extractFileBlocks(reply->content, withoutBlocks);
                std::string rawJson = extractJsonObject(withoutBlocks);
                if (rawJson.empty()) { failAttempt("missing JSON object"); if (sameErrCount >= 2) break; continue; }
                const std::size_t itemsPos = rawJson.find("\"items\"");
                if (itemsPos == std::string::npos) { failAttempt("missing items array"); if (sameErrCount >= 2) break; continue; }
                const std::size_t arrOpen = rawJson.find('[', itemsPos);
                const std::size_t arrClose = rawJson.rfind(']');
                if (arrOpen == std::string::npos || arrClose == std::string::npos || arrClose <= arrOpen) { failAttempt("malformed items array"); if (sameErrCount >= 2) break; continue; }
                std::string siblingPlaceholders;
                for (std::size_t oi = 0; oi < design->leaves.size(); ++oi) {
                    if (oi == idx) continue;
                    const std::string oSlug = slugOf(design->leaves[oi].id);
                    siblingPlaceholders += ",{\"id\":\"dev-" + oSlug + "\",\"title\":\"s\",\"goal\":\"s\",\"files\":[\"__sib_" + oSlug + ".js\"],\"deps\":[],\"complexity\":1,\"card\":{\"context\":\"s\",\"contract\":\"s\",\"acceptance\":[\"s\"],\"include\":[],\"notes\":[],\"examples\":[]},\"gate\":{\"tests\":[\"tests/__sib_" + oSlug + testSuffix + "\"],\"minTests\":1}}";
                }
                const std::string itemsBody = withoutTesterDeps(rawJson.substr(arrOpen + 1, arrClose - arrOpen - 1), testId);
                const std::string wrapped = "{\"schema\":\"plan-4\",\"task\":\"t\",\"kit\":\"" + kitId + "\",\"project\":\"app\",\"reasons\":[\"m\"],\"limitations\":[],\"items\":[" + itemsBody + siblingPlaceholders + "]}";
                auto parsed = Plan::fromJson(wrapped);
                if (!parsed) {
                    if (const std::string fixed = repairJson(wrapped); !fixed.empty()) parsed = Plan::fromJson(fixed);
                }
                const std::size_t expectedTotal = 2 + (design->leaves.size() - 1);
                if (!parsed || parsed->items.size() != expectedTotal) {
                    failAttempt(parsed ? "expected 2 items" : parsed.error());
                    if (sameErrCount >= 2) break;
                    continue;
                }
                WorkItem& ti = parsed->items[0];
                WorkItem& di = parsed->items[1];
                if (workOf(ti) != Work::tests && workOf(di) == Work::tests) std::swap(ti, di);
                ti.id = testId;
                di.id = devId;
                ti.files = {testFile};   // the tester writes its test file and nothing else; the developer never writes it
                std::erase(di.files, testFile);
                if (di.files.empty()) di.files = {srcFile};
                else if (std::ranges::find(di.files, srcFile) == di.files.end()) {
                    // A module that is only the page has no script of its own: forced to write one, it writes a file nothing imports, which the drive refuses.
                    const bool pageOnly = isWebApp && std::ranges::find(di.files, "index.html") != di.files.end() &&
                                          std::ranges::none_of(stubs, [&](const PlanFile& s) { return s.path == srcFile; });
                    if (!pageOnly) di.files.insert(di.files.begin(), srcFile);
                }
                if (const std::string& shown = std::ranges::find(di.files, srcFile) != di.files.end() ? srcFile : std::string{"index.html"};
                    std::ranges::find(ti.card.include, shown) == ti.card.include.end())
                    ti.card.include.push_back(shown);
                ti.gate.tests = {testFile};
                di.gate.tests = {testFile};
                if (std::ranges::find(di.card.include, testFile) == di.card.include.end()) di.card.include.push_back(testFile);
                for (const auto& d : testDeps)
                    if (std::ranges::find(ti.deps, d) == ti.deps.end()) ti.deps.push_back(d);
                for (const auto& d : reqDeps)
                    if (std::ranges::find(di.deps, d) == di.deps.end()) di.deps.push_back(d);
                if (isEntry && std::ranges::find(di.files, "index.html") == di.files.end()) di.files.push_back("index.html");
                if (ti.card.examples.size() < 3 || di.card.examples.size() < 3) { failAttempt("need >= 3 examples on both items"); if (sameErrCount >= 2) break; continue; }
                if (ti.card.contract.empty() || di.card.contract.empty()) { failAttempt("empty contract"); if (sameErrCount >= 2) break; continue; }
                if (hollowAcceptance(di.card.acceptance)) {
                    const std::string refusal = renderPrompt("planner/hollow-acceptance");
                    if (prevErr != refusal) { failAttempt(refusal); continue; }
                    // Asked once and answered the same way: the card's own worked examples are what can be observed. One card never costs the whole plan.
                    for (const auto& example : di.card.examples) di.card.acceptance.push_back("Observable: " + example);
                    std::fprintf(stderr, "llm-planner: per-module '%s': acceptance taken from the card's examples\n", m.id.c_str());
                }
                std::string missingStub;
                for (const auto& f : di.files) {
                    const auto itS = std::ranges::find_if(stubs, [&](const PlanFile& s) { return s.path == f; });
                    const bool isJs = f.ends_with(".js") || f.ends_with(".mjs");
                    if (itS == stubs.end()) {
                        if (isJs) { missingStub = "missing FILE block with export declarations for " + f; break; }
                        stubs.push_back({f, f.ends_with(".html") ? "<!doctype html><meta charset=\"utf-8\"><body></body>\n" : (f.ends_with(".json") ? "{}\n" : "// stub\n")});
                    } else if (isJs && itS->content.find("export ") == std::string::npos && itS->content.find("export{") == std::string::npos) {
                        missingStub = "stub FILE block for " + f + " has no export declarations";
                        break;
                    }
                }
                if (!missingStub.empty()) { failAttempt(missingStub); if (sameErrCount >= 2) break; continue; }
                { std::scoped_lock lk(sharedMu); authored[idx] = {std::move(ti), std::move(di), std::move(stubs)}; }
                return true;
            }
            std::fprintf(stderr, "llm-planner: per-module '%s' failed: %s\n", m.id.c_str(), err.c_str());
            return false;
        };

        const auto runBatch = [&](const std::vector<std::pair<std::size_t, std::vector<std::string>>>& batch) -> bool {
            const std::size_t workers = std::max<std::size_t>(1, std::min<std::size_t>(static_cast<std::size_t>(std::max(1, slots)), batch.size()));
            std::atomic<std::size_t> next{0};
            std::atomic<bool> ok{true};
            std::vector<std::thread> pool;
            pool.reserve(workers);
            for (std::size_t w = 0; w < workers; ++w) {
                pool.emplace_back([&] {
                    while (ok.load(std::memory_order_relaxed)) {
                        const std::size_t pos = next.fetch_add(1, std::memory_order_relaxed);
                        if (pos >= batch.size()) break;
                        const auto& [idx, notes] = batch[pos];
                        { std::scoped_lock lk(sharedMu); events::progress(static_cast<int>(pos), static_cast<int>(batch.size()), "planning " + design->leaves[idx].id); }
                        if (!authorOne(idx, notes)) ok.store(false, std::memory_order_relaxed);
                    }
                });
            }
            for (auto& t : pool) t.join();
            return ok.load();
        };

        std::vector<std::pair<std::size_t, std::vector<std::string>>> initialBatch;
        initialBatch.reserve(design->leaves.size());
        for (std::size_t i = 0; i < design->leaves.size(); ++i) initialBatch.push_back({i, {}});
        if (!runBatch(initialBatch)) { record(false, totalCalls); return 1; }

        const auto assemble = [&]() -> Plan {
            Plan p;
            p.task = request;
            p.kit = kitId;
            p.project = "app";
            p.reasons = {"Per-module plan from design.md"};
            std::set<std::string> seenStubs;
            for (const auto& mc : authored) {
                p.items.push_back(mc.testItem);
                p.items.push_back(mc.devItem);
                for (const auto& s : mc.stubs)
                    if (seenStubs.insert(s.path).second) p.scaffold.push_back(s);
            }
            seedPlanFromBase(p, dir);   // a run on an existing product starts every workspace from it
            showTestersTheSource(p);
            for (const auto& m : mendPlan(p, rootKit(p))) mendsMade.push_back({totalCalls, m});
            for (const auto& m : waitForCalledModules(p)) mendsMade.push_back({totalCalls, m});
            for (const auto& m : mendScaffoldImports(p)) mendsMade.push_back({totalCalls, m});
            return p;
        };

        Plan finalPlan = assemble();
        std::set<std::string> sentStatic;   // a fault already sent back and unchanged is not sent again: it is logged once
        const auto fixStaticScaffolds = [&]() {
            if (!kitId.starts_with("web/")) return;
            for (int sp = 0; sp < 2; ++sp) {
                const auto staticProbs = checkWebScaffoldImports(finalPlan);
                if (staticProbs.empty()) break;
                std::map<std::size_t, std::vector<std::string>> fixMap;
                for (const auto& prob : staticProbs) {
                    if (!sentStatic.insert(prob).second) continue;
                    std::fprintf(stderr, "llm-planner: static check: %s\n", prob.c_str());
                    for (std::size_t i = 0; i < design->leaves.size(); ++i) {
                        const std::string slug = slugOf(design->leaves[i].id);
                        if (prob.find(canonicalSrc(slug)) != std::string::npos || prob.find("dev-" + slug) != std::string::npos ||
                            (isWebApp && i == entryLeaf && prob.find("index.html") != std::string::npos))
                            fixMap[i].push_back("[static-check] " + prob);
                    }
                }
                if (fixMap.empty()) break;
                std::fprintf(stderr, "llm-planner: pre-review static check found %zu issue(s), fixing %zu module(s)\n", staticProbs.size(), fixMap.size());
                std::vector<std::pair<std::size_t, std::vector<std::string>>> batch;
                for (auto& [idx, notes] : fixMap) batch.push_back({idx, std::move(notes)});
                (void)runBatch(batch);
                finalPlan = assemble();
            }
        };
        fixStaticScaffolds();

        const auto publishPlanning = [&](const std::string& kind, int rev, const std::string& path, const std::string& text, const std::string& actor, const std::string& prevKey = {}, const std::string& derivedFrom = {}) -> std::string {
            const std::string key = "planning/" + kind + "@r" + std::to_string(rev);
            if (!runStore) return key;
            const std::string bodyId = storeBody(storeDir, text);
            json::Writer mw;
            mw.beginObject().kv("kind", kind).kv("revision", static_cast<std::int64_t>(rev)).kv("path", path).kv("bodyId", bodyId).kv("bytes", static_cast<std::int64_t>(text.size())).endObject();
            sub0canvas::ItemInput in;
            in.item = {"planning", 0, kind, kind + " (rev " + std::to_string(rev) + ")", path, {}, key};
            in.data = mw.take();
            (void)runStore->putItem("planning", actor, in);
            if (!prevKey.empty()) (void)runStore->link(key, "revises", prevKey, actor);
            if (!derivedFrom.empty()) (void)runStore->link(key, "derived-from", derivedFrom, actor);
            return key;
        };
        const auto issueKeyOf = [](const PlanReviewFinding& f) {
            std::string norm = f.category + "/" + f.item;
            for (char& ch : norm) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '/' && ch != '-') ch = '-';
            const std::size_t h = std::hash<std::string>{}(f.category + "|" + f.item + "|" + f.text.substr(0, 80));
            return "plan-issue/" + norm.substr(0, 48) + "/" + std::to_string(h % 1000000);
        };
        int planRevNum = 1;
        int briefRevNum = 1;
        std::string curPlanKey = publishPlanning("plan", planRevNum, "plan.json", finalPlan.toJson(), "planner", {}, "planning/design@r1");
        std::string curBriefKey = "planning/design-brief@r1";
        std::set<std::string> openIssueKeys;

        bool unresolvedBlocking = false;
        if (planReviewEnabled) {
            EngineProfile reviewEngine = *engine;
            if (!reviewEngineArg.empty()) {
                auto parsedRev = EngineProfile::parse(reviewEngineArg);
                if (!parsedRev) { std::fprintf(stderr, "llm-planner: --review-engine: %s\n", parsedRev.error().c_str()); return 64; }
                reviewEngine = std::move(*parsedRev);
            }
            std::string prevFindingSig;
            // A round that judged nothing (the engine failed, or the reply was cut off) is retried once, without thinking; twice running holds the plan.
            int unjudged = 0;
            bool everJudged = false;
            struct Topic { std::set<std::string> names; std::vector<PlanFinding> said; int rounds = 0, last = 0; bool decided = false; };
            std::vector<Topic> topics;
            std::size_t fewest = 0;
            int fewestAt = 0;
            Plan best;
            std::vector<PlanReviewFinding> priorOpen;
            reviewEngine.thinking = true;   // a trace needs to reason before it judges
            for (int r = 1; r <= maxPlanReviews; ++r) {
                Plan bare = finalPlan;
                std::string scList;
                for (const auto& f : bare.scaffold) scList += "- " + f.path + "\n";
                bare.scaffold.clear();
                bare.base.clear();
                std::string revUser = "# Request\n" + request + "\n";
                revUser += existingSection(finalPlan);
                if (!designDocText.empty()) revUser += "\n# Module Design (design.md)\n" + designDocText + "\n";
                if (!designBriefText.empty()) revUser += "\n# Design Brief\n" + designBriefText + "\n";
                revUser += "\n# Candidate Plan (plan-4)\n" + layoutJson(bare.toJson()) + "\n";   // whole every round: a trace follows calls across cards
                if (!scList.empty()) revUser += "\n# Scaffold Files\n" + scList;
                revUser += changedSources(finalPlan);
                if (!priorOpen.empty()) {
                    revUser += "\n# Prior Open Findings\n";
                    for (std::size_t fi = 0; fi < priorOpen.size(); ++fi)
                        revUser += "- F" + std::to_string(fi + 1) + " [" + priorOpen[fi].severity + "|" + priorOpen[fi].category + "] " + priorOpen[fi].item + ": " + priorOpen[fi].text + "\n";
                }
                const std::vector<ChatMessage> revMsgs{{"system", renderPrompt("reviewer/plan-review-system")}, {"user", revUser}};
                const ReplyBudget rb = replyBudget(reviewEngine, revMsgs, reviewCap(maxTokensArg));
                ++totalCalls;
                const std::string cid = "call/plan-reviewer/r" + std::to_string(r);
                std::unique_ptr<LiveFeedWriter> feed;
                if (runStore) feed = std::make_unique<LiveFeedWriter>(storeDir, cid, "plan-reviewer r" + std::to_string(r), "control/" + cid, rb.tokens);
                const auto revReply = chatCompleteMessages(reviewEngine, revMsgs, rb.tokens, timeoutSec, feed ? feed->deltaSink() : DeltaSink{});
                if (feed) feed->finish(docName, "control", cid, revReply ? revReply->promptTokens + revReply->completionTokens : 0);
                if (!revReply) {
                    std::fprintf(stderr, "llm-planner: plan-review round %d failed: %s\n", r, revReply.error().c_str());
                    if (++unjudged > 1) break;
                    continue;
                }
                promptTokens += revReply->promptTokens;
                completionTokens += revReply->completionTokens;
                agent::recordTurnInStore(runStore.get(), storeDir,
                                         {docName, "plan-reviewer", "", "", "reviewer", r, totalCalls, reviewEngine, reviewEngine.seed,
                                          agent::formatMessagesForStore(revMsgs), *revReply, revReply->finishReason, ""});
                const PlanReply said = readPlanReply(revReply->content);   // the verdict is worked out from the findings, not taken on trust
                PlanReviewRound rr{.round = r, .turn = totalCalls, .verdict = said.verdict, .raw = revReply->content, .findings = said.findings};
                if (std::erase_if(rr.findings, asksTesterToAwaitItsCode) > 0) {   // test-first: what only makes a cycle is no finding
                    std::fprintf(stderr, "llm-planner: plan-review round %d asked a tester to wait for its own code: dropped\n", r);
                    if (std::ranges::none_of(rr.findings, [](const PlanFinding& f) { return f.needsWork(); }) && rr.verdict == "revise") rr.verdict = "accept";
                }
                writeFile(dir / ("plan-trace-r" + std::to_string(r) + ".md"), revReply->content + "\n");   // what was traced, for whoever checks the review
                planReviewRounds.push_back(rr);
                json::Writer rw;
                rw.beginObject().kv("schema", "plan-review-1").key("rounds").beginArray();
                for (const auto& rd : planReviewRounds) {
                    rw.beginObject().kv("round", static_cast<std::int64_t>(rd.round)).kv("turn", static_cast<std::int64_t>(rd.turn))
                        .kv("verdict", rd.verdict).key("findings").beginArray();
                    for (const auto& f : rd.findings)
                        rw.beginObject().kv("category", f.category).kv("item", f.item).kv("severity", f.severity).kv("text", f.text).endObject();
                    rw.endArray().endObject();
                }
                rw.endArray().endObject();
                const std::string reviewJsonText = rw.take() + "\n";
                writeFile(dir / "plan-review.json", reviewJsonText);
                (void)publishPlanning("plan-review", r, "plan-review.json", reviewJsonText, "plan-reviewer", r > 1 ? "planning/plan-review@r" + std::to_string(r - 1) : std::string{}, curPlanKey);

                if (rr.verdict == "none") {
                    std::fprintf(stderr, "llm-planner: plan-review round %d gave no verdict\n", r);
                    if (++unjudged > 1) break;
                    reviewEngine.thinking = false;   // the reply did not fit: the same request again would be cut off the same way
                    continue;
                }
                unjudged = 0;
                everJudged = true;
                reviewEngine.thinking = true;

                // Sync Canvas `issues` layer: emit new/continuing defects as `open`, resolve previously open issues no longer reported.
                std::set<std::string> roundIssueKeys;
                if (runStore) {
                    for (const auto& f : rr.findings) {
                        const std::string ik = issueKeyOf(f);
                        roundIssueKeys.insert(ik);
                        json::Writer iw;
                        iw.beginObject().kv("severity", f.severity).kv("category", f.category).kv("item", f.item).kv("round", static_cast<std::int64_t>(r)).kv("text", f.text).endObject();
                        sub0canvas::ItemInput in;
                        in.item = {"issues", 0, "plan-defect", "[" + f.severity + "|" + f.category + "] " + f.item, f.text, {}, ik};
                        in.data = iw.take();
                        (void)runStore->putItem("issues", "plan-reviewer", in);
                        (void)runStore->link(ik, "affects", f.item, "plan-reviewer");
                        (void)runStore->link(ik, "found-in", curPlanKey, "plan-reviewer");
                    }
                    for (const auto& prevIk : openIssueKeys) {
                        if (!roundIssueKeys.contains(prevIk))
                            (void)runStore->setState(prevIk, sub0canvas::ItemState::verified, "plan-reviewer", "verified resolved in round " + std::to_string(r));
                    }
                    openIssueKeys = roundIssueKeys;
                }
                std::fprintf(stderr, "llm-planner: per-module plan-review round %d: %s (%zu finding(s))\n", r, rr.verdict.c_str(), rr.findings.size());

                // Apply any brief-errata findings directly to design-brief.md so future rounds don't oscillate against a poisoned brief.
                std::string errataBlock;
                for (const auto& f : rr.findings)
                    if (f.category == "brief-errata") errataBlock += "- " + f.text + "\n";
                if (!errataBlock.empty()) {
                    designBriefText += "\n## Errata (Plan Review Round " + std::to_string(r) + ")\n" + errataBlock;
                    writeFile(dir / "design-brief.md", designBriefText + "\n");
                    const std::string prevBrief = curBriefKey;
                    curBriefKey = publishPlanning("design-brief", ++briefRevNum, "design-brief.md", designBriefText + "\n", "plan-reviewer", prevBrief);
                }

                priorOpen.clear();
                std::string curSig;
                std::size_t blocking = 0;
                for (const auto& f : rr.findings) {
                    if (f.blocks()) ++blocking;
                    if (f.needsWork() || planReviewStrict) {
                        priorOpen.push_back(f);
                        curSig += f.category + "|" + f.item + "|" + f.severity + "\n";
                    }
                }
                unresolvedBlocking = blocking > 0;
                if (fewestAt == 0 || blocking < fewest) { fewest = blocking; fewestAt = r; best = finalPlan; }
                if (rr.verdict != "revise" || r == maxPlanReviews) break;
                if (!curSig.empty() && curSig == prevFindingSig) {
                    std::fprintf(stderr, "llm-planner: plan-review stagnated at round %d\n", r);
                    break;
                }
                prevFindingSig = curSig;
                if (r - fewestAt >= 4) {
                    std::fprintf(stderr, "llm-planner: plan-review: no fewer blocking findings in four rounds (fewest %zu at round %d)\n", fewest, fewestAt);
                    break;
                }
                // What keeps coming back is settled once, by one call that sees every side; a settled one that still comes back ends the rounds.
                std::vector<Topic*> due;
                bool settledAndBack = false;
                for (const auto& f : rr.findings) {
                    if (!f.blocks()) continue;
                    const auto names = findingNames(f.text);
                    auto at = std::ranges::find_if(topics, [&](const Topic& t) { return sameTopic(t.names, names); });
                    if (at == topics.end()) { topics.push_back({names, {}, 0, 0, false}); at = std::prev(topics.end()); }
                    if (at->last != r) { ++at->rounds; at->last = r; }
                    at->said.push_back(f);
                }
                for (auto& t : topics) {
                    if (t.last != r) continue;
                    if (t.decided) settledAndBack = settledAndBack || ++t.rounds >= 6;
                    else if (t.rounds >= 3) due.push_back(&t);
                }
                if (settledAndBack) {
                    std::fprintf(stderr, "llm-planner: plan-review: a settled disagreement is still open; the plan is held\n");
                    break;
                }
                if (!due.empty()) {
                    std::string ask = "# Request\n" + request + "\n" + existingSection(finalPlan) + "\n# Disagreements that keep coming back\n";
                    for (std::size_t i = 0; i < due.size(); ++i) {
                        ask += "\n## " + std::to_string(i + 1) + "\n";
                        for (std::size_t k = due[i]->said.size() > 3 ? due[i]->said.size() - 3 : 0; k < due[i]->said.size(); ++k) ask += "- " + due[i]->said[k].item + ": " + due[i]->said[k].text + "\n";
                    }
                    const std::vector<ChatMessage> msgs{{"system", renderPrompt("reviewer/plan-decide-system")}, {"user", ask}};
                    const ReplyBudget db = replyBudget(reviewEngine, msgs, reviewCap(maxTokensArg));
                    ++totalCalls;
                    const std::string did = "call/plan-decide/r" + std::to_string(r);
                    std::unique_ptr<LiveFeedWriter> dfeed;
                    if (runStore) dfeed = std::make_unique<LiveFeedWriter>(storeDir, did, "plan-decide r" + std::to_string(r), "control/" + did, db.tokens);
                    const auto decided = chatCompleteMessages(reviewEngine, msgs, db.tokens, timeoutSec, dfeed ? dfeed->deltaSink() : DeltaSink{});
                    if (dfeed) dfeed->finish(docName, "control", did, decided ? decided->promptTokens + decided->completionTokens : 0);
                    if (decided)
                        agent::recordTurnInStore(runStore.get(), storeDir,
                                                 {docName, "plan-reviewer", "", "", "reviewer", r, totalCalls, reviewEngine, reviewEngine.seed,
                                                  agent::formatMessagesForStore(msgs), *decided, decided->finishReason, ""});
                    if (decided) {
                        promptTokens += decided->promptTokens;
                        completionTokens += decided->completionTokens;
                        std::string rules;
                        std::istringstream in(decided->content);
                        for (std::string line; std::getline(in, line);)
                            if (const auto at = line.find("DECISION |"); at != std::string::npos) rules += "- " + line.substr(at + 10) + "\n";
                        if (!rules.empty()) {
                            designBriefText += "\n## Decisions (binding: they settle what cards disagreed on)\n" + rules;
                            writeFile(dir / "design-brief.md", designBriefText + "\n");
                            curBriefKey = publishPlanning("design-brief", ++briefRevNum, "design-brief.md", designBriefText + "\n", "plan-reviewer", curBriefKey);
                            for (Topic* t : due) t->decided = true;
                            std::fprintf(stderr, "llm-planner: plan-review: settled %zu recurring disagreement(s)\n%s", due.size(), rules.c_str());
                        }
                    }
                }

                std::map<std::size_t, std::vector<std::string>> notesByMod;
                for (const auto& f : rr.findings) {   // no round of revision can fix what no module owns: an existing file a finding says nobody edits gets one
                    if (f.severity != "blocking") continue;
                    for (const std::string& path : unownedExistingFiles(finalPlan, f.text)) {
                        std::string id = fs::path{path}.stem().string();
                        if (const auto dash = id.find('-'); dash != std::string::npos) id[dash] = '.';
                        if (canonicalSrc(slugOf(id)) != path || std::ranges::any_of(design->leaves, [&](const auto& m) { return m.id == id; })) continue;
                        DesignModule owner;
                        owner.id = id;
                        owner.prose = "This module exists and must change: " + f.text;
                        design->leaves.push_back(std::move(owner));
                        authored.resize(design->leaves.size());
                        moduleIndex += "- " + id + " (`dev-" + slugOf(id) + "`, file: `" + path + "`)\n";
                        notesByMod[design->leaves.size() - 1].push_back("[unowned] " + f.text);
                        std::fprintf(stderr, "llm-planner: %s had no owner: module %s added\n", path.c_str(), id.c_str());
                    }
                }
                for (const auto& f : rr.findings) {   // minor findings are for the polish pass: revising sound cards for them breeds new contradictions
                    if (!f.needsWork()) continue;
                    std::vector<std::string> leafIds;
                    for (const auto& leaf : design->leaves) leafIds.push_back(leaf.id);
                    std::set<std::size_t> hit = leavesNamed(f.item + " " + f.text, leafIds);   // both sides of a disagreement hear of it
                    for (const std::size_t i : leavesForFinding(f.item, leafIds)) hit.insert(i);
                    if (f.category == "brief-errata" && hit.empty())
                        for (std::size_t i = 0; i < leafIds.size(); ++i) hit.insert(i);
                    for (const std::size_t i : hit) notesByMod[i].push_back("[" + f.category + "] " + f.text);
                }
                if (notesByMod.empty()) break;
                std::vector<std::pair<std::size_t, std::vector<std::string>>> revBatch;
                for (auto& [idx, notes] : notesByMod) {
                    revBatch.push_back({idx, std::move(notes)});
                }
                (void)runBatch(revBatch);
                finalPlan = assemble();
                fixStaticScaffolds();
                const std::string prevPlan = curPlanKey;
                curPlanKey = publishPlanning("plan", ++planRevNum, "plan.json", finalPlan.toJson(), "planner", prevPlan);
            }
            if (!everJudged || unjudged > 0) {
                unresolvedBlocking = true;
                std::fprintf(stderr, "llm-planner: the plan as it stands was not reviewed: it is held\n");
            }
            if (unresolvedBlocking && fewestAt > 0 && fewest == 0) {   // a plan was reviewed with nothing blocking: later revisions only made it worse
                std::fprintf(stderr, "llm-planner: taking the plan of review round %d, which had nothing blocking\n", fewestAt);
                finalPlan = best;
                unresolvedBlocking = false;
            }
            if (unresolvedBlocking && fewestAt > 0) writeFile(dir / "plan.candidate.json", best.toJson());   // the best that was reviewed, for whoever decides
            if (!unresolvedBlocking && planPolishEnabled) {
                std::string prevPolSig;
                for (int pr = 1; pr <= planPolishRounds; ++pr) {
                    Plan bare = finalPlan;
                    bare.scaffold.clear();
                    bare.base.clear();
                    std::string polUser = "# Request\n" + request + "\n";
                    polUser += existingSection(finalPlan);
                    if (!designBriefText.empty()) polUser += "\n# Design Brief\n" + designBriefText + "\n";
                    polUser += "\n# Accepted Plan (plan-4)\n" + layoutJson(bare.toJson()) + "\n";
                    const std::vector<ChatMessage> polMsgs{{"system", renderPrompt("reviewer/plan-polish-system", {{"scope", scope.wording}})}, {"user", polUser}};
                    const ReplyBudget pb = replyBudget(reviewEngine, polMsgs, reviewCap(maxTokensArg));
                    ++totalCalls;
                    const std::string cid = "call/plan-polish/r" + std::to_string(pr);
                    std::unique_ptr<LiveFeedWriter> feed;
                    if (runStore) feed = std::make_unique<LiveFeedWriter>(storeDir, cid, "plan-polish r" + std::to_string(pr), "control/" + cid, pb.tokens);
                    const auto polReply = chatCompleteMessages(reviewEngine, polMsgs, pb.tokens, timeoutSec, feed ? feed->deltaSink() : DeltaSink{});
                    if (feed) feed->finish(docName, "control", cid, polReply ? polReply->promptTokens + polReply->completionTokens : 0);
                    if (!polReply) break;
                    promptTokens += polReply->promptTokens;
                    completionTokens += polReply->completionTokens;
                    const PlanReply polished = readPlanReply(polReply->content);
                    PlanReviewRound prr{.round = static_cast<int>(planReviewRounds.size()) + 1, .turn = totalCalls, .verdict = polished.verdict, .raw = polReply->content, .findings = polished.findings};
                    planReviewRounds.push_back(prr);
                    json::Writer rw;
                    rw.beginObject().kv("schema", "plan-review-1").key("rounds").beginArray();
                    for (const auto& rd : planReviewRounds) {
                        rw.beginObject().kv("round", static_cast<std::int64_t>(rd.round)).kv("turn", static_cast<std::int64_t>(rd.turn))
                            .kv("verdict", rd.verdict).key("findings").beginArray();
                        for (const auto& f : rd.findings)
                            rw.beginObject().kv("category", f.category).kv("item", f.item).kv("severity", f.severity).kv("text", f.text).endObject();
                        rw.endArray().endObject();
                    }
                    rw.endArray().endObject();
                    const std::string reviewJsonText = rw.take() + "\n";
                    writeFile(dir / "plan-review.json", reviewJsonText);
                    (void)publishPlanning("plan-review", prr.round, "plan-review.json", reviewJsonText, "plan-polish", "planning/plan-review@r" + std::to_string(prr.round - 1), curPlanKey);
                    if (prr.verdict != "revise" || prr.findings.empty()) break;
                    std::string polSig;
                    std::map<std::size_t, std::vector<std::string>> polMap;
                    for (const auto& f : prr.findings) {
                        polSig += f.category + "|" + f.item + "\n";
                        std::vector<std::string> leafIds;
                        for (const auto& leaf : design->leaves) leafIds.push_back(leaf.id);
                        for (const std::size_t i : leavesForFinding(f.item, leafIds)) polMap[i].push_back("[polish:" + f.category + "] " + f.text);
                    }
                    if (polMap.empty() || polSig == prevPolSig) break;
                    prevPolSig = polSig;
                    std::vector<std::pair<std::size_t, std::vector<std::string>>> pBatch;
                    for (auto& [idx, notes] : polMap) pBatch.push_back({idx, std::move(notes)});
                    (void)runBatch(pBatch);
                    finalPlan = assemble();
                    fixStaticScaffolds();
                    const std::string prevPlan = curPlanKey;
                    curPlanKey = publishPlanning("plan", ++planRevNum, "plan.json", finalPlan.toJson(), "planner", prevPlan);
                }
            }
        }
        // Calls no dependency exports, and existing functions a contract no longer keeps, go back to the authors (docs/sessions/vertical-slices-roadmap.md).
        std::string prevFaults;
        for (int round = 0; round < 3 && !unresolvedBlocking; ++round) {
            std::string sig;
            std::map<std::size_t, std::set<std::string>> notesByMod;
            std::vector<std::string> leafIds;
            for (const auto& leaf : design->leaves) leafIds.push_back(leaf.id);
            const auto send = [&](const std::string& item, const std::string& note) {
                for (const std::size_t i : leavesForFinding(item, leafIds)) notesByMod[i].insert(note);
            };
            for (const UnmetCall& call : unmetCalls(finalPlan)) {
                sig += call.item + " " + call.module + "." + call.name + "\n";
                send(call.item, "[unmet-call] " + call.toText());
                for (std::size_t i = 0; i < leafIds.size(); ++i)   // and the module called: its contract may be what has to change
                    if (("." + leafIds[i] + ".").find("." + call.module + ".") != std::string::npos) notesByMod[i].insert("[unmet-call] " + call.toText());
            }
            for (const ChangedSignature& changed : changedSignatures(finalPlan)) {
                sig += changed.item + " " + changed.signature + "\n";
                send(changed.item, "[signature] " + changed.toText());
            }
            if (notesByMod.empty() || sig == prevFaults) break;
            prevFaults = sig;
            std::fprintf(stderr, "llm-planner: calls and signatures to put right:\n%s", sig.c_str());
            std::vector<std::pair<std::size_t, std::vector<std::string>>> batch;
            for (auto& [idx, notes] : notesByMod) batch.push_back({idx, {notes.begin(), notes.end()}});
            (void)runBatch(batch);
            finalPlan = assemble();
            fixStaticScaffolds();
            curPlanKey = publishPlanning("plan", ++planRevNum, "plan.json", finalPlan.toJson(), "planner", curPlanKey);
        }
        for (const ChangedSignature& changed : changedSignatures(finalPlan)) {   // what the authors would not keep is written into the contract
            for (auto& item : finalPlan.items)
                if (item.id == changed.item) item.card.contract += " Kept unchanged, whatever is said above: " + changed.signature + ".";
            mendsMade.push_back({totalCalls, "kept in the contract of '" + changed.item + "': " + changed.signature});
            std::fprintf(stderr, "llm-planner: kept in the contract of '%s': %s\n", changed.item.c_str(), changed.signature.c_str());
        }
        for (const UnmetCall& call : unmetCalls(finalPlan)) std::fprintf(stderr, "llm-planner: warning: %s\n", call.toText().c_str());
        if (unresolvedBlocking) {
            std::fprintf(stderr, "llm-planner: per-module plan held with unresolved blocking findings (see plan-review.json)\n");
            record(false, totalCalls);
            return 1;
        }
        auto ok = finalPlan.validate();
        if (ok) ok = runnable(finalPlan);
        if (!ok) { std::fprintf(stderr, "llm-planner: per-module plan refused: %s\n", ok.error().c_str()); record(false, totalCalls); return 1; }
        const PlanLint lint = lintPlan(finalPlan, 5.0, slots);
        lastSpeedup = lint.expectedSpeedup;
        barMet = true;
        lintText = lint.toText();
        if (!writeFile(dir / "plan.json", finalPlan.toJson())) { std::fprintf(stderr, "llm-planner: cannot write plan.json\n"); return 1; }
        agent::recordVerdictInStore(runStore.get(), storeDir, "planner", "", 1, totalCalls,
                                    "accepted: planned " + std::to_string(finalPlan.items.size()) + " item(s) per-module in " + std::to_string(totalCalls) + " call(s)");
        events::metric("plan.items", static_cast<double>(finalPlan.items.size()));
        events::metric("plan.turns", static_cast<double>(totalCalls));
        record(true, totalCalls);
        std::printf("%s", lintText.c_str());
        std::printf("planned %zu item(s) per-module for '%s' on kit %s in %d call(s)\n", finalPlan.items.size(), request.c_str(), finalPlan.kit.c_str(), totalCalls);
        return 0;
    }

    // The plan as a DOCUMENT (docs/core/backlog.md): once a first reply exists, a repair is a few edits to it, not a second plan. The document is
    // `plan.json` laid out one field per line (so a line number names a place) plus one file per scaffold file. The model is shown the numbered document and the
    // problems, and answers with EDIT transactions; nothing it got right is rewritten, and no history is carried (the conversation is rebuilt from the document).
    std::map<std::string, std::string> doc;
    const auto numbered = [](const std::string& text) {
        std::string out;
        std::istringstream in(text);
        std::string line;
        for (int n = 1; std::getline(in, line); ++n) out += std::to_string(n) + "| " + line + "\n";
        return out;
    };
    // The document as the model last wrote it, from a reply's pieces: the plan JSON (mended when strict parsing fails) with the scaffold taken out into files.
    const auto toDocument = [&](const std::string& rawJson, const std::string& fullReplyBody, std::vector<PlanFile> files) {
        doc.clear();
        std::string jsonText = rawJson;
        if (auto parsed = Plan::fromJson(jsonText)) {
            for (const auto& f : parsed->scaffold) if (std::none_of(files.begin(), files.end(), [&](const PlanFile& g) { return g.path == f.path; })) files.push_back(f);
            parsed->scaffold.clear();
            jsonText = parsed->toJson();
        } else if (const std::string fixed = repairJson(fullReplyBody); !fixed.empty()) jsonText = fixed;
        doc["plan.json"] = layoutJson(jsonText) + "\n";
        for (const auto& f : files) doc[f.path] = f.content;
    };
    // What the model is shown on a repair turn: every file that matters to the problems whole and numbered, the rest by name.
    const auto documentView = [&](const std::vector<std::string>& problems) {
        std::string joined;
        for (const auto& p : problems) joined += p + "\n";
        std::string view;
        for (const auto& [path, text] : doc) {
            const bool mentioned = path == "plan.json" || joined.find(path) != std::string::npos;
            if (mentioned || text.size() < 700) view += "=== " + path + " ===\n" + numbered(text) + "=== END " + path + " ===\n";
            else view += "=== " + path + " === (" + std::to_string(std::count(text.begin(), text.end(), '\n') + 1) + " lines, not shown: no problem names it)\n";
        }
        return view;
    };
    bool haveDocument = false;
    std::vector<std::string> lastProblems;

    for (int turn = 1; turn <= maxTurns; ++turn) {
        const int left = wallSec - static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count());
        if (left < 300) { std::fprintf(stderr, "llm-planner: %d s of the wall budget left, too little for another turn\n", left); break; }
        events::progress(turn - 1, maxTurns, turn == 1 ? "planning" : "repairing the plan");
        if (haveDocument) {   // a repair turn: the document and the problems only, answered with edits (small replies)
            std::string fix = "Request: " + request + "\n\nYou wrote the plan below (as files; `N| ` is a line number, not part of the file). It was refused for these reasons:\n";
            for (const auto& p : lastProblems) fix += "- " + p + "\n";
            fix += "\nFix exactly these problems with the SMALLEST edits; do not rewrite what is right. A missing bracket is an insert at that line. A new file (for example a header) is a === FILE: path === block. The `=== path ===` and `=== END path ===` lines around each file below only show where it starts and ends: they are not reply forms.\n\n" + documentView(lastProblems) + "\n" + agent::editSyntax() + "\n";
            if (!proseReads.empty()) fix += "\nThe planning lead inspected these kits in the workflow snapshot:\n" + proseReads;
            messages = {{"system", systemPrompt}, {"user", fix}};
        }
        auto askedMessages = messages;
        if (!readAnswers.empty())
            askedMessages.back().content += (discoveryRequest.empty() ? "\nThe lines you asked to read:\n" : "\nThe results you asked to read:\n") + readAnswers;
        if (!discoveryRequest.empty() && freeReads >= maxTurns)
            askedMessages.back().content += "\nThe read allowance is spent. Return the plan or requested edits now.\n";
        const int turnBudget = budgetFor(turn, askedMessages);
        const int callId = ++callSeq;
        const std::string callKey = "call/planner/a1/t" + std::to_string(callId);
        std::unique_ptr<LiveFeedWriter> feed;
        if (runStore) feed = std::make_unique<LiveFeedWriter>(storeDir, callKey, "planner turn " + std::to_string(turn), "control/" + callKey, turnBudget);
        auto reply = chatCompleteMessages(*engine, askedMessages, turnBudget, std::min(timeoutSec, left), feed ? feed->deltaSink() : DeltaSink{});
        if (feed) feed->finish(docName, "control", callKey, reply ? reply->promptTokens + reply->completionTokens : 0);
        if (!reply) { std::fprintf(stderr, "llm-planner: engine call failed: %s\n", reply.error().c_str()); record(false, turn - 1); return 2; }
        agent::recordTurnInStore(runStore.get(), storeDir,
                                 {docName, "planner", "", "", "planner", 1, callId, *engine, engine->seed,
                                  agent::formatMessagesForStore(askedMessages), *reply, reply->finishReason, ""});
        promptTokens += reply->promptTokens; completionTokens += reply->completionTokens;
        auto asked = haveDocument || !discoveryRequest.empty() ? parseReadRequests(reply->content) : std::vector<ReadRequest>{};
        if (!haveDocument) std::erase_if(asked, [](const ReadRequest& read) { return !isKitRead(read); });
        const bool onlyReads = !asked.empty() && reply->content.find("=== EDIT:") == std::string::npos && reply->content.find("=== FILE:") == std::string::npos && reply->content.find("\"schema\"") == std::string::npos;
        const bool freeRead = onlyReads && freeReads < maxTurns;
        recordCall(dir / "planner", turn, engine->name, *reply);   // one record per engine call: `run coverage` counts these (backbone review D3)
        // What is read: from the document, kept to a quarter of the window so that the next reply has room (the rest is asked for again).
        const auto answerReads = [&](const std::map<std::string, std::string>& from) {
            for (const auto& r : asked) {
                std::string answer;
                if (!discoveryRequest.empty() && isKitRead(r)) answer = readKitCatalogue(kits, r);
                else if (const auto file = from.find(r.path); file != from.end()) answer = answerRead(r, file->second);
                else answer = "=== " + r.path + ": the plan document has no such file ===\n";
                if (!appendReadAnswer(r, std::move(answer), readAnswers, proseReads.size())) break;
            }
        };
        if (freeRead) {
            ++freeReads;
            answerReads(doc);
            std::fprintf(stderr, "llm-planner: turn %d: answered %zu read request(s) (read %d of %d)\n", turn, asked.size(), freeReads, maxTurns);
            --turn;   // the same turn is asked again, with the answers
            continue;
        }
        readAnswers.clear();

        std::vector<std::string> problems;
        std::string withoutBlocks;
        std::vector<PlanFile> blocks = extractFileBlocks(reply->content, withoutBlocks);
        std::string json = extractJsonObject(withoutBlocks);
        bool edited = false;
        if (onlyReads) {   // past the allowance
            readAllowanceSpent = true;
            answerReads(doc);
            problems = lastProblems;
            problems.insert(problems.begin(), "the read allowance is spent (" + std::to_string(freeReads) + " free reads): this reply only reads, so it used a turn; return the plan or requested edits");
        } else if (haveDocument && withoutBlocks.find("\"schema\"") == std::string::npos) {   // not a second plan: the edits apply to the document
            std::set<std::string> allowed;
            for (const auto& [path, text] : doc) allowed.insert(path);
            for (const auto& b : blocks) allowed.insert(b.path);
            if (auto next = applyReplyText(reply->content, doc, allowed, "planner")) {
                doc = std::move(*next);
                edited = true;
            } else {
                problems = lastProblems;   // the edits changed nothing, so the original problems stand
                problems.insert(problems.begin(), "your edits were not applied (nothing changed): " + next.error());
            }
        }
        if (edited) {   // rebuild the plan from the edited document
            json = doc["plan.json"];
            blocks.clear();
            for (const auto& [path, text] : doc) if (path != "plan.json") blocks.push_back({path, text});
            withoutBlocks = json;
        } else if (!haveDocument || problems.empty()) {   // a first reply, or a whole new plan: the old document is replaced
            if (reply->finishReason == "length") problems.push_back("the reply was cut off at the token limit: reply with the complete JSON object again, keeping every item, rule and example, with nothing said twice and no commentary");
            else if (json.empty()) problems.push_back("the reply holds no JSON object: reply with ONE plan-4 JSON object and nothing else");
        }
        if (problems.empty()) {
            auto plan = Plan::fromJson(json);
            if (!plan)
                if (const std::string fixed = repairJson(withoutBlocks); !fixed.empty())
                    if (auto again = Plan::fromJson(fixed)) {
                        plan = std::move(again);
                        std::fprintf(stderr, "llm-planner: turn %d: the JSON was mended (quotes escaped, brackets closed)\n", turn);
                    }
            if (!plan) problems.push_back("the plan is refused: " + plan.error() + (plan.error().find("not valid JSON") != std::string::npos
                    ? ". Check the JSON: every string on ONE line with no double quote inside it (use single quotes), commas between all fields and items, 'reasons' is a list of short sentences only, and every item (id, title, goal, files, deps, complexity, card, gate) goes inside the 'items' list" : ""));
            else {
                if (plan->task.empty()) plan->task = request;
                if (edited) plan->scaffold.clear();   // the document's files are the scaffold
                for (const auto& b : blocks) {   // a block replaces a scaffold file of the same path in the JSON, or adds one
                    auto same = std::find_if(plan->scaffold.begin(), plan->scaffold.end(), [&](const PlanFile& f) { return f.path == b.path; });
                    if (same != plan->scaffold.end()) same->content = b.content; else plan->scaffold.push_back(b);
                }
                for (const auto& m : mendPlan(*plan, rootKit(*plan))) { std::fprintf(stderr, "llm-planner: turn %d: mended: %s\n", turn, m.c_str()); mendsMade.push_back({turn, m}); }
                {
                    auto ok = plan->validate();
                    if (ok) ok = runnable(*plan);
                    if (!ok) problems.push_back("the plan is refused: " + ok.error());
                }
                // given tests are the owner's (Plan::given): a planner that wrote them would be grading its own plan
                if (!plan->given.empty()) problems.push_back("the plan is refused: 'given' is for the owner's acceptance tests; the squad's tests come from tester items (leave 'given' out)");
                if (problems.empty()) problems = checkPlan(*plan, rootKit(*plan));
                if (problems.empty() && design) problems = checkPlanCoversDesign(*plan, *design);
                if (problems.empty() && !unmetCallsShown) {   // asked for once: a wrong guess about prose must not spend every repair turn
                    for (const UnmetCall& call : unmetCalls(*plan)) problems.push_back(call.toText());
                    unmetCallsShown = !problems.empty();
                }
                if (problems.empty())
                    if (const std::string bad = scaffoldProblems(*plan); !bad.empty()) problems.push_back(bad);
                PlanLint barLint;
                if (problems.empty()) {
                    barLint = lintPlan(*plan, 5.0, slots);
                    lastSpeedup = barLint.expectedSpeedup;
                    const bool below = bar > 0 && barLint.expectedSpeedup + 1e-9 < bar;
                    barWaived = below ? serialByNature(*plan, slots, bar) : std::string{};
                    if (below && barWaived.empty()) {
                        if (barLint.expectedSpeedup > bestSpeedup) { bestSpeedup = barLint.expectedSpeedup; bestPlanJson = plan->toJson(); bestLintText = barLint.toText(); }
                        char num[400];
                        std::snprintf(num, sizeof num, "the plan is valid but too serial: its expected speedup on %d slots is %.2fx and the bar is %.2fx (at most %d items can be ready at once; no schedule can beat %.2fx)", slots, barLint.expectedSpeedup, bar, barLint.maxWidth, barLint.boundSpeedup);
                        std::string why = num;
                        why += ". Raise it by splitting the work into more INDEPENDENT deliverables: modules that share no files and depend on nothing but their own tester item, each with its own tester item and developer item, so that several items can start at once and a slot that frees finds work waiting. Do not pad with invented parts; do not split one file's internals into items. Keep every card complete";
                        problems.push_back(why);
                        std::fprintf(stderr, "llm-planner: turn %d: valid, but %.2fx is below the %.2fx bar\n", turn, barLint.expectedSpeedup, bar);
                    }
                }
                if (problems.empty() && planReviewEnabled && planReviewsDone < maxPlanReviews) {
                    EngineProfile reviewEngine = *engine;
                    if (!reviewEngineArg.empty()) {
                        auto parsedRev = EngineProfile::parse(reviewEngineArg);
                        if (!parsedRev) { std::fprintf(stderr, "llm-planner: --review-engine: %s\n", parsedRev.error().c_str()); return 64; }
                        reviewEngine = std::move(*parsedRev);
                    }
                    reviewEngine.thinking = true;
                    ++planReviewsDone;
                    Plan bareForReview = *plan;
                    std::string scaffoldList;
                    for (const auto& f : bareForReview.scaffold) scaffoldList += "- " + f.path + "\n";
                    bareForReview.scaffold.clear();
                    bareForReview.base.clear();
                    std::string revUser = "# Request\n" + request + "\n";
                    revUser += existingSection(*plan);
                    if (!designBriefText.empty()) revUser += "\n# Design Brief\n" + designBriefText + "\n";
                    if (!designDocText.empty()) revUser += "\n# Module Design (design.md)\n" + designDocText + "\n";
                    revUser += "\n# Candidate Plan (plan-4)\n" + layoutJson(bareForReview.toJson()) + "\n";
                    if (!scaffoldList.empty()) revUser += "\n# Scaffold Files\n" + scaffoldList;
                    revUser += changedSources(*plan);
                    revUser += "\nAudit this plan before workers start.";
                    const std::vector<ChatMessage> revMsgs{{"system", renderPrompt("reviewer/plan-review-system")}, {"user", revUser}};
                    const ReplyBudget revBudget = replyBudget(reviewEngine, revMsgs, reviewCap(maxTokensArg));
                    const std::string revCallId = "call/plan-reviewer/r" + std::to_string(planReviewsDone) + "/t" + std::to_string(turn);
                    std::unique_ptr<LiveFeedWriter> revFeed;
                    if (runStore) revFeed = std::make_unique<LiveFeedWriter>(storeDir, revCallId, "plan-reviewer r" + std::to_string(planReviewsDone), "control/" + revCallId, revBudget.tokens);
                    const auto revReply = chatCompleteMessages(reviewEngine, revMsgs, revBudget.tokens, timeoutSec, revFeed ? revFeed->deltaSink() : DeltaSink{});
                    if (revFeed) revFeed->finish(docName, "control", revCallId, revReply ? revReply->promptTokens + revReply->completionTokens : 0);
                    if (!revReply) {
                        std::fprintf(stderr, "llm-planner: plan-review round %d failed: %s\n", planReviewsDone, revReply.error().c_str());
                    } else {
                        promptTokens += revReply->promptTokens;
                        completionTokens += revReply->completionTokens;
                        agent::recordTurnInStore(runStore.get(), storeDir,
                                                 {docName, "plan-reviewer", "", "", "reviewer", planReviewsDone, turn, reviewEngine, reviewEngine.seed,
                                                  agent::formatMessagesForStore(revMsgs), *revReply, revReply->finishReason, ""});
                        const PlanReply said = readPlanReply(revReply->content);
                        PlanReviewRound rr{.round = planReviewsDone, .turn = turn, .verdict = said.verdict, .raw = revReply->content, .findings = said.findings};
                        if (rr.verdict == "none") problems.push_back("[plan-review] the review gave no verdict: reply with the plan again, unchanged");
                        if (rr.verdict == "revise") {
                            for (const auto& f : rr.findings)
                                if (f.needsWork() || rr.findings.size() <= 3)
                                    problems.push_back("[plan-review:" + f.category + "] " + f.item + ": " + f.text);
                        }
                        planReviewRounds.push_back(rr);
                        json::Writer rw;
                        rw.beginObject().kv("schema", "plan-review-1").key("rounds").beginArray();
                        for (const auto& r : planReviewRounds) {
                            rw.beginObject().kv("round", static_cast<std::int64_t>(r.round)).kv("turn", static_cast<std::int64_t>(r.turn))
                                .kv("verdict", r.verdict).key("findings").beginArray();
                            for (const auto& f : r.findings)
                                rw.beginObject().kv("category", f.category).kv("item", f.item).kv("severity", f.severity).kv("text", f.text).endObject();
                            rw.endArray().endObject();
                        }
                        rw.endArray().endObject();
                        writeFile(dir / "plan-review.json", rw.take() + "\n");
                        std::fprintf(stderr, "llm-planner: plan-review round %d: %s (%zu finding(s))\n", planReviewsDone, rr.verdict.c_str(), rr.findings.size());
                    }
                }
                if (problems.empty()) {
                    problemsByTurn.push_back({});
                    kindByTurn.push_back(edited ? "edit" : "plan");
                    barMet = barWaived.empty();
                    const PlanLint& lint = barLint;
                    lintText = lint.toText();
                    if (!barWaived.empty()) std::fprintf(stderr, "llm-planner: turn %d: the %.2fx bar is waived: %s\n", turn, bar, barWaived.c_str());
                    if (!writeFile(dir / "plan.json", plan->toJson())) { std::fprintf(stderr, "llm-planner: cannot write plan.json\n"); return 1; }
                    agent::recordVerdictInStore(runStore.get(), storeDir, "planner", "", 1, callId,
                                                "accepted: planned " + std::to_string(plan->items.size()) + " item(s) in " + std::to_string(turn) + " turn(s)");
                    events::metric("plan.items", static_cast<double>(plan->items.size()));
                    events::metric("plan.turns", static_cast<double>(turn));
                    events::progress(maxTurns, maxTurns, "planned");
                    record(true, turn);
                    std::printf("%s", lintText.c_str());
                    std::printf("planned %zu item(s) for '%s' on kit %s in %d turn(s)\n", plan->items.size(), request.c_str(), plan->kit.c_str(), turn);
                    return 0;
                }
                Plan bare = *plan;   // the mended plan is the document to repair: its JSON laid out, its scaffold as files
                bare.scaffold.clear();
                bare.base.clear();
                doc.clear();
                doc["plan.json"] = layoutJson(bare.toJson()) + "\n";
                for (const auto& f : plan->scaffold) doc[f.path] = f.content;
                haveDocument = true;
            }
            if (!plan && !edited) { toDocument(json, withoutBlocks, blocks); haveDocument = true; }   // not even a plan: repair the raw text
        }
        if (!haveDocument) {   // nothing to edit (no JSON at all, or cut off): the request is asked again with the reasons
            std::string again = user + "\n\nAn earlier reply was refused for these reasons; write the COMPLETE plan again, fixing them:\n";
            for (const auto& p : problems) again += "- " + p + "\n";
            messages = {{"system", systemPrompt}, {"user", again}};
        }
        if (!onlyReads && !asked.empty()) answerReads(doc);   // reads sent beside edits: answered from the document as it now is
        // The document is kept on disk, every turn: the planner can be resumed from it, and a reader sees what each repair changed.
        for (const auto& [path, text] : doc) writeFile(dir / "planner" / "doc" / ("turn-" + std::to_string(turn)) / path, text);
        if (!problems.empty()) {
            std::string joined;
            for (const auto& p : problems) joined += (joined.empty() ? "" : "; ") + p;
            agent::recordRefusalInStore(runStore.get(), storeDir, docName, "planner", "", 1, callId, "plan-refused", joined, reply->content);
        }
        lastProblems = problems;
        kindByTurn.push_back(edited ? "edit" : json.empty() ? "unreadable" : "plan");
        problemsByTurn.push_back(problems);
        std::fprintf(stderr, "llm-planner: turn %d refused: %zu problem(s); first: %s\n", turn, problems.size(), problems.front().substr(0, 200).c_str());
    }
    if (!bestPlanJson.empty()) {   // valid plans exist but none reached the bar: the best one stands, and the record says the bar was not met
        if (!writeFile(dir / "plan.json", bestPlanJson)) return 1;
        lintText = bestLintText;
        lastSpeedup = bestSpeedup;
        record(true, static_cast<int>(problemsByTurn.size()));
        std::printf("%s", lintText.c_str());
        std::printf("planned with the BAR NOT MET: best expected speedup %.2fx, bar %.2fx, after %zu turn(s)\n", bestSpeedup, bar, problemsByTurn.size());
        return 0;
    }
    record(false, static_cast<int>(problemsByTurn.size()));
    std::fprintf(stderr, "llm-planner: no valid plan in %zu turn(s)\n", problemsByTurn.size());
    return 1;
}

}  // namespace sub0squad
