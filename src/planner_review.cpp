// The plan review: the one builder of the request both planner paths send, and the per-module path's review and polish rounds over an assembled plan.
#include "planner_impl.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/machine_paths.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <format>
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
    prior += ask.disputes;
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
    if (!said.whole || said.verdict == "none") std::erase_if(said.answers, &FindingAnswer::closes);   // nor does it pass what was open before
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

std::string keepTexts(PlanningRun& run, DesignTexts left, const std::string& derivedFrom, const std::string& by)
{
    const auto keep = [&](std::string& held, std::string& next, const ArtefactKind& kind) -> std::string {
        if (next == held) return {};
        held = std::move(next);
        const auto key = writeArtefact(run.dir, kind, {}, held, by, derivedFrom);
        if (!key) std::println(stderr, "llm-planner: {}", key.error());
        return key.value_or(std::string{});
    };
    const std::string brief = keep(run.designBriefText, left.brief, artefact::designBrief);
    if (keep(run.designDocText, left.design, artefact::design).empty() || !run.design) return brief;
    if (const auto now = projectDesign(run.designDocText, {}, baseModules(run.dir))) restate(*run.design, *now);
    return brief;
}

void PlanPublisher::publishPlan(const std::string& planJson, const std::string& derivedFrom)
{
    if (auto key = publishArtefact(storeDir.parent_path(), artefact::plan, {}, planJson, "planner", derivedFrom)) planKey = std::move(*key);
    else std::println(stderr, "llm-planner: {}", key.error());
}

namespace {
constexpr const char* kUntold = "untold";   ///< the session's fact that holds the last review's reply
constexpr const char* kAuthoring = "authoring";   ///< ... and the one that says that the cards are still being written: no review of them began
}

// ---- One review -------------------------------------------------------------------------------------------------------------------------------------------

PlanReviewer::PlanReviewer(PlanningRun& run, PlanPublisher& publisher, int& totalCalls, ReviewStyle style)
    : run_(run), findings_(run.findings), publisher_(publisher), totalCalls_(totalCalls), style_(std::move(style))
{
    int asked = 0;
    bool pending = false;
    const auto count = [&](const PlanReviewRound& round) {
        lastRound_ = std::max(lastRound_, round.round);
        if (round.stage != ReviewStage::polish) ++asked;
        pending = round.judged();
    };
    std::ranges::for_each(run_.planReviewRounds, count);
    if (run_.takenUp.plan)
        if (const auto& facts = findings_.desk().session().facts; facts.contains(kUntold))
            if (auto kept = readPlanReview(facts.find(kUntold)->second); kept && kept->size() == 1 && kept->front().round > lastRound_) {
                untold_ = std::move(kept->front());
                count(*untold_);
            }
    // A review the job before did not get is asked for whatever it had spent: without one the plan could only be held again.
    left_ = run_.takenUp.more > 0 ? run_.takenUp.more : std::max(run_.maxPlanReviews - asked, pending ? 0 : 1);
}

std::expected<std::vector<ReviewPart>, std::string> PlanReviewer::partsOf(const Plan& plan, const std::vector<PlanFinding>& open, int round, const std::set<std::string>& only, const std::string& system)
{
    auto parts = reviewParts(plan, run_.designDocText, &open, true, [&](const Plan& part, const std::string& design, const std::vector<PlanFinding>* prior, const std::string& closing) {
        return planReviewRequest({.request = run_.request, .plan = part, .whole = &plan, .designDoc = design, .designBrief = run_.designBriefText, .briefLast = style_.briefLast,
                                  .priorOpen = prior, .disputes = findings_.disputes()},
                                 run_.reviewEngineBase, system, run_.dir, round, closing + style_.closing);
    }, only, run_.policy.smallParts());
    if (!parts) std::println(stderr, "llm-planner: plan-review: {}: nothing is sent", parts.error());
    else {
        for (const ReviewPart& part : *parts) recordCompose(run_.dir, part.text);
        if (parts->size() > 1)
            std::println(stderr, "llm-planner: plan-review round {}: the plan does not fit one request{}: {} parts", round,
                         run_.reviewEngineBase.priceStepTokens > 0 ? " under the price step" : "", parts->size());
    }
    return parts;
}

std::vector<std::string> PlanReviewer::askAlone(PlanReply& said, const std::vector<std::string>& asked, const Plan& plan, EngineProfile engine, int round)
{
    const std::vector<PlanFinding> overdue = findings_.overdue(said, asked);
    if (overdue.empty()) return {};
    std::vector<std::string> ids;
    std::string list, cards;
    std::set<std::string> shown;
    for (const PlanFinding& f : overdue) {
        ids.push_back(f.id);
        list += "- " + f.id + " [" + f.severity + "|" + f.category + "] " + f.item + ": " + f.text + "\n";
        for (const WorkItem& item : plan.items)
            if ((f.item == item.id || f.text.contains(item.id)) && shown.insert(item.id).second) cards += "## " + item.id + "\n" + item.card.contract + "\n";
    }
    const std::string brief = run_.designBriefText.empty() ? std::string{} : "\n# Design Brief\n" + run_.designBriefText + "\n";
    const std::vector<ChatMessage> msgs{{"system", renderPrompt("reviewer/plan-ask-alone-system")},
                                        {"user", "# Request\n" + run_.request + "\n" + brief + "\n# Cards They Are About\n" + cards + "\n# Prior Open Findings\n" + list}};
    ++totalCalls_;
    const agent::ModelCall call{"call/plan-reviewer/r" + std::to_string(round) + "/alone", "plan-reviewer r" + std::to_string(round) + " unanswered", "plan-reviewer", "alone", "reviewer", round, totalCalls_};
    const auto reply = run_.model.ask(engine, msgs, call, longReplyBudget(engine, msgs, run_.maxTokensArg).tokens, run_.timeoutSec);
    if (!reply) return {};   // the next review may ask again
    PlanReply answers = readPlanReply(reply->content);
    if (!readReply(reply->finishReason, ReplyNeeds::unbroken).usable()) std::erase_if(answers.answers, &FindingAnswer::closes);
    std::ranges::move(answers.answers, std::back_inserter(said.answers));
    return ids;
}

