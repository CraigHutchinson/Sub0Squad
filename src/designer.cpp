#include "job_args.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/designer.hpp"

#include "sub0squad/design.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/run_store.hpp"
#include "agent_impl.hpp"
#include "model_calls.hpp"
#include "file_util.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <map>
#include <set>
#include <sstream>
#include <utility>
#include <print>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;


struct Section
{
    std::string id, text, provides, split, covers;
    std::vector<std::string> observable, needs;
    int size = 0;
};

std::string leafNameOf(const std::string& id)
{
    const auto dot = id.rfind('.');
    return dot == std::string::npos ? id : id.substr(dot + 1);
}

/// Everything wrong with the children as a set: a heading a level too deep, a sibling duplicate, a need nothing answers, a loop of needs. Empty: nothing.
/// All of it at once, with the names that would be right: a division has one retry, so a fault it is not told of is the end of the run (calc-haiku-full-3:
/// eight modules missing, one named on each of the two tries).
std::vector<std::string> slipsIn(const std::string& reply, const Section& parent, const std::vector<Section>& children, const std::set<std::string>& known)
{
    std::vector<std::string> slips;
    for (std::size_t at = 0; (at = reply.find("## " + parent.id + ".", at)) != std::string::npos; ++at) {
        const std::string id = reply.substr(at + 3, reply.find_first_of(" \r\n", at + 3) - at - 3);
        if (const std::string leaf = leafNameOf(id); leaf == "test" || leaf == "tests") continue;   // test code at any depth is no module: left out, not refused
        if (id.find('.', parent.id.size() + 1) != std::string::npos)
            slips.push_back(id + " is not a child of " + parent.id + ": every id is exactly one level below it (" + parent.id + ".<name>, no further dots)");
    }
    for (const auto& c : children) {
        const std::string shortName = leafNameOf(c.id);
        for (const auto& need : parent.needs) {
            if (leafNameOf(need) == shortName)
                slips.push_back(c.id + " duplicates existing module '" + need + "' that " + parent.id + " already needs: call " + need + " via Needs instead of recreating it as a child");
        }
        // The same name under another parent is the same concern twice (calc-14: app.theme and app.page.theme), and two owners never agree in review.
        for (const auto& other : known)
            if (other != c.id && other != parent.id && leafNameOf(other) == shortName && !parent.id.starts_with(other + ".") && std::ranges::find(parent.needs, other) == parent.needs.end())
                slips.push_back(c.id + " and the existing module '" + other + "' are one concern named twice: name " + other + " in the Needs line of the part that uses it, and create no second one");
    }
    std::map<std::string, const Section*> siblings;
    for (const auto& c : children) siblings[c.id] = &c;
    std::map<std::string, std::string> missing;   // a needed module that is not there, and who needs it
    for (const auto& c : children)
        for (const auto& n : c.needs)
            if (!siblings.contains(n) && !known.contains(n)) missing[n] += (missing[n].empty() ? "" : ", ") + c.id;
    if (!missing.empty()) {
        std::string there;
        for (const auto& [id, c] : siblings) there += (there.empty() ? "" : ", ") + id;
        for (const auto& id : known)
            if (id != "app" && !siblings.contains(id)) there += (there.empty() ? "" : ", ") + id;
        for (const auto& [id, by] : missing) slips.push_back(by + (by.contains(',') ? " need " : " needs ") + id + ", which is no module");
        slips.back() += ". The modules are: " + there + ". Write the section of each that is missing, or take its id out of the Needs line";
    }
    std::set<std::string> clear;
    while (clear.size() < siblings.size()) {
        const std::size_t before = clear.size();
        for (const auto& [id, c] : siblings)
            if (std::ranges::all_of(c->needs, [&](const std::string& n) { return !siblings.contains(n) || clear.contains(n); })) clear.insert(id);
        if (clear.size() == before) {
            std::string stuck;
            for (const auto& [id, c] : siblings)
                if (!clear.contains(id)) stuck += (stuck.empty() ? "" : ", ") + id;
            slips.push_back("these modules need each other in a loop: " + stuck + ". Needs names only what a module calls");
            break;
        }
    }
    return slips;
}

