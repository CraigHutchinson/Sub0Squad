#include "sub0squad/triage.hpp"

#include "json_util.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/plan.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string_view>

namespace sub0squad {

namespace {
bool has(const std::string& text, std::initializer_list<const char*> words)
{
    for (const char* w : words) if (text.find(w) != std::string::npos) return true;
    return false;
}
// A blueprint builds exactly one thing, so it takes a request FOR that thing and no other: every word is the thing, a platform or filler. A request that
// only MENTIONS a calculator (an operating system with one among its apps) goes to a planner: a needless plan costs a call, the wrong project costs the run.
bool asksOnlyForCalculator(const std::string& lowercase)
{
    static constexpr std::string_view known[] = {"a", "an", "the", "please", "me", "my", "write", "build", "make", "create", "implement", "develop", "simple",
        "basic", "small", "scientific", "calculator", "calc", "app", "application", "program", "project", "tool", "as", "in", "for", "with", "using", "to",
        "web", "page", "webpage", "website", "browser", "html", "javascript", "js", "css", "frontend", "native", "c++", "cpp", "python", "py", "command", "line",
        "command-line", "cli", "console", "terminal"};
    bool calculator = false;
    std::string word;
    for (std::size_t i = 0; i <= lowercase.size(); ++i) {
        const char c = i < lowercase.size() ? lowercase[i] : ' ';
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '+' || c == '-' || (static_cast<unsigned char>(c) & 0x80)) { word += c; continue; }
        if (word.empty()) continue;
        if (std::find(std::begin(known), std::end(known), word) == std::end(known)) return false;
        calculator = calculator || word == "calculator" || word == "calc";
        word.clear();
    }
    return calculator;
}
/// How many of the kit's request words the request uses.
std::size_t wordsUsed(const KitManifest& kit, const std::string& lowercase)
{
    return static_cast<std::size_t>(std::ranges::count_if(kit.requestWords, [&](const std::string& word) { return lowercase.contains(word); }));
}

/// The kit with no project harness that the request names more plainly than any kit that has one; nullptr when there is none.
const KitManifest* plainlyNamed(const KitCatalogue& kits, const std::string& lowercase)
{
    const KitManifest* best = nullptr;
    std::size_t most = 0, mostWithHarness = 0;
    for (const KitManifest& kit : kits.all()) {
        const std::size_t used = wordsUsed(kit, lowercase);
        if (!legacyHarnessForKit(kit.id.str()).empty()) mostWithHarness = std::max(mostWithHarness, used);
        else if (used > most) { most = used; best = &kit; }
    }
    return most > mostWithHarness ? best : nullptr;
}
}  // namespace

bool isKnownTask(const std::string& t) { return findFixture(t) != nullptr; }

std::string TriageResult::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "triage-1").kv("projectType", projectType).kv("blueprint", blueprint).kv("complexity", complexity).kvBool("split", split);
    w.key("personas").beginArray();
    for (const auto& p : personas) w.str(p);
    w.endArray().kv("architect", architect).kv("cardBudgetTokens", cardBudgetTokens).key("reasons").beginArray();
    for (const auto& r : reasons) w.str(r);
    w.endArray().endObject();
    return w.take();
}