void PlanReviewer::settleEdits(const PlanReviewRound& round)
{
    if (!round.judged()) return;
    std::vector<PlanFinding> again = round.findings;   // an edit that is made is not made twice
    (void)keepTexts(run_, amendTexts({run_.designBriefText, run_.designDocText}, again), latestKey(run_.dir, artefact::planReview));
    for (const PlanFinding& f : round.findings)
        if (f.needsWork() && f.outcome.contains("now says")) findings_.ruled(round.round, f, {"contract-owner", {}}, {f.outcome});
}

void PlanReviewer::record(PlanReviewRound& round)
{
    PlanReply said{.verdict = round.verdict, .whole = round.whole, .findings = round.findings, .answers = round.answers};
    findings_.take(said, round.round, "call/plan-reviewer/r" + std::to_string(round.round), round.asked);
    if (said.verdict != "none") (void)amendTexts({run_.designBriefText, run_.designDocText}, said.findings);   // the outcome of each edit, which `settleEdits` makes
    round.verdict = said.verdict;   // worked out from the findings, not taken on trust
    round.findings = std::move(said.findings);
    run_.planReviewRounds.push_back(round);
    run_.writePlanReview(round.planKey);
    settleEdits(round);
    std::println(stderr, "llm-planner: plan-review round {}: {} ({} finding(s))", round.round, round.verdict, round.findings.size());
    for (const PlanFinding& f : round.findings)
        if (!f.outcome.empty()) std::println(stderr, "llm-planner: plan-review round {}: {}", round.round, f.outcome);
}

PlanReviewer::Outcome PlanReviewer::review(const Plan& plan, ReviewStage stage, const std::set<std::string>& only)
{
    EngineProfile engine = run_.reviewEngineBase;
    engine.thinking = true;   // a trace needs to reason before it judges
    Outcome out;
    // A round that judged nothing (the engine failed, or the reply was cut off) is asked once more, in brief.
    for (int tries = 0; tries < 2 && !out.judged && !out.refused && left_ > 0; ++tries) {
        const int round = ++lastRound_;
        --left_;
        const std::vector<PlanFinding> open = findings_.toAsk();
        const std::set<std::string> read = left_ > 0 ? only : std::set<std::string>{};   // the last one allowed reads the whole plan, a second try too
        PlanReading reading = readingOf(run_, plan, style_.system, round);
        const auto parts = partsOf(plan, open, round, read, reading.system);
        if (!parts) break;
        ++totalCalls_;
        const std::string of = std::to_string(round);
        const agent::ModelCall call{"call/plan-reviewer/r" + of, "plan-reviewer " + std::string{stage == ReviewStage::polished ? "after polish " : ""} + "r" + of, "plan-reviewer", "", "reviewer", round, totalCalls_};
        Judgement judged = judge(run_.model, engine, reading.system, *parts, call, totalCalls_, run_.maxTokensArg, run_.timeoutSec, reading.get());
        if (!judged.answered) {
            std::println(stderr, "llm-planner: plan-review round {} failed: {}", round, judged.failure);
            out.refused = judged.refused;
            out.asks.clear();   // the lost call is what the next job asks first
            if (agent::providerStopped() || judged.sliced || engine.leavesMachine()) break;   // the engine client has asked a hosted engine again already
            engine = inBrief(std::move(engine));
            continue;
        }
        writeFile(run_.dir / ("plan-trace-r" + of + ".md"), judged.raw + "\n");   // what was traced, for whoever checks the review
        PlanReply& said = judged.said;
        PlanReviewRound rr{.round = round, .turn = totalCalls_, .verdict = said.verdict, .raw = judged.raw, .stage = stage, .planKey = publisher_.planKey,
                           .briefKey = latestKey(run_.dir, artefact::designBrief), .designKey = latestKey(run_.dir, artefact::design), .changed = {read.begin(), read.end()}, .whole = said.whole};
        for (const PlanFinding& f : open)
            if (std::ranges::any_of(*parts, [&](const ReviewPart& part) { return part.text.user.contains("- " + f.id + " ["); }))
                rr.asked.push_back(f.id);
        if (said.verdict != "none") rr.alone = askAlone(said, rr.asked, plan, engine, round);
        rr.findings = std::move(said.findings);
        rr.dropped = std::move(said.dropped);
        rr.answers = std::move(said.answers);
        // Kept before anything is made of it: a job stopped half way through its findings goes on with this reply, and does not pay for another.
        if (const auto kept = findings_.desk().note(kUntold, planReviewJson({rr})); !kept) std::println(stderr, "llm-planner: findings: {}", kept.error());
        record(rr);
        if (rr.judged()) { out.judged = true; continue; }
        out.refused = judged.refused;
        out.asks.insert(out.asks.end(), judged.unjudged.begin(), judged.unjudged.end());
        if (judged.sliced) break;
        engine = inBrief(std::move(engine));
    }
    if (out.judged) out.asks.clear();
    return out;
}

bool PlanReviewer::mayRevise(const Outcome& outcome) const
{
    return !outcome.judged && !outcome.refused && !outcome.asks.empty() && left_ > 0 && mayReviseUnjudged(run_.planReviewRounds);
}

// ---- The rounds of a plan its modules can revise ----------------------------------------------------------------------------------------------------------

namespace {

using Notes = std::map<std::size_t, std::vector<std::string>>;

/// How a plan has come along, from the rounds that judged it: worked out again from their record when a job goes on where another stopped.
struct Progress
{
    std::size_t fewest = 0;       ///< the fewest findings that stop a plan, of any round,
    int bestAt = 0;               ///< that round,
    int sinceBest = 0;            ///< the rounds since,
    Plan best;                    ///< and its plan
    std::string bestKey;
    Plan reviewed;                ///< the plan the last round was about
    std::vector<PlanFinding> findings;
    std::string verdict = "none", signature, before;   ///< its verdict, what it found as one text, and the same of the round before
    int last = 0, rounds = 0;
    std::size_t blocking = 0, stopping = 0, stoppingBefore = 0;
    bool whole = true;
    bool partial = false;         ///< the last round read only what had changed