constexpr const char* kSortClauses = R"(
First sort the request's clauses. A clause that binds the whole deliverable (how it is delivered, the stack, the target browser, the licence) is not a module:
write it before the first section as one line each, with ONE kind (delivery, stack, target or licence) and the request's own words, for example:
Directive: delivery - "the words of the request"
Everything a person can check as behaviour goes down into the modules.)";

std::string lowered(std::string_view text)
{
    std::string out;
    for (const char c : text) {
        const char l = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (l != ' ' && l != '\n' && l != '\r' && l != '\t') out += l;
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    return out;
}

/// The `Directive:` lines of a reply, without the key.
std::vector<std::string> directivesIn(const std::string& reply)
{
    std::vector<std::string> out;
    for (std::size_t start = 0; start < reply.size();) {
        const auto end = std::min(reply.find('\n', start), reply.size());
        std::string line = reply.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.starts_with("Directive:")) out.push_back(line.substr(std::min(line.size(), line.find_first_not_of(' ', 10))));
    }
    return out;
}

std::string quoteOf(const std::string& directive)
{
    const auto open = directive.find('"'), close = directive.rfind('"');
    return open == std::string::npos || close <= open ? std::string{} : directive.substr(open + 1, close - open - 1);
}

/// Whether a reason for not dividing only restates a directive: it holds two meaningful words of the quoted clause in a row, or names the one-file delivery.
bool citesDirective(const std::string& reason, const std::vector<std::string>& directives)
{
    const std::string r = lowered(reason);
    for (const auto& d : directives) {
        std::istringstream words(lowered(quoteOf(d)));
        for (std::string before, w; words >> w; before = w)
            if (before.size() >= 4 && w.size() >= 4 && r.find(before + " " + w) != std::string::npos) return true;   // "a single" says nothing
        if (d.starts_with("delivery"))
            for (const char* said : {"single file", "single-file", "single script", "single-script", "one script", "single page", "single html"})
                if (r.find(said) != std::string::npos) return true;
    }
    return false;
}

constexpr const char* kCore = R"(
Name the shared core first: a section `## app.core` whose Provides are the interfaces the features use (events, windows, loop, input, storage, drawing).
A function is offered by one module only: what two modules need belongs in their parent's core. The core never needs a feature.
If nothing at all is shared, write `## app.core` with `Split: write - no shared service` and why.)";

/// Everything the core rules refuse in the children of `parent`; empty: nothing.
std::vector<std::string> coreSlips(const std::string& parent, const std::vector<Section>& children)
{
    std::vector<std::string> slips;
    const std::string core = parent + ".core";
    const Section* kernel = nullptr;
    for (const auto& c : children)
        if (c.id == core) kernel = &c;
    if (parent == "app" && (!kernel || (kernel->provides.empty() && kernel->split.find("no shared service") == std::string::npos)))
        slips.push_back("there is no `## app.core` section with a Provides line: name the shared interfaces first, or say `Split: write - no shared service`");
    std::map<std::string, std::string> offered;
    for (const auto& c : children) {
        const std::string& p = c.provides;
        for (std::size_t i = 1; i < p.size(); ++i) {
            if (p[i] != '(') continue;
            std::size_t from = i;
            while (from > 0 && (std::isalnum(static_cast<unsigned char>(p[from - 1])) || p[from - 1] == '_' || p[from - 1] == '.')) --from;
            if (from == i) continue;
            const std::string name = p.substr(from, i - from);
            const auto [at, fresh] = offered.emplace(name, c.id);
            if (!fresh && at->second != c.id)
                slips.push_back(name + " is provided by both " + at->second + " and " + c.id + ": offer it once, from " + core);
        }
    }
    if (kernel)
        for (const auto& need : kernel->needs)
            for (const auto& c : children)
                if (c.id == need && c.id != core) slips.push_back(core + " needs " + need + ": the core never needs a feature");
    return slips;
}

