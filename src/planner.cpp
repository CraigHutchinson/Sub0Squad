#include "sub0squad/design.hpp"
#include "sub0squad/planner.hpp"

#include "agent_impl.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/stance.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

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
    return kitPlanningIndex(kits, request) +
           "\nTo inspect a kit before choosing it, send ONLY one or more catalogue READ lines. The next call shows the results. "
           "Read the chosen kit's detail before planning its scaffold, tests and limitations if its detail is absent above.\n"
           "=== READ: kit-catalogue SYMBOL show web/app@1 ===\n"
           "=== READ: kit-catalogue SYMBOL list target=browser;theme=SVG;query=inline svg ===\n"
           "For part of a long detail use === READ: kit-catalogue/web/app@1 LINES 1-20 ===.\n"
           "To list kits use === READ: kit-catalogue === and add page=2 to list for the next page. List filters are optional and intersect. Filter names are task, theme, target, runner and query.\n\n";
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
    for (;;) {
        const auto open = reply.find("=== FILE: ", at);
        if (open == std::string::npos) { rest += reply.substr(at); break; }
        rest += reply.substr(at, open - at);
        const auto nameEnd = reply.find(" ===", open + 10);
        const auto bodyStart = nameEnd == std::string::npos ? std::string::npos : reply.find('\n', nameEnd);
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
    std::string s;
    s += "You are the PLANNING LEAD of a small software squad. Think about WHAT to build and how to split it, and write the plan in plain prose. Do NOT write JSON, code or file contents: a formatter turns your prose into the exact plan form afterwards, and a different worker writes each file.\n\n";
    if (discoveryRequest.empty()) s += "Project kinds the squad can build (name the one that fits, or the one the request names):\n" + projects + "\n";
    else s += plannerKitIndex(kits, discoveryRequest);
    s += "Write these parts, with these headings, in as much detail as the work needs (leave out only repetition and filler):\n";
    s += "Plan the full scope and ambition of the request on reusable foundations (modules another project could lift out); never settle for something smaller or plainer than asked.\n";
    s += "PROJECT: a short name and the kind.\n";
    s += "SPLIT: why this split. The work is test-first: for each independent deliverable (a library; a command-line program that uses it) a TESTER item writes tests from the contract, then a DEVELOPER item implements it and is graded by those tests. As many items as the work really divides into, each with one purpose.\n";
    s += "For each item: ITEM <id> (tester or developer): its goal in one sentence; the file it writes (tests/NAME... or src/NAME...); the items it depends on.\n";
    s += "INTERFACE: the project's header in words (the names, parameter and result types, and how an error is reported) and which source files need a stub.\n";
    s += "CONTRACT, per deliverable: exact behaviour in prose, nothing left open (names, types, errors, argument order of anything a test calls).\n";
    s += "EXAMPLES, per deliverable: at least 4 lines of the form `input = exact result`, worked out CAREFULLY (both the tests and the code are checked against them).\n";
    s += "ACCEPTANCE, per item: the observable checks that say it is done.\n";
    if (slots == 1) s += "\nTHE ENGINE runs one request at a time, so items run one after another: do not split work only to create parallelism, and never pad with invented parts.\n";
    else if (slots > 0) s += "\nTHE ENGINE runs " + std::to_string(slots) + " requests at once. Items take unknown, different times, so plan for more independent items than slots when the work really is independent (never pad with invented parts), so a slot that frees finds work waiting.\n";
    return s;
}