TriageResult triage(const std::string& original, const KitCatalogue& kits)
{
    std::string t = original;
    for (auto& c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    TriageResult r;
    const auto claims = [&](const char* id) { const KitManifest* kit = builtinKits().find(id); return kit && wordsUsed(*kit, t) > 0; };
    // A request worded for a browser is a web project even when it also says "command line" or "python".
    const bool browserWorded = has(t, {"html", "browser", "website", "web page", "javascript", "frontend"});
    const bool native = claims("cpp/app@1") && !browserWorded;
    const bool python = claims("py/app@1") && !browserWorded;
    const bool web = !native && !python && claims("web/app@1");
    const bool calc = asksOnlyForCalculator(t);
    r.projectType = python ? "py-unittest" : native ? "cpp-cmake" : web ? "web-static" : calc ? "cpp-cmake" : "unknown";
    r.reasons.push_back(python ? "mentions Python: py-unittest project harness (standard library, unittest, a TAP runner, a text-frame capture)" : native ? "mentions a native or command-line program: cpp-cmake project harness (CMake, sanitizers, test executables, a text-frame capture)" : web ? "mentions a web page or browser: web-static project harness (static server, node test runner, fake DOM)" : calc ? "a calculator with no web wording: header-only C++ sandbox project" : "no known project type in the task text");
    const KitManifest* other = calc ? nullptr : plainlyNamed(kits, t);
    if (other) {
        r.projectType = other->id.str();
        r.reasons.back() = "the request uses the words of the kit " + other->id.str() + ": " + other->description;
    }
    int c = 1 + static_cast<int>(std::count(t.begin(), t.end(), ' ') / 12);
    for (const char* feature : {"scientific", "matrix", "plot", "graph", "units", "history", "database", "login", "network", "multi", "mobile"}) if (t.find(feature) != std::string::npos) ++c;
    r.complexity = std::min(5, std::max(1, c));
    if (calc && python) { r.blueprint = "calculator-py"; r.personas = {"tester", "developer"}; r.split = true; }
    else if (calc && native) { r.blueprint = "calculator-cpp"; r.personas = {"tester", "developer"}; r.split = true; }
    else if (calc && web) { r.blueprint = "calculator-web"; r.personas = {"tester", "developer"}; r.split = true; }
    else if (calc) { r.blueprint = "calculator-cpp"; r.personas = {"tester", "developer"}; r.split = true; r.platformAssumed = true; }   // no platform named: the native one
    if (!r.blueprint.empty()) {
        r.architect = "not needed";
        r.reasons.push_back("a known blueprint ('" + r.blueprint + "') covers this task: no architect, no project manager, no frontier");
        r.reasons.push_back(r.split ? "blueprint splits the work into independent items" : "blueprint is a single item: splitting would cost more than it saves");
    } else {
        r.architect = "deferred";
        r.personas = {"tester", "developer"};
        r.split = true;
        r.reasons.push_back("no blueprint: an architect must write the plan; DEFERRED as a file handoff (needs-plan.md), nothing is sent anywhere");
    }
    return r;
}

std::string needsPlanPacket(const std::string& taskText, const TriageResult& t, const std::string& workflowId, const KitCatalogue* kits)
{
    std::string s;
    s += "# Plan needed for workflow " + workflowId + "\n\n";
    s += "You are asked to act as the **architect** (a frontier model or a person). Triage found no blueprint for this task, so the squad needs a plan.\n";
    s += std::string{"Answer with ONE file in `"} + (kits ? "plan-3" : "plan-2") + "` JSON and supply it with `sub0squad project plan " + workflowId + " --file plan.json`.\n\n";
    s += "## Task\n\n" + taskText + "\n\n## Triage\n\n```json\n" + t.toJson() + "\n```\n\n";
    s += "## What the squad can do\n\n- Personas: `tester` (writes only under tests/), `developer` (writes implementation files, never tests).\n";
    if (kits) {
        s += "- Kits (name the one that fits the project in \"kit\"):\n";
        for (const KitManifest& kit : kits->all()) s += describeKit(kit);
        s += "- Gates are declarative: `{ \"tests\": [...], \"minTests\": N }`; a test file ends in its kit's test suffix, and a tester's tests must fail against the stubs. A plan never contains commands.\n";
        s += "- Workers are SMALL local models: keep every item tiny (one to three files), test-first (a tester item with no dependencies, then the developer item that depends on it and `include`s the test file).\n\n";
        s += "## plan-3 syntax\n\n```json\n{ \"schema\": \"plan-3\", \"task\": \"...\", \"kit\": \"<kit id>\", \"project\": \"name\", \"reasons\": [\"why this split\"],\n";
        s += "  \"items\": [ { \"id\": \"short-id\", \"title\": \"...\", \"persona\": \"tester|developer\", \"goal\": \"one sentence\", \"files\": [\"relative/paths\"], \"deps\": [\"ids\"], \"complexity\": 1,\n";
        s += "    \"card\": { \"context\": \"1-2 sentences\", \"contract\": \"the interface, exact\", \"acceptance\": [\"observable checks\"], \"include\": [\"files from dependencies to inline\"], \"notes\": [] },\n";
        s += "    \"gate\": { \"tests\": [\"tests/<area><test suffix>\"], \"minTests\": 6 } } ] }\n```\n\n";
    } else {
        s += "- Project harness `web-static` (the only one today): " + builtinKit("web/app@1").brief + "\n";
        s += "- Gates are declarative: `{ \"kind\": \"node-test\", \"tests\": [...], \"minTests\": N, \"mustFailOnStub\": bool }`. A plan never contains commands.\n";
        s += "- Workers are SMALL local models: keep every item tiny (one to three files), test-first (a tester item with no dependencies, then the developer item that depends on it and `include`s the test file).\n\n";
        s += "## plan-2 syntax\n\n```json\n{ \"schema\": \"plan-2\", \"task\": \"...\", \"harness\": \"web-static\", \"project\": \"name\", \"reasons\": [\"why this split\"],\n";
        s += "  \"items\": [ { \"id\": \"short-id\", \"title\": \"...\", \"persona\": \"tester|developer\", \"goal\": \"one sentence\", \"files\": [\"relative/paths\"], \"deps\": [\"ids\"], \"complexity\": 1,\n";
        s += "    \"card\": { \"context\": \"1-2 sentences\", \"contract\": \"the interface, exact\", \"acceptance\": [\"observable checks\"], \"include\": [\"files from dependencies to inline\"], \"notes\": [] },\n";
        s += "    \"gate\": { \"kind\": \"node-test\", \"tests\": [\"tests/x.test.mjs\"], \"minTests\": 6, \"mustFailOnStub\": true } } ] }\n```\n\n";
    }
    s += "## Rules the daemon enforces\n\n- Item ids are `[a-z0-9_-]` and say role and area: `test-NAME` (tester), `dev-NAME` (developer), `int-NAME` (integrator); dependencies exist and are acyclic; editable files are disjoint, relative, no `..`.\n";
    s += "- Each work card must be at most about " + std::to_string(t.cardBudgetTokens) + " tokens (length/4): that is the context a small model receives. Be exact and brief.\n";
    s += std::string{"- The tester gate requires most tests to FAIL against the "} + (kits ? "kit's" : "harness") + " stubs, so tests must really exercise the contract.\n";
    return s;
}

}  // namespace sub0squad
