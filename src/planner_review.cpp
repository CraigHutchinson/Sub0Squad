// The plan review: the one builder of the request both planner paths send, and the per-module path's review and polish rounds over an assembled plan.
#include "planner_impl.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/prompts.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <print>

namespace sub0squad::planning {

namespace fs = std::filesystem;
using files::writeFile;

namespace {
/// The review of a per-module plan, whose ids and files are the design's: what the reviewer is told besides.
[[nodiscard]] std::string moduleReviewSystem() { return renderPrompt("reviewer/plan-review-system") + "\n\n" + renderPrompt("reviewer/plan-fixed-names"); }
}  // namespace

std::string planForJudges(Plan plan)
{
    plan.base.clear();   // shown on its own, as what exists
    for (PlanFile& file : plan.scaffold) file.content = renderPrompt("reviewer/stub-left-out");
    return layoutJson(plan.toJson());
}

std::vector<Section> planReviewSections(const ReviewRequest& ask, const agent::TokenScale& scale)
{
    const std::string design = ask.designDoc.empty() ? std::string{} : "\n# Module Design (design.md)\n" + ask.designDoc + "\n";
    const std::string brief = ask.designBrief.empty() ? std::string{} : "\n# Design Brief\n" + ask.designBrief + "\n";
    std::string prior;
    if (ask.priorOpen && !ask.priorOpen->empty()) {
        prior += "\n# Prior Open Findings\n";
        for (const PlanFinding& f : *ask.priorOpen) prior += "- " + f.id + " [" + f.severity + "|" + f.category + "] " + f.item + ": " + f.text + "\n";
    }
    if (!ask.disputes.empty()) prior += "\n# Findings Their Authors Dispute\n" + ask.disputes;
    const Plan& plan = ask.plan;
    const auto view = [&plan, scale](std::size_t room) {
        agent::ViewInput input;
        for (const PlanFile& file : plan.base) {
            const bool changed = std::ranges::any_of(plan.items, [&](const WorkItem& it) { return std::ranges::find(it.files, file.path) != it.files.end(); });
            (changed ? input.attempt : input.project)[file.path] = file.content;
            if (changed) input.own.push_back(file.path);
        }
        const agent::RenderedView shown = agent::renderView(input, {}, {0, room, scale});
        std::string out = "\n# Changed modules and their siblings, folded\n";
        for (const auto& [path, rows] : shown.own) out += "=== " + path + " (current, folded) ===\n" + rows + "=== END ===\n";
        return out + shown.context;
    };
    return {
        {"request", "# Request\n" + ask.request + "\n", 9},
        {"existing", existingSection(ask.whole ? *ask.whole : plan), 9},
        {"design", ask.briefLast ? design + brief : brief + design, 9},   // each path's order as its prompts were measured
        {"plan", "\n# Candidate Plan (plan-4)\n" + planForJudges(plan) + "\n", 9},   // whole every round: a trace follows calls across cards
        {"sources", changedSources(plan), 1, 0, view},
        {"prior", prior, 9},
    };
}

void ReviewRoom::measure(ReviewText& text, std::size_t tokens) const
{
    text.tokens = tokens;
    text.over = tokens > window ? tokens - window : 0;
    text.overStep = cheap < window && tokens > cheap ? tokens - cheap : 0;
}

ReviewRoom reviewRoom(const EngineProfile& engine, const std::string& system, const agent::TokenScale& scale)
{
    const std::size_t fixed = scale.tokens(system);
    const auto beside = [&](std::size_t turn) { return turn > fixed ? turn - fixed : 0; };
    const int reply = engine.contextTokens / 4;
    return {beside(turnBudget(engine.contextTokens, reply)), beside(turnBudget(engine, reply))};
}

void recordCompose(const fs::path& dir, const ReviewText& text)
{
    if (text.record.empty()) return;
    if (text.overStep > 0)
        std::println(stderr, "llm-planner: a review request of about {} tokens passes the engine's price step by {} and cannot be made smaller", text.tokens, text.overStep);
    std::error_code ec;
    fs::create_directories(dir / "planner", ec);
    std::ofstream(dir / "planner" / "compose.ndjson", std::ios::app | std::ios::binary) << text.record << '\n';
}

ReviewText planReviewRequest(const ReviewRequest& ask, const EngineProfile& engine, const std::string& system, const fs::path& dir, int round, const std::string& closing)
{
    const std::string sources = changedSources(ask.plan);
    const agent::TokenScale scale = agent::tokenScale(engine, sources, dir);
    std::vector<Section> sections = planReviewSections(ask, scale);
    sections.push_back({"closing", closing, 9});
    const ReviewRoom room = reviewRoom(engine, system, scale);
    const auto count = [&](std::string_view t) { return scale.tokens(t); };
    std::size_t budget = room.cheap;
    Composed composed = compose(sections, budget, count);
    if (composed.over > 0 && room.cheap < room.window) composed = compose(std::move(sections), budget = room.window, count);   // it pays the step whatever gives way
    ReviewText out;
    room.measure(out, composed.tokens);
    out.record = composeLine(round, composed.record, "", budget, out.over, out.overStep);
    for (const std::string& text : composed.texts) out.user += text;
    return out;
}

bool providerRefusedRequest(std::string_view error)
{
    return error.contains("provider_refused") || error.contains("anthropic.com/legal/aup") || error.contains("declined the request (refusal)");
}

PlanReply planReviewReply(agent::ModelCalls& model, const agent::ModelCall& call, const ChatResult& reply)
{
    PlanReply said = readPlanReply(reply.content);
    said.whole = readReply(reply.finishReason, ReplyNeeds::unbroken).usable();
    // Its findings are then notes; what it did not get to is not judged.
    if (!verdictStands(reply.finishReason, said.verdict != "revise") || (!said.whole && !said.concluded)) said.verdict = "none";
    if (!said.whole || said.verdict == "none") std::erase_if(said.answers, &PriorAnswer::closes);   // nor does it pass what was open before
    if (said.verdict != "none") model.accepted(call);
    // The count is not read: every caller asks a second time at most, and otherwise than before (without thinking), then holds the plan.
    else (void)model.refused(call, {.kind = "review-without-verdict", .reason = "the reply gave no verdict (finish " + reply.finishReason + ")", .reply = reply.content});
    return said;
}

bool mayReviseUnjudged(const std::vector<PlanReviewRound>& rounds)
{
    std::size_t since = 0;
    while (since < rounds.size() && rounds[rounds.size() - 1 - since].verdict == "none") ++since;
    return since < rounds.size() && since <= 2;
}

void noteFindings(std::vector<PlanFinding>& notes, const std::vector<PlanFinding>& found)
{
    for (const PlanFinding& f : found)
        if (f.needsWork() && !onBrief(f) && std::ranges::none_of(notes, [&](const PlanFinding& had) { return had.item == f.item && sameMatter(had.text, f.text); })) notes.push_back(f);
}

namespace {

/// The modules of `held` with what the amended design says of each now. What is built and in what order stays: no amendment changes that.
void restate(DesignProjection& held, const DesignProjection& now)
{
    for (auto* list : {&held.modules, &held.divided})
        for (DesignModule& module : *list)
            for (const auto* said : {&now.modules, &now.divided})
                if (const auto at = std::ranges::find(*said, module.id, &DesignModule::id); at != said->end()) {
                    module.observable = at->observable;
                    module.prose = at->prose;
                    module.check = at->check;
                }
}

}  // namespace

std::string keepTexts(PlanningRun& run, DesignTexts left, const std::string& derivedFrom)
{
    const auto keep = [&](std::string& held, std::string& next, const ArtefactKind& kind, const char* copy) -> std::string {
        if (next == held) return {};
        held = std::move(next);
        writeFile(run.dir / "planner" / copy, held);
        const auto key = writeArtefact(run.dir, kind, {}, held, "plan-reviewer", derivedFrom);
        if (!key) std::println(stderr, "llm-planner: {}", key.error());
        return key.value_or(std::string{});
    };
    const std::string brief = keep(run.designBriefText, left.brief, artefact::designBrief, "brief-as-left.md");
    if (keep(run.designDocText, left.design, artefact::design, "design-as-left.md").empty() || !run.design) return brief;
    if (const auto now = projectDesign(run.designDocText, {}, baseModules(run.dir))) restate(*run.design, *now);
    return brief;
}

void PlanPublisher::publishPlan(const std::string& planJson, const std::string& derivedFrom)
{
    if (auto key = publishArtefact(storeDir.parent_path(), artefact::plan, {}, planJson, "planner", derivedFrom)) planKey = std::move(*key);
    else std::println(stderr, "llm-planner: {}", key.error());
}

std::string reviewModulePlan(PlanningRun& run, ModuleSet& modules, PlanPublisher& publisher, Plan& finalPlan)
{
    DesignProjection& design = modules.design;
    int& totalCalls = modules.totalCalls;
    const auto& slugOf = modules.slugOf;
    const auto& canonicalSrc = modules.canonicalSrc;
    const auto& runBatch = modules.revise;
    const auto& assemble = modules.assemble;
    const auto& fixStaticScaffolds = modules.fixStaticScaffolds;
    auto& dir = run.dir;
    auto& request = run.request;
    auto& timeoutSec = run.timeoutSec;
    auto& maxTokensArg = run.maxTokensArg;
    auto& model = run.model;
    auto& runStore = run.runStore;
    auto& planReviewEnabled = run.planReviewEnabled;
    auto& planReviewStrict = run.planReviewStrict;
    auto& scope = run.scope;
    auto& planPolishRounds = run.planPolishRounds;
    auto& planPolishEnabled = run.planPolishEnabled;
    auto& maxPlanReviews = run.maxPlanReviews;
    auto& reviewEngineBase = run.reviewEngineBase;
    auto& planReviewRounds = run.planReviewRounds;
    auto& designBriefText = run.designBriefText;
    auto& designDocText = run.designDocText;
    auto& writePlanReview = run.writePlanReview;
    std::map<std::string, std::string> issueKeys;   // by finding id: one issue however later rounds word it
    const auto issueKeyOf = [&](const PlanFinding& f) {
        if (const auto known = issueKeys.find(f.id); known != issueKeys.end()) return known->second;
        std::string norm = f.category + "/" + f.item;
        for (char& ch : norm) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '/' && ch != '-') ch = '-';
        const std::size_t h = std::hash<std::string>{}(f.category + "|" + f.item + "|" + f.text.substr(0, 80));
        return issueKeys[f.id] = "plan-issue/" + norm.substr(0, 48) + "/" + std::to_string(h % 1000000);
    };
    // The modules a finding goes to: every one it is about or names, so both sides of a disagreement hear of it, and all of them for one on the brief, to
    // which every card was written.
    const auto hearersOf = [&](const PlanFinding& f) {
        std::vector<std::string> leafIds;
        for (const auto& leaf : design.modules) leafIds.push_back(leaf.id);
        std::set<std::size_t> hit = leavesNamed(f.item + " " + f.text, leafIds);
        for (const std::size_t i : leavesForFinding(f.item, leafIds)) hit.insert(i);
        if (onBrief(f) && hit.empty())
            for (std::size_t i = 0; i < leafIds.size(); ++i) hit.insert(i);
        return hit;
    };
    std::set<std::string> openIssueKeys;
    bool unresolvedBlocking = false;
    std::vector<PlanFinding> open;   // the blocking and major findings nothing was done about yet, whether or not a later review says them again
    Plan openIn;                     // the plan they were open in
    // A finding whose revision the harness refused (with the refusal): it asks for what the harness's fixed facts forbid, so it is
    // overruled from then on, never sent again and never holds the plan (calc-haiku-full-1: "classic scripts, no export" against the stub check).
    std::vector<Overruled> overruled;
    int lastId = 0;   // of the findings' ids (`nameFindings`)
    // `open` after a review of `plan` that found and answered `said`.
    const auto reviewed = [&](const PlanReply& said, const Plan& plan) {
        open = stillOpen(open, said, plan, openIn, overruled, modules.disputes());
        openIn = plan;
    };
    std::string heldFor = "unresolved blocking findings (see plan-review.json)";
    // The requests a reviewer reads about a plan: the plan as its judges are shown it, and what was open before. Recorded as they are chosen.
    const auto reviewOf = [&](const Plan& plan, const std::vector<PlanFinding>* priorOpen, int round) {
        const std::string system = moduleReviewSystem();
        auto parts = reviewParts(plan, designDocText, priorOpen, true,
                                 [&](const Plan& part, const std::string& design, const std::vector<PlanFinding>* open, const std::string& closing) {
                                     return planReviewRequest({.request = request, .plan = part, .whole = &plan, .designDoc = design, .designBrief = designBriefText,
                                                               .briefLast = true, .priorOpen = open, .disputes = modules.disputes()},
                                                              reviewEngineBase, system, dir, round, closing);
                                 });
        if (!parts) std::println(stderr, "llm-planner: plan-review: {}: nothing is sent", parts.error());
        else {
            for (const ReviewPart& part : *parts) recordCompose(dir, part.text);
            if (parts->size() > 1) std::println(stderr, "llm-planner: plan-review round {}: the plan does not fit one request{}: {} parts", round, reviewEngineBase.priceStepTokens > 0 ? " under the price step" : "", parts->size());
        }
        return parts;
    };
    // The polish turn's requests, fitted the same way; polish is about each card, so it has no wiring part.
    const auto polishOf = [&](const Plan& plan, const std::string& system) {
        const agent::TokenScale scale = agent::tokenScale(reviewEngineBase, changedSources(plan), dir);
        const ReviewRoom room = reviewRoom(reviewEngineBase, system, scale);
        return reviewParts(plan, {}, nullptr, false, [&](const Plan& part, const std::string&, const std::vector<PlanFinding>*, const std::string& closing) {
            ReviewText out{.user = "# Request\n" + request + "\n" + existingSection(plan)};
            if (!designBriefText.empty()) out.user += "\n# Design Brief\n" + designBriefText + "\n";
            out.user += "\n# Accepted Plan (plan-4)\n" + planForJudges(part) + "\n" + closing;
            room.measure(out, scale.tokens(out.user));
            if (out.overStep > 0) out.record = composeLine(0, {}, "polish", room.window, out.over, out.overStep);
            return out;
        });
    };
    if (planReviewEnabled) {
        EngineProfile thorough = reviewEngineBase;
        thorough.thinking = true;   // a trace needs to reason before it judges
        EngineProfile reviewEngine = thorough;
        std::string prevFindingSig;
        // A round that judged nothing (the engine failed, or the reply was cut off) is retried once, in brief. Twice running, the plan is revised once more to what
        // is still open and what those replies found, when an earlier round judged (`mayReviseUnjudged`); else it is held.
        int unjudged = 0;
        std::vector<std::string> unjudgedAsks;   // the requests of those rounds, and
        std::vector<PlanFinding> unjudgedNotes;  // what their replies found
        bool everJudged = false, refused = false;
        struct Topic { std::set<std::string> names; std::vector<PlanFinding> said; int rounds = 0, last = 0; bool decided = false; };
        std::vector<Topic> topics;
        std::size_t fewest = 0;
        int fewestAt = 0;
        int judgedSinceBest = 0;
        Plan best;
        Plan lastReviewed;                        // the plan the last round that judged was about,
        std::vector<PlanFinding> lastFindings;    // and what it said of it
        std::string bestPlanKey;
        std::vector<PlanFinding> bestOpen;
        std::vector<PlanFinding> priorOpen;
        int lastJudged = 0;            // the last round that judged
        std::size_t lastBlocking = 0;  // and what it found blocking
        bool lastWhole = true;         // and whether its reply was whole: only such a review clears a plan
        bool decides = true;   // whether what keeps coming back is still put to a decision: not after two replies that decided nothing
        /// Sends `said`, a review's findings, and `priorOpen` to the authors of the modules they are about, and takes the plan they make. False: nobody to send to.
        const auto answerFindings = [&](const std::vector<PlanFinding>& said, bool blockerFocus = false) {
            std::map<std::size_t, std::vector<std::string>> notesByMod;
            const auto add = [&](const std::string& id, const std::string& why) {
                const auto displaced = modules.addModule(id, why);
                notesByMod[design.modules.size() - 1];   // authored this round, whatever else is said to it
                if (displaced) notesByMod[*displaced].push_back("[unowned] " + modules.entryFile + " is now `dev-" + slugOf(id) + "`'s file: this module no longer owns or writes it");
            };
            for (const auto& f : said) {   // no round of revision can fix what no module owns: an existing file a finding says nobody edits gets one
                if (f.severity != "blocking") continue;
                std::vector<std::string> leafIds;
                for (const auto& leaf : design.modules) leafIds.push_back(leaf.id);
                for (const std::string& id : unownedNewModules(f, leafIds)) {   // the reviewer names a module nobody has: its cards are authored like any other's
                    if (std::ranges::any_of(design.modules, [&](const auto& m) { return slugOf(m.id) == slugOf(id); })) continue;
                    const ModuleProximity prox = matchModuleProximity(id, leafIds);
                    std::string why = "No module owned this, so this one is added: " + f.text;
                    if (!prox.hint.empty()) {
                        why += "\n[proximity] " + prox.hint;
                        std::println(stderr, "llm-planner: proximity hint for {}: {}", id, prox.hint);
                    }
                    add(id, why);   // told the finding by the routing below, which names it
                    std::println(stderr, "llm-planner: the review asks for a module no card had: {} added", id);
                }
                for (const std::string& path : unownedExistingFiles(finalPlan, f.text)) {
                    std::string id = fs::path{path}.stem().string();
                    if (const auto dash = id.find('-'); dash != std::string::npos) id[dash] = '.';
                    if (canonicalSrc(slugOf(id)) != path || std::ranges::any_of(design.modules, [&](const auto& m) { return slugOf(m.id) == slugOf(id); })) continue;
                    add(id, "This module exists and must change: " + f.text);
                    notesByMod[design.modules.size() - 1].push_back("[unowned] " + f.text);
                    std::println(stderr, "llm-planner: {} had no owner: module {} added", path, id);
                }
            }
            std::vector<std::pair<const PlanFinding*, std::set<std::size_t>>> routes;   // where each finding went: a revision refused there may overrule it
            for (const auto& f : priorOpen) {   // minor findings are for the polish pass: revising sound cards for them breeds new contradictions
                if (blockerFocus && !f.stops()) continue;
                std::set<std::size_t> hit = hearersOf(f);
                for (const std::size_t i : hit) notesByMod[i].push_back(f.told());
                if (f.needsWork()) routes.emplace_back(&f, std::move(hit));
            }
            if (notesByMod.empty()) return false;
            std::vector<std::pair<std::size_t, std::vector<std::string>>> revBatch;
            for (auto& [idx, notes] : notesByMod) {
                revBatch.push_back({idx, std::move(notes)});
            }
            (void)runBatch(revBatch);
            for (const auto& [finding, why] : overruledBy(routes, modules.refusedRevisions(), overruled))
                std::println(stderr, "llm-planner: plan-review: {} {} is overruled: its revision was refused twice by the harness: {}", finding->category, finding->item, why);
            finalPlan = assemble();
            fixStaticScaffolds();
            publisher.publishPlan(finalPlan.toJson());
            return true;
        };
        for (int r = 1; r <= maxPlanReviews; ++r) {
            const auto parts = reviewOf(finalPlan, &priorOpen, r);
            if (!parts) { ++unjudged; break; }
            ++totalCalls;
            const std::string cid = "call/plan-reviewer/r" + std::to_string(r);
            const agent::ModelCall revCall{cid, "plan-reviewer r" + std::to_string(r), "plan-reviewer", "", "reviewer", r, totalCalls};
            Judgement judged = judge(model, reviewEngine, moduleReviewSystem(), *parts, revCall, totalCalls, maxTokensArg, timeoutSec);
            if (!judged.answered) {
                std::println(stderr, "llm-planner: plan-review round {} failed: {}", r, judged.failure);
                refused = judged.refused;
                unjudgedAsks.clear();   // the lost call is what the next job asks first
                if (++unjudged > 1 || refused || judged.sliced) break;
                continue;
            }
            PlanReply& said = judged.said;   // the verdict is worked out from the findings, not taken on trust
            nameFindings(said, priorOpen, lastId);
            PlanReviewRound rr{.round = r, .turn = totalCalls, .verdict = said.verdict, .raw = judged.raw, .findings = said.findings, .dropped = said.dropped,
                               .answers = said.answers, .planKey = publisher.planKey};
            if (overrule(rr.findings, overruled) > 0) {
                std::println(stderr, "llm-planner: plan-review round {}: a finding the harness refused before is overruled", r);
                if (std::ranges::none_of(rr.findings, [](const PlanFinding& f) { return f.needsWork(); }) && rr.verdict == "revise") rr.verdict = said.whole ? "accept" : "none";
            }
            writeFile(dir / ("plan-trace-r" + std::to_string(r) + ".md"), judged.raw + "\n");   // what was traced, for whoever checks the review
            // What the findings change in the brief and the design is changed there, before anyone is sent them again.
            const DesignTexts held{designBriefText, designDocText};
            DesignTexts amended = rr.verdict == "none" ? held : amendTexts(held, rr.findings);
            planReviewRounds.push_back(rr);
            writePlanReview(publisher.planKey);
            const std::string briefKey = keepTexts(run, std::move(amended), latestKey(dir, artefact::planReview));

            if (rr.verdict == "none") {
                std::println(stderr, "llm-planner: plan-review round {} gave no verdict", r);
                refused = judged.refused;
                unjudgedAsks.insert(unjudgedAsks.end(), judged.unjudged.begin(), judged.unjudged.end());
                noteFindings(unjudgedNotes, rr.findings);
                if (++unjudged > 1 || refused || judged.sliced) {
                    const bool clean = fewestAt > 0 && fewest == 0;   // a plan with nothing blocking stands: there is nothing to hold
                    if (refused || clean || r == maxPlanReviews || !mayReviseUnjudged(planReviewRounds)) break;
                    reviewed({.findings = unjudgedNotes}, finalPlan);
                    priorOpen = open;
                    if (open.empty() || !answerFindings(unjudgedNotes)) break;
                    std::println(stderr, "llm-planner: plan-review round {}: the plan is revised to the {} finding(s) still open, and reviewed again", r, open.size());
                    unjudged = 0;
                    unjudgedAsks.clear();
                    unjudgedNotes.clear();
                    reviewEngine = thorough;
                } else reviewEngine = inBrief(std::move(reviewEngine));
                continue;
            }
            unjudged = 0;
            unjudgedAsks.clear();
            unjudgedNotes.clear();
            everJudged = true;
            reviewEngine = thorough;

            reviewed({.findings = rr.findings, .answers = said.answers}, finalPlan);
            // The run's `issues` layer: what was found is `open`, and what was open and is so no longer is verified.
            std::set<std::string> roundIssueKeys;
            for (const auto& f : open) roundIssueKeys.insert(issueKeyOf(f));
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
                    (void)runStore->setState(ik, sub0canvas::ItemState::open, "plan-reviewer", "reported in round " + std::to_string(r));   // one that comes back is open again
                    (void)runStore->link(ik, "affects", f.item, "plan-reviewer");
                    (void)runStore->link(ik, "found-in", publisher.planKey, "plan-reviewer");
                    if (!briefKey.empty() && !f.outcome.empty()) (void)runStore->link(ik, "answered-by", briefKey, "plan-reviewer");
                }
                for (const auto& prevIk : openIssueKeys) {
                    if (!roundIssueKeys.contains(prevIk))
                        (void)runStore->setState(prevIk, sub0canvas::ItemState::verified, "plan-reviewer", "verified resolved in round " + std::to_string(r));
                }
                openIssueKeys = roundIssueKeys;
            }
            std::println(stderr, "llm-planner: per-module plan-review round {}: {} ({} finding(s))", r, rr.verdict, rr.findings.size());
            for (const auto& f : rr.findings)
                if (!f.outcome.empty()) std::println(stderr, "llm-planner: plan-review round {}: {}", r, f.outcome);