/// The `## id` sections of a reply that are direct children of `parent`; anything else is chatter.
std::vector<Section> childrenIn(const std::string& reply, const std::string& parent)
{
    std::vector<Section> out;
    bool inside = false;
    for (std::size_t start = 0; start < reply.size();) {
        const auto end = std::min(reply.find('\n', start), reply.size());
        std::string line = reply.substr(start, end - start);
        start = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.starts_with("## ")) {
            const std::string id = line.substr(3);
            inside = id.starts_with(parent + ".") && id.find('.', parent.size() + 1) == std::string::npos && id.find(' ') == std::string::npos;
            if (inside) out.push_back({.id = id, .text = line + "\n", .provides = {}, .split = {}, .covers = {}, .observable = {}, .needs = {}, .size = 0});
            continue;
        }
        if (!inside || line.starts_with("```") || line.starts_with("Directive:")) continue;   // a directive is the root's alone
        Section& s = out.back();
        const auto value = [&](std::string_view key) { return line.substr(std::min(line.size(), line.find_first_not_of(' ', key.size()))); };
        // A Needs line keeps only module ids: a model writes "(none)" or a note there. The section's text is what design.md holds, so it is cleaned too.
        if (line.starts_with("Needs:")) {
            std::string list = value("Needs:");
            std::ranges::replace(list, ',', ' ');
            std::istringstream words(list);
            std::string kept;
            for (std::string w; words >> w;) {
                while (!w.empty() && (w.back() == '.' || w.back() == ';' || w.back() == '`')) w.pop_back();
                if (!w.empty() && w.front() == '`') w.erase(0, 1);
                if (!w.starts_with("app.")) continue;
                s.needs.push_back(w);
                kept += (kept.empty() ? "" : ", ") + w;
            }
            if (!kept.empty()) s.text += "Needs: " + kept + "\n";
            continue;
        }
        s.text += line + "\n";
        if (line.starts_with("Provides:")) s.provides = value("Provides:");
        else if (line.starts_with("Observable:")) s.observable.push_back(value("Observable:"));
        else if (line.starts_with("Split:")) s.split = value("Split:");
        else if (line.starts_with("Covers:")) s.covers = value("Covers:");
        else if (line.starts_with("Size:")) s.size = std::atoi(value("Size:").c_str());
    }
    return out;
}

}  // namespace

