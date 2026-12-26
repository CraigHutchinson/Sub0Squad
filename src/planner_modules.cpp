// The planner's per-module path (`--per-module`): one pair of cards for each leaf of a settled design, authored side by side, then assembled into the plan and
// held to the same checks as any other (planner_review.cpp reviews it).
#include "planner_impl.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/run_record.hpp"

#include "agent_impl.hpp"
#include "file_util.hpp"
#include "job_args.hpp"
#include "json_util.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/surface.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/triage.hpp"

#include <regex>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <print>

namespace sub0squad::planning {

namespace {

/// Every module that `leaves[from]` needs, directly or through another (a need may name a parent: all of its leaves).
std::set<std::size_t> needed(const std::vector<DesignModule>& leaves, std::size_t from)
{
    std::set<std::size_t> out;
    std::vector<std::size_t> open{from};
    while (!open.empty()) {
        const std::size_t at = open.back();
        open.pop_back();
        for (const auto& n : leaves[at].needs)
            for (std::size_t i = 0; i < leaves.size(); ++i)
                if ((leaves[i].id == n || leaves[i].id.starts_with(n + ".")) && out.insert(i).second) open.push_back(i);
    }
    return out;
}

/// A module's cards and stubs as its author wrote them, in the form it replies in: a revision may replace any of it, so it is shown all of it.
std::string cardsText(const std::vector<const WorkItem*>& items, const std::vector<PlanFile>& stubs)
{
    std::string out = "{\"items\":[";
    for (const WorkItem* item : items) {
        json::Writer w;
        const auto list = [&](const char* name, const std::vector<std::string>& lines) {
            w.key(name).beginArray();
            for (const auto& line : lines) w.str(line);
            w.endArray();
        };
        w.beginObject().kv("id", item->id).kv("title", item->title).kv("goal", item->goal);
        list("files", item->files);
        w.kv("complexity", item->complexity).key("card").beginObject().kv("context", item->card.context).kv("contract", item->card.contract);
        list("acceptance", item->card.acceptance);
        list("include", item->card.include);
        list("notes", item->card.notes);
        list("examples", item->card.examples);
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
                        if (json::keyOf(field) != "card") continue;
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

/// The module that assembles the program, of those nothing needs: the one the design gives the file a person opens (`entryFile`, named in its Provides;
/// empty: the kit has none), when one alone is; else the one that needs the most, the last written among equals. Whoever it is writes that file, so the design's
/// owner of it is never given a second.
std::size_t entryModule(const std::vector<DesignModule>& leaves, std::string_view entryFile)
{
    std::set<std::size_t> used;
    for (std::size_t i = 0; i < leaves.size(); ++i) used.merge(needed(leaves, i));
    std::vector<std::size_t> page;
    std::size_t entry = leaves.size() - 1, most = 0;
    for (std::size_t i = 0; i < leaves.size(); ++i) {
        if (used.contains(i)) continue;
        if (!entryFile.empty() && leaves[i].provides.contains(entryFile)) page.push_back(i);
        if (const std::size_t wires = needed(leaves, i).size(); wires >= most) { entry = i; most = wires; }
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
    auto& slots = run.slots;
    auto& lintText = run.lintText;
    auto& problemsByTurn = run.problemsByTurn;
    auto& mendsMade = run.mendsMade;
    auto& rootKit = run.rootKit;
    auto& runnable = run.runnable;
    auto& scaffoldProblems = run.scaffoldProblems;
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
    const std::string modSysPrompt = renderPrompt("planner/module-card-system", {{"cardBudget", std::to_string(Plan::kCardBudgetTokens)}});
    struct ModuleCards { WorkItem testItem, devItem; std::vector<PlanFile> stubs; };
    std::vector<ModuleCards> authored(design->leaves.size());
    std::size_t entryLeaf = entryModule(design->leaves, entryFile);   // from the design; only a design with no module that wires anything can lose it to an added one
    /// The file each module is known by, stated once for every prompt: an owner of the page that the design gives no function is known by index.html alone.
    const auto fileOf = [&](std::size_t idx) {
        const DesignModule& m = design->leaves[idx];
        if (entryFile.empty() || idx != entryLeaf) return canonicalSrc(slugOf(m.id));
        if (!isWebApp) return entryFile + "` and `" + canonicalSrc(slugOf(m.id));
        return declaresFunctions(m.provides) ? "index.html` and `" + canonicalSrc(slugOf(m.id)) : std::string{"index.html"};
    };
    /// By module revised since the design: the signatures of its cards' stub, which stand in place of the design's `Provides:` (a finding may have changed them).
    std::map<std::size_t, std::string> revisedNames;
    /// The modules and what each provides. `revising` is the one whose cards the reader is shown whole.
    const auto moduleIndex = [&](std::optional<std::size_t> revising) {
        std::string index;
        for (std::size_t i = 0; i < design->leaves.size(); ++i) {
            const DesignModule& m = design->leaves[i];
            index += "- " + m.id + " (`dev-" + slugOf(m.id) + "`, file: `" + fileOf(i) + "`)";
            const auto revised = revisedNames.find(i);
            const std::string& provides = revised != revisedNames.end() ? revised->second : m.provides;
            if (!provides.empty() && revising != i) index += ": " + provides;
            index += "\n";
        }
        return index;
    };
    std::mutex sharedMu;
    int totalCalls = 0;

    std::string disputes;   // what the authors of the last revision say is wrong with the review (ModuleSet::disputes)
    std::map<std::size_t, std::string> refusedRevisions;   // a revision the harness refused twice for one reason, by module (ModuleSet::refusedRevisions)
    const auto authorOne = [&](std::size_t idx, const std::vector<std::string>& reviewNotes) -> bool {
        const DesignModule& m = design->leaves[idx];
        const std::string slug = slugOf(m.id);
        const std::string testId = "test-" + slug;
        const std::string devId = "dev-" + slug;
        const std::string testFile = moduleTest(testSuffix, slug);
        const std::string srcFile = canonicalSrc(slug);
        const bool isEntry = !entryFile.empty() && idx == entryLeaf;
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
        // The entry item (owns what a person opens and wires the whole runtime) must test and build after all non-dependent sibling modules.
        if (isEntry) {
            for (const auto& other : design->leaves) {
                if (other.id == m.id) continue;
                if (needed(design->leaves, static_cast<std::size_t>(&other - design->leaves.data())).contains(idx)) continue;   // it waits for this one, however far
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
        // A revision amends the cards its module has: they say what it provides, and the design's line of it may be what a finding found wrong.
        const bool revising = [&] { const std::scoped_lock lk(sharedMu); return !reviewNotes.empty() && !authored[idx].devItem.id.empty(); }();
        mUser += "\n# All Modules\n" + moduleIndex(revising ? std::optional{idx} : std::nullopt);
        mUser += "\n# Target Module: " + m.id + "\n";
        if (const std::string existing = baseSource(dir, canonicalSrc(slugOf(m.id))); !existing.empty())
            mUser += "\n" + renderPrompt("planner/existing-module", {{"path", canonicalSrc(slugOf(m.id))}, {"source", existing}, {"signatures", signatureList(existing)}}) + "\n";
        if (!m.prose.empty()) mUser += m.prose + "\n";
        if (!m.provides.empty() && !revising) mUser += "Provides: " + m.provides + "\n";
        for (const auto& o : m.observable) mUser += "Observable: " + o + "\n";
        if (!m.check.empty()) mUser += "Check: " + m.check + "\n";
        {   // the brief's obligations the design gave this module (`Covers:`): its card is where each gets a check, or none does
            std::string owned;
            const std::vector<std::string> ids = coveredIds(m.covers);
            for (const Obligation& o : obligationsOf(designBriefText))
                if (std::ranges::contains(ids, o.id)) owned += "- " + o.id + ": " + o.text + "\n";
            if (!owned.empty()) mUser += "\n# Obligations it meets\n" + owned;
        }
        mUser += "\nKit: " + kitId + "\nTest id: " + testId + "\nDev id: " + devId + "\nTest file: " + testFile + "\nSource file: " +
                 (!isEntry ? srcFile
                  : isWebApp ? "index.html, which you stub; a script of its own, only if it needs one, is " + srcFile
                             : srcFile + ", which you stub, and " + entryFile + ", which starts the program (its stub is given)") + "\nTest deps: " + (testDepsStr.empty() ? "(none)" : testDepsStr) + "\nDev deps: " + depsStr + "\n";
        if (kitPtr && !kitPtr->planBrief.empty()) mUser += "Kit brief: " + kitPtr->planBrief + "\n";
        // What the kit already supplies, read from the files themselves with its signatures: an author not told writes a card for a helper that is there
        // (calc-haiku-8), and one told only the names writes a test contract that cannot name the call (calc-haiku-11: createDom, startServer).
        if (kitPtr)
            if (const std::string supplied = suppliedView(*kitPtr, SuppliedDetail::signatures, kSuppliedRoom); !supplied.empty()) mUser += supplied + "\n";
        if (!reviewNotes.empty()) {   // a revision amends its own earlier cards; authored afresh it repeats what the design says and drops the finding
            std::string previous, findings;
            {
                std::scoped_lock lk(sharedMu);
                if (!authored[idx].devItem.id.empty()) previous = cardsText({&authored[idx].testItem, &authored[idx].devItem}, authored[idx].stubs);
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
                    others += "## " + other.id + "\n" + other.card.contract + "\n";
                }
                if (!others.empty()) mUser += "\n# Contracts you must agree with\n" + others;
            }
            mUser += "\n" + renderPrompt("planner/revision", {{"previous", previous}, {"findings", findings}}) + "\n";
        }
        /// The cards a reply holds, with what the harness owns set from the design, or why they are refused. A refusal the author can put right only.
        const auto cardsFrom = [&](const std::string& content, bool hollowAsked) -> std::expected<ModuleCards, std::string> {
            std::string withoutBlocks;
            auto stubs = extractFileBlocks(content, withoutBlocks);
            const std::string rawJson = extractJsonObject(withoutBlocks);
            if (rawJson.empty()) return std::unexpected(std::string{"missing JSON object"});
            const std::size_t itemsPos = rawJson.find("\"items\"");
            if (itemsPos == std::string::npos) return std::unexpected(std::string{"missing items array"});
            const std::size_t arrOpen = rawJson.find('[', itemsPos);
            const std::size_t arrClose = rawJson.rfind(']');
            if (arrOpen == std::string::npos || arrClose == std::string::npos || arrClose <= arrOpen) return std::unexpected(std::string{"malformed items array"});
            std::string itemsRead = "{\"schema\":\"plan-4\",\"task\":\"t\",\"kit\":\"" + kitId + "\",\"project\":\"app\",\"reasons\":[\"m\"],\"limitations\":[],\"items\":["
                                        + rawJson.substr(arrOpen + 1, arrClose - arrOpen - 1) + "]}";
            auto parsed = Plan::read(itemsRead);
            if (!parsed)
                if (std::string fixed = repairJson(itemsRead); !fixed.empty())
                    if (parsed = Plan::read(fixed); parsed) itemsRead = std::move(fixed);
            if (!parsed) return std::unexpected(parsed.error());
            if (parsed->items.size() != 2) return std::unexpected(std::string{"expected 2 items"});
            WorkItem& ti = parsed->items[0];
            WorkItem& di = parsed->items[1];
            auto given = cardFieldsGiven(itemsRead);
            given.resize(2);
            if (workOf(ti) != Work::tests && workOf(di) == Work::tests) { std::swap(ti, di); std::swap(given[0], given[1]); }
            if (!reviewNotes.empty()) {   // a revision amends the cards it was shown
                const std::scoped_lock lk(sharedMu);
                if (!authored[idx].devItem.id.empty()) {
                    keepUngiven(ti.card, authored[idx].testItem.card, given[0]);
                    keepUngiven(di.card, authored[idx].devItem.card, given[1]);
                }
            }
            const auto leftOut = [&](const std::string& what, const std::string& why) { (void)recordDropped(dir, "planner", "cards of " + m.id, what, why); };
            // Ids, test files, dependencies and gates are the design's and the harness's: what the model wrote for them is not judged, only replaced.
            ti.id = testId;
            di.id = devId;
            ti.complexity = std::clamp(ti.complexity, 1, 5);
            di.complexity = std::clamp(di.complexity, 1, 5);
            ti.files = {testFile};   // the tester writes its test file and nothing else; the developer never writes it
            std::erase_if(di.files, [&](const std::string& f) {   // nor a test, nor another module's source
                const bool anothers = f.starts_with("tests/") || (!isWebApp && !isEntry && f == entryFile) || std::ranges::any_of(design->leaves, [&](const DesignModule& other) {
                    return other.id != m.id && canonicalSrc(slugOf(other.id)) == f && f != srcFile; });
                if (anothers && f != testFile) leftOut(f, "the developer card of " + m.id + " lists it, and another item writes it");
                return anothers;
            });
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
            if (auto said = di.deps; !said.empty()) {
                std::erase_if(said, [&](const std::string& d) { return std::ranges::find(reqDeps, d) != reqDeps.end(); });
                for (const auto& d : said) leftOut(d, "the developer card of " + m.id + " depends on it, and the design does not");
            }
            ti.deps = testDeps;
            di.deps = reqDeps;
            if (isEntry && !std::ranges::contains(di.files, entryFile)) di.files.push_back(entryFile);
            {   // what is missing from the pair, all of it at once and by item
                std::string lacking;
                for (const WorkItem* item : {&ti, &di}) {
                    if (item->card.contract.empty()) lacking += (lacking.empty() ? "" : "; ") + item->id + ": empty contract";
                    if (item->card.examples.size() < 3) lacking += (lacking.empty() ? "" : "; ") + item->id + ": need >= 3 examples on both items, it has " + std::to_string(item->card.examples.size());
                }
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
                const auto itS = std::ranges::find_if(stubs, [&](const PlanFile& s) { return s.path == f; });
                const bool isJs = f.ends_with(".js") || f.ends_with(".mjs");
                if (itS == stubs.end()) {
                    if (f == "src/main.cpp") continue;   // mendPlan gives it an empty main
                    if (isJs) { stubless += (stubless.empty() ? "" : "; ") + ("missing FILE block with export declarations for " + f); continue; }
                    stubs.push_back({f, f.ends_with(".html") ? "<!doctype html><meta charset=\"utf-8\"><body></body>\n" : (f.ends_with(".json") ? "{}\n" : "// stub\n")});
                } else if (isJs && itS->content.find("export ") == std::string::npos && itS->content.find("export{") == std::string::npos && declaresFunctions(di.card.contract))
                    stubless += (stubless.empty() ? "" : "; ") + ("stub FILE block for " + f + " has no export declarations");
            }
            if (!stubless.empty()) return std::unexpected(stubless);
            // What a plan holds every item to (card size, entry lengths, paths) is held here, to this pair: found at assembly it would refuse the whole plan.
            Plan pair;
            pair.kit = kitId;
            pair.items = {ti, di};
            for (auto& item : pair.items) std::erase_if(item.deps, [&](const std::string& d) { return d != testId; });
            if (const auto ok = pair.validate(); !ok) return std::unexpected(ok.error());
            return ModuleCards{std::move(ti), std::move(di), std::move(stubs)};
        };
        const auto keep = [&](ModuleCards cards) {
            const std::scoped_lock lk(sharedMu);
            authored[idx] = std::move(cards);
        };
        // Cards authored for this very request are on disk: a planning job run again pays only for the modules that failed.
        const fs::path kept = dir / "planner" / "cards" / (slug + "-" + std::to_string(std::hash<std::string>{}(modSysPrompt + mUser)) + ".md");
        if (reviewNotes.empty() && fs::exists(kept))
            if (auto cards = cardsFrom(slurp(kept), true)) { keep(std::move(*cards)); return true; }
        std::string err, prevErr, refused;
        int sameErrCount = 0, timesRefused = 0;
        bool hollowAsked = false;
        for (int attempt = 1; attempt <= 6; ++attempt) {
            std::vector<ChatMessage> msgs{{"system", modSysPrompt}, {"user", mUser}};
            if (!refused.empty()) {
                msgs.push_back({"assistant", refused});
                msgs.push_back({"user", renderPrompt("planner/card-rejected", {{"error", err}})});
            }
            const ReplyBudget b = replyBudget(*engine, msgs, maxTokensArg);
            int callNum = 0;
            { std::scoped_lock lk(sharedMu); callNum = ++totalCalls; }
            const agent::ModelCall call{"call/planner/mod-" + slug + "/a" + std::to_string(attempt), "planner " + m.id, "planner", m.id, "planner", attempt, callNum};
            const auto reply = model.ask(*engine, msgs, call, b.tokens, timeoutSec);
            if (reply) {
                auto cards = cardsFrom(reply->content, hollowAsked);
                if (cards) {
                    if (reviewNotes.empty()) writeFile(kept, reply->content);
                    else if (const auto said = disputesIn(reply->content); !said.empty()) {
                        const std::scoped_lock lk(sharedMu);
                        for (const auto& one : said) disputes += "- " + devId + ": " + one + "\n";
                    }
                    keep(std::move(*cards));
                    model.accepted(call);
                    return true;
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
            err = reply.error();
            if (err == prevErr) ++sameErrCount; else { prevErr = err; sameErrCount = 1; }
            if (sameErrCount >= 2) break;
        }
        if (!reviewNotes.empty() && timesRefused >= agent::kRefusalsToStop) {   // its cards stood before these findings, and the harness refuses what they ask: said, for the review
            const std::scoped_lock lk(sharedMu);
            if (!authored[idx].devItem.id.empty()) refusedRevisions[idx] = err;
        }
        std::println(stderr, "llm-planner: per-module '{}' failed: {}", m.id, err);
        return false;
    };

    const auto runBatch = [&](const std::vector<std::pair<std::size_t, std::vector<std::string>>>& batch) -> bool {
        { const std::scoped_lock lk(sharedMu); refusedRevisions.clear(); disputes.clear(); }
        const std::size_t workers = std::max<std::size_t>(1, std::min<std::size_t>(static_cast<std::size_t>(std::max(1, slots)), batch.size()));
        std::atomic<std::size_t> next{0};
        std::atomic<bool> ok{true};
        std::vector<char> written(batch.size(), 0);
        std::vector<std::thread> pool;
        pool.reserve(workers);
        for (std::size_t w = 0; w < workers; ++w) {
            pool.emplace_back([&] {
                for (;;) {
                    const std::size_t pos = next.fetch_add(1, std::memory_order_relaxed);
                    if (pos >= batch.size()) break;
                    const auto& [idx, notes] = batch[pos];
                    { std::scoped_lock lk(sharedMu); events::progress(static_cast<int>(pos), static_cast<int>(batch.size()), "planning " + design->leaves[idx].id); }
                    if (authorOne(idx, notes)) written[pos] = 1;
                    else ok.store(false, std::memory_order_relaxed);   // the others are still authored
                }
            });
        }
        for (auto& t : pool) t.join();
        for (std::size_t pos = 0; pos < batch.size(); ++pos) {   // between batches, so that every author of one batch is shown the same
            const auto& [idx, notes] = batch[pos];
            if (!written[pos] || notes.empty()) continue;
            std::string names;
            for (const PlanFile& stub : authored[idx].stubs)
                if (const std::string here = signatureList(stub.content); !here.empty()) names += (names.empty() ? "" : ", ") + here;
            if (!names.empty()) revisedNames[idx] = std::move(names);
        }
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
            if (mc.testItem.id.empty()) continue;   // a module the review asked for whose cards could not be made: the plan goes on without it
            p.items.push_back(mc.testItem);
            p.items.push_back(mc.devItem);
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

    /// The modules a harness finding is for: the owner of the item it is about, when it names one; else by the item ids and the source files it names,
    /// and the entry when it is about the file a person opens.
    const auto modulesNaming = [&](const std::string& problem) {
        std::set<std::size_t> named;
        std::vector<std::string> leafIds;
        for (const auto& leaf : design->leaves) leafIds.push_back(leaf.id);
        if (const std::string subject = planCheckSubject(problem); !subject.empty())
            if (const auto owners = leavesForFinding(subject, leafIds); !owners.empty()) return std::set<std::size_t>(owners.begin(), owners.end());
        named = leavesNamed(problem, leafIds);
        for (std::size_t i = 0; i < design->leaves.size(); ++i)
            if (problem.find(canonicalSrc(slugOf(design->leaves[i].id))) != std::string::npos || (!entryFile.empty() && i == entryLeaf && problem.contains(entryFile)))
                named.insert(i);
        return named;
    };
    /// What every planner path holds a plan to: the plan's own checks, and the parse or compile check of its scaffold.
    const auto planProblems = [&](const Plan& plan) {
        std::vector<std::string> found = checkPlan(plan, rootKit(plan));
        if (const std::string bad = scaffoldProblems(plan); !bad.empty()) found.push_back(bad);
        return found;
    };

    Plan finalPlan = assemble();
    std::set<std::string> sentStatic;   // a fault already sent back and unchanged is not sent again: it is logged once
    const auto fixStaticScaffolds = [&]() {
        if (!isWebApp) return;
        for (int sp = 0; sp < 2; ++sp) {
            const auto staticProbs = checkWebScaffoldImports(finalPlan);
            if (staticProbs.empty()) break;
            std::map<std::size_t, std::vector<std::string>> fixMap;
            for (const auto& prob : staticProbs) {
                if (!sentStatic.insert(prob).second) continue;
                std::println(stderr, "llm-planner: static check: {}", prob);
                for (const std::size_t i : modulesNaming(prob)) fixMap[i].push_back("[static-check] " + prob);
            }
            if (fixMap.empty()) break;
            std::println(stderr, "llm-planner: pre-review static check found {} issue(s), fixing {} module(s)", staticProbs.size(), fixMap.size());
            std::vector<std::pair<std::size_t, std::vector<std::string>>> batch;
            for (auto& [idx, notes] : fixMap) batch.push_back({idx, std::move(notes)});
            (void)runBatch(batch);
            finalPlan = assemble();
        }
    };
    fixStaticScaffolds();

    PlanPublisher publisher{storeDir};
    publisher.publishPlan(finalPlan.toJson(), latestKey(dir, artefact::design));
    ModuleSet modules{.design = *design,
                      .totalCalls = totalCalls,
                      .slugOf = slugOf,
                      .canonicalSrc = canonicalSrc,
                      .addModule =
                          [&](const std::string& id, const std::string& /*path: the canonical one, which the index states*/, const std::string& why) {
                              DesignModule owner;
                              owner.id = id;
                              owner.prose = why;
                              design->leaves.push_back(std::move(owner));
                              authored.resize(design->leaves.size());
                              // A design whose entry calls nothing gave the page to a leaf (a module of pure functions, say). A review that asks for a new owner of
                              // index.html can only be met by moving the page: else the leaf keeps it, the finding stays and the plan is held.
                              if (!isWebApp || !claimsThePage(why, "dev-" + slugOf(id)) || !needed(design->leaves, entryLeaf).empty() || !baseSource(dir, "index.html").empty())
                                  return std::optional<std::size_t>{};
                              const std::size_t was = std::exchange(entryLeaf, design->leaves.size() - 1);
                              if (auto& files = authored[was].devItem.files; files.size() > 1) {   // taken from it here too, should its author fail to write again
                                  std::erase(files, "index.html");
                                  std::erase_if(authored[was].stubs, [](const PlanFile& stub) { return stub.path == "index.html"; });
                              }
                              std::println(stderr, "llm-planner: index.html moves from {} to {}", design->leaves[was].id, id);
                              return std::optional<std::size_t>{was};
                          },
                      .revise = runBatch,
                      .assemble = assemble,
                      .fixStaticScaffolds = fixStaticScaffolds,
                      .refusedRevisions = [&] { const std::scoped_lock lk(sharedMu); return refusedRevisions; },
                      .disputes = [&] { const std::scoped_lock lk(sharedMu); return disputes; }};
    const bool unresolvedBlocking = reviewModulePlan(run, modules, publisher, finalPlan);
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
        for (const std::string& problem : planProblems(finalPlan)) {
            sig += problem + "\n";
            for (const std::size_t i : modulesNaming(problem)) notesByMod[i].insert("[plan-check] " + problem);
        }
        if (notesByMod.empty() || sig == prevFaults) break;
        prevFaults = sig;
        std::print(stderr, "llm-planner: calls and signatures to put right:\n{}", sig);
        std::vector<std::pair<std::size_t, std::vector<std::string>>> batch;
        for (auto& [idx, notes] : notesByMod) batch.push_back({idx, {notes.begin(), notes.end()}});
        (void)runBatch(batch);
        finalPlan = assemble();
        fixStaticScaffolds();
        publisher.publishPlan(finalPlan.toJson());
    }
    for (const ChangedSignature& changed : changedSignatures(finalPlan)) {   // what the authors would not keep is written into the contract
        for (auto& item : finalPlan.items)
            if (item.id == changed.item) item.card.contract += " Kept unchanged, whatever is said above: " + changed.signature + ".";
        mendsMade.push_back({totalCalls, "kept in the contract of '" + changed.item + "': " + changed.signature});
        std::println(stderr, "llm-planner: kept in the contract of '{}': {}", changed.item, changed.signature);
    }
    for (const UnmetCall& call : unmetCalls(finalPlan)) std::println(stderr, "llm-planner: warning: {}", call.toText());
    // What the authors could not put right is said and recorded. It does not hold the plan: the gates judge the same faults on the work itself.
    if (std::vector<std::string> left = planProblems(finalPlan); !left.empty()) {
        for (const std::string& problem : left) std::println(stderr, "llm-planner: warning: {}", problem);
        problemsByTurn.push_back(std::move(left));
    }
    if (unresolvedBlocking) {
        std::println(stderr, "llm-planner: per-module plan held with unresolved blocking findings (see plan-review.json)");
        record(false, totalCalls);
        return 1;
    }
    auto ok = finalPlan.validate();
    if (ok) ok = runnable(finalPlan);
    if (!ok) { std::println(stderr, "llm-planner: per-module plan refused: {}", ok.error()); record(false, totalCalls); return 1; }
    const PlanLint lint = lintPlan(finalPlan, 5.0, slots);
    lastSpeedup = lint.expectedSpeedup;
    barMet = true;
    lintText = lint.toText();
    if (const auto written = writeArtefact(dir, artefact::plan, {}, finalPlan.toJson(), "planner"); !written) { std::println(stderr, "llm-planner: {}", written.error()); return 1; }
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