    [[nodiscard]] bool clean() const { return bestAt > 0 && fewest == 0; }

    void note(const PlanReviewRound& round, const Plan& plan)
    {
        before = std::exchange(signature, {});
        stoppingBefore = stopping;
        blocking = static_cast<std::size_t>(std::ranges::count_if(round.findings, &PlanFinding::stops));
        for (const PlanFinding& f : round.findings)
            if (f.needsWork()) signature += f.category + "|" + f.item + "|" + f.severity + "\n";
        // A review that was not whole, or not of the whole plan, clears nothing: a plan it found nothing blocking in counts as one with something left.
        partial = !round.changed.empty();
        stopping = round.whole && !partial ? blocking : std::max<std::size_t>(blocking, 1);
        whole = round.whole;
        verdict = round.verdict;
        last = round.round;
        ++rounds;
        reviewed = plan;
        findings = round.findings;
        const auto take = [&] { bestAt = last; sinceBest = 0; best = plan; bestKey = round.planKey; };
        // A blocking finding on words the best plan has too was missed there, not brought in since: that plan is no better for it, and is not taken as one
        // with nothing blocking (calc-haiku-full-10: a page that nothing started).
        if (clean()) {
            fewest = static_cast<std::size_t>(std::ranges::count_if(findings, [&](const PlanFinding& f) { return f.stops() && standsIn(f, plan, best); }));
            if (fewest > 0) std::println(stderr, "llm-planner: plan-review round {}: {} blocking finding(s) hold for the plan of round {} too", last, fewest, bestAt);
            if (fewest > 0 && stopping == fewest) { take(); return; }   // no worse in that, and revised since
        }
        if (bestAt == 0 || stopping < fewest) { fewest = stopping; take(); }
        else ++sinceBest;
    }
};

/// The review and polish rounds over a plan made by module: one loop, whatever wrote the plan it judges.
class ModuleReview
{
public:
    ModuleReview(PlanningRun& run, ModuleSet& modules, PlanPublisher& publisher, Plan& plan)
        : run_(run), modules_(modules), publisher_(publisher), findings_(run.findings), plan_(plan), latest_(plan),
          reviewer_(run, publisher, modules.totalCalls, {.system = moduleReviewSystem(), .closing = {}, .briefLast = true})
    {
        if (!run_.takenUp.plan) return;
        const auto& recorded = run_.planReviewRounds;
        for (std::size_t i = 0; i < recorded.size(); ++i) {   // the modules its revisions added, each by the round it was revised to
            const PlanReviewRound* next = i + 1 < recorded.size() ? &recorded[i + 1] : reviewer_.untold();
            if (next && recorded[i].stage != ReviewStage::polish && recorded[i].planKey != next->planKey) (void)addUnowned(recorded[i], planOf(recorded[i].planKey));
        }
        if (!recorded.empty()) modules_.adopt(planOf(recorded.front().planKey));   // what has been revised since is then known by its new names
        modules_.adopt(latest_);
        findings_.now(latest_, ids());
        reviewer_.finishRound();
    }

    PlanHeld rounds()
    {
        PlanHeld held = converge(ReviewStage::review, {});
        if (!held.why.empty() || held.carries || !run_.planPolishEnabled) return held;   // polish is for a plan with nothing blocking in it
        const auto polishes = of(ReviewStage::polish);
        Before before{plan_, publisher_.planKey, {run_.designBriefText, run_.designDocText}, reviewer_.lastRound()};
        if (!polishes.empty()) {
            before.planKey = polishes.front()->planKey;
            before.plan = planOf(before.planKey);
            before.texts = {textOf(artefact::designBrief, polishes.front()->briefKey), textOf(artefact::design, polishes.front()->designKey)};
            before.round = polishes.front()->round - 1;
        }
        // Polish rewrites accepted cards, so what it wrote is reviewed too, and the plan as it was is the one to go back to. A finding that holds for that
        // plan as well is no reason to: the plan is held (calc-haiku-full-10: the finding was dropped with the polish, and the run was built on it).
        const bool polished = polish();
        if (agent::providerStopped()) return {"want of a review: the provider stopped during polish", false};
        return polished ? converge(ReviewStage::polished, std::move(before)) : held;
    }

private:
    struct Before { Plan plan; std::string planKey; DesignTexts texts; int round = 0; };

    std::vector<std::string> ids() const
    {
        std::vector<std::string> out;
        for (const DesignModule& leaf : modules_.design.modules) out.push_back(leaf.id);
        return out;
    }
    std::vector<const PlanReviewRound*> of(ReviewStage stage) const
    {
        std::vector<const PlanReviewRound*> out;
        for (const PlanReviewRound& round : run_.planReviewRounds)
            if (round.stage == stage) out.push_back(&round);
        return out;
    }
    std::string textOf(const ArtefactKind& kind, const std::string& key) const
    {
        if (!record_) record_ = RunArtefacts::load(run_.dir);
        for (const ArtefactRevision& revision : record_->history(kind, {}))
            if (revision.key == key) return revision.text;
        return {};
    }
    Plan planOf(const std::string& key) const
    {
        auto plan = Plan::read(textOf(artefact::plan, key));
        return plan ? std::move(*plan) : latest_;
    }

