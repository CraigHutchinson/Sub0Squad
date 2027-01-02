#include "sub0squad/triage.hpp"
#include "sub0squad/verdict.hpp"

#include "json_util.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <sstream>
#include <cctype>
#include <iterator>
#include <string_view>

namespace sub0squad {

namespace {
/// Whether `text` uses `word` as a word of its own (or a phrase as words of their own): `pip` is not in "pipeline", nor `web` in "cobweb".
bool names(const std::string& text, std::string_view word)
{
    const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
        const std::size_t end = at + word.size();
        std::size_t after = end;
        if (after < text.size() && text[after] == 's') ++after;   // the plural is the word
        if ((at == 0 || !letter(text[at - 1])) && (after >= text.size() || !letter(text[after]))) return true;
    }
    return false;
}
bool has(const std::string& text, std::initializer_list<const char*> words)
{
    return std::ranges::any_of(words, [&](const char* w) { return names(text, w); });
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
    return static_cast<std::size_t>(std::ranges::count_if(kit.requestWords, [&](const std::string& word) { return names(lowercase, word); }));
}

/// How many of `kit`'s request words `lowercase` uses that are not already in `base`.
std::size_t distinctiveWordsUsed(const KitManifest& kit, const KitManifest& base, const std::string& lowercase)
{
    return static_cast<std::size_t>(std::ranges::count_if(kit.requestWords, [&](const std::string& word) {
        return names(lowercase, word) && std::ranges::find(base.requestWords, word) == base.requestWords.end();
    }));
}

/// Whether `kit` is one of the three the platform wording above already sorts.
bool isPlatformKit(const KitManifest& kit) { const std::string id = kit.id.str(); return id == "web/app@1" || id == "cpp/app@1" || id == "py/app@1"; }

/// The other kit that the request names more plainly than any platform kit, or a specialized kit in `basePlatform`'s own family when the request uses at least
/// one of its distinctive words; nullptr when there is none. `language` is the family of the language the request names (`py`, `web`; empty: none that rules
/// another out): a Python program with a window is no request for a kit of C++.
const KitManifest* plainlyNamed(const KitCatalogue& kits, const std::string& lowercase, std::string_view language, const KitManifest* basePlatform)
{
    const bool asksForWebPage = has(lowercase, {"html", "browser", "website", "web page", "web app", "page", "game", "frontend"});
    const KitManifest* best = nullptr;
    const KitManifest* bestSameFamily = nullptr;
    const KitManifest* bestKitAuthor = nullptr;
    std::size_t most = 0, mostPlatform = 0, mostDistinctive = 0, bestSameFamilyUsed = 0, mostKitAuthor = 0;
    for (const KitManifest& kit : kits.all()) {
        const std::size_t used = wordsUsed(kit, lowercase);
        if (isPlatformKit(kit)) { mostPlatform = std::max(mostPlatform, used); continue; }
        if (kit.id.family == "kit") {
            if (used > mostKitAuthor) { mostKitAuthor = used; bestKitAuthor = &kit; }
            continue;
        }
        if (!language.empty() && kit.id.family != language && (kit.id.family == "cpp" || kit.id.family == "py" || kit.id.family == "web")) continue;
        if (kit.id.str() == "web/library@1" && asksForWebPage) continue;
        if (basePlatform && basePlatform->id.str() == "web/app@1" && kit.id.family == basePlatform->id.family) {
            const std::size_t distinctive = distinctiveWordsUsed(kit, *basePlatform, lowercase);
            if (distinctive > 0 && (distinctive > mostDistinctive || (distinctive == mostDistinctive && used > bestSameFamilyUsed))) {
                mostDistinctive = distinctive;
                bestSameFamilyUsed = used;
                bestSameFamily = &kit;
            }
            continue;
        }
        if (used > most) { most = used; best = &kit; }
    }
    if (bestKitAuthor) return bestKitAuthor;
    if (most > mostPlatform) return best;
    return bestSameFamily;
}
}  // namespace

bool isKnownTask(const std::string& t) { return findFixture(t) != nullptr; }

