// The plan review: the one builder of the request both planner paths send, and the per-module path's review and polish rounds over an assembled plan.
#include "planner_impl.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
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

std::vector<Section> planReviewSections(const ReviewRequest& ask, const agent::TokenScale& scale)
{
    const std::string design = ask.designDoc.empty() ? std::string{} : "\n# Module Design (design.md)\n" + ask.designDoc + "\n";
    const std::string brief = ask.designBrief.empty() ? std::string{} : "\n# Design Brief\n" + ask.designBrief + "\n";
    std::string prior;
    if (ask.priorOpen && !ask.priorOpen->empty()) {
        prior += "\n# Prior Open Findings\n";
        for (std::size_t i = 0; i < ask.priorOpen->size(); ++i) {
            const PlanFinding& f = (*ask.priorOpen)[i];
            prior += "- F" + std::to_string(i + 1) + " [" + f.severity + "|" + f.category + "] " + f.item + ": " + f.text + "\n";
        }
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
        {"existing", existingSection(plan), 9},
        {"design", ask.briefLast ? design + brief : brief + design, 9},   // each path's order as its prompts were measured
        {"plan", "\n# Candidate Plan (plan-4)\n" + layoutJson(ask.candidate.toJson()) + "\n", 9},   // whole every round: a trace follows calls across cards
        {"scaffold", ask.scaffoldList.empty() ? std::string{} : "\n# Scaffold Files\n" + ask.scaffoldList, 9},
        {"sources", changedSources(plan), 1, 0, view},
        {"prior", prior, 9},
    };
}

std::string planReviewRequest(const ReviewRequest& ask, const EngineProfile& engine, const std::string& system, const fs::path& dir, int round, const std::string& closing)
{
    const std::string sources = changedSources(ask.plan);
    const agent::TokenScale scale = agent::tokenScale(engine, sources, dir);
    std::vector<Section> sections = planReviewSections(ask, scale);
    sections.push_back({"closing", closing, 9});
    const std::size_t turn = turnBudget(engine.contextTokens, engine.contextTokens / 4), fixed = scale.tokens(system);
    const std::size_t budget = turn > fixed ? turn - fixed : 0;
    const Composed composed = compose(std::move(sections), budget, [&](std::string_view t) { return scale.tokens(t); });
    std::error_code ec;
    fs::create_directories(dir / "planner", ec);
    std::ofstream(dir / "planner" / "compose.ndjson", std::ios::app | std::ios::binary) << composeLine(round, composed.record, "", budget, composed.over) << '\n';
    std::string out;
    for (const std::string& text : composed.texts) out += text;
    return out;
}

std::string PlanPublisher::publish(const std::string& kind, int rev, const std::string& path, const std::string& text, const std::string& actor, const std::string& prevKey,
                                   const std::string& derivedFrom)
{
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
        
}

