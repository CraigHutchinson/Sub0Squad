#include "job_args.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/designer.hpp"

#include "sub0squad/brief_amend.hpp"
#include "sub0squad/context_policy.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/run_store.hpp"
#include "agent_impl.hpp"
#include "ask_context.hpp"
#include "context_desk.hpp"
#include "context_scope.hpp"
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

/// What stands before the list of the modules there are, in a refusal that names one there is not.
constexpr std::string_view kModulesThere = ". The modules are: ";

/// A refusal without that list, which names modules that have no fault.
std::string faultsOf(std::string refusal)
{
    if (const auto from = refusal.find(kModulesThere); from != std::string::npos) refusal.erase(from, refusal.find(". ", from + kModulesThere.size()) - from);
    return refusal;
}

/// Whether `text` names the module `id`, not only one under it or one whose name begins with it.
bool saysId(std::string_view text, std::string_view id)
{
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '-'; };
    for (auto at = text.find(id); at != std::string_view::npos; at = text.find(id, at + 1)) {
        const std::string_view rest = text.substr(at + id.size());
        const bool goesOn = !rest.empty() && (part(rest[0]) || (rest[0] == '.' && rest.size() > 1 && part(rest[1])));
        if (!goesOn && (at == 0 || (!part(text[at - 1]) && text[at - 1] != '.'))) return true;
    }
    return false;
}