    PlanHeld converge(ReviewStage stage, std::optional<Before> before);
    bool finished(const Progress& p, ReviewStage stage) const;
    bool standstill(const Progress& p) const;
    /// What the next review reads: what changed since the last, where the process says so and that one found something blocking; empty: the whole plan.
    std::set<std::string> scopeOf(const Progress& p, ReviewStage stage) const;
    bool revise(const Progress& p, const Plan& judged, ReviewStage stage, bool everything = false);
    /// Whether every blocking finding left is one module's to put right by itself, and so may be carried once its author has answered.
    bool localised() const;
    /// Asks the authors of what is left once more, then accepts the plan with it. False when it may not be carried after all; the plan is then as they revised it.
    bool carryRest(const Progress& p, ReviewStage stage);
    struct Added { std::map<std::string, std::size_t> modules; Notes notes; };   ///< by finding, the module made for it; and who writes because of it
    Added addUnowned(const PlanReviewRound& round, const Plan& judged);
    void settle(const std::vector<PlanFinding>& disputed, int round);
    std::vector<ModuleRevision> rewrite(Notes notes, const Plan& judged, int round);
    bool polish();
    /// Puts what the polish round `number` found and nothing was done about on record (`PlanFindings::leave`).
    void leave(int number, const Plan* judged = nullptr)
    {
        const auto round = std::ranges::find(run_.planReviewRounds, number, &PlanReviewRound::round);
        if (findings_.leave(*round, "call/plan-polish/r" + std::to_string(number), judged)) run_.writePlanReview(round->planKey);
    }
    /// The plan is `plan` again, and so are the cards of its modules.
    void goBack(Plan plan, const std::string& derivedFrom = {})
    {
        plan_ = std::move(plan);
        modules_.adopt(plan_);
        publisher_.publishPlan(plan_.toJson(), derivedFrom);
    }