bool reviewModulePlan(PlanningRun& run, ModuleSet& modules, PlanPublisher& publisher, Plan& finalPlan)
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
    const auto issueKeyOf = [](const PlanFinding& f) {
        std::string norm = f.category + "/" + f.item;
        for (char& ch : norm) if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '/' && ch != '-') ch = '-';
        const std::size_t h = std::hash<std::string>{}(f.category + "|" + f.item + "|" + f.text.substr(0, 80));
        return "plan-issue/" + norm.substr(0, 48) + "/" + std::to_string(h % 1000000);
    };
    std::set<std::string> openIssueKeys;
    bool unresolvedBlocking = false;
    // What a reviewer reads about a plan: the cards alone, the scaffold's paths, and what was open before.
    const auto reviewOf = [&](const Plan& plan, const std::vector<PlanFinding>* priorOpen, int round) {
        Plan bare = plan;
        std::string scList;
        for (const auto& f : bare.scaffold) scList += "- " + f.path + "\n";
        bare.scaffold.clear();
        bare.base.clear();
        return planReviewRequest({.request = request, .plan = plan, .designDoc = designDocText, .designBrief = designBriefText,
                                  .candidate = bare, .scaffoldList = scList, .briefLast = true, .priorOpen = priorOpen, .disputes = modules.disputes()},
                                 reviewEngineBase, renderPrompt("reviewer/plan-review-system"), dir, round);
    };
    if (planReviewEnabled) {
        EngineProfile reviewEngine = reviewEngineBase;
        std::string prevFindingSig;
        // A round that judged nothing (the engine failed, or the reply was cut off) is retried once, without thinking; twice running holds the plan.
        int unjudged = 0;
        bool everJudged = false;
        struct Topic { std::set<std::string> names; std::vector<PlanFinding> said; int rounds = 0, last = 0; bool decided = false; };
        std::vector<Topic> topics;
        std::size_t fewest = 0;
        int fewestAt = 0;
        Plan best;
        std::vector<PlanFinding> priorOpen;
        // A finding whose revision the harness refused (category and item -> the refusal): it asks for what the harness's fixed facts forbid, so it is
        // overruled from then on, never sent again and never holds the plan (calc-haiku-full-1: "classic scripts, no export" against the stub check).
        std::map<std::string, std::string> overruled;
        reviewEngine.thinking = true;   // a trace needs to reason before it judges
        for (int r = 1; r <= maxPlanReviews; ++r) {
            const std::string revUser = reviewOf(finalPlan, &priorOpen, r);
            const std::vector<ChatMessage> revMsgs{{"system", renderPrompt("reviewer/plan-review-system")}, {"user", revUser}};
            const ReplyBudget rb = replyBudget(reviewEngine, revMsgs, longReplyCap(maxTokensArg));
            ++totalCalls;
            const std::string cid = "call/plan-reviewer/r" + std::to_string(r);
            const auto revReply = model.ask(reviewEngine, revMsgs, {cid, "plan-reviewer r" + std::to_string(r), "plan-reviewer", "", "reviewer", r, totalCalls}, rb.tokens, timeoutSec);
            if (!revReply) {
                std::println(stderr, "llm-planner: plan-review round {} failed: {}", r, revReply.error());
                if (++unjudged > 1) break;
                continue;
            }
            const PlanReply said = readPlanReply(revReply->content);   // the verdict is worked out from the findings, not taken on trust
            PlanReviewRound rr{.round = r, .turn = totalCalls, .verdict = said.verdict, .raw = revReply->content, .findings = said.findings, .dropped = said.dropped};
            if (std::erase_if(rr.findings, asksTesterToAwaitItsCode) > 0) {   // test-first: what only makes a cycle is no finding
                std::println(stderr, "llm-planner: plan-review round {} asked a tester to wait for its own code: dropped", r);
                if (std::ranges::none_of(rr.findings, [](const PlanFinding& f) { return f.needsWork(); }) && rr.verdict == "revise") rr.verdict = "accept";
            }
            if (overrule(rr.findings, overruled) > 0) {
                std::println(stderr, "llm-planner: plan-review round {}: a finding the harness refused before is overruled", r);
                if (std::ranges::none_of(rr.findings, [](const PlanFinding& f) { return f.needsWork(); }) && rr.verdict == "revise") rr.verdict = "accept";
            }
            writeFile(dir / ("plan-trace-r" + std::to_string(r) + ".md"), revReply->content + "\n");   // what was traced, for whoever checks the review
            planReviewRounds.push_back(rr);
            const std::string reviewJsonText = writePlanReview();
            (void)publisher.publish("plan-review", r, "plan-review.json", reviewJsonText, "plan-reviewer", r > 1 ? "planning/plan-review@r" + std::to_string(r - 1) : std::string{}, publisher.planKey);

            if (rr.verdict == "none") {
                std::println(stderr, "llm-planner: plan-review round {} gave no verdict", r);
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
                    (void)runStore->link(ik, "found-in", publisher.planKey, "plan-reviewer");
                }
                for (const auto& prevIk : openIssueKeys) {
                    if (!roundIssueKeys.contains(prevIk))
                        (void)runStore->setState(prevIk, sub0canvas::ItemState::verified, "plan-reviewer", "verified resolved in round " + std::to_string(r));
                }
                openIssueKeys = roundIssueKeys;
            }
            std::println(stderr, "llm-planner: per-module plan-review round {}: {} ({} finding(s))", r, rr.verdict, rr.findings.size());

            // Apply any brief-errata findings directly to design-brief.md so future rounds don't oscillate against a poisoned brief.
            std::string errataBlock;
            for (const auto& f : rr.findings)
                if (f.category == "brief-errata") errataBlock += "- " + f.text + "\n";
            if (!errataBlock.empty()) errataBlock = unsaidPoints(designBriefText, errataBlock);
            if (!errataBlock.empty()) {
                // One errata section, last in the brief and added to: a heading per round only repeated itself.
                if (designBriefText.find("\n## Errata\n") == std::string::npos) designBriefText += "\n## Errata\n";
                else if (!designBriefText.ends_with('\n')) designBriefText += '\n';
                designBriefText += errataBlock;
                writeFile(dir / "design-brief.md", designBriefText + "\n");
                writeFile(dir / "planner" / "brief-as-left.md", designBriefText + "\n");
                const std::string prevBrief = publisher.briefKey;
                publisher.briefKey = publisher.publish("design-brief", ++publisher.briefRev, "design-brief.md", designBriefText + "\n", "plan-reviewer", prevBrief);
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
            // Nothing blocking was left and one round of revision for the rest has been had: further rounds mostly rewrite sound cards and bring blockers back.
            if (fewestAt > 0 && fewest == 0 && r > fewestAt) break;
            if (!curSig.empty() && curSig == prevFindingSig) {
                std::println(stderr, "llm-planner: plan-review stagnated at round {}", r);
                break;
            }
            prevFindingSig = curSig;
            if (r - fewestAt >= 4) {
                std::println(stderr, "llm-planner: plan-review: no fewer blocking findings in four rounds (fewest {} at round {})", fewest, fewestAt);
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
                std::println(stderr, "llm-planner: plan-review: a settled disagreement is still open; the plan is held");
                break;
            }
            if (!due.empty()) {
                std::string ask = "# Request\n" + request + "\n" + existingSection(finalPlan) + "\n# Disagreements that keep coming back\n";
                for (std::size_t i = 0; i < due.size(); ++i) {
                    ask += "\n## " + std::to_string(i + 1) + "\n";
                    for (std::size_t k = due[i]->said.size() > 3 ? due[i]->said.size() - 3 : 0; k < due[i]->said.size(); ++k) ask += "- " + due[i]->said[k].item + ": " + due[i]->said[k].text + "\n";
                }
                const std::vector<ChatMessage> msgs{{"system", renderPrompt("reviewer/plan-decide-system")}, {"user", ask}};
                const ReplyBudget db = replyBudget(reviewEngine, msgs, longReplyCap(maxTokensArg));
                ++totalCalls;
                const std::string did = "call/plan-decide/r" + std::to_string(r);
                const auto decided = model.ask(reviewEngine, msgs, {did, "plan-decide r" + std::to_string(r), "plan-reviewer", "", "reviewer", r, totalCalls}, db.tokens, timeoutSec);
                if (decided) {
                    std::string rules;
                    std::istringstream in(decided->content);
                    for (std::string line; std::getline(in, line);)
                        if (const auto at = line.find("DECISION |"); at != std::string::npos) rules += "- " + line.substr(at + 10) + "\n";
                    if (!rules.empty()) {
                        designBriefText += "\n## Decisions (binding: they settle what cards disagreed on)\n" + rules;
                        writeFile(dir / "design-brief.md", designBriefText + "\n");
                        writeFile(dir / "planner" / "brief-as-left.md", designBriefText + "\n");
                        publisher.briefKey = publisher.publish("design-brief", ++publisher.briefRev, "design-brief.md", designBriefText + "\n", "plan-reviewer", publisher.briefKey);
                        for (Topic* t : due) t->decided = true;
                        std::print(stderr, "llm-planner: plan-review: settled {} recurring disagreement(s)\n{}", due.size(), rules);
                    }
                }
            }

            std::map<std::size_t, std::vector<std::string>> notesByMod;
            for (const auto& f : rr.findings) {   // no round of revision can fix what no module owns: an existing file a finding says nobody edits gets one
                if (f.severity != "blocking") continue;
                std::vector<std::string> leafIds;
            for (const auto& leaf : design.leaves) leafIds.push_back(leaf.id);
            for (const std::string& id : unownedNewModules(f, leafIds)) {   // the reviewer names a module nobody has: its cards are authored like any other's
                const std::string path = canonicalSrc(slugOf(id));
                const auto displaced = modules.addModule(id, path, "No module owned this, so this one is added: " + f.text);
                notesByMod[design.leaves.size() - 1];   // authored this round, with the finding (the routing below names it)
                if (displaced) notesByMod[*displaced].push_back("[unowned] index.html is now `dev-" + slugOf(id) + "`'s file: this module no longer owns or writes the page");
                std::println(stderr, "llm-planner: the review asks for a module no card had: {} added", id);
            }
            for (const std::string& path : unownedExistingFiles(finalPlan, f.text)) {
                    std::string id = fs::path{path}.stem().string();
                    if (const auto dash = id.find('-'); dash != std::string::npos) id[dash] = '.';
                    if (canonicalSrc(slugOf(id)) != path || std::ranges::any_of(design.leaves, [&](const auto& m) { return m.id == id; })) continue;
                    (void)modules.addModule(id, path, "This module exists and must change: " + f.text);
                    notesByMod[design.leaves.size() - 1].push_back("[unowned] " + f.text);
                    std::println(stderr, "llm-planner: {} had no owner: module {} added", path, id);
                }
            }
            std::vector<std::pair<const PlanFinding*, std::set<std::size_t>>> routes;   // where each finding went: a revision refused there may overrule it
            for (const auto& f : rr.findings) {   // minor findings are for the polish pass: revising sound cards for them breeds new contradictions
                if (!f.needsWork() && !planReviewStrict) continue;   // strict carries minor findings forward, so their authors are told of them
                std::vector<std::string> leafIds;
                for (const auto& leaf : design.leaves) leafIds.push_back(leaf.id);
                std::set<std::size_t> hit = leavesNamed(f.item + " " + f.text, leafIds);   // both sides of a disagreement hear of it
                for (const std::size_t i : leavesForFinding(f.item, leafIds)) hit.insert(i);
                if (f.category == "brief-errata" && hit.empty())
                    for (std::size_t i = 0; i < leafIds.size(); ++i) hit.insert(i);
                for (const std::size_t i : hit) notesByMod[i].push_back("[" + f.category + "] " + f.text);
                if (f.needsWork()) routes.emplace_back(&f, std::move(hit));
            }
            if (notesByMod.empty()) break;
            std::vector<std::pair<std::size_t, std::vector<std::string>>> revBatch;
            for (auto& [idx, notes] : notesByMod) {
                revBatch.push_back({idx, std::move(notes)});
            }
            (void)runBatch(revBatch);
            for (const auto& [finding, why] : overruledBy(routes, modules.refusedRevisions(), overruled))
                std::println(stderr, "llm-planner: plan-review: {} {} is overruled: its revision was refused twice by the harness: {}", finding->category, finding->item, why);
            finalPlan = assemble();
            fixStaticScaffolds();
            const std::string prevPlan = publisher.planKey;
            publisher.planKey = publisher.publish("plan", ++publisher.planRev, "plan.json", finalPlan.toJson(), "planner", prevPlan);
        }
        if (!everJudged || unjudged > 0) {
            unresolvedBlocking = true;
            std::println(stderr, "llm-planner: the plan as it stands was not reviewed: it is held");
        }
        if (unresolvedBlocking && fewestAt > 0 && fewest == 0) {   // a plan was reviewed with nothing blocking: later revisions only made it worse
            std::println(stderr, "llm-planner: taking the plan of review round {}, which had nothing blocking", fewestAt);
            finalPlan = best;
            unresolvedBlocking = false;
        }
        if (unresolvedBlocking && fewestAt > 0) writeFile(dir / "plan.candidate.json", best.toJson());   // the best that was reviewed, for whoever decides
        if (!unresolvedBlocking && planPolishEnabled) {
            const Plan unpolished = finalPlan;
            bool polishedCards = false;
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
                const ReplyBudget pb = replyBudget(reviewEngine, polMsgs, longReplyCap(maxTokensArg));
                ++totalCalls;
                const std::string cid = "call/plan-polish/r" + std::to_string(pr);
                const auto polReply = model.ask(reviewEngine, polMsgs, {cid, "plan-polish r" + std::to_string(pr), "plan-reviewer", "", "reviewer", pr, totalCalls}, pb.tokens, timeoutSec);
                if (!polReply) break;
                const PlanReply polished = readPlanReply(polReply->content);
                PlanReviewRound prr{.round = static_cast<int>(planReviewRounds.size()) + 1, .turn = totalCalls, .verdict = polished.verdict, .raw = polReply->content, .findings = polished.findings, .polish = true, .dropped = polished.dropped};
                planReviewRounds.push_back(prr);
                const std::string reviewJsonText = writePlanReview();
                (void)publisher.publish("plan-review", prr.round, "plan-review.json", reviewJsonText, "plan-polish", "planning/plan-review@r" + std::to_string(prr.round - 1), publisher.planKey);
                if (prr.verdict != "revise" || prr.findings.empty()) break;
                std::string polSig;
                std::map<std::size_t, std::vector<std::string>> polMap;
                for (const auto& f : prr.findings) {
                    polSig += f.category + "|" + f.item + "\n";
                    std::vector<std::string> leafIds;
                    for (const auto& leaf : design.leaves) leafIds.push_back(leaf.id);
                    for (const std::size_t i : leavesForFinding(f.item, leafIds)) polMap[i].push_back("[polish:" + f.category + "] " + f.text);
                }
                if (polMap.empty() || polSig == prevPolSig) break;
                prevPolSig = polSig;
                std::vector<std::pair<std::size_t, std::vector<std::string>>> pBatch;
                for (auto& [idx, notes] : polMap) pBatch.push_back({idx, std::move(notes)});
                (void)runBatch(pBatch);
                finalPlan = assemble();
                fixStaticScaffolds();
                polishedCards = true;
                const std::string prevPlan = publisher.planKey;
                publisher.planKey = publisher.publish("plan", ++publisher.planRev, "plan.json", finalPlan.toJson(), "planner", prevPlan);
            }
            // Polish rewrites accepted cards, so what it wrote is reviewed too: a plan it made worse is put back.
            if (polishedCards) {
                const int round = static_cast<int>(planReviewRounds.size()) + 1;
                const std::vector<ChatMessage> msgs{{"system", renderPrompt("reviewer/plan-review-system")}, {"user", reviewOf(finalPlan, nullptr, round)}};
                const ReplyBudget b = replyBudget(reviewEngine, msgs, longReplyCap(maxTokensArg));
                ++totalCalls;
                const auto reply = model.ask(reviewEngine, msgs, {"call/plan-reviewer/polished", "plan-reviewer after polish", "plan-reviewer", "", "reviewer", round, totalCalls},
                                             b.tokens, timeoutSec);
                const PlanReply said = reply ? readPlanReply(reply->content) : PlanReply{};
                if (reply) {
                    planReviewRounds.push_back({.round = round, .turn = totalCalls, .verdict = said.verdict, .raw = reply->content, .findings = said.findings, .dropped = said.dropped});
                    (void)publisher.publish("plan-review", round, "plan-review.json", writePlanReview(), "plan-reviewer", "planning/plan-review@r" + std::to_string(round - 1), publisher.planKey);
                }
                if (!reply || said.verdict == "none" || std::ranges::any_of(said.findings, &PlanFinding::blocks)) {
                    std::println(stderr, "llm-planner: the polished plan {}: the plan as it stood before polish is kept", !reply || said.verdict == "none" ? "was not judged" : "has blocking findings");
                    finalPlan = unpolished;
                    publisher.planKey = publisher.publish("plan", ++publisher.planRev, "plan.json", finalPlan.toJson(), "planner", publisher.planKey);
                }
            }
        }
    }
    return unresolvedBlocking;
}

}  // namespace sub0squad::planning