            priorOpen = open;   // what the next round is asked about, and the authors are told of
            std::string curSig;
            std::size_t blocking = 0;
            for (const auto& f : rr.findings) {
                if (f.stops()) ++blocking;
                if (!f.needsWork() && planReviewStrict) priorOpen.push_back(f);   // strict carries minor findings forward too
                if (f.needsWork() || planReviewStrict) {
                    curSig += f.category + "|" + f.item + "|" + f.severity + "\n";
                }
            }
            lastJudged = r;
            lastBlocking = blocking;
            lastWhole = said.whole;
            // A review that was not whole clears nothing: a plan it found nothing blocking in counts as one with something left.
            const std::size_t stopping = said.whole ? blocking : std::max<std::size_t>(blocking, 1);
            unresolvedBlocking = stopping > 0;
            lastReviewed = finalPlan;
            lastFindings = rr.findings;
            if (stopping == 0) modules.cleared(finalPlan);
            // A blocking finding on words the best plan has too was missed there, not brought in since: that plan is no better for it, and is not taken as one
            // with nothing blocking (calc-haiku-full-10: a page that nothing started).
            bool bestReset = false;
            if (fewestAt > 0 && fewest == 0) {
                fewest = static_cast<std::size_t>(std::ranges::count_if(rr.findings, [&](const PlanFinding& f) { return f.stops() && standsIn(f, finalPlan, best); }));
                if (fewest > 0) std::println(stderr, "llm-planner: plan-review round {}: {} blocking finding(s) hold for the plan of round {} too", r, fewest, fewestAt);
                if (fewest > 0 && stopping == fewest) { fewestAt = r; judgedSinceBest = 0; bestReset = true; best = finalPlan; bestPlanKey = publisher.planKey; bestOpen = open; }   // no worse in that, and revised since
            }
            if (fewestAt == 0 || stopping < fewest) { fewest = stopping; fewestAt = r; judgedSinceBest = 0; best = finalPlan; bestPlanKey = publisher.planKey; bestOpen = open; }
            else if (!bestReset) ++judgedSinceBest;
            if (rr.verdict != "revise" || r == maxPlanReviews) break;
            // Nothing blocking was left and one round of revision for the rest has been had: further rounds mostly rewrite sound cards and bring blockers back.
            if (fewestAt > 0 && fewest == 0 && r > fewestAt) break;
            if (!curSig.empty() && curSig == prevFindingSig) {
                std::println(stderr, "llm-planner: plan-review stagnated at round {}", r);
                break;
            }
            prevFindingSig = curSig;
            if (judgedSinceBest >= 4) {
                std::println(stderr, "llm-planner: plan-review: no fewer blocking findings in four rounds (fewest {} at round {})", fewest, fewestAt);
                break;
            }
            // What keeps coming back is settled once, by one call that sees every side; a settled one that still comes back ends the rounds.
            std::vector<Topic*> due;
            bool settledAndBack = false;
            for (const auto& f : rr.findings) {
                if (!f.stops()) continue;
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
                std::println(stderr, "llm-planner: plan-review: a settled disagreement is still open; the plan is held");
                break;
            }
            if (!due.empty() && decides) {
                std::string ask = "# Request\n" + request + "\n" + existingSection(finalPlan) + "\n# Disagreements that keep coming back\n";
                for (std::size_t i = 0; i < due.size(); ++i) {
                    ask += "\n## " + std::to_string(i + 1) + "\n";
                    for (std::size_t k = due[i]->said.size() > 3 ? due[i]->said.size() - 3 : 0; k < due[i]->said.size(); ++k) ask += "- " + due[i]->said[k].item + ": " + due[i]->said[k].text + "\n";
                }
                const std::vector<ChatMessage> msgs{{"system", renderPrompt("reviewer/plan-decide-system")}, {"user", ask}};
                const ReplyBudget db = longReplyBudget(reviewEngine, msgs, maxTokensArg);
                ++totalCalls;
                const std::string did = "call/plan-decide/r" + std::to_string(r);
                const agent::ModelCall decideCall{did, "plan-decide r" + std::to_string(r), "plan-reviewer", "decide", "reviewer", r, totalCalls};
                const auto decided = model.ask(reviewEngine, msgs, decideCall, db.tokens, timeoutSec);
                if (decided && readReply(decided->finishReason, ReplyNeeds::unbroken).usable()) {   // a ruling is a verdict: half of one settles nothing
                    std::vector<std::string> rules;
                    std::istringstream in(decided->content);
                    for (std::string line; std::getline(in, line);)
                        if (const auto at = line.find("DECISION |"); at != std::string::npos) rules.push_back(line.substr(at + 10));
                    if (rules.empty())
                        decides = model.refused(decideCall, {.kind = "decision-refused", .reason = "the reply holds no `DECISION |` line", .reply = decided->content}) < agent::kRefusalsToStop;
                    else {
                        model.accepted(decideCall);
                        (void)keepTexts(run, {decideInBrief(designBriefText, rules), designDocText}, latestKey(dir, artefact::planReview));
                        for (Topic* t : due) t->decided = true;
                        std::println(stderr, "llm-planner: plan-review: settled {} recurring disagreement(s)", due.size());
                        for (const std::string& rule : rules) std::println(stderr, "-{}", rule);
                    }
                }
            }