    PlanningRun& run_;
    ModuleSet& modules_;
    PlanPublisher& publisher_;
    PlanFindings& findings_;
    Plan& plan_;
    Plan latest_;    ///< the plan as this job was given it
    PlanReviewer reviewer_;
    bool decides_ = true;   ///< whether what keeps coming back is still put to a decision: not after two replies that decided nothing
    mutable std::optional<RunArtefacts> record_;   ///< as this job found it
};

bool ModuleReview::finished(const Progress& p, ReviewStage stage) const
{
    if (reviewer_.left() <= 0) return true;
    if (p.partial) return false;   // the whole plan is read once more before it is taken or held
    // The cards such findings name are revised and reviewed again while fewer are left each time.
    if (stage == ReviewStage::polished) return p.stopping == 0 || (p.rounds > 1 && p.stopping >= p.stoppingBefore);
    if (p.verdict != "revise") return true;
    // Nothing blocking was left and one round of revision for the rest has been had: further rounds mostly rewrite sound cards and bring blockers back.
    if (p.clean() && p.last > p.bestAt) return true;
    return run_.takenUp.more <= 0 && standstill(p);   // rounds given on request: neither a repeat nor a standstill ends them
}

bool ModuleReview::standstill(const Progress& p) const
{
    if (!p.signature.empty() && p.signature == p.before) {
        std::println(stderr, "llm-planner: plan-review stagnated at round {}", p.last);
        return true;
    }
    if (run_.policy.carries()) return false;   // `churned` says when to stop, and what is left is carried where it can be
    // The counts of the arm `findings.carry=none`, as it was measured. They go with that arm (docs/architecture/findings-desk.md, experiment B).
    if (p.sinceBest >= 4) {
        std::println(stderr, "llm-planner: plan-review: no fewer blocking findings in four rounds (fewest {} at round {})", p.fewest, p.bestAt);
        return true;
    }
    if (findings_.raisedThoughRuled() >= 6) {
        std::println(stderr, "llm-planner: plan-review: a settled disagreement is still open; the plan is held");
        return true;
    }
    return false;
}

std::set<std::string> ModuleReview::scopeOf(const Progress& p, ReviewStage stage) const
{
    // The last review allowed is of the whole plan, and so is the one after a partial round that stood still: nothing else can end the rounds.
    if (!run_.policy.changedOnly() || stage != ReviewStage::review || p.rounds == 0 || p.blocking == 0 || reviewer_.left() <= 1 || (p.partial && standstill(p))) return {};
    std::vector<std::string> named;
    for (const PlanFinding& f : findings_.open()) {
        if (!f.needsWork() || f.category == "asked-value") continue;
        if (const FindingRecord* rec = findings_.desk().find(f.id);
            rec && std::ranges::any_of(rec->subjects, [](const Mark& m) { return m.kind == MarkKind::planRule && m.value.starts_with("asked-value"); }))
            continue;
        std::ranges::move(findings_.modulesOf(f), std::back_inserter(named));
    }
    return modulesToReview(p.reviewed, plan_, named);
}

bool ModuleReview::localised() const
{
    const std::vector<PlanFinding> left = findings_.stopping();
    return std::ranges::all_of(left, [&](const PlanFinding& f) { return findings_.localised(f); }) && findings_.conflictFree(left) && (!left.empty() || !findings_.carried().empty());
}

bool ModuleReview::carryRest(const Progress& p, ReviewStage stage)
{
    (void)revise(p, p.reviewed, stage, true);   // of the major ones too: what nobody was asked of cannot be carried
    return localised() && findings_.carry(p.last, findings_.stopping(), publisher_.planKey);
}

ModuleReview::Added ModuleReview::addUnowned(const PlanReviewRound& round, const Plan& judged)
{
    Added out;
    auto& [added, notes] = out;
    DesignProjection& design = modules_.design;
    const auto& slugOf = modules_.slugOf;
    const auto add = [&](const PlanFinding& f, const std::string& id, const std::string& why) {
        const auto displaced = modules_.addModule(id, why);
        added[f.id] = design.modules.size() - 1;
        notes[design.modules.size() - 1];   // authored this round, whatever else is said to it
        if (displaced) notes[*displaced].push_back("[unowned] " + modules_.entryFile + " is now `dev-" + slugOf(id) + "`'s file: this module no longer owns or writes it");
    };
    const auto has = [&](const std::string& id) { return std::ranges::any_of(design.modules, [&](const auto& m) { return slugOf(m.id) == slugOf(id); }); };
    for (const PlanFinding& f : round.findings) {   // no round of revision can fix what no module owns: an existing file a finding says nobody edits gets one
        if (!f.blocks()) continue;
        const std::vector<std::string> leafIds = ids();
        for (const std::string& id : unownedNewModules(f, leafIds)) {   // the reviewer names a module nobody has: its cards are authored like any other's
            if (has(id)) continue;
            const ModuleProximity prox = matchModuleProximity(id, leafIds);
            std::string why = "No module owned this, so this one is added: " + f.text;
            if (!prox.hint.empty()) {
                why += "\n[proximity] " + prox.hint;
                std::println(stderr, "llm-planner: proximity hint for {}: {}", id, prox.hint);
            }
            add(f, id, why);
            std::println(stderr, "llm-planner: the review asks for a module no card had: {} added", id);
        }
        for (const std::string& path : unownedExistingFiles(judged, f.text)) {
            std::string id = fs::path{path}.stem().string();
            if (const auto dash = id.find('-'); dash != std::string::npos) id[dash] = '.';
            if (modules_.canonicalSrc(slugOf(id)) != path || has(id)) continue;
            add(f, id, "This module exists and must change: " + f.text);
            std::println(stderr, "llm-planner: {} had no owner: module {} added", path, id);
        }
    }
    return out;
}

void ModuleReview::settle(const std::vector<PlanFinding>& disputed, int round)
{
    std::string ask = "# Request\n" + run_.request + "\n" + existingSection(plan_) + "\n# Disagreements that keep coming back\n";
    for (std::size_t i = 0; i < disputed.size(); ++i) {
        std::vector<std::string> said;
        for (const ToldEntry& told : findings_.desk().find(disputed[i].id)->history)
            if (!told.refusal && !told.entry.text.empty() && (told.entry.event == FindingEvent::raise || told.entry.event == FindingEvent::giveBack))
                said.push_back("- " + (told.entry.event == FindingEvent::raise ? disputed[i].item : toString(told.entry.by)) + ": " + told.entry.text + "\n");
        ask += "\n## " + std::to_string(i + 1) + "\n";
        for (std::size_t k = said.size() > 3 ? said.size() - 3 : 0; k < said.size(); ++k) ask += said[k];
    }
    EngineProfile engine = run_.reviewEngineBase;
    engine.thinking = true;
    const std::vector<ChatMessage> msgs{{"system", renderPrompt("reviewer/plan-decide-system")}, {"user", ask}};
    ++modules_.totalCalls;
    const std::string of = std::to_string(round);
    const agent::ModelCall call{"call/plan-decide/r" + of, "plan-decide r" + of, "plan-reviewer", "decide", "reviewer", round, modules_.totalCalls};
    const auto reply = run_.model.ask(engine, msgs, call, longReplyBudget(engine, msgs, run_.maxTokensArg).tokens, run_.timeoutSec);
    if (!reply) return;
    std::vector<std::string> rules;
    if (readReply(reply->finishReason, ReplyNeeds::unbroken).usable()) {   // a ruling is a verdict: half of one settles nothing
        std::istringstream in(reply->content);
        for (std::string line; std::getline(in, line);)
            if (const auto at = line.find("DECISION |"); at != std::string::npos) rules.push_back(line.substr(at + 10));
    }
    if (rules.empty())
        decides_ = run_.model.refused(call, {.kind = "decision-refused", .reason = "the reply holds no `DECISION |` line", .reply = reply->content}) < agent::kRefusalsToStop;
    else {
        run_.model.accepted(call);
        (void)keepTexts(run_, {decideInBrief(run_.designBriefText, rules), run_.designDocText}, latestKey(run_.dir, artefact::planReview), "arbitrator");
        std::println(stderr, "llm-planner: plan-review: settled {} recurring disagreement(s)", disputed.size());
        for (const std::string& rule : rules) std::println(stderr, "-{}", rule);
    }
    for (const PlanFinding& f : disputed) findings_.ruled(round, f, {"arbitrator", {}}, rules);
}

std::vector<ModuleRevision> ModuleReview::rewrite(Notes notes, const Plan& judged, int round)
{
    std::vector<ModuleRevision> out;
    std::vector<std::pair<std::size_t, std::vector<std::string>>> batch;
    for (auto& [idx, said] : notes) {   // what a job that was stopped here had written already stands
        if (const std::string cards = PlanFindings::cardsOf(plan_, modules_.design.modules[idx].id); cards != PlanFindings::cardsOf(judged, modules_.design.modules[idx].id)) out.push_back({.module = idx, .written = true});
        else batch.push_back({idx, std::move(said)});
    }
    if (!batch.empty()) {
        const std::vector<ModuleRevision> made = modules_.revise(batch);
        plan_ = modules_.assemble();
        modules_.afterRevision("r" + std::to_string(round), made);
        std::ranges::copy(made, std::back_inserter(out));
        publisher_.publishPlan(plan_.toJson());
    }
    findings_.now(plan_, ids());
    return out;
}

bool ModuleReview::revise(const Progress& p, const Plan& judged, ReviewStage stage, bool everything)
{
    const PlanReviewRound& round = run_.planReviewRounds.back();
    // Once down to the final few blockers after initial broad rounds, stop rewriting sound modules for minor/major findings
    // (which breeds fresh cross-module contradictions and prevents convergence); the dedicated polish pass handles them once blockers reach 0.
    const bool blockerFocus = round.judged() && p.blocking > 0 && !everything &&
                              (run_.policy.carries() ? p.rounds > 1 && findings_.churned(p.last) : (p.rounds >= 4 && p.blocking <= 2) || p.sinceBest >= 2);
    if (blockerFocus && stage == ReviewStage::review)
        std::println(stderr, "llm-planner: plan-review round {}: focusing revisions on {} blocking finding(s) to converge", round.round, p.blocking);
    const bool stopping = blockerFocus || stage == ReviewStage::polished;
    auto [added, notes] = addUnowned(round, judged);
    if (!added.empty() && run_.takenUp.plan) modules_.adopt(plan_);   // a job that was stopped here may have written its cards
    findings_.now(plan_, ids());
    PlanFindings::Asking asking = findings_.handOffs(round.round, stopping, added);
    if (!asking.disputed.empty() && decides_) {
        settle(asking.disputed, round.round);
        asking = findings_.handOffs(round.round, stopping, added);
    }
    for (const PlanHandOff& work : asking.work)
        for (const std::size_t i : work.modules) notes[i].push_back(work.finding.told());
    if (notes.empty()) return findings_.acted(round.round);   // nobody to send to, or a job that was stopped had sent it
    for (const PlanHandOff& work : asking.work)
        for (const std::size_t i : work.beside)
            if (notes.contains(i)) notes[i].push_back(renderPrompt("planner/beside", {{"holder", work.holder.node}, {"finding", work.finding.told()}}));
    if (!stopping) {   // what no card is written again for is put right where one is written anyway
        std::set<std::size_t> writing;
        for (const auto& [module, said] : notes) writing.insert(module);
        for (const auto& [module, minors] : findings_.alongside(writing))
            for (const PlanFinding& f : minors) notes[module].push_back(renderPrompt("planner/alongside", {{"finding", f.told()}}));
    }
    std::vector<ModuleRevision> revisions = rewrite(std::move(notes), judged, round.round);
    for (ModuleRevision& revision : revisions) {   // a dispute that names no id is about the one finding its author was asked of
        std::vector<std::string> of;
        for (const PlanHandOff& work : asking.work)
            if (std::ranges::contains(work.modules, revision.module)) of.push_back(work.finding.id);
        for (FindingDispute& dispute : revision.disputes)
            if (dispute.id.empty() && of.size() == 1) dispute.id = of.front();
    }
    for (const PlanHandOff& work : asking.work) findings_.answered(round.round, work, revisions, judged, publisher_.planKey);
    return true;
}

PlanHeld ModuleReview::converge(ReviewStage stage, std::optional<Before> before)
{
    Progress p;
    if (before) { p.best = before->plan; p.bestAt = before->round; p.bestKey = before->planKey; }
    const auto recorded = of(stage);
    if (stage == ReviewStage::review)
        if (const auto polishes = of(ReviewStage::polish); !polishes.empty()) {   // this stage was gone through before the job was stopped
            plan_ = planOf(polishes.front()->planKey);
            return {};
        }
    bool pending = false;   // a round is on record that nothing may have been done about yet
    for (const PlanReviewRound* round : recorded)
        if (round->judged()) { p.note(*round, planOf(round->planKey)); pending = true; }
    if (!recorded.empty() && !recorded.back()->judged()) pending = false;   // what it had found was sent, or is asked about again
    if (pending) {
        findings_.now(p.reviewed, ids());
        reviewer_.settleEdits(*recorded.back());
    }
    PlanHeld held;
    bool unreviewed = false, refused = false;
    std::vector<std::string> asks;
    for (;;) {
        findings_.now(plan_, ids());
        if (!std::exchange(pending, false)) {
            const PlanReviewer::Outcome outcome = reviewer_.review(plan_, stage, scopeOf(p, stage));
            if (agent::providerStopped()) {
                unreviewed = true;
                refused = outcome.refused;
                asks.clear();
                break;
            }
            if (!outcome.judged) {
                // Twice running it judged nothing: the plan is revised once more to what is still open and what those replies found, when an earlier round
                // judged; else it is held.
                if (!p.clean() && reviewer_.mayRevise(outcome) && revise(p, plan_, stage)) {
                    if (agent::providerStopped()) { unreviewed = true; break; }
                    std::println(stderr, "llm-planner: plan-review round {}: the plan is revised to what is still open, and reviewed again", reviewer_.lastRound());
                    continue;
                }
                unreviewed = true;
                refused = outcome.refused;
                asks = outcome.asks;
                break;
            }
            p.note(run_.planReviewRounds.back(), plan_);
        }
        if (p.stopping == 0) modules_.cleared(p.reviewed);
        const bool over = finished(p, stage);
        // Another round trades faults, or none is left to have: what one module can put right by itself goes on with the plan.
        if (run_.policy.carries() && stage == ReviewStage::review && p.blocking > 0 && p.whole && !p.partial && !p.clean() &&
            (over || (p.rounds > 1 && findings_.churned(p.last))) && localised()) {
            if (carryRest(p, stage)) return {.carries = true};
            if (agent::providerStopped()) { unreviewed = true; break; }
            if (!over) continue;   // it was revised to what was left: the reviewer looks at that
        }
        if (over) {
            if (plan_.toJson() != p.reviewed.toJson()) goBack(p.reviewed);   // what a job that was stopped after this review went on to do is done again
            break;
        }
        const Plan of = p.reviewed;
        if (!revise(p, of, stage) && !p.partial) {
            if (agent::providerStopped()) unreviewed = true;
            break;
        }
        if (agent::providerStopped()) { unreviewed = true; break; }
    }
    if (unreviewed) {
        held = {refused ? "want of a review: the provider refused it, so the plan was not reviewed" : "want of a review: the plan as it stands was not reviewed", false};
        std::println(stderr, "llm-planner: {}the plan as it stands was not reviewed", refused ? "the provider refused the plan review: " : "");
    } else if (p.stopping > 0) held.why = p.whole || p.blocking > 0 ? "unresolved blocking findings (see plan-review.json)" : "want of a whole review: the last one was continued past its limit";
    if (!held.why.empty() && p.clean() && !unreviewed && !agent::providerStopped()) {   // a plan was reviewed with nothing blocking, and a later real review judged the revision worse
        held = {};
        std::println(stderr, "llm-planner: taking {}: {}", before ? "the plan as it stood before polish" : "the plan of review round " + std::to_string(p.bestAt),
                     std::format("round {} found {} blocking finding(s) in the one after it", p.last, p.blocking));
        const Plan dropped = plan_;
        plan_ = p.best;
        if (const auto carried = carryUnfaulted(plan_, p.reviewed, p.findings); !carried.empty()) {
            std::string names;
            for (const std::string& id : carried) names += " " + id;
            std::println(stderr, "llm-planner: kept from the later revision, its contract unchanged and nothing found against it:{}", names);
        }
        if (before) (void)keepTexts(run_, before->texts, latestKey(run_.dir, artefact::planReview));   // what a revision of polished cards amended goes with them
        goBack(plan_, p.bestKey);
        findings_.now(plan_, ids());
        findings_.putBack(p.bestAt, publisher_.planKey, dropped);
        if (before)   // what polish found and had put right is as it was again
            for (const PlanReviewRound* round : of(ReviewStage::polish)) {
                const Plan judged = planOf(round->planKey);
                leave(round->round, &judged);
            }
    }
    if (!held.why.empty() && unreviewed && !refused) run_.model.askAgain(asks);
    if (!held.why.empty() && p.bestAt > 0) (void)keepArtefact(run_.dir, artefact::planCandidate, {}, p.best.toJson(), "planner", p.bestKey);   // the best that was reviewed, for whoever decides
    return held;
}

bool ModuleReview::polish()
{
    const std::string task = renderPrompt("reviewer/plan-polish-system", {{"scope", run_.scope.wording}});
    const std::vector<PlanReviewRound> recorded = [&] { std::vector<PlanReviewRound> out; for (const auto* round : of(ReviewStage::polish)) out.push_back(*round); return out; }();
    const auto reviews = of(ReviewStage::polished);
    if (!reviews.empty()) { plan_ = reviews.back()->judged() ? latest_ : planOf(reviews.back()->planKey); return true; }
    // Polish is about each card, so its requests have no wiring part.
    const auto partsOfPolish = [&](const std::string& system) {
        const agent::TokenScale scale = agent::tokenScale(run_.reviewEngineBase, changedSources(plan_), run_.dir);
        const ReviewRoom room = reviewRoom(run_.reviewEngineBase, system, scale);
        const std::string minor = findings_.minors();
        return reviewParts(plan_, {}, nullptr, false, [&](const Plan& part, const std::string&, const std::vector<PlanFinding>*, const std::string& closing) {
            ReviewText out{.user = "# Request\n" + run_.request + "\n" + existingSection(plan_)};
            if (!run_.designBriefText.empty()) out.user += "\n# Design Brief\n" + run_.designBriefText + "\n";
            out.user += "\n# Accepted Plan (plan-4)\n" + planForJudges(part) + "\n" + minor + closing;
            room.measure(out, scale.tokens(out.user));
            if (out.overStep > 0) out.record = composeLine(0, {}, "polish", room.window, out.over, out.overStep);
            return out;
        });
    };
    EngineProfile engine = run_.reviewEngineBase;
    engine.thinking = true;
    bool wrote = false;
    std::size_t majorsBefore = 0;   // blocking and major findings of the polish round before
    for (int pr = 1; pr <= run_.planPolishRounds; ++pr) {
        PlanReviewRound round;
        const bool given = static_cast<std::size_t>(pr) <= recorded.size();
        if (given) {
            round = recorded[static_cast<std::size_t>(pr) - 1];
            plan_ = planOf(round.planKey);
        } else {
            PlanReading reading = readingOf(run_, plan_, task, pr);
            const auto parts = partsOfPolish(reading.system);
            if (!parts) { std::println(stderr, "llm-planner: plan-polish: {}: nothing is sent", parts.error()); break; }
            for (const ReviewPart& part : *parts) recordCompose(run_.dir, part.text);
            ++modules_.totalCalls;
            const agent::ModelCall call{"call/plan-polish/r" + std::to_string(pr), "plan-polish r" + std::to_string(pr), "plan-reviewer", "", "reviewer", pr, modules_.totalCalls};
            const Judgement polished = judge(run_.model, engine, reading.system, *parts, call, modules_.totalCalls, run_.maxTokensArg, run_.timeoutSec, reading.get());
            if (!polished.answered || agent::providerStopped()) break;
            round = {.round = reviewer_.nextRound(), .turn = modules_.totalCalls, .verdict = polished.said.verdict, .raw = polished.raw, .findings = polished.said.findings,
                     .stage = ReviewStage::polish, .dropped = polished.said.dropped, .planKey = publisher_.planKey, .briefKey = latestKey(run_.dir, artefact::designBrief),
                     .designKey = latestKey(run_.dir, artefact::design)};
            run_.planReviewRounds.push_back(round);
            run_.writePlanReview(publisher_.planKey);
        }
        // Polish goes on while it finds less of what matters: with nothing major, or no fewer than the round before, another revision only rewrites
        // sound cards and brings faults in (calc-haiku-full-12 and 13: six rounds each, and the result then dropped).
        const auto majors = static_cast<std::size_t>(std::ranges::count_if(round.findings, &PlanFinding::needsWork));
        Notes notes;
        if (round.verdict == "revise" && majors > 0 && (pr == 1 || majors < majorsBefore))
            for (const PlanFinding& f : round.findings)
                for (const std::size_t i : leavesForFinding(f.item, ids())) notes[i].push_back("[polish:" + f.category + "] " + f.text);
        if (notes.empty()) {
            findings_.now(plan_, ids());
            leave(round.round);
            break;
        }
        majorsBefore = majors;
        wrote = true;
        if (given && (static_cast<std::size_t>(pr) < recorded.size() || latest_.toJson() != plan_.toJson())) { plan_ = latest_; continue; }   // done before the job was stopped
        const Plan judged = plan_;
        (void)rewrite(std::move(notes), judged, round.round);
        if (agent::providerStopped()) break;
    }
    return wrote;
}

}  // namespace

