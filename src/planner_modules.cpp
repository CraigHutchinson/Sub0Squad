// The planner's per-module path (`--per-module`): one pair of cards for each module a settled design has built, authored side by side, then assembled into the plan and
// held to the same checks as any other (planner_review.cpp reviews it).
#include "planner_impl.hpp"
#include "ask_context.hpp"
#include "plan_check_desk.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/run_record.hpp"

#include "agent_impl.hpp"
#include "file_util.hpp"
#include "parallel_for.hpp"
#include "job_args.hpp"
#include "json_util.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/surface.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/triage.hpp"

#include <regex>
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <print>

namespace sub0squad::planning {

namespace {

/// Every module that `modules[from]` needs, directly or through another (a need may name a parent: itself and all of its parts).
std::set<std::size_t> needed(const std::vector<DesignModule>& modules, std::size_t from)
{
    std::set<std::size_t> out;
    std::vector<std::size_t> open{from};
    while (!open.empty()) {
        const std::size_t at = open.back();
        open.pop_back();
        for (const auto& n : modules[at].needs)
            for (std::size_t i = 0; i < modules.size(); ++i)
                if ((modules[i].id == n || modules[i].id.starts_with(n + ".")) && out.insert(i).second) open.push_back(i);
    }
    return out;
}

/// A module's cards and stubs as its author wrote them, in the form it replies in: a revision may replace any of it, so it is shown all of it.
std::string cardsText(const std::vector<const WorkItem*>& items, const std::vector<PlanFile>& stubs)
{
    std::string out = "{\"items\":[";
    for (const WorkItem* item : items) {
        const bool tests = workOf(*item) == Work::tests;   // its contract and examples are the developer card's, written once there
        json::Writer w;
        const auto list = [&](const char* name, const std::vector<std::string>& lines) {
            w.key(name).beginArray();
            for (const auto& line : lines) w.str(line);
            w.endArray();
        };
        w.beginObject().kv("id", item->id).kv("title", item->title).kv("goal", item->goal);
        list("files", item->files);
        if (!item->parts.empty()) w.kvRaw("parts", partUsesJson(item->parts));
        w.kv("complexity", item->complexity).key("card").beginObject().kv("context", item->card.context);
        if (!tests) w.kv("contract", item->card.contract);
        list("acceptance", item->card.acceptance);
        list("include", item->card.include);
        list("notes", item->card.notes);
        if (!tests) list("examples", item->card.examples);
        w.endObject().endObject();
        out += (item == items.front() ? "\n " : ",\n ") + w.take();
    }
    out += "\n]}\n";
    for (const auto& stub : stubs) out += "=== FILE: " + stub.path + " ===\n" + stub.content + (stub.content.ends_with('\n') ? "" : "\n") + "=== END FILE ===\n";
    return out;
}

/// The fields each item's `card` gives, by the item's place in the plan `text`.
std::vector<std::set<std::string>> cardFieldsGiven(const std::string& text)
{
    std::vector<std::set<std::string>> out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& plan) {
            for (auto part : plan) {
                if (json::keyOf(part) != "items") continue;
                for (auto item : part.value().get_array()) {
                    std::set<std::string>& given = out.emplace_back();
                    for (auto field : item.get_object()) {
                        const auto key = json::keyOf(field);
                        if (key == "parts") { given.insert("item.parts"); continue; }
                        if (key != "card") continue;
                        for (auto entry : field.value().get_object()) given.emplace(json::keyOf(entry));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { return out; }
    return out;
}

/// `card` with each field its author did not give as it was in `before`: left out is unchanged, and only an empty value written out clears a field.
void keepUngiven(WorkCard& card, const WorkCard& before, const std::set<std::string>& given)
{
    if (!given.contains("context")) card.context = before.context;
    if (!given.contains("contract")) card.contract = before.contract;
    if (!given.contains("acceptance")) card.acceptance = before.acceptance;
    if (!given.contains("include")) card.include = before.include;
    if (!given.contains("notes")) card.notes = before.notes;
    if (!given.contains("examples")) card.examples = before.examples;
}

/// Makes `edits` (each `<item id or stub path> | <old> | <new>`) in a module's cards and stubs, each at every place its text holds the old words. A test card's contract
/// and examples are the developer card's, so an edit of them is made there. Returns the edits whose words no text holds; "" when every one was made.
std::string editCards(WorkItem& test, WorkItem& dev, std::vector<PlanFile>& stubs, const std::vector<std::string>& edits)
{
    const auto trimmed = [](std::string_view s) {
        const auto from = s.find_first_not_of(" \t\r`"), to = s.find_last_not_of(" \t\r`");
        return from == std::string_view::npos ? std::string{} : std::string{s.substr(from, to + 1 - from)};
    };
    const auto asText = [](std::string said) {   // the cards are shown as JSON, and an author may quote them so
        for (const auto& [from, to] : {std::pair{"\\n", "\n"}, std::pair{"\\\"", "\""}})
            for (std::size_t at = 0; (at = said.find(from, at)) != std::string::npos; at += 1) said.replace(at, 2, to);
        return said;
    };
    const auto inItem = [](WorkItem& item, bool owns, const std::string& edit) {
        bool made = amendText(item.title, {edit});
        made = amendText(item.goal, {edit}) || made;
        made = amendText(item.card.context, {edit}) || made;
        if (owns) made = amendText(item.card.contract, {edit}) || made;
        for (auto* list : {&item.card.acceptance, &item.card.notes, owns ? &item.card.examples : nullptr})
            if (list)
                for (std::string& line : *list) made = amendText(line, {edit}) || made;
        return made;
    };
    std::set<std::string> done;
    std::string unplaced;
    for (const std::string& said : edits) {
        const std::size_t bar = std::min(said.find('|'), said.size());
        const std::string name = trimmed(said.substr(0, bar));
        const auto stub = std::ranges::find(stubs, name, &PlanFile::path);
        const bool named = name == test.id || name == dev.id || stub != stubs.end();
        const std::string edit = trimmed(named ? std::string_view{said}.substr(std::min(bar + 1, said.size())) : std::string_view{said});
        const auto make = [&](const std::string& words) {
            if (stub != stubs.end()) return amendText(stub->content, {words});
            if (name == dev.id) return inItem(dev, true, words);
            if (inItem(test, false, words)) return true;
            return inItem(dev, true, words);
        };
        if (make(edit) || make(asText(edit)) || done.contains(edit)) done.insert(edit);   // one said of both cards is made once, where the words are
        else unplaced += (unplaced.empty() ? "" : "; ") + trimmed(said);
    }
    return unplaced;
}

/// The files a revision takes away: a line `=== REMOVE FILE: <path> ===` each, in `text`, the reply without its file blocks.
std::set<std::string> filesRemoved(const std::string& text)
{
    static const std::regex line(R"((?:^|\n)[ \t]*=== REMOVE FILE:[ \t]*`?([^`\n]*?)`?[ \t]*===)");
    std::set<std::string> out;
    for (std::sregex_iterator it(text.begin(), text.end(), line), end; it != end; ++it) out.insert((*it)[1]);
    return out;
}

/// What stands for `path` until its item writes it, when its author gave nothing: "" where there is nothing neutral to put there.
std::string_view emptyStub(std::string_view path)
{
    if (path.ends_with(".html")) return "<!doctype html><meta charset=\"utf-8\"><body></body>\n";
    if (path.ends_with(".css")) return "/* stub */\n";
    if (path.ends_with(".json")) return "{}\n";
    return {};
}

/// The signatures `stubs` declare.
std::string namesOf(const std::vector<PlanFile>& stubs)
{
    std::string names;
    for (const PlanFile& stub : stubs)
        if (const std::string here = signatureList(stub.content); !here.empty()) names += (names.empty() ? "" : ", ") + here;
    return names;
}

/// The module that assembles the program, of those nothing needs: the one the design gives the file a person opens (`entryFile`, named in its Provides;
/// empty: the kit has none), when one alone is; else the one that needs the most, the last written among equals. Whoever it is writes that file, so the design's
/// owner of it is never given a second.
std::size_t entryModule(const std::vector<DesignModule>& modules, std::string_view entryFile)
{
    std::set<std::size_t> used;
    for (std::size_t i = 0; i < modules.size(); ++i) used.merge(needed(modules, i));
    std::vector<std::size_t> page;
    std::size_t entry = modules.size() - 1, most = 0;
    for (std::size_t i = 0; i < modules.size(); ++i) {
        if (used.contains(i)) continue;
        if (!entryFile.empty() && modules[i].provides.contains(entryFile)) page.push_back(i);
        if (const std::size_t wires = needed(modules, i).size(); wires >= most) { entry = i; most = wires; }
    }
    return page.size() == 1 ? page.front() : entry;
}

/// Whether a review's finding says the new item `dev` is to own the page. Naming the page is not enough: "add a module for the sums, which index.html
/// imports" asks for an owner of the sums, and moving the page to it would take it from the module that wires everything.
bool claimsThePage(const std::string& finding, const std::string& dev)
{
    // Between the item and the verb: the rest of one clause, with no other item in it and no word that makes the page another module's.
    const std::string gap = R"((?:(?!\bimport|\bload|\buse|\bcall|\bso\b|\bby\b|dev-)[^.;]){0,100}?)";
    const std::string page = R"([\s`'"(]*index\.html)";
    const std::regex says{"\\b" + dev + "\\b" + gap + R"(\bown(?:s|er|ing)?(?: of)?(?: the)?(?: page)?)" + page + "|" +
                              page + R"(['"`)]?[^.;]{0,40}?\b(?:owned|written) by\s+[`'"]?)" + dev + "\\b|" +
                              R"(\bno (?:module|card|item) (?:owns|writes))" + page,
                          std::regex::icase};
    return std::regex_search(finding, says);
}

}  // namespace

using files::slurp;
using files::writeFile;

int planPerModule(PlanningRun& run)
{
    auto& args = run.args;
    auto& dir = run.dir;
    auto& request = run.request;
    auto& timeoutSec = run.timeoutSec;
    auto& maxTokensArg = run.maxTokensArg;
    auto& lastSpeedup = run.lastSpeedup;
    auto& barMet = run.barMet;
    auto& kits = run.kits;
    auto& engine = run.engine;
    auto& model = run.model;
    auto& storeDir = run.storeDir;
    auto& designBriefText = run.designBriefText;
    auto& design = run.design;
    auto& designDocText = run.designDocText;
    auto& slots = run.slots;
    auto& lintText = run.lintText;
    auto& problemsByTurn = run.problemsByTurn;
    auto& mendsMade = run.mendsMade;
    auto& rootKit = run.rootKit;
    auto& record = run.record;
    std::string kitId = jobArg(args, "kit");
    if (kitId.empty()) kitId = kitOfDesign(readArtefact(dir, artefact::designBrief, {}), request, kits);
    const KitManifest* kitPtr = kits.find(kitId);
    const std::string testSuffix = kitPtr && !kitPtr->testSuffix.empty() ? kitPtr->testSuffix : ".test.mjs";
    const bool isWebApp = kitPtr && kitPtr->planRules == "web-modules";
    const Surface* surface = kitPtr ? surfaceOf(*kitPtr) : nullptr;
    const std::string entryFile = isWebApp ? "index.html" : surface ? std::string{surface->entryFile} : std::string{};   // what a person opens: one module writes it; empty: none does
    const auto slugOf = [](const std::string& id) { return moduleSlug(id); };
    const std::string modulePath = kitPtr ? kitPtr->modulePath : std::string{};
    const auto canonicalSrc = [&](const std::string& slug) { return moduleSource(modulePath, slug); };
    const auto partRules = partPlannerRules(run.partsOffered);
    const std::string modSysPlain = renderPrompt("planner/module-card-system", {{"obligations", false}}) + partRules;
    const std::string modSysWithObligations = renderPrompt("planner/module-card-system", {{"obligations", true}}) + partRules;
    struct ModuleCards { WorkItem testItem, devItem; std::vector<PlanFile> stubs; };
    std::vector<ModuleCards> authored(design->modules.size());
    std::size_t entryLeaf = entryModule(design->modules, entryFile);   // from the design; only a design with no module that wires anything can lose it to an added one
    /// The design may give the page to another module than the one chosen to write it: its text is put right, so no card is written against it.
    const auto settlePage = [&] {
        if (notePageOwner(designDocText, design->modules, entryLeaf, entryFile)) (void)keepArtefact(dir, artefact::design, {}, designDocText, "planner");
    };
    settlePage();
    /// The file each module is known by, stated once for every prompt: an owner of the page that the design gives no function is known by index.html alone.
    const auto fileOf = [&](std::size_t idx) {
        const DesignModule& m = design->modules[idx];
        if (entryFile.empty() || idx != entryLeaf) return canonicalSrc(slugOf(m.id));
        if (!isWebApp) return entryFile + "` and `" + canonicalSrc(slugOf(m.id));
        return declaresFunctions(m.provides) ? "index.html` and `" + canonicalSrc(slugOf(m.id)) : std::string{"index.html"};
    };
    /// By module revised since the design: the signatures of its cards' stub, which stand in place of the design's `Provides:` (a finding may have changed them).
    std::map<std::size_t, std::string> revisedNames;
    /// The modules and what each provides. `revising` is the one whose cards the reader is shown whole.
    const auto moduleIndex = [&](std::optional<std::size_t> revising) {
        std::string index;
        for (std::size_t i = 0; i < design->modules.size(); ++i) {
            const DesignModule& m = design->modules[i];
            index += "- " + m.id + " (`dev-" + slugOf(m.id) + "`, file: `" + fileOf(i) + "`)";
            const auto revised = revisedNames.find(i);
            const std::string& provides = revised != revisedNames.end() ? revised->second : m.provides;
            if (!provides.empty() && revising != i) index += ": " + provides;
            index += "\n";
        }
        return index;
    };
    /// The developer items module `idx` waits for, by the design as it now stands: those of what it needs and, for the entry (it owns what a person opens and
    /// wires the whole program), of every module that does not wait for it.
    const auto waitsOf = [&](std::size_t idx) {
        std::vector<std::string> out;
        const auto waitFor = [&](std::size_t other) {
            if (const std::string id = "dev-" + slugOf(design->modules[other].id); other != idx && !std::ranges::contains(out, id)) out.push_back(id);
        };
        for (const std::string& need : design->modules[idx].needs)
            for (std::size_t i = 0; i < design->modules.size(); ++i)
                if (design->modules[i].id == need || design->modules[i].id.starts_with(need + ".")) waitFor(i);
        if (!entryFile.empty() && idx == entryLeaf)
            for (std::size_t i = 0; i < design->modules.size(); ++i)
                if (!needed(design->modules, i).contains(idx)) waitFor(i);
        return out;
    };
    /// Whether the item that writes the page waits for module `idx`: until it has, the page is a stub, so no check on it can grade that module.
    const auto pageComesAfter = [&](std::size_t idx) { return isWebApp && idx != entryLeaf && std::ranges::contains(waitsOf(entryLeaf), "dev-" + slugOf(design->modules[idx].id)); };
    /// What module `idx`'s author and its test card are told of the order of the page and the modules; "" when there is nothing to tell.
    const auto pageOrder = [&](std::size_t idx) {
        if (pageComesAfter(idx)) return renderPrompt("planner/page-later", {{"page", "dev-" + slugOf(design->modules[entryLeaf].id)}});
        for (std::size_t other = 0; other < design->modules.size(); ++other)
            if (idx == entryLeaf && pageComesAfter(other)) return renderPrompt("planner/page-checks");
        return std::string{};
    };
    std::mutex sharedMu;
    int totalCalls = 0;

    std::optional<agent::ContextScope> mayRead;   ///< what the authors of a batch may ask for; none while they may not (`context.ask`)
    /// `cardOf`: another module's developer card as this author is shown it, null when it has none.
    const auto authorOne = [&](std::size_t idx, const std::vector<std::string>& reviewNotes, const std::function<const WorkItem*(std::size_t)>& cardOf) -> ModuleRevision {
        ModuleRevision out{.module = idx};
        const auto done = [&out] { out.written = true; return std::move(out); };
        const DesignModule& m = design->modules[idx];
        const std::string slug = slugOf(m.id);
        const std::string testId = "test-" + slug;
        const std::string devId = "dev-" + slug;
        const std::string defaultTest = moduleTest(testSuffix, slug);
        const std::string srcFile = canonicalSrc(slug);
        const bool isEntry = !entryFile.empty() && idx == entryLeaf;
        const std::vector<std::string> testDeps = waitsOf(idx);
        std::vector<std::string> reqDeps{testId};
        reqDeps.insert(reqDeps.end(), testDeps.begin(), testDeps.end());
        const int cardBudget = Plan::scaledCardBudget(Plan::kCardBudgetTokens, testDeps.size(), design->modules.size());   // `Plan::cardBudgetOf` of both cards, once assembled
        std::string depsStr, testDepsStr;
        for (std::size_t i = 0; i < reqDeps.size(); ++i) depsStr += (i ? ", " : "") + reqDeps[i];
        for (std::size_t i = 0; i < testDeps.size(); ++i) testDepsStr += (i ? ", " : "") + testDeps[i];
        std::vector<Section> asked;
        const auto say = [&asked](const char* id, std::string text, bool document = false) {
            if (!text.empty()) asked.push_back({.id = id, .text = std::move(text), .priority = 9, .document = document});
        };
        say("request", "# Request\n" + request + "\n", true);
        if (!designBriefText.empty()) say("brief", "\n# Design Brief\n" + designBriefText + "\n", true);
        // A revision amends the cards its module has: they say what it provides, and the design's line of it may be what a finding found wrong.
        const bool revising = [&] { const std::scoped_lock lk(sharedMu); return !reviewNotes.empty() && !authored[idx].devItem.id.empty(); }();
        say("modules", "\n# All Modules\n" + moduleIndex(revising ? std::optional{idx} : std::nullopt));
        std::string target = "\n# Target Module: " + m.id + "\n";
        if (const std::string existing = baseSource(dir, canonicalSrc(slugOf(m.id))); !existing.empty())
            target += "\n" + renderPrompt("planner/existing-module", {{"path", canonicalSrc(slugOf(m.id))}, {"source", existing}, {"signatures", signatureList(existing)}}) + "\n";
        {
            std::string parts;
            for (const auto& other : design->modules)
                if (other.id.starts_with(m.id + ".")) parts += (parts.empty() ? "" : ", ") + other.id;
            if (!parts.empty()) target += renderPrompt("planner/divided-module", {{"parts", parts}}) + "\n";
        }
        if (!m.prose.empty()) target += m.prose + "\n";
        if (!m.provides.empty() && !revising) target += "Provides: " + m.provides + "\n";
        for (const auto& o : m.observable) target += "Observable: " + o + "\n";
        if (!m.check.empty()) target += "Check: " + m.check + "\n";
        say("target", std::move(target));
        bool hasObligations = false;
        {   // the brief's obligations the design gave this module (`Covers:`): its card is where each gets a check, or none does
            std::string owned;
            const std::vector<std::string> ids = coveredIds(m.covers);
            for (const Obligation& o : obligationsOf(designBriefText))
                if (std::ranges::contains(ids, o.id)) owned += "- " + o.id + ": " + o.text + "\n";
            if (!owned.empty()) {
                hasObligations = true;
                say("obligations", "\n# Obligations it meets\n" + owned);   // which of the brief's they are is what it says: never "as said above"
            }
        }
        std::string names = "\nKit: " + kitId + "\nTest id: " + testId + "\nDev id: " + devId + "\nTest file: " + defaultTest + "\nSource file: " +
                 (!isEntry ? srcFile
                  : isWebApp ? "index.html, which you stub; a script of its own, only if it needs one, is " + srcFile
                             : srcFile + ", which you stub, and " + entryFile + ", which starts the program (its stub is given)") + "\nTest deps: " + (testDepsStr.empty() ? "(none)" : testDepsStr) + "\nDev deps: " + depsStr + "\nCard budget: " + std::to_string(cardBudget) + " tokens\n";
        if (kitPtr && !kitPtr->planBrief.empty()) names += "Kit brief: " + kitPtr->planBrief + "\n";
        // What the kit already supplies, read from the files themselves with its signatures: an author not told writes a card for a helper that is there
        // (calc-haiku-8), and one told only the names writes a test contract that cannot name the call (calc-haiku-11: createDom, startServer).
        const std::string order = pageOrder(idx);
        if (!order.empty()) names += order + "\n";
        say("names", std::move(names));
        if (kitPtr)
            if (const std::string supplied = suppliedView(*kitPtr, SuppliedDetail::signatures, kSuppliedRoom); !supplied.empty()) say("supplied", supplied + "\n");
        std::string upstreamContracts;
        {
            std::vector<std::string> leafIds;
            for (const auto& leaf : design->modules) leafIds.push_back(leaf.id);
            std::set<std::size_t> around;
            if (!reviewNotes.empty()) {
                std::string allNotes;
                for (const auto& note : reviewNotes) allNotes += "- " + note + "\n";
                around = leavesNamed(allNotes, leafIds);
            }
            for (std::size_t j = 0; j < design->modules.size(); ++j) {
                const bool neededByMe = std::ranges::find(m.needs, design->modules[j].id) != m.needs.end() ||
                                        std::ranges::contains(testDeps, "dev-" + slugOf(design->modules[j].id));
                const bool needsMe = !reviewNotes.empty() && std::ranges::find(design->modules[j].needs, m.id) != design->modules[j].needs.end();
                if (neededByMe || needsMe) around.insert(j);
            }
            around.erase(idx);
            std::string others;
            for (const std::size_t j : around)
                if (const WorkItem* other = cardOf(j)) others += "## " + other->id + "\n" + other->card.contract + "\n";
            if (!others.empty()) {
                if (reviewNotes.empty()) upstreamContracts = "\n# Upstream Module Contracts\n" + others;
                else say("neighbours", "\n# Contracts you must agree with\n" + others, true);
            }
        }
        if (!reviewNotes.empty()) {   // a revision amends its own earlier cards; authored afresh it repeats what the design says and drops the finding
            std::string previous, findings;
            {
                std::scoped_lock lk(sharedMu);
                if (!authored[idx].devItem.id.empty()) previous = cardsText({&authored[idx].testItem, &authored[idx].devItem}, authored[idx].stubs);
            }
            for (const auto& note : reviewNotes) findings += "- " + note + "\n";
            say("revision", "\n" + renderPrompt("planner/revision", {{"previous", previous}, {"findings", findings}, {"edits", run.policy.edits() && revising}}) + "\n");
        }
        // Fitted like any other turn, and recorded. Nothing here can give way: a request past the window is refused by the engine client, and says so.
        const std::string& modSysPrompt = hasObligations ? modSysWithObligations : modSysPlain;
        const agent::TokenScale scale = agent::tokenScale(*engine, {}, dir);
        const std::string system = mayRead ? modSysPrompt + "\n" + agent::howToAsk(mayRead->as({.role = agent::ContextRole::cardAuthor, .item = m.id})) : modSysPrompt;
        const ReviewRoom room = reviewRoom(*engine, system, scale);
        std::string baseUser;
        if (!upstreamContracts.empty()) {
            const Composed baseComposed = compose(asked, room.cheap, [&](std::string_view t) { return scale.tokens(t); });
            for (const std::string& text : baseComposed.texts) baseUser += text;
            say("neighbours", upstreamContracts, true);
        }
        const Composed composed = compose(std::move(asked), room.cheap, [&](std::string_view t) { return scale.tokens(t); });
        std::string mUser;
        for (const std::string& text : composed.texts) mUser += text;
        /// The cards a reply holds, with what the harness owns set from the design, or why they are refused. A refusal the author can put right only.
        const auto cardsFrom = [&](const std::string& content, bool hollowAsked) -> std::expected<ModuleCards, std::string> {
            std::string withoutBlocks;
            auto stubs = extractFileBlocks(content, withoutBlocks);
            std::optional<ModuleCards> before;   // what a revision amends: whatever it leaves out stays
            if (!reviewNotes.empty()) {
                const std::scoped_lock lk(sharedMu);
                if (!authored[idx].devItem.id.empty()) before = authored[idx];
            }
            const bool byEdits = before && run.policy.edits();
            const std::vector<std::string> edits = byEdits ? takeEdits(withoutBlocks) : std::vector<std::string>{};
            if (!edits.empty())
                if (const std::string unplaced = editCards(before->testItem, before->devItem, before->stubs, edits); !unplaced.empty())
                    return std::unexpected("these edits quote words that are not in the text they name: " + unplaced);
            std::expected<Plan, std::string> parsed;
            std::vector<std::set<std::string>> given;
            if (byEdits && !withoutBlocks.contains("\"items\"")) {   // edits, new stubs or a dispute alone: the cards are as they were but for those
                if (edits.empty() && stubs.empty() && filesRemoved(withoutBlocks).empty() && disputesIn(content).empty())
                    return std::unexpected(std::string{"it holds no REPLACE line, no FILE block, no JSON object and no dispute"});
                parsed->items = {before->testItem, before->devItem};
                for (const PlanFile& stub : stubs)
                    if (!std::ranges::contains(before->stubs, stub.path, &PlanFile::path) && !std::ranges::contains(parsed->items[1].files, stub.path)) parsed->items[1].files.push_back(stub.path);
                for (WorkItem& item : parsed->items) item.deps.clear();   // the harness's
            } else {
                const std::string rawJson = jsonObject(withoutBlocks);
                if (rawJson.empty()) return std::unexpected(std::string{"missing JSON object"});
                const std::size_t itemsPos = rawJson.find("\"items\"");
                if (itemsPos == std::string::npos) return std::unexpected(std::string{"missing items array"});
                const std::size_t arrOpen = rawJson.find('[', itemsPos);
                const std::size_t arrClose = rawJson.rfind(']');
                if (arrOpen == std::string::npos || arrClose == std::string::npos || arrClose <= arrOpen) return std::unexpected(std::string{"malformed items array"});
                const std::string itemsRead = "{\"schema\":\"plan-4\",\"task\":\"t\",\"kit\":\"" + kitId + "\",\"project\":\"app\",\"reasons\":[\"m\"],\"limitations\":[],\"items\":["
                                            + rawJson.substr(arrOpen + 1, arrClose - arrOpen - 1) + "]}";
                parsed = Plan::read(itemsRead);
                if (!parsed) return std::unexpected(parsed.error());
                given = cardFieldsGiven(itemsRead);
                if (parsed->items.size() != 2) {
                    // Match by id/role to report exactly which expected item is missing, duplicated, or extra.
                    std::vector<std::string> seenIds, duplicates, extra;
                    std::map<std::string, int> counts;
                    int testCount = 0, devCount = 0;
                    for (const WorkItem& it : parsed->items) {
                        seenIds.push_back(it.id.empty() ? "(unnamed)" : it.id);
                        if (!it.id.empty() && ++counts[it.id] == 2) duplicates.push_back(it.id);
                        if (it.id == testId || workOf(it) == Work::tests) ++testCount;
                        else if (it.id == devId || workOf(it) == Work::code) ++devCount;
                        if (!it.id.empty() && it.id != testId && it.id != devId) extra.push_back(it.id);
                    }
                    std::string detail;
                    const auto addPart = [&](std::string_view label, const std::vector<std::string>& list) {
                        if (list.empty()) return;
                        if (!detail.empty()) detail += "; ";
                        detail += label;
                        for (std::size_t i = 0; i < list.size(); ++i) detail += (i ? ", " : "") + ("'" + list[i] + "'");
                    };
                    std::vector<std::string> missing;
                    if (testCount == 0) missing.push_back(testId);
                    if (devCount == 0) missing.push_back(devId);
                    addPart("missing ", missing);
                    addPart("duplicate ", duplicates);
                    addPart("extra ", extra);
                    if (detail.empty()) addPart("got ", seenIds);
                    return std::unexpected(std::format("expected 2 items ({} and {}), got {}: {}", testId, devId, parsed->items.size(), detail));
                }
            }
            given.resize(2);
            WorkItem& ti = parsed->items[0];
            WorkItem& di = parsed->items[1];
            if (workOf(ti) != Work::tests && workOf(di) == Work::tests) { std::swap(ti, di); std::swap(given[0], given[1]); }
            const auto stubOf = [&stubs](const std::string& path) { return std::ranges::find(stubs, path, &PlanFile::path); };
            if (before) {
                keepUngiven(ti.card, before->testItem.card, given[0]);
                keepUngiven(di.card, before->devItem.card, given[1]);
                if (!given[0].contains("item.parts")) ti.parts = before->testItem.parts;
                if (!given[1].contains("item.parts")) di.parts = before->devItem.parts;
                std::set<std::string> removed = filesRemoved(withoutBlocks);
                std::erase_if(removed, [&](const std::string& path) { return (isEntry && path == entryFile) || stubOf(path) != stubs.end(); });
                std::erase_if(di.files, [&](const std::string& path) { return removed.contains(path); });
                for (const std::string& path : before->devItem.files)
                    if (!removed.contains(path) && !std::ranges::contains(di.files, path)) di.files.push_back(path);
                for (const PlanFile& stub : before->stubs)
                    if (!removed.contains(stub.path) && stubOf(stub.path) == stubs.end()) stubs.push_back(stub);
            }
            const auto leftOut = [&](const std::string& what, const std::string& why) { (void)recordDropped(dir, "planner", "cards of " + m.id, what, why); };
            // Ids, test files, dependencies and gates are the design's and the harness's: what the model wrote for them is not judged, only replaced.
            ti.id = testId;
            di.id = devId;
            ti.complexity = std::clamp(ti.complexity, 1, 5);
            di.complexity = std::clamp(di.complexity, 1, 5);
            const bool proposal = run.partsOffered && di.parts.size() == 1 && !di.parts.front().outputRef.empty();
            const bool pinned = proposal && !di.parts.front().ref.empty();
            const auto& testFile = proposal ? di.parts.front().test : defaultTest;
            const auto& primary = pinned ? di.parts.front().module : srcFile;
            ti.files = {testFile};   // the tester writes its test file and nothing else; the developer never writes it
            const auto anothers = [&](const std::string& f) {   // a test, another module's source, or what a person opens when this is not the module that writes it
                return f.starts_with("tests/") || (!isEntry && !entryFile.empty() && f == entryFile) || std::ranges::any_of(design->modules, [&](const DesignModule& other) {
                    return other.id != m.id && canonicalSrc(slugOf(other.id)) == f && f != srcFile; });
            };
            std::erase_if(di.files, [&](const std::string& f) {
                if (!anothers(f)) return false;
                if (f != testFile) leftOut(f, "the developer card of " + m.id + " lists it, and another item writes it");
                return true;
            });
            std::erase_if(stubs, [&](const PlanFile& stub) { return anothers(stub.path); });
            if (di.files.empty()) di.files = {primary};
            else if (std::ranges::find(di.files, primary) == di.files.end()) {
                // A module that is only the page has no script of its own: forced to write one, it writes a file nothing imports, which the drive refuses.
                const bool pageOnly = isWebApp && std::ranges::find(di.files, "index.html") != di.files.end() &&
                                      std::ranges::none_of(stubs, [&](const PlanFile& s) { return s.path == srcFile; });
                if (!pageOnly) di.files.insert(di.files.begin(), primary);
            }
            if (const std::string& shown = std::ranges::find(di.files, primary) != di.files.end() ? primary : std::string{"index.html"};
                std::ranges::find(ti.card.include, shown) == ti.card.include.end())
                ti.card.include.push_back(shown);
            ti.gate.tests = {testFile};
            di.gate.tests = {testFile};
            if (std::ranges::find(di.card.include, testFile) == di.card.include.end()) di.card.include.push_back(testFile);
            if (auto said = di.deps; !said.empty()) {
                std::erase_if(said, [&](const std::string& d) { return std::ranges::find(reqDeps, d) != reqDeps.end(); });
                for (const auto& d : said) leftOut(d, "the developer card of " + m.id + " depends on it, and the design does not");
            }
            ti.deps = testDeps;
            di.deps = reqDeps;
            if (isEntry && !std::ranges::contains(di.files, entryFile)) di.files.push_back(entryFile);
            // One contract and one set of examples a module, the developer card's: two copies written apart differ, and the code is then built to one and
            // tested against the other. An author that wrote either on the test card alone is taken at its word. The test card says whose the contract is.
            if (di.card.contract.empty()) di.card.contract = ti.card.contract;
            if (di.card.examples.empty()) di.card.examples = ti.card.examples;
            if (before && !given[1].contains("item.parts")) {
                for (auto& choice : di.parts) {
                    if (choice.outputRef.empty()) continue;
                    choice.contract = di.card.contract;
                    choice.examples = di.card.examples;
                }
            }
            ti.card.contract = testsContract(di, testFile);
            ti.card.examples = di.card.examples;
            if (!order.empty() && !std::ranges::contains(ti.card.notes, order)) ti.card.notes.push_back(order);   // the tester sees only its card
            {   // what is missing from the pair, all of it at once
                std::string lacking;
                if (di.card.contract.empty()) lacking = devId + ": empty contract";
                if (di.card.examples.size() < 3) lacking += (lacking.empty() ? "" : "; ") + devId + ": need >= 3 examples, it has " + std::to_string(di.card.examples.size());
                if (!lacking.empty()) return std::unexpected(lacking);
            }
            if (hollowAcceptance(di.card.acceptance)) {
                if (!hollowAsked) return std::unexpected(renderPrompt("planner/hollow-acceptance"));
                // Asked once and answered the same way: the card's own worked examples are what can be observed. One card never costs the whole plan.
                for (const auto& example : di.card.examples) di.card.acceptance.push_back("Observable: " + example);
                std::println(stderr, "llm-planner: per-module '{}': acceptance taken from the card's examples", m.id);
            }
            std::string stubless;
            for (const auto& f : di.files) {
                const auto itS = stubOf(f);
                const bool isJs = f.ends_with(".js") || f.ends_with(".mjs");
                if (itS == stubs.end()) {
                    if (pinned) continue;   // projectParts verifies the pin and supplies the editable files, except for replacements
                    if (f == "src/main.cpp") continue;   // mendPlan gives it an empty main
                    if (const std::string_view empty = emptyStub(f); !empty.empty()) stubs.push_back({f, std::string{empty}});
                    else if (namesSourceFile(f)) stubless += (stubless.empty() ? "" : "; ") + ((isJs ? "missing FILE block with export declarations for " : "missing FILE block for ") + f);
                } else if (isJs && itS->content.find("export ") == std::string::npos && itS->content.find("export{") == std::string::npos && declaresFunctions(di.card.contract))
                    stubless += (stubless.empty() ? "" : "; ") + ("stub FILE block for " + f + " has no export declarations");
            }
            // A module's own header, which its stub includes and nothing gives: nothing that uses the module would compile.
            static const std::regex included(R"re(#[ \t]*include[ \t]*"([^"\n]+)")re");
            std::set<std::string> headerless;
            for (const PlanFile& stub : stubs)
                for (std::sregex_iterator it(stub.content.begin(), stub.content.end(), included), end; it != end; ++it) {
                    const std::string header = fs::path{(*it)[1].str()}.filename().string();
                    if (fs::path{header}.stem() != slug || std::ranges::any_of(stubs, [&](const PlanFile& s) { return fs::path{s.path}.filename() == header; })) continue;
                    if (!baseSource(dir, "src/" + header).empty() || !headerless.insert(header).second) continue;
                    stubless += (stubless.empty() ? "" : "; ") + ("missing FILE block for the header " + header + ", which " + stub.path + " includes");
                }
            if (!stubless.empty()) return std::unexpected(stubless);
            // What a plan holds every item to (card size, entry lengths, paths) is held here, to this pair: found at assembly it would refuse the whole plan.
            Plan pair;
            pair.kit = kitId;
            pair.items = {ti, di};
            for (auto& item : pair.items) std::erase_if(item.deps, [&](const std::string& d) { return d != testId; });
            if (const auto ok = pair.validate(cardBudget); !ok) return std::unexpected(ok.error().text);
            const bool usedByOthers = std::ranges::any_of(design->modules, [&](const DesignModule& other) {
                return other.id != m.id && std::ranges::any_of(other.needs, [&](const std::string& need) { return need == m.id || m.id.starts_with(need + "."); }); });
            pair.scaffold = stubs;
            if (const std::string script = isWebApp && !usedByOthers ? unloadedScript(pair, pair.items[1]) : std::string{}; !script.empty())
                return std::unexpected(renderPrompt("planner/unloaded-script", {{"problem", unloadedScriptText(script, devId)}, {"script", script}}));
            recordOverLimit(dir, "planner", "cards of " + m.id, pair.overLimit(cardBudget));
            return ModuleCards{std::move(ti), std::move(di), std::move(stubs)};
        };
        const auto keep = [&](ModuleCards cards) {
            const std::scoped_lock lk(sharedMu);
            authored[idx] = std::move(cards);
        };
        // Cards authored for this very request are on disk: a planning job run again pays only for the modules that failed.
        const auto keptFor = [&](const std::string& userText) { return dir / "planner" / "cards" / (slug + "-" + std::to_string(std::hash<std::string>{}(system + userText)) + ".md"); };
        const fs::path kept = keptFor(mUser);
        const auto tryKept = [&](const fs::path& file) {
            if (!fs::exists(file)) return false;
            if (const std::string before = slurp(file); auto cards = cardsFrom(before, true)) { keep(std::move(*cards)); out.lacks = missingIn(before); return true; }
            return false;
        };
        if (reviewNotes.empty() && (tryKept(kept) || (!baseUser.empty() && tryKept(keptFor(baseUser))))) return done();
        std::string err, refused;
        int timesRefused = 0;
        bool hollowAsked = false;
        std::optional<agent::ContextDesk> desk;
        if (mayRead) desk.emplace(mayRead->as({.role = agent::ContextRole::cardAuthor, .item = m.id}), *run.runStore, storeDir);
        std::vector<ChatMessage> convo{{"system", system}, {"user", mUser}};   // with what its author asked for and was shown
        for (int attempt = 1; attempt <= 6; ++attempt) {
            if (agent::providerStopped()) {   // nothing more is asked: a module the stop skips is neither counted nor blamed
                if (attempt == 1) return out;
                break;
            }
            std::vector<ChatMessage> msgs = convo;
            if (!refused.empty()) {
                msgs.push_back({"assistant", refused});
                msgs.push_back({"user", renderPrompt("planner/card-rejected", {{"error", err}, {"edits", run.policy.edits() && revising}})});
            }
            int callNum = 0;
            {
                const std::scoped_lock lk(sharedMu);
                callNum = ++totalCalls;
                if (attempt == 1) {
                    ReviewText sent;
                    sent.record = composeLine(callNum, composed.record, m.id, room.cheap, composed.over);
                    recordCompose(dir, sent);
                }
            }
            agent::ContextCall made{.engine = *engine,
                                    .call = {"call/planner/mod-" + slug + "/a" + std::to_string(attempt), "planner " + m.id, "planner", m.id, "planner", attempt, callNum},
                                    .timeoutSec = timeoutSec,
                                    .limit = [&](const std::vector<ChatMessage>& messages) { return longReplyBudget(*engine, messages, maxTokensArg).tokens; },
                                    .then = "Now write your cards.",
                                    .answers = [](std::string_view text) { return text.contains('{') || text.contains("=== FILE:"); }};
            const std::size_t before = msgs.size();
            const auto reply = agent::askWithContext(model, desk ? &*desk : nullptr, msgs, made);
            convo.insert(convo.end(), msgs.begin() + static_cast<std::ptrdiff_t>(before), msgs.end());
            const agent::ModelCall& call = made.call;
            if (reply) {
                const ReadReply read = readReply(reply->finishReason, ReplyNeeds::ended, made.lastLimit);
                auto cards = read.usable() ? cardsFrom(reply->content, hollowAsked) : std::unexpected(read.refusal + (run.policy.edits() && revising ? ": give fewer and shorter edits" : ": give both cards whole, in fewer words"));
                if (cards) {
                    if (reviewNotes.empty()) writeFile(kept, reply->content);
                    else out.disputes = disputesIn(reply->content);
                    out.lacks = missingIn(reply->content);
                    keep(std::move(*cards));
                    model.accepted(call);
                    return done();
                }
                err = cards.error();
                refused = reply->content;
                hollowAsked = hollowAsked || err == renderPrompt("planner/hollow-acceptance");
                // Counted across rounds: a revision refused as the last one was is asked once, not twice more (calc-haiku-full-1: every round re-asked six
                // modules twice each for a stub the review had made impossible).
                timesRefused = model.refused(call, {.kind = "card-refused", .reason = err, .reply = reply->content});
                const bool hollowOnce = err == renderPrompt("planner/hollow-acceptance") && timesRefused == agent::kRefusalsToStop;   // the hollow refusal is shown its examples once more
                if (timesRefused >= agent::kRefusalsToStop && !hollowOnce) break;
                continue;
            }
            err = reply.error();   // a passing fault is the engine client's to ask again; the same request is not sent from here a second time
            break;
        }
        if (!reviewNotes.empty() && timesRefused >= agent::kRefusalsToStop) {   // its cards stood before these findings, and the harness refuses what they ask: said, for the review
            const std::scoped_lock lk(sharedMu);
            if (!authored[idx].devItem.id.empty()) out.refused = err;
        }
        std::println(stderr, "llm-planner: per-module '{}' failed: {}", m.id, err);
        return out;
    };

    const auto runBatch = [&](const std::vector<std::pair<std::size_t, std::vector<std::string>>>& batch) -> std::vector<ModuleRevision> {
        const std::size_t workers = std::max<std::size_t>(1, std::min<std::size_t>(static_cast<std::size_t>(std::max(1, slots)), batch.size()));
        std::vector<ModuleRevision> made(batch.size());
        // A revision is shown its neighbours' cards as revised by those `workers` or more places before it, which it waits for, and as they were for the rest:
        // the same whatever order the replies come in, so a job run again asks what this one asked and is given its replies.
        std::vector<WorkItem> were;
        for (const ModuleCards& cards : authored) were.push_back(cards.devItem);
        std::vector<char> done(batch.size(), 0);
        std::condition_variable someDone;
        const auto revisedBefore = [&](std::size_t pos, std::size_t at) { return at + workers <= pos; };
        const auto partsId = jobArg(args, "parts-id");
        if (run.context.everyRoleAsks() || !partsId.empty()) {   // one snapshot a batch: its authors are shown the same, whoever is answered first
            Plan cards;
            cards.task = request;
            cards.kit = kitId;
            for (const ModuleCards& module : authored)
                if (!module.devItem.id.empty()) cards.items.insert(cards.items.end(), {module.testItem, module.devItem});
            mayRead = agent::ContextScope::open(dir, cards.items.empty() ? nullptr : &cards, {.role = agent::ContextRole::cardAuthor});
            if (!partsId.empty()) mayRead->offerParts(dir, partsId);
        }
        parallelFor(batch.size(), workers, [&](std::size_t pos) {
            const auto& [idx, notes] = batch[pos];
            const auto cardOf = [&, pos](std::size_t j) -> const WorkItem* {
                const auto at = static_cast<std::size_t>(std::ranges::find(batch, j, &std::pair<std::size_t, std::vector<std::string>>::first) - batch.begin());
                const WorkItem& card = at < batch.size() && revisedBefore(pos, at) ? authored[j].devItem : were[j];
                return card.id.empty() ? nullptr : &card;
            };
            if (!notes.empty()) {
                std::unique_lock lk(sharedMu);
                someDone.wait(lk, [&] {
                    for (std::size_t at = 0; at < pos; ++at)
                        if (revisedBefore(pos, at) && !done[at]) return false;
                    return true;
                });
            }
            if (!agent::providerStopped()) { std::scoped_lock lk(sharedMu); events::progress(static_cast<int>(pos), static_cast<int>(batch.size()), "planning " + design->modules[idx].id); }
            made[pos] = authorOne(idx, notes, cardOf);   // one that fails stops no other
            { const std::scoped_lock lk(sharedMu); done[pos] = 1; }
            someDone.notify_all();
        });
        for (std::size_t pos = 0; pos < batch.size(); ++pos) {   // between batches, so that every author of one batch is shown the same
            const auto& [idx, notes] = batch[pos];
            if (!made[pos].written || notes.empty()) continue;
            if (std::string names = namesOf(authored[idx].stubs); !names.empty()) revisedNames[idx] = std::move(names);
        }
        return made;
    };

    /// Whose each stub is that neither an item lists nor a module gives its name, a line `<module id> <path>` each: a plan does not say it, and a job run again
    /// would have the wrong author put it right.
    constexpr const char* kStubWriters = "stubWriters";
    const auto writtenByName = [&](std::size_t idx, const std::string& path) {
        return std::ranges::contains(authored[idx].devItem.files, path) || (namesSourceFile(path) && fs::path{path}.stem() == slugOf(design->modules[idx].id));
    };
    const auto noteStubWriters = [&] {
        std::string writers;
        for (std::size_t i = 0; i < authored.size(); ++i)
            for (const PlanFile& stub : authored[i].stubs)
                if (!writtenByName(i, stub.path)) writers += design->modules[i].id + " " + stub.path + "\n";
        if (writers == factOf(run, kStubWriters)) return;
        if (const auto noted = run.findings.desk().note(kStubWriters, std::move(writers)); !noted) std::println(stderr, "llm-planner: findings: {}", noted.error());
    };
    const auto assemble = [&]() -> Plan {
        Plan p;
        p.task = request;
        p.kit = kitId;
        p.project = "app";
        p.reasons = {"Per-module plan from design.md"};
        std::set<std::string> seenStubs;
        for (std::size_t i = 0; i < authored.size(); ++i) {
            const ModuleCards& mc = authored[i];
            if (mc.testItem.id.empty()) continue;   // a module the review asked for whose cards could not be made: the plan goes on without it
            const std::vector<std::string> waits = waitsOf(i);   // as the design is now: a module may have been added since these cards were written
            p.items.push_back(mc.testItem);
            p.items.back().deps = waits;
            p.items.push_back(mc.devItem);
            p.items.back().deps = {mc.testItem.id};
            p.items.back().deps.insert(p.items.back().deps.end(), waits.begin(), waits.end());
            for (const auto& s : mc.stubs)
                if (seenStubs.insert(s.path).second) p.scaffold.push_back(s);
        }
        for (auto& item : p.items) std::erase_if(item.deps, [&](const std::string& d) { return !p.find(d); });
        seedPlanFromBase(p, dir);   // a run on an existing product starts every workspace from it
        showTestersTheSource(p);
        for (const auto& m : mendPlan(p, rootKit(p))) mendsMade.push_back({totalCalls, m});
        for (const auto& m : waitForCalledModules(p)) mendsMade.push_back({totalCalls, m});
        Canvas mended;
        for (const auto& m : mendScaffoldImports(p, &mended)) mendsMade.push_back({totalCalls, m});
        if (!mended.paths().empty()) AttemptLog(dir, "mend-plan", 0).record(mended);
        return p;
    };

    /// Why a plan cannot be run, by the rule every plan is held to (plan_scaffold.hpp); empty when it can. A plan is checked once, however often it is asked about.
    std::string judgedPlan;
    PlanProblems judgement;
    const auto refusalOf = [&](const Plan& plan) -> const PlanProblems& {
        if (std::string text = plan.toJson(); text != judgedPlan) {
            const auto view = run.projected(plan);
            if (!view) judgement = {{"part-binding", {}, {}, view.error()}};
            else {
                const auto ok = canRun(*view, kits);
                judgement = ok ? PlanProblems{} : ok.error();
            }
            judgedPlan = std::move(text);
        }
        return judgement;
    };
    PlanCheckDesk checks{run.findings.desk(), [&] {
        PlanCheckDesk::Modules out{.ids = {}, .writerOf = [&](const std::string& path) -> std::optional<std::size_t> {
            for (std::size_t i = 0; i < authored.size(); ++i)
                if (std::ranges::contains(authored[i].devItem.files, path) || std::ranges::contains(authored[i].testItem.files, path) || std::ranges::contains(authored[i].stubs, path, &PlanFile::path)) return i;
            return !entryFile.empty() && path == entryFile ? std::optional{entryLeaf} : std::nullopt;
        }};
        for (const DesignModule& leaf : design->modules) out.ids.push_back(leaf.id);
        return out;
    }};
    /// What every planner path holds a plan to: the plan's own checks, whether it can be run, and the functions of the existing product that a contract no longer keeps.
    const auto planProblems = [&](const Plan& plan) {
        PlanProblems found;
        for (const ChangedSignature& changed : changedSignatures(plan)) found.push_back({std::string{kKeptSignature}, {changed.item}, {changed.file, changed.signature}, changed.toText()});
        const auto view = run.projected(plan);
        if (!view) found.push_back({"part-binding", {}, {}, view.error()});
        else {
            std::ranges::move(checkPlan(*view, rootKit(*view)), std::back_inserter(found));
            std::ranges::copy(refusalOf(plan), std::back_inserter(found));
        }
        return found;
    };
    const auto ofThePlan = [](std::string_view rule, const std::string&) { return rule != kUnmetCall && rule != kAskedValue; };   // the rules of `planProblems`
    const auto ofTheCalls = [](std::string_view rule, const std::string&) { return rule == kUnmetCall; };
    const auto unmetProblems = [&](const Plan& plan) {
        PlanProblems found;
        for (const UnmetCall& call : unmetCalls(plan)) found.push_back(problemOf(call, plan));
        return found;
    };
    /// What `made`'s authors say they need of another module and were not given: its owner's to state. One no module has is nobody's, and stays on record.
    const auto lackedIn = [&](const std::vector<ModuleRevision>& made) {
        PlanProblems found;
        for (const ModuleRevision& revision : made)
            for (const MissingValue& value : revision.lacks) {
                const auto owner = std::ranges::find_if(design->modules, [&](const DesignModule& one) { return slugOf(one.id) == slugOf(value.module); });
                const std::string reader = "dev-" + slugOf(design->modules[revision.module].id);
                if (owner == design->modules.end()) std::println(stderr, "llm-planner: warning: {} needs from {}, which has no card: {}", design->modules[revision.module].id, value.module, value.what);
                else if (static_cast<std::size_t>(owner - design->modules.begin()) == revision.module) continue;
                found.push_back({std::string{kAskedValue}, owner == design->modules.end() ? std::vector<std::string>{} : std::vector{"dev-" + slugOf(owner->id)}, {reader, value.module, value.what},
                                 renderPrompt("planner/asked-of-module", {{"reader", reader}, {"what", value.what}})});
            }
        return found;
    };
    Plan finalPlan;
    /// Puts what is `asked` to its authors and takes the plan as they leave it.
    const auto putRight = [&](const std::vector<PlanCheckDesk::Asked>& asked) {
        std::vector<ModuleRevision> made = runBatch(notesOf(asked));   // one that writes no usable cards keeps those it had
        for (ModuleRevision& revision : made) {   // a dispute that names no id is about the one it was asked of, or the one whose name it says
            std::vector<const PlanCheckDesk::Asked*> of;
            for (const auto& work : asked)
                if (std::ranges::contains(work.modules, revision.module)) of.push_back(&work);
            for (FindingDispute& dispute : revision.disputes) {
                if (!dispute.id.empty()) continue;
                const auto named = std::ranges::find_if(of, [&](const auto* work) { return std::ranges::any_of(work->problem.over, [&](const std::string& name) { return dispute.about.contains(name); }); });
                if (of.size() == 1) dispute.id = of.front()->id;
                else if (named != of.end()) dispute.id = (*named)->id;
            }
        }
        finalPlan = assemble();
        noteStubWriters();
        for (const auto& work : asked) checks.answered(work, made, finalPlan);
        return made;
    };
    /// What `made`'s authors could not get from another module goes to the card that owns it: their request otherwise reaches nobody. With `unsaid`, so does a field
    /// that a card reads from a record and its owner's never says (any other call read from prose is not sure enough to rewrite a card for). One round: what the
    /// owners ask in their turn, and what they did not state, is on record.
    const auto askOwners = [&](const std::string& pass, const std::vector<ModuleRevision>& made, bool unsaid) {
        const auto fieldsUnsaid = [&] {
            PlanProblems found;
            if (unsaid)
                for (const UnmetCall& call : unmetCalls(finalPlan))
                    if (!call.owner.empty()) found.push_back(problemOf(call, finalPlan));
            return found;
        };
        const PlanProblems values = lackedIn(made);
        PlanProblems wanted = values;
        std::ranges::move(fieldsUnsaid(), std::back_inserter(wanted));
        if (wanted.empty()) return;
        checks.begin(pass, finalPlan);
        const auto asked = checks.ask(wanted);
        if (asked.empty()) return;
        std::println(stderr, "llm-planner: {} module(s) asked to state what others need of them", notesOf(asked).size());
        const Plan were = finalPlan;
        const std::vector<ModuleRevision> stated = putRight(asked);
        checks.begin(pass + "/stated", finalPlan);
        PlanProblems left = fieldsUnsaid();
        for (const PlanProblem& value : values) {   // a value is stated when the card that owns it was written again to say it
            const auto cards = [&](const Plan& plan) { const WorkItem* owner = value.items.empty() ? nullptr : plan.find(value.items.front()); return owner ? owner->card.contract : std::string{}; };
            if (cards(were) == cards(finalPlan)) left.push_back(value);
        }
        checks.settle(left, [&](std::string_view rule, const std::string& key) { return (unsaid && rule == kUnmetCall) || std::ranges::contains(values, key, &PlanProblem::key); });
        checks.raise(lackedIn(stated));
    };
    std::optional<Plan> sound;   // the last assembled plan that can be run and that no review held
    const auto keepIfSound = [&](const Plan& plan) { if (refusalOf(plan).empty()) sound = plan; };

    /// The cards of every module as `plan` holds them (`ModuleSet::adopt`). A stub goes to the item that writes its file, and a header to the module it is named after.
    const auto adopt = [&](const Plan& plan) {
        const std::vector<ModuleCards> were = std::exchange(authored, std::vector<ModuleCards>(design->modules.size()));
        std::set<std::string> placed;
        const std::string writers = "\n" + factOf(run, kStubWriters);
        for (std::size_t i = 0; i < authored.size(); ++i) {
            const std::string slug = slugOf(design->modules[i].id);
            const WorkItem *test = plan.find("test-" + slug), *dev = plan.find("dev-" + slug);
            if (!test || !dev) continue;
            authored[i] = {*test, *dev, {}};
            for (const PlanFile& file : plan.scaffold)
                if (writtenByName(i, file.path) || writers.contains("\n" + design->modules[i].id + " " + file.path + "\n")) {
                    authored[i].stubs.push_back(file);
                    placed.insert(file.path);
                }
            if (i < were.size() && were[i].devItem.id == dev->id && namesOf(were[i].stubs) == namesOf(authored[i].stubs)) continue;
            if (std::string names = namesOf(authored[i].stubs); !names.empty() && i < were.size() && !were[i].devItem.id.empty()) revisedNames[i] = std::move(names);
        }
        const Plan again = assemble();
        for (const PlanFile& file : plan.scaffold)   // what no item writes and the harness does not add by itself: whoever wires the program keeps it
            if (!placed.contains(file.path) && std::ranges::find(again.scaffold, file.path, &PlanFile::path) == again.scaffold.end()) authored[entryLeaf].stubs.push_back(file);
    };

    if (run.takenUp.plan) {
        finalPlan = *run.takenUp.plan;   // `reviewModulePlan` adopts it, once the modules its rounds added are known
    } else {
        beginAuthoring(run);
        const bool deferEntry = design->modules.size() > 1 && !entryFile.empty() && entryLeaf < design->modules.size();
        std::vector<std::pair<std::size_t, std::vector<std::string>>> initialBatch;
        for (std::size_t i = 0; i < design->modules.size(); ++i)
            if (!deferEntry || i != entryLeaf) initialBatch.push_back({i, {}});
        std::vector<ModuleRevision> made = runBatch(initialBatch);
        if (deferEntry && !agent::providerStopped()) {
            // Author the entry/integrator after the modules it wires so it reads their finished contracts on its first pass;
            // still run even if an earlier module failed so a single failure never stops other cards from being authored and kept.
            std::vector<ModuleRevision> entryMade = runBatch({{entryLeaf, {}}});
            made.push_back(std::move(entryMade.front()));
        }
        if (!std::ranges::all_of(made, &ModuleRevision::written)) { record(false, totalCalls); return 1; }
        finalPlan = assemble();
        noteStubWriters();
        // Before anything reviews or builds the plan: a field read from a record that its owner's card never says goes with what the authors ask for.
        askOwners("asked", made, true);
    }
    if (!run.planReviewEnabled) keepIfSound(finalPlan);   // else a review says first whether it may stand
    const auto fixStaticScaffolds = [&](const std::string& after) {
        if (!isWebApp) return;
        for (int sp = 0; sp < 2; ++sp) {
            checks.begin(after + "/stubs" + std::to_string(sp + 1), finalPlan);
            const auto view = run.projected(finalPlan);
            if (!view) break;
            const PlanProblems found = checkWebScaffoldImports(*view);
            checks.settle(found, [](std::string_view rule, const std::string&) { return ofScaffoldImports(rule); });
            for (const PlanProblem& problem : found) std::println(stderr, "llm-planner: static check: {}", problem.text);
            const auto asked = checks.ask(found);
            if (asked.empty()) break;
            std::println(stderr, "llm-planner: static check found {} issue(s), fixing {} module(s)", found.size(), notesOf(asked).size());
            (void)putRight(asked);
        }
    };
    const auto afterRevision = [&](const std::string& pass, const std::vector<ModuleRevision>& made) {
        askOwners(pass + "/asked", made, false);
        fixStaticScaffolds(pass);
    };
    PlanPublisher publisher{storeDir};
    if (!run.takenUp.plan) {
        fixStaticScaffolds("written");
        publisher.publishPlan(finalPlan.toJson(), latestKey(dir, artefact::design));
    } else publisher.planKey = latestKey(dir, artefact::plan);
    ModuleSet modules{.design = *design,
                      .totalCalls = totalCalls,
                      .entryFile = entryFile,
                      .slugOf = slugOf,
                      .canonicalSrc = canonicalSrc,
                      .addModule =
                          [&](const std::string& id, const std::string& why) {
                              DesignModule owner;
                              owner.id = id;
                              const auto designed = std::ranges::find_if(design->divided, [&](const DesignModule& one) { return slugOf(one.id) == slugOf(id); });
                              if (designed != design->divided.end()) {   // the design has it, as no more than its parts: what it says of it holds, and its needs (its parts too)
                                  owner = *designed;
                                  design->divided.erase(designed);
                              }
                              owner.prose += (owner.prose.empty() ? "" : "\n") + why;
                              design->modules.push_back(std::move(owner));
                              authored.resize(design->modules.size());
                              const std::size_t added = design->modules.size() - 1;
                              std::size_t entry = entryLeaf;
                              // One that wires more than the entry does is asked for by the design's own rule: what a person opens is written by the module nothing else needs.
                              if (needed(design->modules, added).size() > needed(design->modules, entryLeaf).size()) entry = entryModule(design->modules, entryFile);
                              // A design whose entry calls nothing gave the page to a leaf (a module of pure functions, say). A review that asks for a new owner of
                              // index.html can only be met by moving the page: else the leaf keeps it, the finding stays and the plan is held.
                              else if (isWebApp && claimsThePage(why, "dev-" + slugOf(id)) && needed(design->modules, entryLeaf).empty() && baseSource(dir, "index.html").empty())
                                  entry = added;
                              if (entryFile.empty() || entry == entryLeaf) return std::optional<std::size_t>{};
                              const std::size_t was = std::exchange(entryLeaf, entry);
                              if (auto& files = authored[was].devItem.files; files.size() > 1) {   // taken from it here too, should its author fail to write again
                                  std::erase(files, entryFile);
                                  std::erase_if(authored[was].stubs, [&](const PlanFile& stub) { return stub.path == entryFile; });
                              }
                              std::println(stderr, "llm-planner: {} moves from {} to {}", entryFile, design->modules[was].id, design->modules[entry].id);
                              settlePage();
                              return std::optional<std::size_t>{was};
                          },
                      .revise = runBatch,
                      .assemble = [&] { Plan plan = assemble(); noteStubWriters(); return plan; },
                      .afterRevision = afterRevision,
                      .cleared = keepIfSound,
                      .adopt = adopt};
    const auto conclude = [&](const std::string& outcome) {
        if (const auto told = run.findings.desk().conclude(outcome); !told) std::println(stderr, "llm-planner: findings: {}", told.error());
    };
    if (const PlanHeld held = reviewModulePlan(run, modules, publisher, finalPlan); !held.why.empty()) {
        std::println(stderr, "llm-planner: per-module plan held for {}", held.why);
        if (held.reviewed) conclude("held");   // else the job run again asks for the review it lacks
        record(false, totalCalls);
        return 1;
    }
    keepIfSound(finalPlan);
    // Existing functions a contract no longer keeps, and what the plan's own checks find, go back to the authors (docs/sessions/vertical-slices-roadmap.md). A
    // call that no dependency exports goes with them and never on its own: it is read from prose, and a plan that is otherwise sound was broken by the
    // rewriting it caused (calc-haiku-qt-2). Who has answered on the cards as they are is not asked again, and an author's word that it is no call settles it.
    for (int round = 1; round <= 3; ++round) {
        const std::string pass = "last" + std::to_string(round);
        checks.begin(pass, finalPlan);
        const PlanProblems found = planProblems(finalPlan), calls = unmetProblems(finalPlan);
        checks.settle(found, ofThePlan);
        checks.settle(calls, ofTheCalls);
        std::vector<PlanCheckDesk::Asked> asked = checks.ask(found);
        if (asked.empty()) break;
        std::ranges::move(checks.ask(calls), std::back_inserter(asked));
        for (const auto& work : asked) std::println(stderr, "llm-planner: to put right: {}: {}", toString(work.holder), work.told());
        const std::vector<ModuleRevision> made = putRight(asked);
        afterRevision(pass, made);
        publisher.publishPlan(finalPlan.toJson());
        keepIfSound(finalPlan);
    }
    if (const std::string refused = toText(refusalOf(finalPlan)); !refused.empty()) {
        if (!sound) {
            std::println(stderr, "llm-planner: per-module plan refused: {}", refused);
            (void)keepArtefact(dir, artefact::planCandidate, {}, finalPlan.toJson(), "planner", publisher.planKey);
            problemsByTurn.push_back({refused});
            conclude("held");
            record(false, totalCalls);
            return 1;
        }
        std::println(stderr, "llm-planner: taking the last plan that passed its checks; the one after it does not: {}", refused);
        finalPlan = std::move(*sound);
        publisher.publishPlan(finalPlan.toJson());
    }
    for (const ChangedSignature& changed : changedSignatures(finalPlan)) {   // what the authors would not keep is written into the contract
        for (auto& item : finalPlan.items)
            if (item.id == changed.item) item.card.contract += " Kept unchanged, whatever is said above: " + changed.signature + ".";
        mendsMade.push_back({totalCalls, "kept in the contract of '" + changed.item + "': " + changed.signature});
        std::println(stderr, "llm-planner: kept in the contract of '{}': {}", changed.item, changed.signature);
    }
    // What is said of the cards' words and could not be put right is advice: it is recorded, and the gates judge the same faults on the work itself.
    checks.begin("taken", finalPlan);
    const PlanProblems left = planProblems(finalPlan);
    checks.settle(left, ofThePlan);
    const PlanProblems calls = unmetProblems(finalPlan);
    for (const PlanProblem& call : calls) std::println(stderr, "llm-planner: warning: {}", call.text);
    checks.settle(calls, ofTheCalls);
    checks.raise(left);
    if (!left.empty()) {
        std::vector<std::string>& said = problemsByTurn.emplace_back();
        for (const PlanProblem& problem : left) {
            std::println(stderr, "llm-planner: warning: {}", problem.text);
            said.push_back(problem.text);
        }
    }
    if (const std::string refused = toText(refusalOf(finalPlan)); !refused.empty()) { std::println(stderr, "llm-planner: per-module plan refused: {}", refused); conclude("held"); record(false, totalCalls); return 1; }
    const PlanLint lint = lintPlan(finalPlan, 5.0, slots);
    lastSpeedup = lint.expectedSpeedup;
    barMet = true;
    lintText = lint.toText();
    if (const auto written = writeArtefact(dir, artefact::plan, {}, finalPlan.toJson(), "planner"); !written) { std::println(stderr, "llm-planner: {}", written.error()); return 1; }
    conclude("accepted");
    model.verdict({"", "", "planner", "", "planner", 1, totalCalls},
                                "accepted: planned " + std::to_string(finalPlan.items.size()) + " item(s) per-module in " + std::to_string(totalCalls) + " call(s)");
    events::metric("plan.items", static_cast<double>(finalPlan.items.size()));
    events::metric("plan.turns", static_cast<double>(totalCalls));
    record(true, totalCalls);
    std::print("{}", lintText);
    std::println("planned {} item(s) per-module for '{}' on kit {} in {} call(s)", finalPlan.items.size(), request, finalPlan.kit, totalCalls);
    return 0;
}

}  // namespace sub0squad::planning