static int llmDesigner(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string request = jobArg(args, "request");
    if (dir.empty() || request.empty()) { std::println(stderr, "llm-designer: --workflow-dir and --request are required"); return 64; }
    auto engine = EngineProfile::parse(jobArg(args, "engine"));
    if (!engine) { std::println(stderr, "llm-designer: {}", engine.error()); return 64; }
    const DesignLimits limits;
    const bool sortClauses = std::ranges::find(args, "--directives") != args.end();
    std::vector<std::string> directives;
    const bool coreFirst = std::ranges::find(args, "--core") != args.end();
    const bool frameFirst = std::ranges::find(args, "--frame") != args.end();
    const ScopeLevel scope = scopeLevel(jobArg(args, "scope-level"));   // how far beyond the request this run may go
    const PromptValues scoped{{"scope", scope.wording}};
    const int ideationRounds = std::min(scope.ideationRounds, std::max(0, std::atoi(jobArg(args, "ideation-rounds", "0").c_str())));
    const int maxCalls = std::atoi(jobArg(args, "max-calls", "0").c_str());   // 0 = unlimited (no hardcoded scope cap)
    const int runCap = longReplyCap(std::atoi(jobArg(args, "max-tokens", "0").c_str()));
    const auto replyLimit = [&](const std::vector<ChatMessage>& messages) { return replyBudget(*engine, messages, runCap, 12000).tokens; };
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "3300").c_str());
    agent::ModelCalls model(dir, "designer");
    // A document the later steps build on: one cut off at its limit is not taken for a shorter one.
    const auto askWhole = [&](const std::vector<ChatMessage>& messages, const agent::ModelCall& call) {
        const int limit = replyLimit(messages);
        return wholeReply(model.ask(*engine, messages, call, limit, timeoutSec), limit);
    };
    const fs::path& storeDir = model.storeDir();
    RunStoreWriter* const runStore = model.store();

    Section root{.id = "app", .text = "## app\n" + request + "\nCheck: every clause of the request is met in the assembled project\n", .provides = {}, .split = "divide", .covers = {}, .observable = {}, .needs = {}, .size = 0};
    std::string design = root.text + "\n";
    std::deque<Section> toDivide{root};
    std::vector<std::string> deficiencies;
    std::set<std::string> known = baseModules(dir);   // a run on an existing product may call what is already built
    known.insert(root.id);
    int calls = 0;
    std::string vision, brief;
    // The one place every design role is told what the kit fixes: a role not told writes the page's module format and delivery itself, and every later role
    // must obey it or fight it (calc-haiku-full-1 and -3: classic scripts, because the page "opens from disk"). Until the brief names the kit, it is the
    // one the request suggests.
    const auto kitFacts = [&]() -> std::string {
        const KitManifest* kit = builtinKits().find(kitOfDesign(brief, request, builtinKits()));
        return kit ? kitBriefSection(*kit, !brief.empty()) : std::string{};
    };
    if (ideationRounds > 0) {
        std::string accumulated;
        std::string lastIdeationKey;
        for (int round = 1; round <= ideationRounds; ++round) {
            events::progress(calls, calls + ideationRounds - round + 2,
                             round == 1 ? "ideating feature axes (round 1)" : std::format("expanding ideation gaps & depth (round {})", round));
            ++calls;
            std::string ask = "# Request\n" + request + "\n" + kitFacts();
            if (round > 1) ask += "\n# Prior Brainstorm\n" + accumulated + "\n\n# Round " + std::to_string(round);
            const std::vector<ChatMessage> msgs{{"system", renderPrompt(round == 1 ? "designer/ideate-diverge-system" : "designer/ideate-deepen-system", scoped)}, {"user", ask}};
            const auto reply = askWhole(msgs, {std::format("call/designer/ideate/r{}", round), std::format("designer ideate r{}", round), "designer",
                                                         std::format("ideate-r{}", round), "designer", 1, calls});
            if (!reply) { std::println(stderr, "llm-designer: ideate round {}: {}", round, reply.error()); return 2; }
            const std::string text = reply->content;
            if (round > 1 && text.find("CONVERGED") == 0) break;
            const std::string relPath = std::format("designer/ideation-r{}.md", round);
            files::writeFile(dir / relPath, text + "\n");
            accumulated += (accumulated.empty() ? "" : "\n\n---\n\n") + std::format("# Ideation Round {}\n\n", round) + text;
            const std::string itemKey = std::format("planning/ideation@r{}", round);
            if (runStore) {
                const std::string bodyId = storeBody(storeDir, text + "\n");
                sub0canvas::ItemInput in;
                in.item = {"planning", 0, std::format("ideation-r{}", round), std::format("Feature-axis ideation (round {})", round), relPath, {}, itemKey};
                in.data = std::format("{{\"kind\":\"ideation\",\"round\":{},\"path\":\"{}\",\"bodyId\":\"{}\",\"bytes\":{}}}", round, relPath, bodyId, text.size());
                (void)runStore->putItem("planning", "designer-ideator", in);
                if (!lastIdeationKey.empty()) (void)runStore->link(itemKey, "derived-from", lastIdeationKey, "designer-ideator");
            }
            lastIdeationKey = itemKey;
        }
        // Converge accumulated brainstorm rounds into a curated, buildable design-vision.md
        if (!accumulated.empty()) {
            events::progress(calls, calls + 1, "synthesizing design vision");
            ++calls;
            const std::vector<ChatMessage> synthMsgs{
                {"system", renderPrompt("designer/ideate-converge-system", scoped)},
                {"user", "# Request\n" + request + "\n" + kitFacts() + "\n# Brainstorm\n" + accumulated}};
            const auto reply = askWhole(synthMsgs, {"call/designer/ideate/converge", "designer vision", "designer", "vision", "designer", 1, calls});
            if (!reply) { std::println(stderr, "llm-designer: vision: {}", reply.error()); return 2; }
            vision = reply->content;
            files::writeFile(dir / "design-vision.md", vision + "\n");
            if (runStore) {
                const std::string bodyId = storeBody(storeDir, vision + "\n");
                sub0canvas::ItemInput in;
                in.item = {"planning", 0, "design-vision", "Curated feature vision (rev 1)", "design-vision.md", {}, "planning/design-vision@r1"};
                in.data = std::format("{{\"kind\":\"design-vision\",\"revision\":1,\"path\":\"design-vision.md\",\"rounds\":{},\"bodyId\":\"{}\",\"bytes\":{}}}", ideationRounds, bodyId, vision.size());
                (void)runStore->putItem("planning", "designer-ideator", in);
                if (!lastIdeationKey.empty()) (void)runStore->link("planning/design-vision@r1", "derived-from", lastIdeationKey, "designer-ideator");
            }
        }
    }
    if (frameFirst) {
        events::progress(0, maxCalls > 0 ? maxCalls : 1, "framing design brief");
        ++calls;
        std::string frameUser = "Request:\n" + request + "\n";
        frameUser += "\n# Available Kits\n" + kitPlanningIndex(builtinKits(), request) + "\n" + kitFacts();
        if (!vision.empty()) frameUser += "\n# Feature Vision\n" + vision + "\n";
        frameUser += "\nProduce the design brief (including ## Kit Selection).";
        const std::vector<ChatMessage> frameMsgs{
            {"system", renderPrompt("designer/frame-system", scoped)},
            {"user", frameUser}
        };
        const auto reply = askWhole(frameMsgs, {"call/designer/a1/t" + std::to_string(calls), "designer frame", "designer", "app", "designer", 1, calls});
        if (!reply) { std::println(stderr, "llm-designer: frame: {}", reply.error()); return 2; }
        brief = reply->content;
        files::writeFile(dir / "design-brief.md", brief + "\n");
        if (runStore) {
            const std::string bodyId = storeBody(storeDir, brief + "\n");
            sub0canvas::ItemInput in;
            in.item = {"planning", 0, "design-brief", "Design brief (rev 1)", "design-brief.md", {}, "planning/design-brief@r1"};
            in.data = std::format("{{\"kind\":\"design-brief\",\"revision\":1,\"path\":\"design-brief.md\",\"bodyId\":\"{}\",\"bytes\":{}}}", bodyId, brief.size());
            (void)runStore->putItem("planning", "designer", in);
            if (!vision.empty()) (void)runStore->link("planning/design-brief@r1", "derived-from", "planning/design-vision@r1", "designer");
        }
    }
    // Only a kit whose pages are built as modules has markup and styling that are no module of their own.
    const std::vector<Obligation> obligations = obligationsOf(brief);   // each is owned by a module at the root (`Covers:`), and its leaves carry it
    const KitManifest* designKit = builtinKits().find(kitOfDesign(brief, request, builtinKits()));
    const bool webPages = designKit && designKit->planRules == "web-modules";
    while (!toDivide.empty()) {
        const Section parent = std::move(toDivide.front());
        toDivide.pop_front();
        std::string problem, refused;
        std::vector<Section> children;
        for (int attempt = 0; attempt < 2 && children.empty() && (maxCalls <= 0 || calls < maxCalls); ++attempt) {
            events::progress(calls, maxCalls > 0 ? maxCalls : calls + static_cast<int>(toDivide.size()) + 1, "designing " + parent.id);
            std::string user = "Request: " + request + "\n";
            if (!vision.empty() && parent.id == "app") user += "\n# Feature Vision\n" + vision + "\n";
            if (!brief.empty() && parent.id == "app") user += "\nDesign brief (every obligation, flow, shared convention and risk must be covered by the modules):\n" + brief + "\n";
            if (parent.id == "app") user += kitFacts();
            user += "\nDivide this module into its children:\n" + parent.text;
            if (parent.id != "app" && known.size() > 1) {
                user += "\nAlready owned by other modules in this design (call them via Needs; NEVER recreate or duplicate them as children of " + parent.id + "):\n";
                for (const auto& k : known)
                    if (k != "app" && k != parent.id) user += "- " + k + "\n";
            }
            if (sortClauses && parent.id == "app") user += kSortClauses;
            if (coreFirst && parent.id == "app") user += kCore;
            if (!obligations.empty() && parent.id == "app") user += "\n" + renderPrompt("designer/covers") + "\n";
            if (!directives.empty()) {
                user += "\nDecided for the whole deliverable; never a reason to divide or not to divide:\n";
                for (const auto& d : directives) user += "- " + d + "\n";
            }
            // The retry is shown what it wrote: asked blind, it starts again and can lose the parts that were right (calc-11: the page).
            if (!problem.empty()) user += "\nYour last reply was refused: " + problem + "\nIt was:\n" + refused +
                                         "\nSend all of it again, changing only what the refusal names: every other section stays.\n";
            ++calls;
            const std::vector<ChatMessage> msgs{{"system", renderPrompt("designer/system")}, {"user", user}};
            const agent::ModelCall call{"call/designer/a1/t" + std::to_string(calls), "designer " + parent.id, "designer", parent.id, "designer", 1, calls};
            const auto reply = model.ask(*engine, msgs, call, replyLimit(msgs), timeoutSec);
            if (!reply) { std::println(stderr, "llm-designer: {}: {}", parent.id, reply.error()); return 2; }
            files::writeFile(dir / "designer" / std::format("call-{}.md", calls), reply->content + "\n");
            children = childrenIn(reply->content, parent.id);
            // Tests are not a module (every module is tested by its own card). A part that only tests is dropped where it stands: nothing has to be
            // asked again, unless a sibling needs it, which makes it something other than tests.
            std::erase_if(children, [&](const Section& c) {
                const std::string name = leafNameOf(c.id);
                if (name != "test" && name != "tests") return false;
                if (std::ranges::any_of(children, [&](const Section& o) { return std::ranges::find(o.needs, c.id) != o.needs.end(); })) return false;
                deficiencies.push_back(c.id + ": left out, tests are not a module");
                return true;
            });
            // Every fault of the division is said at once: it has one retry.
            std::vector<std::string> slips;
            if (reply->finishReason == "length") slips.push_back("it was cut off at its limit, so its last sections are missing: say less about each module");
            if (children.empty()) slips.push_back("it has no `## " + parent.id + ".<name>` section");
            for (const auto& c : children)
                if (!parent.provides.empty() && c.provides == parent.provides && c.observable == parent.observable)
                    slips.push_back(c.id + " restates its parent: its Provides and Observable lines are the same. Give each child a part of the work");
            if (coreFirst && !children.empty())
                for (auto& slip : coreSlips(parent.id, children)) slips.push_back(std::move(slip));
            for (auto& slip : slipsIn(reply->content, parent, children, known)) slips.push_back(std::move(slip));
            problem.clear();
            for (const auto& slip : slips) problem += (problem.empty() ? "" : "; ") + slip;
            if (problem.empty() && parent.id == "app" && !obligations.empty()) {
                std::vector<std::string> covers;
                for (const auto& c : children) covers.push_back(c.covers);
                if (const auto unowned = unownedObligations(obligations, covers); !unowned.empty()) {
                    std::string ids;
                    for (const auto& id : unowned) ids += (ids.empty() ? "" : ", ") + id;
                    const std::string said = "no module's `Covers:` line names " + ids + " of the design brief; name each in the module that meets it";
                    if (attempt == 0) problem = said;   // asked once; still unowned, the design goes on and the report names it
                    else deficiencies.push_back("obligations-unowned: " + ids);
                }
            }
            // A page cut into its markup, its styles and its behaviour has parts nothing can test as a page: asked once, and below the root refused until the
            // page is kept whole (a refused division is built whole).
            if (problem.empty() && webPages && (attempt == 0 || parent.id != "app"))
                for (const auto& c : children)
                    if (const std::string name = leafNameOf(c.id); name == "markup" || name == "styles" || name == "style" || name == "css" || name == "html" || name == "template")
                        problem = c.id + ": a page's markup and styling are not modules. Keep them in the module that owns the page";
            if (problem.empty() && parent.id == "app") {
                const std::set<std::string> existing = baseModules(dir);
                std::vector<std::pair<std::string, std::vector<std::string>>> wiring;
                for (const auto& c : children) wiring.emplace_back(c.id, c.needs);
                if (const auto uncalled = uncalledNewModules(wiring, existing); !uncalled.empty()) {
                    std::string lost, choices;
                    for (const auto& id : uncalled) lost += (lost.empty() ? "" : ", ") + id;
                    for (const auto& id : existing) choices += (choices.empty() ? "" : ", ") + id;
                    std::string silent;   // existing modules written here with no Needs: most often the caller, which forgot the line
                    for (const auto& c : children)
                        if (existing.contains(c.id) && c.needs.empty()) silent += (silent.empty() ? "" : ", ") + c.id;
                    const std::string said = lost + ": new, and no module of the existing product calls them, so they would never run. Give the existing module that "
                                             "calls them a section of its own with the SAME id (" + choices + ") and list them in its Needs" +
                                             (silent.empty() ? std::string{} : ". These have a section and no Needs line: " + silent);
                    if (attempt == 0) problem = said;   // asked once; a design still unwired goes on, recorded, for the plan review to meet
                    else deficiencies.push_back(said);
                }
            }
            std::vector<std::string> said;
            if (problem.empty() && sortClauses && parent.id == "app") {
                said = directivesIn(reply->content);
                for (const auto& d : said) {
                    const std::string kind = d.substr(0, d.find(' '));
                    if (kind != "delivery" && kind != "stack" && kind != "target" && kind != "licence")
                        problem = "the directive `" + d + "` needs one kind: delivery, stack, target or licence, then ` - ` and the quoted words";
                    else if (quoteOf(d).empty() || lowered(request).find(lowered(quoteOf(d))) == std::string::npos)
                        problem = "the directive `" + d + "` quotes no clause of the request: quote the request's own words, or leave the line out";
                }
            }
            if (!problem.empty()) {
                refused = reply->content;
                model.refused(call, "design-refused", problem, reply->content);
                children.clear();
            }
            else if (!said.empty()) {
                directives = std::move(said);
                std::string lines;
                for (const auto& d : directives) lines += "Directive: " + d + "\n";
                design.insert(design.size() - 1, lines);   // inside the root's section: nothing follows it yet
            }
        }
        if (children.empty()) {
            if (maxCalls > 0 && calls >= maxCalls && parent.id != "app") {
                deficiencies.push_back(std::format("{}: stopped-by-guard design.maxCalls {}", parent.id, maxCalls));
                continue;
            }
            if (parent.id != "app") {   // it has a Check of its own: built whole, it is worse than divided and far better than no run
                deficiencies.push_back(parent.id + ": not divided, its division was refused: " + problem);
                continue;
            }
            std::println(stderr, "llm-designer: {}: no usable division: {}", parent.id, problem);
            return 1;
        }
        if (coreFirst) std::ranges::stable_partition(children, [&](const Section& c) { return c.id == parent.id + ".core"; });
        for (const auto& c : children) {
            design += c.text + "\n";
            known.insert(c.id);
            const bool cited = c.split.starts_with("write") && citesDirective(c.split, directives);
            if (cited) deficiencies.push_back(c.id + ": directive-cited: its reason not to divide only restated a directive");
            const bool divides = cited || c.split.starts_with("divide") || c.size > limits.divideAt;
            if (!divides) continue;
            if (limits.maxDepth > 0 && std::ranges::count(c.id, '.') >= limits.maxDepth) deficiencies.push_back(std::format("{}: stopped-by-guard design.maxDepth {}", c.id, limits.maxDepth));
            else toDivide.push_back(c);
        }
    }
    const auto projected = projectDesign(design, limits, baseModules(dir));
    if (!projected) { std::println(stderr, "llm-designer: the design does not project: {}", projected.error()); return 1; }
    for (const auto& d : projected->deficiencies) deficiencies.push_back(d);
    if (!files::writeFile(dir / "design.md", design)) { std::println(stderr, "llm-designer: cannot write the design"); return 1; }
    if (runStore) {
        const std::string bodyId = storeBody(storeDir, design);
        sub0canvas::ItemInput in;
        in.item = {"planning", 0, "design", std::format("Module design ({} leaves)", projected->leaves.size()), "design.md", {}, "planning/design@r1"};
        in.data = std::format("{{\"kind\":\"design\",\"revision\":1,\"path\":\"design.md\",\"leaves\":{},\"bodyId\":\"{}\",\"bytes\":{}}}", projected->leaves.size(), bodyId, design.size());
        (void)runStore->putItem("planning", "designer", in);
        if (!brief.empty()) (void)runStore->link("planning/design@r1", "derived-from", "planning/design-brief@r1", "designer");
    }
    // The brief was written before its modules had names: from here it is read with the harness's file names in it, and kept so by every revision.
    std::set<std::string> kitFiles;
    if (designKit) for (const KitFile& f : designKit->files) kitFiles.insert(f.path);
    const auto ownNames = [&](const std::string& text) {
        return designKit ? withModuleFiles(text, projected->leaves, designKit->modulePath, designKit->testSuffix.empty() ? ".test.mjs" : designKit->testSuffix, kitFiles) : text;
    };
    int briefRev = 1;
    const auto saveBrief = [&](const std::string& text, const std::string& how, const std::string& by) {
        brief = text;
        files::writeFile(dir / "design-brief.md", brief);
        ++briefRev;
        if (!runStore) return;
        const std::string key = std::format("planning/design-brief@r{}", briefRev);
        sub0canvas::ItemInput in;
        in.item = {"planning", 0, "design-brief", std::format("Design brief (rev {}, {})", briefRev, how), "design-brief.md", {}, key};
        in.data = std::format("{{\"kind\":\"design-brief\",\"revision\":{},\"path\":\"design-brief.md\",\"bodyId\":\"{}\",\"bytes\":{}}}", briefRev, storeBody(storeDir, brief), brief.size());
        (void)runStore->putItem("planning", by, in);
        (void)runStore->link(key, "revises", std::format("planning/design-brief@r{}", briefRev - 1), by);
    };
    if (const std::string named = ownNames(brief); named != brief) saveBrief(named, "the harness's file names", "designer");
    const bool designPolishFlag = std::ranges::find(args, std::string{"--design-polish"}) != args.end();
    const int designPolishRounds = std::min(scope.designPolishRounds, std::max(designPolishFlag ? 1 : 0, std::atoi(jobArg(args, "design-polish-rounds", "0").c_str())));
    if (designPolishRounds > 0) {
        std::string allReviews;
        for (int pr = 1; pr <= designPolishRounds; ++pr) {
            events::progress(calls, calls + designPolishRounds - pr + 1, std::format("polishing design (round {})", pr));
            ++calls;
            std::string pUser = "# Request\n" + request + "\n";
            if (!vision.empty()) pUser += "\n# Feature Vision\n" + vision + "\n";
            if (!brief.empty()) pUser += "\n# Design Brief\n" + brief + "\n";
            pUser += kitFacts();
            pUser += "\n# Module Design (design.md)\n" + design + "\n";
            const std::vector<ChatMessage> pMsgs{{"system", renderPrompt("designer/polish-system", scoped)}, {"user", pUser}};
            const auto pReply = model.ask(*engine, pMsgs, {std::format("call/designer/polish/r{}", pr), std::format("designer polish r{}", pr), "designer",
                                                           std::format("polish-r{}", pr), "designer", 1, calls}, replyLimit(pMsgs), timeoutSec);
            if (!pReply || pReply->content.empty() || pReply->finishReason == "length") break;   // a cut revision would pass for a shorter brief
            const std::string trimmed = pReply->content;
            allReviews += (allReviews.empty() ? "" : "\n\n---\n\n") + trimmed + "\n";
            files::writeFile(dir / "design-review.md", allReviews);
            if (runStore) {
                const std::string rBodyId = storeBody(storeDir, trimmed + "\n");
                const std::string rKey = std::format("planning/design-review@r{}", pr);
                sub0canvas::ItemInput ri;
                ri.item = {"planning", 0, "design-review", std::format("Design polish review (round {})", pr), "design-review.md", {}, rKey};
                ri.data = std::format("{{\"kind\":\"design-review\",\"revision\":{},\"path\":\"design-review.md\",\"bodyId\":\"{}\",\"bytes\":{}}}", pr, rBodyId, trimmed.size());
                (void)runStore->putItem("planning", "designer-polish", ri);
                (void)runStore->link(rKey, "derived-from", "planning/design@r1", "designer-polish");
            }
            if (trimmed.find("NONE") == 0 || trimmed.find("CONVERGED") == 0 || trimmed.size() <= 16) break;
            // The brief is revised, not appended to: it goes whole to every author. A revision that loses a heading, a name or a number is not used.
            const std::string revised = ownNames(trimmed);
            if (const auto lost = lostByRevision(brief, revised); !lost.empty()) {
                std::println(stderr, "llm-designer: polish {}: lost {} ({})", pr, lost.size(), lost.front());
                break;
            }
            if (revised == brief) break;
            saveBrief(revised, "polished", "designer-polish");
        }
    }
    std::string notes;
    for (const auto& d : deficiencies) notes += d + "\n";
    if (!notes.empty()) files::writeFile(dir / "design-deficiencies.txt", notes);
    std::print("designed {} leaf module(s) in {} call(s)\n{}", projected->leaves.size(), calls, notes);
    return 0;
}

int runLlmDesigner(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmDesigner(args); });
}

}  // namespace sub0squad