PlanHeld reviewModulePlan(PlanningRun& run, ModuleSet& modules, PlanPublisher& publisher, Plan& plan)
{
    PlanHeld held;
    if (!run.planReviewEnabled) return held;
    beginReview(run);
    held = ModuleReview{run, modules, publisher, plan}.rounds();
    if (held.why.empty() && run.policy.carries() && !run.planReviewRounds.empty()) run.findings.carryMajors(run.planReviewRounds.back().round, publisher.planKey);
    for (const PlanFinding& f : run.findings.carried()) std::println(stderr, "llm-planner: plan-review: carried into the work: {}: {}", f.item, f.told());
    std::vector<std::string> said;
    for (const PlanFinding& f : run.findings.open()) said.push_back("[plan-review] open " + f.severity + " finding on " + f.item + ": " + f.told());
    for (const PlanFinding& f : run.findings.carried()) said.push_back("[plan-review] carried into the work: " + f.item + ": " + f.told());
    if (!said.empty()) run.problemsByTurn.push_back(std::move(said));
    return held;
}

// ---- The session of a review ------------------------------------------------------------------------------------------------------------------------------

ReviewTakenUp takeUpReview(FindingDesk& desk, const fs::path& dir, const std::map<std::string, std::string, std::less<>>& of, int more, std::vector<PlanReviewRound>& rounds)
{
    ReviewTakenUp out;
    const FindingSession& session = desk.session();
    const auto anew = [&](const std::string& why) {
        if (more > 0) out.refused = why;
        return out;
    };
    const auto had = session.facts.find(kAuthoring);
    const bool authoring = had != session.facts.end() && !had->second.empty();
    if (session.number == 0 || (authoring && more > 0)) return anew("no plan review is on record");
    if (session.outcome == "accepted") return anew("the last plan review accepted its plan");
    if (!session.outcome.empty() && more <= 0) return out;
    for (const auto& [name, value] : of)
        if (const auto had = session.facts.find(name); had == session.facts.end() || had->second != value) return anew("the last plan review was of another " + name);
    const auto fact = [&](std::string_view name) {
        const auto at = session.facts.find(name);
        return at == session.facts.end() ? std::string{} : at->second;
    };
    if (authoring) return out;   // `beginAuthoring` goes on in it
    const RunArtefacts record = RunArtefacts::load(dir);
    for (const auto& [kind, name] : {std::pair{&artefact::designBrief, "briefKey"}, std::pair{&artefact::design, "designKey"}}) {
        bool since = fact(name).empty();
        for (const ArtefactRevision& revision : record.history(*kind, {})) {
            const auto by = [&](std::string_view actor) { return revision.writer.contains(actor); };
            if (since && !by("plan-reviewer") && !by("planner") && !by("arbitrator")) return anew("the design was changed since the last plan review began");
            since = since || revision.key == fact(name);
        }
    }
    const auto latest = record.latest(artefact::plan, {});
    auto plan = latest ? Plan::read(latest->text) : std::unexpected(std::string{"none is on record"});
    if (!plan) return anew("the plan cannot be read: " + plan.error());
    if (const auto review = record.latest(artefact::planReview, {}); review && review->key != fact("reviewKey")) {
        auto said = readPlanReview(review->text);
        if (!said) {
            std::println(stderr, "llm-planner: {}: the plan is made anew", said.error());
            return anew(said.error());
        }
        rounds = std::move(*said);
    }
    if (const auto reopened = desk.conclude({}); !reopened) return anew(reopened.error());
    std::println(stderr, "llm-planner: the plan review goes on from round {}{}", rounds.empty() ? 0 : rounds.back().round, more > 0 ? std::format(", for at most {} more", more) : "");
    out.plan = std::move(*plan);
    out.more = more;
    return out;
}