/// Everything wrong with the children as a set: a heading a level too deep, a sibling duplicate, a need nothing answers. Empty: nothing.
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
        slips.back() += std::string{kModulesThere} + there + ". Write the section of each that is missing, or take its id out of the Needs line";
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
    const auto context = ContextPolicy::fromArg(jobArg(args, "context"));
    if (!context) { std::println(stderr, "llm-designer: {}", context.error()); return 64; }
    const bool asksAll = context->everyRoleAsks();
    const DesignLimits limits;
    const bool sortClauses = std::ranges::find(args, "--directives") != args.end();
    std::vector<std::string> directives;
    const bool coreFirst = std::ranges::find(args, "--core") != args.end();
    const bool frameFirst = std::ranges::find(args, "--frame") != args.end();
    const ScopeLevel scope = scopeLevel(jobArg(args, "scope-level"));   // how far beyond the request this run may go
    const PromptValues scoped{{"scope", scope.wording}};
    const int ideationRounds = std::min(scope.ideationRounds, std::max(0, std::atoi(jobArg(args, "ideation-rounds", "0").c_str())));
    const int maxCalls = std::atoi(jobArg(args, "max-calls", "0").c_str());   // 0 = unlimited (no hardcoded scope cap)
    const int runCap = std::atoi(jobArg(args, "max-tokens", "0").c_str());
    const auto replyLimit = [&](const std::vector<ChatMessage>& messages) { return longReplyBudget(*engine, messages, runCap, 12000).tokens; };
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "3300").c_str());
    agent::ModelCalls model(dir, "designer");
    const auto openDesk = [&]() -> std::optional<agent::ContextDesk> {
        if (!asksAll) return std::nullopt;
        auto scope = agent::ContextScope::open(dir, nullptr, {agent::ContextRole::designer, {}, 0, engine->vision}, request);
        scope.offerCatalogue(builtinKits());
        return agent::ContextDesk{std::move(scope), *model.store(), model.storeDir()};
    };
    // A document the later steps build on: one cut off at its limit is not taken for a shorter one.
    const auto askWhole = [&](const std::vector<ChatMessage>& messages, const agent::ModelCall& call) {
        const int limit = replyLimit(messages);
        return wholeReply(model.ask(*engine, messages, call, limit, timeoutSec), limit);
    };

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
    std::string modules;
    if (const auto id = jobArg(args, "parts-id"); !id.empty()) {
        if (engine->leavesMachine()) { std::println(stderr, "parts require a local designer"); return 1; }
        try { modules = partBrief(dir, id); }
        catch (const std::exception& e) { std::println(stderr, "parts: {}", e.what()); return 1; }
        const auto room = windowRoom(std::max(engine->contextTokens, 4096), 4);
        if (modules.size() > room) modules.resize(modules.rfind('\n', room) + 1);
    }
    const auto kitFacts = [&]() -> std::string {
        const KitManifest* kit = builtinKits().find(kitOfDesign(brief, request, builtinKits()));
        return (kit ? kitBriefSection(*kit, !brief.empty()) : std::string{}) + modules;
    };
    if (ideationRounds > 0) {
        // Bound accumulated ideation to what the vision synthesis call can actually fit in the engine's context window,
        // leaving room for the system prompt, request, kit facts, margin, and vision reply (prevents runaway ideation rounds
        // from overflowing vision's prompt window and failing retries on cached oversized replies).
        const std::string visionSystem = renderPrompt("designer/ideate-converge-system", scoped);
        const std::string visionHead = "# Request\n" + request + "\n" + kitFacts() + "\n# Brainstorm\n";
        const double cpt = promptCharsPerToken(*engine);
        const int margin = std::max(256, engine->contextTokens / 32);
        const int visionReplyReserve = std::min(std::max(8192, engine->contextTokens / 4), std::max(4096, engine->contextTokens / 2));
        const int overheadTokens = static_cast<int>(static_cast<double>(visionSystem.size() + visionHead.size()) / cpt) + margin + visionReplyReserve;
        const int maxAccumTokens = std::max(4096, engine->contextTokens - overheadTokens);
        const std::size_t maxAccumChars = static_cast<std::size_t>(static_cast<double>(maxAccumTokens) * cpt);
        const int roundShareTokens = std::max(8192, maxAccumTokens / std::max(2, ideationRounds));
        const auto trimAtNewline = [](std::string_view text, std::size_t maxBytes) -> std::string {
            if (text.size() <= maxBytes) return std::string{text};
            std::size_t cut = text.rfind('\n', maxBytes);
            if (cut == std::string_view::npos || cut < maxBytes / 2) cut = maxBytes;
            return std::string{text.substr(0, cut)};
        };

        std::string accumulated;
        for (int round = 1; round <= ideationRounds; ++round) {
            events::progress(calls, calls + ideationRounds - round + 2,
                             round == 1 ? "ideating feature axes (round 1)" : std::format("expanding ideation gaps & depth (round {})", round));
            ++calls;
            std::string ask = "# Request\n" + request + "\n" + kitFacts();
            if (round > 1) ask += "\n# Prior Brainstorm\n" + accumulated + "\n\n# Round " + std::to_string(round);
            auto ideateDesk = openDesk();
            std::string ideateSys = renderPrompt(round == 1 ? "designer/ideate-diverge-system" : "designer/ideate-deepen-system", scoped);
            if (ideateDesk) ideateSys += "\n" + agent::howToAsk(ideateDesk->scope());
            std::vector<ChatMessage> msgs{{"system", std::move(ideateSys)}, {"user", ask}};
            if (!replyBudget(*engine, msgs, runCap, 2048).fits) {
                std::println(stderr, "llm-designer: ideate round {} skipped to preserve context headroom for vision", round);
                break;
            }
            int limit = std::min(replyLimit(msgs), roundShareTokens);
            const agent::ModelCall ideateCall{std::format("call/designer/ideate/r{}", round), std::format("designer ideate r{}", round), "designer",
                                              std::format("ideate-r{}", round), "designer", 1, calls, true};
            std::expected<ChatResult, std::string> reply;
            if (ideateDesk) {
                agent::ContextCall asked{.engine = *engine,
                                         .call = ideateCall,
                                         .timeoutSec = timeoutSec,
                                         .limit = [&](const std::vector<ChatMessage>& m) { return std::min(replyLimit(m), roundShareTokens); },
                                         .reply = 2048,
                                         .then = "Now give your ideation notes.",
                                         .answers = [](std::string_view text) {
                                             return text.contains("# ") || text.contains("## ") || text.contains("CONVERGED") ||
                                                    text.starts_with("- ") || text.contains("\n- ");
                                         }};
                reply = agent::askWithContext(model, &*ideateDesk, msgs, asked);
                limit = asked.lastLimit;
            } else {
                reply = model.ask(*engine, msgs, ideateCall, limit, timeoutSec);
            }
            if (!reply) { std::println(stderr, "llm-designer: ideate round {}: {}", round, reply.error()); return 2; }
            std::string text = reply->content;
            const bool truncated = !readReply(reply->finishReason, ReplyNeeds::unbroken).usable();
            if (truncated) {
                if (const auto nl = text.rfind('\n'); nl != std::string::npos && nl > text.size() / 2) text.resize(nl);
                std::println(stderr, "llm-designer: ideate round {} reached per-round cap ({} tokens); converging with brainstorm so far", round, limit);
            }
            if (round > 1 && text.find("CONVERGED") == 0) break;
            const std::string sep = (accumulated.empty() ? "" : "\n\n---\n\n") + std::format("# Ideation Round {}\n\n", round);
            bool hitBudget = false;
            if (accumulated.size() + sep.size() + text.size() > maxAccumChars) {
                hitBudget = true;
                if (accumulated.size() + sep.size() + 1024 < maxAccumChars) {
                    text = trimAtNewline(text, maxAccumChars - accumulated.size() - sep.size());
                    std::println(stderr, "llm-designer: ideate round {} trimmed to fit vision context window ({} chars budget)", round, maxAccumChars);
                } else {
                    std::println(stderr, "llm-designer: ideate round {} omitted to fit vision context window ({} chars budget)", round, maxAccumChars);
                    break;
                }
            }
            (void)keepArtefact(dir, artefact::ideation, {}, text + "\n", "designer");
            accumulated += sep + text;
            if (truncated || hitBudget) break;
        }
        // Converge accumulated brainstorm rounds into a curated, buildable design-vision.md
        if (!accumulated.empty()) {
            events::progress(calls, calls + 1, "synthesizing design vision");
            ++calls;
            if (accumulated.size() > maxAccumChars) accumulated = trimAtNewline(accumulated, maxAccumChars);
            auto visionDesk = openDesk();
            std::string synthSys = visionSystem;
            if (visionDesk) synthSys += "\n" + agent::howToAsk(visionDesk->scope());
            std::vector<ChatMessage> synthMsgs{
                {"system", std::move(synthSys)},
                {"user", visionHead + accumulated}};
            const agent::ModelCall visionCall{"call/designer/ideate/converge", "designer vision", "designer", "vision", "designer", 1, calls, true};
            std::expected<ChatResult, std::string> reply;
            if (visionDesk) {
                agent::ContextCall asked{.engine = *engine,
                                         .call = visionCall,
                                         .timeoutSec = timeoutSec,
                                         .limit = replyLimit,
                                         .reply = 4096,
                                         .then = "Now write the design vision.",
                                         .answers = [](std::string_view text) { return text.contains("# ") || text.contains("## "); }};
                reply = agent::askWithContext(model, &*visionDesk, synthMsgs, asked);
                reply = wholeReply(std::move(reply), asked.lastLimit);
            } else {
                reply = askWhole(synthMsgs, visionCall);
            }
            if (!reply) { std::println(stderr, "llm-designer: vision: {}", reply.error()); return 2; }
            vision = reply->content;
            (void)keepArtefact(dir, artefact::designVision, {}, vision + "\n", "designer", latestKey(dir, artefact::ideation));
        }
    }
    if (frameFirst) {
        events::progress(0, maxCalls > 0 ? maxCalls : 1, "framing design brief");
        ++calls;
        std::string frameUser = "Request:\n" + request + "\n";
        frameUser += "\n# Available Kits\n" + kitPlanningIndex(builtinKits(), request) + "\n" + kitFacts();
        if (!vision.empty()) frameUser += "\n# Feature Vision\n" + vision + "\n";
        frameUser += "\nProduce the design brief (including ## Kit Selection).";
        auto frameDesk = openDesk();
        std::string frameSys = renderPrompt("designer/frame-system", scoped);
        if (frameDesk) frameSys += "\n" + agent::howToAsk(frameDesk->scope());
        std::vector<ChatMessage> frameMsgs{
            {"system", std::move(frameSys)},
            {"user", frameUser}
        };
        const agent::ModelCall frameCall{"call/designer/a1/t" + std::to_string(calls), "designer frame", "designer", "app", "designer", 1, calls, true};
        std::expected<ChatResult, std::string> reply;
        if (frameDesk) {
            agent::ContextCall asked{.engine = *engine,
                                     .call = frameCall,
                                     .timeoutSec = timeoutSec,
                                     .limit = replyLimit,
                                     .reply = 4096,
                                     .then = "Now produce the design brief.",
                                     .answers = [](std::string_view text) { return text.contains("## ") || text.contains("# ") || text.contains("Kit:"); }};
            reply = agent::askWithContext(model, &*frameDesk, frameMsgs, asked);
            reply = wholeReply(std::move(reply), asked.lastLimit);
        } else {
            reply = askWhole(frameMsgs, frameCall);
        }
        if (!reply) { std::println(stderr, "llm-designer: frame: {}", reply.error()); return 2; }
        brief = briefAlone(reply->content);
        (void)keepArtefact(dir, artefact::designBrief, {}, brief + "\n", "designer", vision.empty() ? std::string{} : latestKey(dir, artefact::designVision));
    }
    // Only a kit whose pages are built as modules has markup and styling that are no module of their own.
    const std::vector<Obligation> obligations = obligationsOf(brief);   // each is owned by a module at the root (`Covers:`), and its parts carry it unless it is built itself
    const KitManifest* designKit = builtinKits().find(kitOfDesign(brief, request, builtinKits()));
    const bool webPages = designKit && designKit->planRules == "web-modules";
    while (!toDivide.empty()) {
        const Section parent = std::move(toDivide.front());
        toDivide.pop_front();
        std::string problem, refused;
        std::vector<Section> children, before;   // `before`: the parts of the reply that was refused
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
            auto divDesk = openDesk();
            std::string divSys = renderPrompt("designer/system", {{"divideAt", std::to_string(limits.divideAt)}, {"wholeUnder", std::to_string(limits.wholeUnder())}});
            if (divDesk) divSys += "\n" + agent::howToAsk(divDesk->scope());
            std::vector<ChatMessage> msgs{{"system", std::move(divSys)}, {"user", user}};
            agent::ModelCall call{"call/designer/a1/t" + std::to_string(calls), "designer " + parent.id, "designer", parent.id, "designer", 1, calls};
            std::expected<ChatResult, std::string> reply;
            if (divDesk) {
                const std::string childHeading = "## " + parent.id + ".";
                agent::ContextCall asked{.engine = *engine,
                                         .call = call,
                                         .timeoutSec = timeoutSec,
                                         .limit = replyLimit,
                                         .reply = 4096,
                                         .then = "Now give the module division.",
                                         .answers = [&](std::string_view text) { return text.contains(childHeading); }};
                reply = agent::askWithContext(model, &*divDesk, msgs, asked);
                call = std::move(asked.call);
            } else {
                reply = model.ask(*engine, msgs, call, replyLimit(msgs), timeoutSec);
            }
            if (!reply) { std::println(stderr, "llm-designer: {}: {}", parent.id, reply.error()); return 2; }
            files::writeFile(dir / "designer" / std::format("call-{}.md", calls), reply->content + "\n");
            const std::string division = flattenedIds(reply->content, parent.id, known);   // a dotted short name is mended here, not asked again
            children = childrenIn(division, parent.id);
            // Tests are not a module (every module is tested by its own card). A part that only tests is dropped where it stands: nothing has to be
            // asked again, unless a sibling needs it, which makes it something other than tests.
            std::erase_if(children, [&](const Section& c) {
                const std::string name = leafNameOf(c.id);
                if (name != "test" && name != "tests") return false;
                if (std::ranges::any_of(children, [&](const Section& o) { return std::ranges::find(o.needs, c.id) != o.needs.end(); })) return false;
                deficiencies.push_back(c.id + ": left out, tests are not a module");
                return true;
            });
            // The retry is told to send every section again and change what the refusal names. One it leaves out that nothing was said about was forgotten, not
            // taken away: it stands as it was.
            for (std::size_t i = 0; i < before.size() && !children.empty(); ++i) {
                if (std::ranges::contains(children, before[i].id, &Section::id) || saysId(faultsOf(problem), before[i].id)) continue;
                deficiencies.push_back(before[i].id + ": left out of the second reply without a word, so it stands as first written");
                children.insert(children.begin() + static_cast<std::ptrdiff_t>(std::min(i, children.size())), before[i]);
            }
            // Every fault of the division is said at once: it has one retry.
            std::vector<std::string> slips;
            if (readReply(reply->finishReason, ReplyNeeds::parts).cut()) slips.push_back("it was cut off at its limit, so its last sections are missing: say less about each module");
            if (children.empty()) slips.push_back("it has no `## " + parent.id + ".<name>` section");
            for (const auto& c : children)
                if (!parent.provides.empty() && c.provides == parent.provides && c.observable == parent.observable)
                    slips.push_back(c.id + " restates its parent: its Provides and Observable lines are the same. Give each child a part of the work");
            if (coreFirst && !children.empty())
                for (auto& slip : coreSlips(parent.id, children)) slips.push_back(std::move(slip));
            for (auto& slip : slipsIn(division, parent, children, known)) slips.push_back(std::move(slip));
            // Over the whole design so far, not only these siblings: a loop that closes across divisions failed the run when every call had been made.
            std::string proposed = design;
            for (const auto& c : children) proposed += c.text + "\n";
            if (const std::string loop = needsLoop(proposed, limits); !loop.empty())
                slips.push_back("these modules need each other in a loop: " + loop + ". Needs names only what a module calls");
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
            if (problem.empty() && webPages && (attempt == 0 || parent.id != "app")) {
                std::string pieces;   // all of them: the retry may leave out only what is named
                for (const auto& c : children)
                    if (const std::string name = leafNameOf(c.id); name == "markup" || name == "styles" || name == "style" || name == "css" || name == "html" || name == "template")
                        pieces += (pieces.empty() ? "" : ", ") + c.id;
                if (!pieces.empty()) problem = pieces + ": a page's markup and styling are not modules. Keep them in the module that owns the page";
            }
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
                refused = division;
                if (readReply(reply->finishReason, ReplyNeeds::parts).cut() && !children.empty()) children.pop_back();   // the one it was cut off in
                before = std::exchange(children, {});
                if (model.refused(call, {.kind = "design-refused", .reason = problem, .reply = reply->content}) >= agent::kRefusalsToStop) break;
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
            // Under the whole-module size, separate responsibilities are functions of one module, not modules of their own; a size not stated says nothing.
            const bool divides = c.size > limits.divideAt || ((cited || c.split.starts_with("divide")) && (c.size == 0 || c.size >= limits.wholeUnder()));
            if (!divides) continue;
            if (limits.maxDepth > 0 && std::ranges::count(c.id, '.') >= limits.maxDepth) deficiencies.push_back(std::format("{}: stopped-by-guard design.maxDepth {}", c.id, limits.maxDepth));
            else toDivide.push_back(c);
        }
    }
    const auto projected = projectDesign(design, limits, baseModules(dir));
    if (!projected) { std::println(stderr, "llm-designer: the design does not project: {}", projected.error()); return 1; }
    for (const auto& d : projected->deficiencies) deficiencies.push_back(d);
    // The brief and the modules' own text were written before the modules had names: from here both are read with the harness's file names in them, and the
    // brief is kept so by every revision.
    std::set<std::string> takenFiles = baseFiles(dir);   // names that are already a file's
    if (designKit) for (const KitFile& f : designKit->files) takenFiles.insert(f.path);
    const auto ownNames = [&](const std::string& text) {
        return designKit ? withModuleFiles(text, *projected, designKit->modulePath, designKit->testSuffix.empty() ? ".test.mjs" : designKit->testSuffix, takenFiles) : text;
    };
    {
        std::string named;
        for (std::size_t at = 0; at < design.size();) {
            const std::size_t end = std::min(design.find('\n', at), design.size() - 1) + 1;
            const std::string line = design.substr(at, end - at);
            named += line.starts_with("Directive:") ? line : ownNames(line);   // a directive quotes the request
            at = end;
        }
        design = std::move(named);
    }
    if (!keepArtefact(dir, artefact::design, {}, design, "designer", brief.empty() ? std::string{} : latestKey(dir, artefact::designBrief))) return 1;
    if (const std::string named = ownNames(brief); named != brief) {
        brief = named;
        (void)keepArtefact(dir, artefact::designBrief, {}, brief, "designer", latestKey(dir, artefact::design));
    }
    const bool designPolishFlag = std::ranges::find(args, std::string{"--design-polish"}) != args.end();
    const int designPolishRounds = std::min(scope.designPolishRounds, std::max(designPolishFlag ? 1 : 0, std::atoi(jobArg(args, "design-polish-rounds", "0").c_str())));
    if (designPolishRounds > 0) {
        std::string allReviews;
        std::vector<std::string> unmade;   // edits of the last round that could not be made: of the brief, then of the design
        std::size_t ofBrief = 0;
        for (int pr = 1; pr <= designPolishRounds; ++pr) {
            events::progress(calls, calls + designPolishRounds - pr + 1, std::format("polishing design (round {})", pr));
            ++calls;
            std::string pUser = "# Request\n" + request + "\n";
            if (!vision.empty()) pUser += "\n# Feature Vision\n" + vision + "\n";
            if (!brief.empty()) pUser += "\n# Design Brief\n" + brief + "\n";
            pUser += kitFacts();
            pUser += "\n# Module Design (design.md)\n" + design + "\n";
            if (!unmade.empty()) pUser += "\n# Edits Not Made Last Round\n";
            for (const std::string& one : unmade) pUser += "- " + one + "\n";
            auto polishDesk = openDesk();
            std::string polishSys = renderPrompt("designer/polish-system", scoped);
            if (polishDesk) polishSys += "\n" + agent::howToAsk(polishDesk->scope());
            std::vector<ChatMessage> pMsgs{{"system", std::move(polishSys)}, {"user", pUser}};
            const agent::ModelCall pCall{std::format("call/designer/polish/r{}", pr), std::format("designer polish r{}", pr), "designer",
                                         std::format("polish-r{}", pr), "designer", 1, calls};
            std::expected<ChatResult, std::string> pReply;
            if (polishDesk) {
                agent::ContextCall asked{.engine = *engine,
                                         .call = pCall,
                                         .timeoutSec = timeoutSec,
                                         .limit = replyLimit,
                                         .reply = 4096,
                                         .then = "Now give your polish edits or NONE.",
                                         .answers = [](std::string_view text) {
                                             return text.contains("BRIEF |") || text.contains("REPLACE |") || text.contains("ADD |") ||
                                                    text.starts_with("NONE") || text.starts_with("CONVERGED") ||
                                                    text.contains("\nNONE") || text.contains("\nCONVERGED");
                                         }};
                pReply = agent::askWithContext(model, &*polishDesk, pMsgs, asked);
            } else {
                pReply = model.ask(*engine, pMsgs, pCall, replyLimit(pMsgs), timeoutSec);
            }
            if (!pReply || pReply->content.empty() || !readReply(pReply->finishReason, ReplyNeeds::unbroken).usable()) break;   // an edit cut short would pass for a shorter one
            std::string reply = pReply->content;
            allReviews += (allReviews.empty() ? "" : "\n\n---\n\n") + reply + "\n";
            (void)keepArtefact(dir, artefact::designReview, {}, allReviews, "designer-polish", latestKey(dir, artefact::design));
            const bool told = !unmade.empty();
            const std::vector<std::string> replaced = takeEdits(reply, "BRIEF"), added = takeEdits(reply, "ADD"), inDesign = takeEdits(reply);
            BriefAmendment polished = polishBrief(brief, replaced, added);
            polished.brief = ownNames(polished.brief);
            const int changed = changedPercent(brief, polished.brief);
            if (polished.brief != brief) {
                brief = std::move(polished.brief);
                (void)keepArtefact(dir, artefact::designBrief, {}, brief, "designer-polish", latestKey(dir, artefact::designReview));
            }
            // What the design says against the brief is put right in the design, against the brief as it now reads: this is its author's last sight of it,
            // and every later role reads both.
            const DesignAmendment amended = amendDesign(design, brief, inDesign);
            if (!amended.made.empty()) {
                design = amended.design;
                (void)keepArtefact(dir, artefact::design, {}, design, "designer-polish", latestKey(dir, artefact::designReview));
            }
            unmade.clear();
            for (const std::string& refused : polished.refused) unmade.push_back("design-brief.md: an edit was not made: " + refused);
            if (replaced.empty() && added.empty() && inDesign.empty() && !reply.starts_with("NONE") && !reply.starts_with("CONVERGED")) unmade.push_back("the reply held no edit line");
            ofBrief = unmade.size();
            for (const std::string& refused : amended.refused) unmade.push_back("design.md: an amendment was not made: " + refused);
            for (const std::string& one : unmade) std::println(stderr, "llm-designer: polish {}: {}", pr, one);
            // Each round reads everything again: once one hardly changes the brief another finds as little (calc-haiku-full-25: six rounds, to the cap). An edit
            // that could not be made is told once, and may be given again.
            if (changed < limits.polishLeast && (unmade.empty() || told)) break;
        }
        deficiencies.insert(deficiencies.end(), unmade.begin() + static_cast<std::ptrdiff_t>(ofBrief), unmade.end());   // the design's owner is told; the brief stands
    }
    std::string notes;
    for (const auto& d : deficiencies) notes += d + "\n";
    if (!notes.empty()) (void)keepArtefact(dir, artefact::designDeficiencies, {}, notes, "designer");
    else (void)withdrawArtefact(dir, artefact::designDeficiencies, {}, "designer", "the design was made again without any");
    std::print("designed {} module(s) in {} call(s)\n{}", projected->modules.size(), calls, notes);
    return 0;
}

int runLlmDesigner(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmDesigner(args); });
}

}  // namespace sub0squad