std::string plannerSystemPrompt(int slots, const std::string& stance, const KitCatalogue& kits, std::string_view discoveryRequest)
{
    std::string s;
    if (stance == "specialist")
        s += "You are the PLANNER of this project: a dedicated, specialised assignment. You turn a request into a plan the squad can build and verify. Every item you write "
             "becomes a dedicated, specialised assignment for one worker, who owns it, is the expert for it, and may contest your contract, examples or tests with evidence. "
             "The workers are small local models and each sees ONLY its own work card, so every card must be exact and self-sufficient: what the piece is for (one "
             "line of why in the context), its exact interface, and the worked facts it is checked against. ";
    else
        s += "You are the PLANNER of a small software squad. You turn a request into a plan the squad can build and verify. The workers are small local models: each sees ONLY its own work card, so every card must be exact and complete. ";
    if (!discoveryRequest.empty()) s += "After any catalogue lookup, ";
    s += discoveryRequest.empty() ? "Reply" : "reply";
    s += " with ONE JSON object in `plan-3` form, then the scaffold file blocks described below, and nothing else (no markdown fences, no commentary).\n\n";
    if (discoveryRequest.empty()) {
        s += "KITS (set \"kit\" to the id of the one that fits the request; if the request names a platform, use it):\n";
        for (const KitManifest& kit : kits.all()) s += describeKit(kit);
        s += "\n";
    } else s += plannerKitIndex(kits, discoveryRequest);
    s += "THE FORM (angle brackets are placeholders):\n";
    s += "{\"schema\":\"plan-3\",\"task\":\"<the request>\",\"kit\":\"<kit id>\",\"project\":\"<short-name>\",\"reasons\":[\"<why this split>\"],\n";
    s += " \"limitations\":[{\"need\":\"<part of the request>\",\"missing\":\"<what the kit lacks>\",\"proposal\":\"<what would handle it>\",\"blocking\":true,\"kit\":\"<kit id>\",\"wants\":\"<a kit that would have it, or empty>\"}],\n";
    s += " \"items\":[{\"id\":\"test-<area>\",\"title\":\"..\",\"persona\":\"tester\",\"goal\":\"one sentence\",\"files\":[\"tests/<area><test suffix>\"],\"deps\":[],\"complexity\":2,\n";
    s += "   \"card\":{\"context\":\"1-2 sentences\",\"contract\":\"the exact interface and behaviour\",\"acceptance\":[\"observable checks\"],\"include\":[],\"notes\":[],\"examples\":[\"<input> = <exact result>\"]},\n";
    s += "   \"gate\":{\"tests\":[\"tests/<area><test suffix>\"],\"minTests\":5}},\n";
    s += "  {\"id\":\"dev-<area>\",\"title\":\"..\",\"persona\":\"developer\",\"goal\":\"one sentence\",\"files\":[\"src/<file>\"],\"deps\":[\"test-<area>\"],\"complexity\":3,\n";
    s += "   \"card\":{\"context\":\"..\",\"contract\":\"..\",\"acceptance\":[\"every test in the tester's file passes\"],\"include\":[\"tests/<area><test suffix>\"],\"notes\":[],\"examples\":[\"<the same facts>\"]},\n";
    s += "   \"gate\":{\"tests\":[\"tests/<area><test suffix>\"],\"minTests\":5}}]}\n";
    s += "AFTER the JSON object, write each scaffold file the kit's plan must supply as a plain file block (NOT inside the JSON):\n=== FILE: <path> ===\n<the project's interface (declarations only), or a STUB: it defines every name the tests use, returns a neutral value, never throws>\n=== END FILE ===\n\n";
    if (slots > 0) {
        s += "THE ENGINE: it runs " + std::to_string(slots) + " requests at once, one per slot, and the goal is to keep every slot busy. Items take different, unknown amounts of time, so some finish early: a slot that frees must find a ready item waiting. ";
        if (slots == 1) s += "With one slot the items run one after another, so do not split work only to create parallelism, and never pad with invented parts. Each item must fit the context window.\n\n";
        else s += "Plan for MORE independent work than slots (about " + std::to_string(slots) + " items that can start at once when the work really is independent), never fewer; but never pad with invented parts. Each item must fit one slot's context window.\n\n";
    }
    s += "HARNESS LIMITS. Before splitting, check every part of the request against the chosen kit: can a worker build it, and can a test or check show it works? "
         "For each part where the answer is no, add an entry to \"limitations\" (leave the list empty when there is none). blocking is true when the part cannot be "
         "delivered as asked, or nothing would show whether it was; false when it is built but only partly checked. Never declare what the project type says is available and testable, and how good something looks or feels is not a blocking limit. NEVER drop, shrink, simplify or fake a requested "
         "part to make it fit, and never answer in prose: declare it, and still plan the rest of the request as asked. A blocking entry holds the run for the owner.\n\n";
    s += "AMBITION AND DESIGN. Plan the full scope, scale and grandeur of the request: a thorough, intricate, richly featured design. Build it on strong foundations: "
         "shared core modules with clear interfaces that the features are composed from. A simple solution is welcome for HOW a part works, never for WHAT is delivered: "
         "do not choose something smaller or plainer than asked, and give each feature enough depth to be worth using.\n";
    s += "REUSABLE WORK PACKAGES. Make every subsystem that another project could want (for example audio, windowing, input, rendering, storage) its own module and "
         "item pair: a self-contained contract, no names or assumptions from this project, everything it needs passed in. A separate worker builds it from that card alone, "
         "and it must be good enough to be lifted into a later project and refined there.\n\n";
    s += "RULES\n";
    s += "- Test-first. A tester item (persona \"tester\", no deps) writes the tests from the contract; a developer item depends on it, lists its test file in card.include and gate.tests, and is graded by tests it did not write. Testers write only under tests/; developers never write tests; no two items edit the same file.\n";
    s += "- The interface comes first. Supply what the kit's entry above says its plan must supply, as scaffold FILE blocks; never write a file the kit itself supplies (tests/helpers/ and its build files).\n";
    s += "- Worked examples. card.examples (at least 3 on every tester and developer item; the same facts on both) are lines of the form `input = exact result`, worked out CAREFULLY by you: they are facts both the tests and the code are checked against, so a wrong example breaks the project. Prefer examples that exercise precedence, edge cases and errors, not only the easy case.\n";
    s += "- Be exact in the contract: names, parameter types, result types, how an error is reported, the order of arguments of anything a test calls. Anything the contract leaves open will be guessed differently by the tester and the developer.\n";
    s += "- Divide the work: as many items as it really divides into, each with one purpose, so that each is owned by one expert and its card says everything that expert needs. There is no limit on the number of items, and more small items with full detail are wanted over a few thin ones. Make ONE tester item and ONE developer item per independent deliverable (a module or library; a command-line program or a page that uses it): a word counter is a library item pair and a command-line app item pair. NEVER make items of a file's internal parts (a lexer, a parser, a \"misc\" item): the developer divides its own file into sections, and two items may not edit the same file.\n";
    s += "- A developer item that imports or loads another developer item's file (a page, a shell, a command-line program) lists that item in deps, so it is written with the module in front of it.\n";
    s += "- Detail over brevity: say everything a worker needs to do its item without guessing, and leave out only repetition and filler. Each worked example is one line. A reply that is cut off is refused. Test files are named tests/NAME followed by the test suffix of the kit.\n";
    s += "- Item ids are lowercase letters, digits, - and _, and say the role and area: test-NAME for a tester, dev-NAME for a developer. A work card is at most about " + std::to_string(Plan::kCardBudgetTokens) + " tokens; a longer one is refused, so divide its item rather than leave detail out.\n";
    s += "- Every gate is declarative (test files and minTests); a plan never contains commands. A tester's minTests is 3 up to the number of worked examples (a small model writes about one test per example, and a gate that asks for more can never pass).\n";
    return s;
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

int runLlmPlanner(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = arg(args, "workflow-dir");
    const std::string request = arg(args, "request");
    const int maxTurns = std::atoi(arg(args, "max-turns", "4").c_str());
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
    const std::string stance = arg(args, "stance", "baseline");   // stance.hpp: an arm of docs/EXPERIMENTS.md E1 for the planner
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
    if (storeEnabled()) runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, "planner"), docName, "planner");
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
    // Two disciplines, two steps (docs/CLEAN_SLATE.md section 8): the planning lead writes the plan in PROSE, a formatter turns the prose into the plan form. The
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
    // A module design (--design, written by an earlier stage): the planner is told its leaves and the plan is held to them.
    std::optional<DesignProjection> design;
    if (std::find(args.begin(), args.end(), "--design") != args.end()) {
        auto projected = projectDesign(slurp(dir / "design.md"));
        if (!projected) { std::fprintf(stderr, "llm-planner: design.md: %s\n", projected.error().c_str()); return 1; }
        design = std::move(*projected);
        user += "\nThe module design is settled. Write a tester item and a developer item for EVERY module below, in this order, with ids test-<id> and dev-<id> where <id> is the module's name with each dot written as '-':\n";
        for (const auto& m : design->leaves) {
            user += "- " + m.id + (m.provides.empty() ? std::string{} : ": provides " + m.provides) + "\n";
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
    std::string lintText;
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
        w.endArray().kv("reads", static_cast<std::int64_t>(freeReads)).kvBool("readAllowanceSpent", readAllowanceSpent).kvBool("prose", !prose.empty()).kv("slots", static_cast<std::int64_t>(slots)).kv("minSpeedup", minSpeedup).kv("bar", bar).kv("speedup", lastSpeedup).kvBool("barMet", barMet).kv("lint", lintText).endObject();
        writeFile(dir / "planner.json", w.take() + "\n");
    };

    // The plan as a DOCUMENT (docs/BACKLOG.md "Repairs as edits"): once a first reply exists, a repair is a few edits to it, not a second plan. The document is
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
            fix += "\nFix exactly these problems with the SMALLEST edits; do not rewrite what is right. A missing bracket is an insert at that line. A new file (for example a header) is a === FILE: path === block.\n\n" + documentView(lastProblems) + "\n" + agent::kEditSyntax + "\n";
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
            else if (json.empty()) problems.push_back("the reply holds no JSON object: reply with ONE plan-3 JSON object and nothing else");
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
                    ? ". Check the JSON: every string on ONE line with no double quote inside it (use single quotes), commas between all fields and items, 'reasons' is a list of short sentences only, and every item (id, title, persona, goal, files, deps, complexity, card, gate) goes inside the 'items' list" : ""));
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
                if (problems.empty())
                    if (const std::string bad = scaffoldProblems(*plan); !bad.empty()) problems.push_back(bad);
                PlanLint barLint;
                if (problems.empty()) {
                    barLint = lintPlan(*plan, 5.0, slots);
                    lastSpeedup = barLint.expectedSpeedup;
                    if (bar > 0 && barLint.expectedSpeedup + 1e-9 < bar) {
                        if (barLint.expectedSpeedup > bestSpeedup) { bestSpeedup = barLint.expectedSpeedup; bestPlanJson = plan->toJson(); bestLintText = barLint.toText(); }
                        char num[400];
                        std::snprintf(num, sizeof num, "the plan is valid but too serial: its expected speedup on %d slots is %.2fx and the bar is %.2fx (at most %d items can be ready at once; no schedule can beat %.2fx)", slots, barLint.expectedSpeedup, bar, barLint.maxWidth, barLint.boundSpeedup);
                        std::string why = num;
                        why += ". Raise it by splitting the work into more INDEPENDENT deliverables: modules that share no files and depend on nothing but their own tester item, each with its own tester item and developer item, so that several items can start at once and a slot that frees finds work waiting. Do not pad with invented parts; do not split one file's internals into items. Keep every card complete";
                        problems.push_back(why);
                        std::fprintf(stderr, "llm-planner: turn %d: valid, but %.2fx is below the %.2fx bar\n", turn, barLint.expectedSpeedup, bar);
                    }
                }
                if (problems.empty()) {
                    problemsByTurn.push_back({});
                    kindByTurn.push_back(edited ? "edit" : "plan");
                    barMet = true;
                    const PlanLint& lint = barLint;
                    lintText = lint.toText();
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