namespace {

void beginSession(PlanningRun& run, bool authoring)
{
    auto facts = run.reviewOf;
    facts["briefKey"] = latestKey(run.dir, artefact::designBrief);
    facts["designKey"] = latestKey(run.dir, artefact::design);
    facts["reviewKey"] = latestKey(run.dir, artefact::planReview);
    if (authoring) facts[kAuthoring] = "yes";
    json::Writer w;   // what it was asked with, so that the review can be gone through again with a setting changed (plan_replay.hpp)
    w.beginArray();
    for (std::size_t i = 0; i < run.args.size(); ++i) {
        if (run.args[i] == "--workflow-dir") { ++i; continue; }
        w.str(withoutMachinePaths(run.args[i], run.dir));
    }
    w.endArray();
    facts[kReviewArgs] = w.take();
    if (const auto begun = run.findings.desk().begin(std::move(facts)); !begun) std::println(stderr, "llm-planner: findings: {}", begun.error());
}

}  // namespace

std::string factOf(const PlanningRun& run, std::string_view name)
{
    const auto& facts = run.findings.desk().session().facts;
    const auto at = facts.find(name);
    return at == facts.end() ? std::string{} : at->second;
}

void beginAuthoring(PlanningRun& run)
{
    // The session of a job that was stopped while the same cards of the same design were being written holds what was asked for them.
    const bool same = run.findings.desk().session().isOpen() && !factOf(run, kAuthoring).empty() && factOf(run, "designKey") == latestKey(run.dir, artefact::design) &&
                      factOf(run, "briefKey") == latestKey(run.dir, artefact::designBrief) && std::ranges::all_of(run.reviewOf, [&](const auto& fact) { return factOf(run, fact.first) == fact.second; });
    if (!same) beginSession(run, true);
}

void beginReview(PlanningRun& run)
{
    if (run.findings.desk().session().isOpen() && !factOf(run, kAuthoring).empty()) {
        if (const auto noted = run.findings.desk().note(kAuthoring, {}); !noted) std::println(stderr, "llm-planner: findings: {}", noted.error());
        return;
    }
    if (run.findings.desk().session().isOpen() && (run.takenUp.plan || !run.planReviewRounds.empty())) return;
    beginSession(run, false);
}

}  // namespace sub0squad::planning