            // Once down to the final few blockers after initial broad rounds, stop rewriting sound modules for minor/major findings
            // (which breeds fresh cross-module contradictions and prevents convergence); the dedicated polish pass handles them once blockers reach 0.
            const bool blockerFocus = blocking > 0 && ((r >= 4 && blocking <= 2) || judgedSinceBest >= 2);
            if (blockerFocus)
                std::println(stderr, "llm-planner: plan-review round {}: focusing revisions on {} blocking finding(s) to converge", r, blocking);
            if (!answerFindings(rr.findings, blockerFocus)) break;
        }
        if (!everJudged || unjudged > 0) {
            unresolvedBlocking = true;
            heldFor = refused ? "want of a review: the provider refused it, so the plan was not reviewed" : "want of a review: the plan as it stands was not reviewed";
            std::println(stderr, "llm-planner: {}the plan as it stands was not reviewed: it is held", refused ? "the provider refused the plan review: " : "");
        } else if (!lastWhole && lastBlocking == 0) heldFor = "want of a whole review: the last one was continued past its limit";
        if (unresolvedBlocking && fewestAt > 0 && fewest == 0) {   // a plan was reviewed with nothing blocking
            // The revision that answered that round's findings is kept unless a later round judged it worse.
            if ((lastJudged == fewestAt || lastBlocking == 0) && finalPlan.toJson() != best.toJson())
                std::println(stderr, "llm-planner: round {} found nothing blocking: the revision that answered its findings is kept, though it was not itself reviewed", fewestAt);
            else {
                if (finalPlan.toJson() != best.toJson())
                    std::println(stderr, "llm-planner: the revisions since review round {} are dropped: round {} found {} blocking finding(s) in them", fewestAt, lastJudged, lastBlocking);
                std::println(stderr, "llm-planner: taking the plan of review round {}, which had nothing blocking", fewestAt);
                finalPlan = best;
                if (const auto carried = carryUnfaulted(finalPlan, lastReviewed, lastFindings); !carried.empty()) {
                    std::string names;
                    for (const std::string& id : carried) names += " " + id;
                    std::println(stderr, "llm-planner: kept from the later revision, its contract unchanged and nothing found against it:{}", names);
                }
                publisher.publishPlan(finalPlan.toJson(), bestPlanKey);
            }
            unresolvedBlocking = false;
            open = bestOpen;
            openIn = finalPlan;
        }
        if (unresolvedBlocking && unjudged > 0 && !refused) model.askAgain(unjudgedAsks);
        if (unresolvedBlocking && fewestAt > 0) (void)keepArtefact(dir, artefact::planCandidate, {}, best.toJson(), "planner", bestPlanKey);   // the best that was reviewed, for whoever decides
        if (!unresolvedBlocking && planPolishEnabled) {
            const Plan unpolished = finalPlan;
            const std::vector<PlanFinding> unpolishedOpen = open;
            const DesignTexts unpolishedTexts{designBriefText, designDocText};
            bool polishedCards = false;
            std::size_t majorsBefore = 0;   // blocking and major findings of the polish round before
            for (int pr = 1; pr <= planPolishRounds; ++pr) {
                const std::string system = renderPrompt("reviewer/plan-polish-system", {{"scope", scope.wording}});
                const auto parts = polishOf(finalPlan, system);
                if (!parts) { std::println(stderr, "llm-planner: plan-polish: {}: nothing is sent", parts.error()); break; }
                for (const ReviewPart& part : *parts) recordCompose(dir, part.text);
                ++totalCalls;
                const std::string cid = "call/plan-polish/r" + std::to_string(pr);
                const agent::ModelCall polCall{cid, "plan-polish r" + std::to_string(pr), "plan-reviewer", "", "reviewer", pr, totalCalls};
                const Judgement polished = judge(model, reviewEngine, system, *parts, polCall, totalCalls, maxTokensArg, timeoutSec);
                if (!polished.answered) break;
                PlanReviewRound prr{.round = static_cast<int>(planReviewRounds.size()) + 1, .turn = totalCalls, .verdict = polished.said.verdict, .raw = polished.raw,
                                    .findings = polished.said.findings, .polish = true, .dropped = polished.said.dropped, .planKey = publisher.planKey};
                planReviewRounds.push_back(prr);
                writePlanReview(publisher.planKey);
                // Polish goes on while it finds less of what matters: with nothing major, or no fewer than the round before, another revision only rewrites
                // sound cards and brings faults in (calc-haiku-full-12 and 13: six rounds each, and the result then dropped).
                const auto majors = static_cast<std::size_t>(std::ranges::count_if(prr.findings, [](const PlanFinding& f) { return f.needsWork(); }));
                if (prr.verdict != "revise" || majors == 0 || (pr > 1 && majors >= majorsBefore)) break;
                majorsBefore = majors;
                std::map<std::size_t, std::vector<std::string>> polMap;
                for (const auto& f : prr.findings) {
                    std::vector<std::string> leafIds;
                    for (const auto& leaf : design.modules) leafIds.push_back(leaf.id);
                    for (const std::size_t i : leavesForFinding(f.item, leafIds)) polMap[i].push_back("[polish:" + f.category + "] " + f.text);
                }
                if (polMap.empty()) break;
                std::vector<std::pair<std::size_t, std::vector<std::string>>> pBatch;
                for (auto& [idx, notes] : polMap) pBatch.push_back({idx, std::move(notes)});
                (void)runBatch(pBatch);
                finalPlan = assemble();
                fixStaticScaffolds();
                polishedCards = true;
                publisher.publishPlan(finalPlan.toJson());
            }
            // Polish rewrites accepted cards, so what it wrote is reviewed too. A finding that an item cannot pass its gate is as bad as a blocking one, whatever
            // the reviewer called it: the run would spend every pass of that item (calc-haiku-full-6). The cards such findings name are revised and reviewed
            // again while fewer are left each time. When one stays, a plan the polish made worse is put back; one that held for the plan before polish as well is
            // no reason to go back to that plan, and the plan is held (calc-haiku-full-10: the finding was dropped with the polish, and the run was built on it).
            bool faultBefore = false;
            std::size_t left = 0;   // what stopped the plan at the last review of this kind
            for (int review = 1; polishedCards; ++review) {
                const int round = static_cast<int>(planReviewRounds.size()) + 1;
                const auto parts = reviewOf(finalPlan, nullptr, round);
                ++totalCalls;
                const std::string again = review > 1 ? "-" + std::to_string(review) : std::string{};
                const agent::ModelCall call{"call/plan-reviewer/polished" + again, "plan-reviewer after polish" + again, "plan-reviewer", "", "reviewer", round, totalCalls};
                const Judgement reply = parts ? judge(model, reviewEngine, moduleReviewSystem(), *parts, call, totalCalls, maxTokensArg, timeoutSec)
                                              : Judgement{};
                PlanReply said = reply.said;
                nameFindings(said, open, lastId);
                if (overrule(said.findings, overruled) > 0 && said.verdict == "revise" && std::ranges::none_of(said.findings, [](const PlanFinding& f) { return f.needsWork(); }))
                    said.verdict = "accept";
                const std::size_t stopping = static_cast<std::size_t>(std::ranges::count_if(said.findings, &PlanFinding::stops));
                const bool judged = reply.answered && said.verdict != "none" && (said.whole || stopping > 0);   // one that was not whole clears nothing
                faultBefore = faultBefore || (judged && std::ranges::any_of(said.findings, [&](const PlanFinding& f) { return f.stops() && standsIn(f, finalPlan, unpolished); }));
                const bool revise = judged && stopping > 0 && (review == 1 || stopping < left);
                const bool kept = judged && stopping == 0;
                // What it changes in the brief and the design is changed there as in any round, for the workers are judged by them (calc-haiku-qt-3: exact new
                // lines were given and only recorded). One that puts the plan back was about cards nobody will build.
                DesignTexts texts{designBriefText, designDocText};
                if (kept || revise) texts = amendTexts(texts, said.findings);
                if (reply.answered) {
                    planReviewRounds.push_back({.round = round, .turn = totalCalls, .verdict = said.verdict, .raw = reply.raw, .findings = said.findings, .dropped = said.dropped,
                                               .planKey = publisher.planKey});
                    writePlanReview(publisher.planKey);
                }
                (void)keepTexts(run, std::move(texts), latestKey(dir, artefact::planReview));
                for (const auto& f : said.findings)
                    if (!f.outcome.empty()) std::println(stderr, "llm-planner: plan-review after polish: {}", f.outcome);
                if (judged) reviewed(said, finalPlan);
                if (kept) break;
                if (revise) {
                    left = stopping;
                    std::map<std::size_t, std::vector<std::string>> notes;
                    for (const auto& f : said.findings)
                        if (f.stops())
                            for (const std::size_t i : hearersOf(f)) notes[i].push_back(f.told());
                    if (!notes.empty()) {
                        std::println(stderr, "llm-planner: {} finding(s) block the polished plan: the cards they name are revised", stopping);
                        std::vector<std::pair<std::size_t, std::vector<std::string>>> batch;
                        for (auto& [idx, of] : notes) batch.push_back({idx, std::move(of)});
                        (void)runBatch(batch);
                        finalPlan = assemble();
                        fixStaticScaffolds();
                        publisher.publishPlan(finalPlan.toJson());
                        continue;
                    }
                }
                if (faultBefore) {
                    std::println(stderr, "llm-planner: a blocking finding holds for the plan before polish and after it: the plan is held");
                    (void)keepArtefact(dir, artefact::planCandidate, {}, finalPlan.toJson(), "planner", publisher.planKey);
                    unresolvedBlocking = true;
                    break;
                }
                std::println(stderr, "llm-planner: the polished plan {}: the plan as it stood before polish is kept", judged ? "has blocking findings" : "was not judged");
                finalPlan = unpolished;
                open = unpolishedOpen;
                openIn = unpolished;
                (void)keepTexts(run, unpolishedTexts, latestKey(dir, artefact::planReview));   // what a revision of polished cards amended goes with them
                publisher.publishPlan(finalPlan.toJson());
                break;
            }
        }
    }
    if (!open.empty()) {
        std::vector<std::string> said;
        for (const PlanFinding& f : open) said.push_back("[plan-review] open " + f.severity + " finding on " + f.item + ": " + f.told());
        run.problemsByTurn.push_back(std::move(said));
    }
    return unresolvedBlocking ? heldFor : std::string{};
}

}  // namespace sub0squad::planning