std::string kitOfDesign(std::string_view designBrief, const std::string& request, const KitCatalogue& kits)
{
    std::istringstream lines{std::string{designBrief}};
    for (std::string line; std::getline(lines, line);) {
        const auto b = line.find_first_not_of(" \t`*-");
        if (b == std::string::npos) continue;
        line.erase(0, b);
        if (!line.starts_with("Kit:") && !line.starts_with("kit:")) continue;
        const std::string said = line.substr(4);
        const auto from = said.find_first_not_of(" \t`");
        if (from == std::string::npos) continue;
        const auto to = said.find_first_of(" \t\r\n`,;()", from);
        if (const std::string id = said.substr(from, to == std::string::npos ? std::string::npos : to - from); kits.find(id)) return id;
    }
    const TriageResult read = triage(request, kits);
    if (read.projectType != "unknown" && kits.find(read.projectType)) return read.projectType;
    if (kits.find("web/app@1")) return "web/app@1";
    return kits.all().empty() ? std::string{} : kits.all().front().id.str();
}

std::string kitBriefSection(const KitManifest& kit, bool chosen)
{
    return "\n" + renderPrompt("common/kit-brief", {{"kit", kit.id.str()}, {"suggested", !chosen}, {"brief", kitBrief(kit)}}) + "\n";
}

std::string TriageResult::toJson() const
{
    json::Writer w;
    w.beginObject().kv("schema", "triage-1").kv("projectType", projectType).kv("blueprint", blueprint).kv("complexity", complexity).kvBool("split", split);
    w.key("work").beginArray();
    for (const auto& p : work) w.str(p);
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
    r.projectType = python ? "py/app@1" : native ? "cpp/app@1" : web ? "web/app@1" : calc ? "cpp/app@1" : "unknown";
    r.reasons.push_back(python ? "mentions Python: the kit py/app@1 (standard library, unittest, a TAP runner, a text-frame capture)" : native ? "mentions a native or command-line program: the kit cpp/app@1 (CMake, sanitizers, test executables, a text-frame capture)" : web ? "mentions a web page or browser: the kit web/app@1 (static server, node test runner, fake DOM)" : calc ? "a calculator with no web wording: header-only C++ sandbox project" : "no known project type in the task text");
    const KitManifest* basePlatform = r.projectType == "unknown" ? nullptr : kits.find(r.projectType);
    const KitManifest* other = calc ? nullptr : plainlyNamed(kits, t, browserWorded || has(t, {"web"}) ? "web" : python ? "py" : "", basePlatform);
    if (other) {
        r.projectType = other->id.str();
        r.reasons.back() = "the request uses the words of the kit " + other->id.str() + ": " + other->description;
    }
    int c = 1 + static_cast<int>(std::count(t.begin(), t.end(), ' ') / 12);
    for (const char* feature : {"scientific", "matrix", "plot", "graph", "units", "history", "database", "login", "network", "multi", "mobile"}) if (t.find(feature) != std::string::npos) ++c;
    r.complexity = std::min(5, std::max(1, c));
    if (calc && python) { r.blueprint = "calculator-py"; r.work = {"tests", "code"}; r.split = true; }
    else if (calc && native) { r.blueprint = "calculator-cpp"; r.work = {"tests", "code"}; r.split = true; }
    else if (calc && web) { r.blueprint = "calculator-web"; r.work = {"tests", "code"}; r.split = true; }
    else if (calc) { r.blueprint = "calculator-cpp"; r.work = {"tests", "code"}; r.split = true; r.platformAssumed = true; }   // no platform named: the native one
    if (!r.blueprint.empty()) {
        r.architect = "not needed";
        r.reasons.push_back("a known blueprint ('" + r.blueprint + "') covers this task: no architect, no project manager, no frontier");
        r.reasons.push_back(r.split ? "blueprint splits the work into independent items" : "blueprint is a single item: splitting would cost more than it saves");
    } else {
        r.architect = "deferred";
        r.work = {"tests", "code"};
        r.split = true;
        r.reasons.push_back("no blueprint: an architect must write the plan; DEFERRED as a file handoff (needs-plan.md), nothing is sent anywhere");
    }
    return r;
}

std::string needsPlanPacket(const std::string& taskText, const TriageResult& t, const std::string& workflowId, const KitCatalogue& kits)
{
    return renderPrompt("triage/needs-plan", {{"workflowId", workflowId}, {"task", taskText}, {"triage", t.toJson()}, {"kitIndex", kitPlanningIndex(kits, taskText)},
                                              {"cardBudget", std::to_string(t.cardBudgetTokens)}});
}

}  // namespace sub0squad
