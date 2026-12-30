// The loop engine's own scenarios (docs/architecture/loop-core.md 12.1 to 12.6, 12.8 to 12.13): the Sim over a journal held in memory, with the reviews written
// into a real sandbox as the review tool writes them. No model runs. Goldens: tests/data/loop-actions/<scenario>.ndjson.
#include "workflow_sim.hpp"
#include "sub0squad/finding_desk.hpp"
#include "recorded.hpp"

#include "sub0squad/review.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include <algorithm>

namespace fs = std::filesystem;

namespace {

/// A sandbox directory that is removed when the scenario ends.
struct Sandbox
{
    fs::path dir = makeTempDir("loop-engine");
    ~Sandbox() { removeTree(dir); }
    void write(const std::string& node, int pass, const std::string& file, const std::string& text) const
    {
        recorded::put(dir / "nodes" / node / ("pass-" + std::to_string(pass)) / file, text);
    }
};

Finding finding(const std::string& id, const std::string& text, int value = 1)
{
    Finding f;
    f.id = id; f.text = text; f.value = value; f.trace = "contract"; f.question = Question::gap; f.proposed = Disposition::now;
    f.fingerprint = "fp-" + id;
    return f;
}

Review reviewOfPass(const std::string& node, int pass, std::string independence, std::vector<Finding> findings, std::string artefact = "tree-1")
{
    Review r;
    r.node = node; r.pass = pass; r.reviewer = "reviewer:scripted"; r.independence = std::move(independence); r.artefact = std::move(artefact);
    r.verdict = findings.empty() ? "accept" : "revise";
    r.findings = std::move(findings);
    return r;
}

Sim startLoop(const Sandbox& sb, const LoopProcess& process, Plan plan, double rootTokens = 0)
{
    Sim s;
    WorkflowSpec spec;
    spec.task = "t";
    spec.sandboxDir = sb.dir.string();
    spec.process = process;
    spec.maxLocalAttempts = 2;
    spec.rootBudget.tokens = rootTokens;
    s.submit(spec);
    s.feed("workflowPlanned", wfbody::planned("w-000001", plan));
    return s;
}

LoopProcess iterative()
{
    auto p = findProcess("iterative", {});
    CHECK(p.has_value());
    return p ? *p : LoopProcess{};
}

const JobRecord* jobOf(Sim& s, const std::vector<std::string>& ids, std::string_view role)
{
    for (const auto& id : ids) if (const JobRecord* j = s.job(id); j && j->spec.role == role) return j;
    return nullptr;
}

bool hasDecision(const std::vector<WorkflowAction>& acts, std::string_view action) { return std::ranges::any_of(acts, [&](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::recordDecision && a.decisionAction == action; }); }

const WorkflowAction* decisionOf(const std::vector<WorkflowAction>& acts, std::string_view action)
{
    for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::recordDecision && a.decisionAction == action) return &a;
    return nullptr;
}

std::string reviewResult(const Review& r) { return "{\"code\":0,\"result\":{\"review\":{\"verdict\":\"" + r.verdict + "\",\"independence\":\"" + r.independence + "\",\"now\":" + std::to_string(r.findings.size()) + ",\"findings\":" + std::to_string(r.findings.size()) + "}}}"; }

/// One pass of a node through its author and gate, up to the point the engine asks for the review (or decides): the actions of that step.
std::vector<WorkflowAction> authorAndGate(Sim& s, const std::string& node, int pass, std::vector<std::string> ids = {}, const std::string& authorExit = {})
{
    if (ids.empty()) ids = s.run(s.step());
    const JobRecord* author = jobOf(s, ids, "agent");
    CHECK(author && author->spec.item == node && author->spec.attempt == pass);
    if (!author) return {};
    s.finishJob(ids[0], JobState::succeeded, authorExit);
    ids = s.run(s.step());
    CHECK(ids.size() == 1 && s.job(ids[0])->spec.role == "gate");
    if (ids.empty()) return {};
    s.finishJob(ids[0], JobState::succeeded);
    return s.step();
}

/// The review job the actions start: it writes `review` as the tool does, finishes, and the engine's next step is returned.
std::vector<WorkflowAction> reviewed(Sim& s, const Sandbox& sb, const std::vector<WorkflowAction>& acts, const Review& review)
{
    CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "review");
    const auto ids = s.run(acts);
    if (ids.empty()) return {};
    sb.write(review.node, review.pass, "review.json", toJson(review));
    s.finishJob(ids[0], JobState::succeeded, reviewResult(review));
    return s.step();
}

Plan planOf(int complexity = 2)
{
    Plan p = onePlan();
    p.items[0].complexity = complexity;
    return p;
}

}  // namespace

int main()
{
    const LoopProcess process = iterative();
    {   // 12.3 (a): a pass that resolves only findings worth 1 ends the loop by rule 5, and what is left open is registered, not dropped
        SCENARIO("loop-endless-small-findings");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "name the helper")}));
        CHECK(decisionOf(acts, "revise") != nullptr);   // pass 1: one finding to take now
        CHECK(acts.size() == 2 && acts[1].kind == WorkflowAction::Kind::startJob && acts[1].job.role == "agent" && acts[1].job.attempt == 2);
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f2", "rename the other helper")}, "tree-2"));   // f1 resolved (worth 1), f2 raised
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept != nullptr);
        CHECK(accept && accept->decisionJson.find("diminishing") != std::string::npos);
        CHECK(accept && accept->decisionJson.find("\"id\":\"f2\"") != std::string::npos);
        s.run(acts);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "integrator");
    }
    {   // 12.3 (b): new findings past the pass budget end it by rule 2: accepted with `budget-spent`, the findings registered
        SCENARIO("loop-pass-budget-spent");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "2").has_value());
        p.stop.diminishing = false;
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "first", 3)}));
        CHECK(hasDecision(acts, "revise"));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f9", "new thing", 3)}, "tree-2"));
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && accept->decisionJson.find("budget-spent") != std::string::npos);
        CHECK(accept && accept->decisionJson.find("accepted-with-deficiencies") != std::string::npos);
        CHECK(!hasDecision(acts, "revise") && !hasDecision(acts, "fail"));
        s.run(acts);
        const auto after = s.step();
        CHECK(after.size() == 1 && after[0].job.role == "integrator");
    }
    {   // a finding that needs a file the node may not change never sends it back: it is registered for that file's owner (calc-haiku-3)
        SCENARIO("loop-finding-for-another");
        Sandbox sb;
        Plan plan = planOf();
        plan.scaffold.push_back({"src/shared.js", "export const k = 1;\n"});
        Sim s = startLoop(sb, process, plan);
        auto acts = authorAndGate(s, "a", 1);
        Finding f = finding("f1", "export the rounding step from the shared module", 3);
        f.anchor = "src/shared.js:1";
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {f}));
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept != nullptr && !hasDecision(acts, "revise"));
        CHECK(accept && accept->decisionJson.contains("\"fp\":\"fp-f1\",\"for\":\"\""));
    }
    {   // what a pass is sent back for is what its next one is told: the decision carries the review as it settled it, and an extra never reopens a node,
        // whatever its reviewer called it (calc-haiku-qt-3: two accepted nodes were reopened for remarks to be registered, and their authors were told nothing)
        SCENARIO("loop-settled-review");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto acts = authorAndGate(s, "a", 1);
        Finding demoted = finding("f1", "the sum is not rounded", 2), extra = finding("f2", "a fixed window size may clip text");
        demoted.proposed = extra.proposed = Disposition::registered;
        extra.question = Question::wrong;
        extra.trace = "extra";
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {demoted, extra}));
        const WorkflowAction* revise = decisionOf(acts, "revise");
        CHECK(revise != nullptr && revise->reviewSettlement.has_value());
        if (revise && revise->reviewSettlement) {
            CHECK(recordSettledReview(sb.dir, *revise->reviewSettlement).has_value());
            const auto settled = settledReviewOf(sb.dir, "a", 1);
            CHECK(settled && settled->verdict == "revise" && settled->node == "a" && settled->pass == 1);
            CHECK(settled && settled->findings.size() == 1 && settled->findings[0].id == "f1" && settled->findings[0].proposed == Disposition::now);
            CHECK(!fs::exists(sb.dir / "nodes/a/pass-1/review-settled.json"));
        }
        acts = authorAndGate(s, "a", 2, s.run(acts));
        Review clean = reviewOfPass("a", 2, "fresh-context", {extra}, "tree-2");
        clean.verdict = "accept";
        acts = reviewed(s, sb, acts, clean);
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept != nullptr && !hasDecision(acts, "revise") && accept->reviewSettlement.has_value());
        if (accept && accept->reviewSettlement) {
            CHECK(recordSettledReview(sb.dir, *accept->reviewSettlement).has_value());
            const auto nothing = settledReviewOf(sb.dir, "a", 2);
            CHECK(nothing && nothing->verdict == "accept" && nothing->findings.empty());
        }
    }
    {   // a remark worth 1 asked for now is registered when every statement is met, or when an earlier pass already registered it (calc-haiku-full-15: an unused
        // import, registered on pass 1 and taken on pass 2, cost a pass, a refused reply and a re-architecture)
        for (const bool statementsMet : {true, false}) {
            SCENARIO(statementsMet ? "loop-polish-statements-met" : "loop-polish-registered-before");
            Sandbox sb;
            Plan plan = planOf();
            plan.items[0].card.acceptance = {"two numbers are added"};
            Sim s = startLoop(sb, process, plan);
            auto acts = authorAndGate(s, "a", 1);
            Finding remark = finding("f1", "an import is not used");
            int pass = 1;
            if (!statementsMet) {
                remark.trace = "extra";
                acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {remark, finding("f2", "the sum is not rounded", 3)}));
                CHECK(hasDecision(acts, "revise"));
                acts = authorAndGate(s, "a", pass = 2, s.run(acts));
                remark.trace = "contract";
            }
            Review again = reviewOfPass("a", pass, "fresh-context", {remark}, "tree-2");
            if (statementsMet) again.statements.push_back({"a1", true, {}, {}});
            acts = reviewed(s, sb, acts, again);
            const WorkflowAction* accept = decisionOf(acts, "accept");
            CHECK(accept != nullptr && !hasDecision(acts, "revise"));
            CHECK(accept && accept->decisionJson.contains("\"fp\":\"fp-f1\""));
        }
    }
    {   // accepted code facing rewritten tests is judged by them: it stands with no pass on a pass, and is disputed and written again on a fail
        for (const bool retestPasses : {true, false}) {
            SCENARIO(retestPasses ? "loop-retest-passes" : "loop-retest-fails");
            Sandbox sb;
            Plan plan = simPlan({{"a", "A", "goal a", {"src/calc.js"}, {}, 1}, {"b", "B", "goal b", {"src/ui.js"}, {"a"}, 1}});
            Sim s = startLoop(sb, process, plan);
            s.run(authorAndGate(s, "a", 1));
            s.run(authorAndGate(s, "b", 1));
            s.feed("workflowDecision", wfbody::decision("w-000001", "b", 1, "retest", "local", R"({"action":"retest"})"));
            auto acts = s.step();
            CHECK(acts.size() == 1 && acts[0].job.role == "regate" && acts[0].job.item == "b" && std::ranges::contains(acts[0].job.argv, std::string{"--accepted"}));
            if (acts.empty()) continue;
            const auto ids = s.run(acts);
            s.finishJob(ids[0], retestPasses ? JobState::succeeded : JobState::failed);
            acts = s.step();
            if (retestPasses) {
                CHECK(acts.size() == 1 && acts[0].job.role == "integrator");
            } else {
                CHECK(hasDecision(acts, "disputed"));
                s.run(acts);
                acts = s.step();
                CHECK(acts.size() == 1 && acts[0].job.role == "agent" && acts[0].job.item == "b" && acts[0].job.attempt == 2);
            }
        }
    }
    {   // a finding the plan was accepted with, which the node's author carries, is named when the node is accepted; another node's is not
        for (const char* holder : {"a", "other"}) {
            SCENARIO(std::string{holder} == "a" ? "loop-carried-finding" : "loop-carried-elsewhere");
            Sandbox sb;
            auto desk = FindingDesk::open(sb.dir, "plan");
            CHECK(desk && desk->begin({}).has_value());
            FindingEntry e;
            e.by = {"plan-reviewer", ""};
            e.text = "the unit is not stated";
            e.evidence = {"call/plan-reviewer/r1"};
            e.grounds = {{"card-line/dev-a", {"c1", "contract-owner of a"}}};
            const std::string id = desk->raise("r1/raise/a", e).value_or("");
            const auto told = [&](FindingEvent event, const Actor& by, const Actor& to, const char* cause) {
                FindingEntry next;
                next.event = event;
                next.by = by;
                next.to = to;
                next.text = "said";
                next.evidence = {"planning/plan@r2"};
                const auto refused = desk->tell(id, cause, next);
                if (refused) std::fprintf(stderr, "%s: %s\n", cause, refused->why.c_str());
                CHECK(!refused);
            };
            const Actor harness{"harness", ""}, author{"contract-owner", "a"};
            told(FindingEvent::handOff, harness, author, "r1/ask/F1");
            told(FindingEvent::giveBack, author, {}, "r1/answer/F1");
            told(FindingEvent::carry, harness, {"author", holder}, "r1/carry/F1");
            Sim s = startLoop(sb, process, planOf());
            const auto acts = authorAndGate(s, "a", 1);
            const auto after = decisionOf(acts, "accept") ? acts : reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {}));
            const WorkflowAction* accept = decisionOf(after, "accept");
            CHECK(accept && accept->decisionJson.contains("\"carried-finding:F1\"") == (std::string{holder} == "a"));
        }
    }
    {   // 12.5: a contract that changes after a dependant was accepted: the author reopens, the dependant is judged again (no pass spent), or reopens if that fails
        for (const bool regatePasses : {true, false}) {
            SCENARIO(regatePasses ? "loop-stale-regate-passes" : "loop-stale-regate-fails");
            Sandbox sb;
            Plan plan = simPlan({{"a", "A", "goal a", {"src/calc.js"}, {}, 1}, {"b", "B", "goal b", {"src/ui.js"}, {"a"}, 1}});
            Sim s = startLoop(sb, process, plan);
            auto acts = authorAndGate(s, "a", 1);
            CHECK(hasDecision(acts, "accept"));   // trivial: judged by its gate, marked mechanical, no deficiency
            s.run(acts);
            acts = authorAndGate(s, "b", 1);
            CHECK(hasDecision(acts, "accept"));
            s.run(acts);
            Plan revised = plan;
            revised.items[0].rev = 2;
            revised.items[0].goal = "goal a, changed";
            s.feed("workflowContractRevised", wfbody::contractRevised("w-000001", "a", 2, "the interface changed", "architect", revised));
            auto statuses = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
            CHECK(statuses.size() == 2 && statuses[0].status == "pending" && statuses[1].status == "pending");
            acts = authorAndGate(s, "a", 2);   // a works again; b waits for it
            CHECK(hasDecision(acts, "accept"));
            s.run(acts);
            acts = s.step();   // b's accepted output is judged again against the new contract
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "regate" && acts[0].job.item == "b" && acts[0].job.attempt == 1);
            if (acts.empty()) continue;
            auto ids = s.run(acts);
            s.finishJob(ids[0], regatePasses ? JobState::succeeded : JobState::failed);
            acts = s.step();
            if (regatePasses) {
                CHECK(acts.size() == 1 && acts[0].job.role == "integrator");   // b stays accepted at pass 1: no pass was spent
                statuses = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
                CHECK(statuses[1].status == "accepted" && statuses[1].attempts == 1);
            } else {
                CHECK(acts.size() == 1 && acts[0].job.role == "agent" && acts[0].job.item == "b" && acts[0].job.attempt == 2);   // it reopens at the next pass
            }
        }
    }
    {   // 12.9: no reviewer available: the node is marked by what reviewed it; a trivial node is mechanical and carries no deficiency
        SCENARIO("loop-no-reviewer");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "mechanical", {}));
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && accept->decisionJson.find("accepted-with-deficiencies") != std::string::npos);
        CHECK(accept && accept->decisionJson.find("unreviewed") != std::string::npos);
    }
    {   // a review job that failed judged nothing: it is asked once more, then the node is accepted unreviewed and says so, even where the process
        // does not require a reviewer (calc-haiku-7: three cut-off replies, exit 2, accepted as if reviewed)
        SCENARIO("loop-review-failed");
        LoopProcess p = process;
        p.acceptance.reviewer = "none";
        p.acceptance.statements = "off";
        Sandbox sb;
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "review");
        auto ids = s.run(acts);
        if (!ids.empty()) s.finishJob(ids[0], JobState::failed);
        acts = s.step();
        CHECK(!hasDecision(acts, "accept"));
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "review");
        ids = s.run(acts);
        if (!ids.empty()) s.finishJob(ids[0], JobState::failed);
        acts = s.step();
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && accept->decisionJson.find("unreviewed") != std::string::npos);
        CHECK(accept && accept->decisionJson.find("accepted-with-deficiencies") != std::string::npos);
    }
    {   // a review the provider stopped (a spent limit) judged nothing and is no failed review: it is asked again as often as that happens, never "unreviewed"
        SCENARIO("loop-review-provider-stopped");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        EngineHealthStore health;
        s.settings.engineHealth = &health;
        auto acts = authorAndGate(s, "a", 1);
        for (int i = 0; i < 3; ++i) {
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "review");
            const auto ids = s.run(acts);
            if (ids.empty()) break;
            s.finishJob(ids[0], JobState::failed, R"({"code":2,"result":{"failureClass":"quota_exhausted"}})");
            acts = s.step();
            CHECK(!hasDecision(acts, "accept"));
        }
    }
    {
        SCENARIO("loop-fresh-context-reviewer");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {}));
        const WorkflowAction* ok = decisionOf(acts, "accept");
        CHECK(ok && ok->decisionJson.find("\"review\":\"fresh-context\"") != std::string::npos);   // marked fresh-context
        CHECK(ok && ok->decisionJson.find("\"outcome\":\"accepted\"") != std::string::npos);
    }
    {
        SCENARIO("loop-trivial-node");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf(1));
        const auto acts = authorAndGate(s, "a", 1);
        const WorkflowAction* trivial = decisionOf(acts, "accept");
        CHECK(trivial && trivial->decisionJson.find("\"review\":\"mechanical\"") != std::string::npos);
        CHECK(trivial && trivial->decisionJson.find("\"outcome\":\"accepted\"") != std::string::npos);
        CHECK(std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "review"; }));
    }
    {   // 12.11: an author job and a review job that end `lost` are run again at the same pass, nothing spent; a second loss raises the `harness` blocker
        SCENARIO("loop-lost-author");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto ids = s.run(s.step());
        s.finishJob(ids[0], JobState::lost);
        auto acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "agent" && acts[0].job.attempt == 1);   // the same pass again
        CHECK(!hasDecision(acts, "retry") && !hasDecision(acts, "fail"));
        ids = s.run(acts);
        s.finishJob(ids[0], JobState::lost);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::raiseRequest && acts[0].request.kind == "blocker" && acts[0].request.from == "harness");
    }
    {   // A root step's lost job spends no try either, so it has the same bound as a node's: run once more, then the owner is asked.
        SCENARIO("loop-lost-root-step");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf(1));
        auto acts = authorAndGate(s, "a", 1);
        for (int guard = 0; guard < 4 && !std::ranges::any_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "integrator"; }); ++guard) {
            s.run(acts);
            acts = s.step();
        }
        auto ids = s.run(acts);
        CHECK_EQ(ids.size(), std::size_t{1});
        if (!ids.empty()) s.finishJob(ids.back(), JobState::lost);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "integrator");
        ids = s.run(acts);
        if (!ids.empty()) s.finishJob(ids.back(), JobState::lost);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::raiseRequest && acts[0].request.kind == "blocker" && acts[0].request.scope == std::vector<std::string>{"root.integrate"});
    }
    {
        SCENARIO("loop-lost-review");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto acts = authorAndGate(s, "a", 1);
        CHECK(acts.size() == 1 && acts[0].job.role == "review");
        const auto started = s.run(acts);
        if (!started.empty()) s.finishJob(started[0], JobState::lost);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "review" && acts[0].job.attempt == 1);
        CHECK(!hasDecision(acts, "revise") && !hasDecision(acts, "accept"));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {}));
        CHECK(hasDecision(acts, "accept"));
    }
    {   // 12.1: two reviewers of a panel disagree: one arbitration (`conflict`), its decision applied, an `intent` decision asks the owner with the decision as the default
        SCENARIO("loop-panel-conflict");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("critique.panel", "2").has_value());
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        CHECK(acts.size() == 2 && acts[0].job.role == "review" && acts[1].job.role == "review");   // both reviewers start together
        const auto reviewers = s.run(acts);
        const Review first = reviewOfPass("a", 1, "other-engine", {});
        const Review second = reviewOfPass("a", 1, "other-engine", {finding("f1", "the second reviewer wants a helper named")});
        sb.write("a", 1, "review.json", toJson(first));
        sb.write("a", 1, "review-2.json", toJson(second));
        for (const auto& id : reviewers) s.finishJob(id, JobState::succeeded, reviewResult(first));
        acts = s.step();
        CHECK(acts.size() == 2 && decisionOf(acts, "arbitrate") != nullptr && acts[1].job.role == "arbitrate" && acts[1].job.argv.back() == "conflict");
        const auto arbitration = s.run(acts);
        s.finishJob(arbitration[0], JobState::succeeded, "{\"code\":0,\"result\":{\"arbitration\":{\"decision\":\"overturn\",\"intent\":true}}}");
        acts = s.step();   // the second review stands: its finding is taken now; the owner is asked what was meant
        const WorkflowAction* revise = decisionOf(acts, "revise");
        CHECK(revise && revise->decisionJson.find("\"take\":[\"f1\"]") != std::string::npos);
        CHECK(std::ranges::any_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::raiseRequest && a.request.from == "arbitrator" && !a.request.blocking; }));
        CHECK(std::ranges::any_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "agent" && a.job.attempt == 2; }));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        CHECK(std::ranges::count_if(s.jobs.jobs(), [](const JobRecord& j) { return j.spec.role == "arbitrate"; }) == 1);
        // The node is accepted by the decision that stands: the owner's question is no deficiency of it, stays in the inbox, and is named when the run ends.
        const Review clean = reviewOfPass("a", 2, "other-engine", {});
        sb.write("a", 2, "review.json", toJson(clean));
        sb.write("a", 2, "review-2.json", toJson(clean));
        for (const auto& id : s.run(acts)) s.finishJob(id, JobState::succeeded, reviewResult(clean));
        acts = s.step();
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && !accept->decisionJson.contains("open-requests"));
        for (int guard = 0; guard < 10 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
            for (const auto& id : s.run(acts)) s.finishJob(id, JobState::succeeded);
            acts = s.step();
        }
        const WorkflowRecord& ended = *s.wfs.find("w-000001");
        CHECK(ended.state == WorkflowState::succeeded && ended.note.contains("from 'arbitrator'"));
        CHECK(ended.requests.size() == 1 && ended.requests[0].status == "open");
    }
    for (const bool revised : {true, false}) {   // 12.4: the author's scope leaves a question open: the parent is asked, revises the contract (next pass works to it) or declines
        SCENARIO(revised ? "loop-contract-request-revised" : "loop-contract-request-declined");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        sub0squad::Scope scope;
        scope.node = "a";
        scope.questions = {"is the grid 8 or 10 wide?"};
        auto acts = authorAndGate(s, "a", 1);
        sb.write("a", 1, "scope.json", toJson(scope));
        acts = s.step();
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {}));
        CHECK(acts.size() == 2 && decisionOf(acts, "askParent") != nullptr && acts[1].kind == WorkflowAction::Kind::raiseRequest && acts[1].request.kind == "proposal" && !acts[1].request.blocking);
        s.run(acts);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "revise" && acts[0].job.attempt == 1);
        auto ids = s.run(acts);
        ContractChange change;
        change.node = "a"; change.pass = 1; change.decision = revised ? "revised" : "declined"; change.answer = revised ? "the grid is 10 wide" : "use 8";
        if (revised) change.changes["goal"] = FieldChange{{"goal a: a 10 wide grid"}, false};
        sb.write("a", 1, "contract.json", toJson(change));
        s.finishJob(ids[0], JobState::succeeded, "{\"code\":0,\"result\":{\"decision\":\"" + change.decision + "\",\"answer\":\"" + change.answer + "\"}}");
        acts = s.step();
        CHECK(revised ? (acts.size() == 2 && acts[0].kind == WorkflowAction::Kind::reviseContract && acts[1].kind == WorkflowAction::Kind::answerRequest)
                      : (acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::answerRequest));
        s.run(acts);
        acts = s.step();
        if (revised) {
            CHECK(s.wfs.find("w-000001")->plan->find("a")->rev == 2 && s.wfs.find("w-000001")->revisions.size() == 1);
            CHECK(acts.size() == 2 && decisionOf(acts, "revise") != nullptr && acts[1].job.role == "agent" && acts[1].job.attempt == 2);
        } else {
            const WorkflowAction* accept = decisionOf(acts, "accept");
            CHECK(accept && accept->decisionJson.find("contract-request-declined:r-1") != std::string::npos);
        }
    }
    for (const bool revised : {true, false}) {   // decide.sendBack: a leaf the ladder would fail asks its parent once; a revision gets fresh passes
        SCENARIO(revised ? "loop-send-back-revised" : "loop-send-back-declined");
        Sandbox sb;
        LoopProcess spent = process;
        spent.decide.moves = {Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};
        CHECK_EQ(spent.validate(), std::string{});
        spent.decide.strategies = {};
        spent.decide.sendBack = true;
        spent.budget.leafPasses = 2;
        Sim s = startLoop(sb, spent, planOf());
        const auto kindsOf = [](const std::vector<WorkflowAction>& acts) {
            std::string out;
            for (const auto& a : acts) out += a.kind == WorkflowAction::Kind::startJob ? a.job.role + std::to_string(a.job.attempt) + " " : a.kind == WorkflowAction::Kind::recordDecision ? a.decisionAction + " " : "other ";
            return out;
        };
        const auto failPass = [&](std::vector<WorkflowAction> acts) {
            auto ids = s.run(acts);
            s.finishJob(ids.back(), JobState::succeeded);
            ids = s.run(s.step());
            s.finishJob(ids.back(), JobState::failed);
            return s.step();
        };
        auto acts = failPass(s.step());
        CHECK_EQ(kindsOf(acts), std::string{"retry agent2 "});
        acts = failPass(acts);
        CHECK_EQ(kindsOf(acts), std::string{"sendBack "});
        s.run(acts);
        acts = s.step();
        CHECK_EQ(kindsOf(acts), std::string{"askParent other "});
        s.run(acts);
        acts = s.step();
        CHECK_EQ(kindsOf(acts), std::string{"revise2 "});
        const auto ids = s.run(acts);
        ContractChange change;
        change.node = "a"; change.pass = 2; change.decision = revised ? "revised" : "declined"; change.answer = revised ? "the grid is 10 wide" : "the contract stands";
        if (revised) change.changes["goal"] = FieldChange{{"goal a: a 10 wide grid"}, false};
        sb.write("a", 2, "contract.json", toJson(change));
        s.finishJob(ids[0], JobState::succeeded, "{\"code\":0,\"result\":{\"decision\":\"" + change.decision + "\",\"answer\":\"" + change.answer + "\"}}");
        s.run(s.step());   // the revision applied, the request answered
        acts = s.step();
        if (!revised) {
            CHECK_EQ(kindsOf(acts), std::string{"fail "});
            for (int k = 0; k < 4 && std::ranges::none_of(acts, [](const WorkflowAction& x) { return x.kind == WorkflowAction::Kind::finish; }); ++k) {
                s.run(acts);
                acts = s.step();   // and the workflow ends: it must not go on waiting for a parent that has answered
            }
            CHECK(std::ranges::any_of(acts, [](const WorkflowAction& x) { return x.kind == WorkflowAction::Kind::finish; }));
        } else {
            CHECK_EQ(kindsOf(acts), std::string{"agent3 "});
            acts = failPass(acts);
            CHECK_EQ(kindsOf(acts), std::string{"retry agent4 "});   // the new contract has its own passes
            acts = failPass(acts);
            CHECK(!hasDecision(acts, "sendBack") && hasDecision(acts, "fail"));   // once per node
        }
    }
    {   // decide.sendBack with tests of the old contract: a revision reopens the tests, and the code waits for them
        SCENARIO("loop-send-back-tests-reopened");
        Sandbox sb;
        LoopProcess spent = process;
        spent.decide.moves = {Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};
        spent.decide.strategies = {};
        spent.decide.sendBack = true;
        spent.budget.leafPasses = 1;
        Plan plan = simPlan({{"t", "T", "tests of a", {"tests/a.test.mjs"}, {}, 1}, {"a", "A", "goal a", {"src/a.js"}, {"t"}, 2}});
        Sim s = startLoop(sb, spent, plan);
        auto acts = authorAndGate(s, "t", 1);
        for (int i = 0; i < 3 && std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob; }); ++i) { s.run(acts); acts = s.step(); }
        auto ids = s.run(acts);
        CHECK(!ids.empty() && s.job(ids.back())->spec.item == "a");
        s.finishJob(ids.back(), JobState::succeeded);
        ids = s.run(s.step());
        s.finishJob(ids.back(), JobState::failed);
        acts = s.step();
        CHECK(hasDecision(acts, "sendBack"));
        s.run(acts);
        s.run(s.step());   // the parent is asked
        ids = s.run(s.step());
        ContractChange change;
        change.node = "a"; change.pass = 1; change.decision = "revised"; change.answer = "renamed";
        change.changes["goal"] = FieldChange{{"goal a, renamed"}, false};
        sb.write("a", 1, "contract.json", toJson(change));
        s.finishJob(ids[0], JobState::succeeded, "{\"code\":0,\"result\":{\"decision\":\"revised\",\"answer\":\"renamed\"}}");
        s.run(s.step());
        acts = s.step();
        CHECK(decisionOf(acts, "disputed") && decisionOf(acts, "disputed")->item == "t" && decisionOf(acts, "disputed")->decisionJson.contains("contract these tests check was revised"));
        CHECK(std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.item == "a"; }));
        s.run(acts);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.item == "t" && acts[0].job.attempt == 2);   // the tests are rewritten first
        acts = authorAndGate(s, "t", 2, s.run(acts));
        for (int i = 0; i < 3 && std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob; }); ++i) { s.run(acts); acts = s.step(); }
        CHECK(!acts.empty() && std::ranges::any_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.item == "a" && a.job.attempt == 2; }));
    }
    {   // every test item of the node is reopened, not only the first
        SCENARIO("loop-send-back-every-test");
        Sandbox sb;
        LoopProcess spent = process;
        spent.decide.moves = {Move::pauseHarness, Move::failoverProvider, Move::budgetSpent, Move::retry};
        spent.decide.strategies = {};
        spent.decide.sendBack = true;
        spent.budget.leafPasses = 1;
        Plan plan = simPlan({{"t", "T", "tests of a", {"tests/a.test.mjs"}, {}, 1}, {"u", "U", "more tests of a", {"tests/b.test.mjs"}, {}, 1}, {"a", "A", "goal a", {"src/a.js"}, {"t", "u"}, 2}});
        Sim s = startLoop(sb, spent, plan);
        std::vector<WorkflowAction> acts;
        std::vector<std::string> ids = s.run(s.step());
        for (int k = 0; k < 16 && !(ids.size() == 1 && s.job(ids[0])->spec.item == "a" && s.job(ids[0])->spec.role == "gate"); ++k) {   // the tests are built, then a's one attempt, up to its gate
            for (const auto& id : ids) s.finishJob(id, JobState::succeeded);
            ids = s.run(s.step());
        }
        CHECK(ids.size() == 1 && s.job(ids[0])->spec.item == "a");
        if (ids.empty()) return finish();
        s.finishJob(ids.back(), JobState::failed);
        acts = s.step();
        CHECK(hasDecision(acts, "sendBack"));
        s.run(acts);
        s.run(s.step());   // the parent is asked
        ids = s.run(s.step());
        ContractChange change;
        change.node = "a"; change.pass = 1; change.decision = "revised"; change.answer = "renamed";
        change.changes["goal"] = FieldChange{{"goal a, renamed"}, false};
        sb.write("a", 1, "contract.json", toJson(change));
        s.finishJob(ids[0], JobState::succeeded, "{\"code\":0,\"result\":{\"decision\":\"revised\",\"answer\":\"renamed\"}}");
        s.run(s.step());
        acts = s.step();
        for (const char* tests : {"t", "u"})
            CHECK(std::ranges::any_of(acts, [&](const WorkflowAction& x) { return x.decisionAction == "disputed" && x.item == tests; }));
    }
    {   // 12.12: a card the envelope cannot hold (estimate times the factor over the node's tokens) is asked of the parent before any author job
        SCENARIO("loop-budget-too-small");
        Sandbox sb;
        Plan plan = planOf();
        plan.items[0].card.context = std::string(1600, 'x');   // about 400 tokens; 6 times that is over the 800 tokens of the envelope
        Sim s = startLoop(sb, process, plan, 1000);
        auto acts = s.step();
        CHECK(acts.size() == 2 && decisionOf(acts, "askParent") != nullptr && acts[1].kind == WorkflowAction::Kind::raiseRequest);
        CHECK(acts.size() == 2 && acts[1].request.detail.find("estimated at 4") != std::string::npos && acts[1].request.detail.find("envelope of 800") != std::string::npos);
        CHECK(std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob; }));
        s.run(acts);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "revise" && acts[0].job.attempt == 0);
        const auto ids = s.run(acts);
        ContractChange change;
        change.node = "a"; change.pass = 0; change.decision = "declined"; change.answer = "do it small";
        sb.write("a", 0, "contract.json", toJson(change));
        s.finishJob(ids[0], JobState::succeeded);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::answerRequest);
        s.run(acts);
        acts = s.step();   // asked once: the author works
        CHECK(acts.size() == 1 && acts[0].job.role == "agent" && acts[0].job.attempt == 1);
    }
    {   // 12.8: a weak engine's node: its author is told to state its scope in writing (the reviewer then checks the statements' meaning) and it has two passes, no more
        SCENARIO("loop-weak-engine");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("critique.scope", "reviewed").has_value());
        CHECK(p.set("budget.passes.leaf", "2").has_value());
        p.stop.diminishing = false;
        Sim s = startLoop(sb, p, planOf());
        const auto first = s.step();
        CHECK(first.size() == 1 && first[0].job.role == "agent");
        const auto& argv = first.empty() ? std::vector<std::string>{} : first[0].job.argv;
        CHECK(std::ranges::find(argv, std::string{"--scope"}) != argv.end() && argv.back() == "reviewed");
        auto acts = authorAndGate(s, "a", 1, s.run(first));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "first", 3)}));
        CHECK(hasDecision(acts, "revise"));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f9", "new thing", 3)}, "tree-2"));
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && accept->decisionJson.find("budget-spent") != std::string::npos);   // the node stops at pass 2
        CHECK(std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "agent"; }));
    }
    {   // 12.13: a reviewer that floods the register: duplicates merge (and are counted), every idea is kept as an entry, none is taken, and the node is accepted
        SCENARIO("loop-register-flood");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        std::vector<Finding> ideas;
        for (int i = 0; i < 20; ++i) {   // the review file holds at most 20 findings: 12 ideas, the first 8 of them said twice
            Finding f = finding("f" + std::to_string(i + 1), "an idea, number " + std::to_string(i % 12), 1);
            f.trace = "extra"; f.question = Question::more; f.cost = 'M'; f.proposed = Disposition::registered;
            f.fingerprint = "idea-" + std::to_string(i % 12);
            ideas.push_back(std::move(f));
        }
        Review flood = reviewOfPass("a", 1, "fresh-context", ideas);
        flood.verdict = "accept";
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, flood);
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept != nullptr);
        const std::string json = accept ? accept->decisionJson : std::string{};
        const auto occurrences = [&](const std::string& what) { std::size_t n = 0; for (auto at = json.find(what); at != std::string::npos; at = json.find(what, at + 1)) ++n; return n; };
        CHECK(json.find("\"duplicates\":8") != std::string::npos && json.find("\"now\":0") != std::string::npos);
        CHECK_EQ(occurrences("\"trace\":\"extra\""), static_cast<std::size_t>(12));   // twelve registered entries, none taken
        CHECK(!hasDecision(acts, "revise"));
        CHECK(std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "agent"; }));
    }
    {   // 12.3 (c): the same met count and nothing resolved two passes in a row ends it by rule 3: the arbitrator is asked (`converged`)
        SCENARIO("loop-converged");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "4").has_value());
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "the helper is still unnamed", 3)}));
        CHECK(hasDecision(acts, "revise"));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f1", "the helper is still unnamed", 3)}, "tree-2"));   // nothing resolved, the same count met
        const WorkflowAction* arbitrate = decisionOf(acts, "arbitrate");
        CHECK(arbitrate && arbitrate->decisionJson.find("\"question\":\"converged\"") != std::string::npos);
        CHECK(acts.size() == 2 && acts[1].job.role == "arbitrate" && acts[1].job.argv.back() == "converged");
        CHECK(!hasDecision(acts, "accept") && !hasDecision(acts, "revise"));
    }
    {   // 12.3 (d): a finding resolved at one pass and raised again two passes later ends it by rule 4 (`oscillation`), the arbitrator is asked
        SCENARIO("loop-oscillation-finding");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "4").has_value());
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f3", "the colours are wrong", 3)}));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f4", "the legend is missing", 3)}, "tree-2"));   // f3 resolved, f4 raised
        CHECK(hasDecision(acts, "revise"));
        acts = authorAndGate(s, "a", 3, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 3, "fresh-context", {finding("f3", "the colours are wrong", 3)}, "tree-3"));   // f3 raised again
        const WorkflowAction* arbitrate = decisionOf(acts, "arbitrate");
        CHECK(arbitrate && arbitrate->decisionJson.find("\"question\":\"oscillation\"") != std::string::npos && arbitrate->decisionJson.find("fp-f3") != std::string::npos);
        CHECK(acts.size() == 2 && acts[1].job.role == "arbitrate" && acts[1].job.argv.back() == "oscillation");
    }
    {   // 12.3 (e): the output of pass 3 is the output of pass 1 (ok, bug, ok) though every pass has its own findings: rule 4 again, by the artefact
        SCENARIO("loop-oscillation-artefact");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "4").has_value());
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "first", 3)}, "tree-ok"));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f2", "second", 3)}, "tree-bug"));
        CHECK(hasDecision(acts, "revise"));
        acts = authorAndGate(s, "a", 3, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 3, "fresh-context", {finding("f3", "third", 3)}, "tree-ok"));
        const WorkflowAction* arbitrate = decisionOf(acts, "arbitrate");
        CHECK(arbitrate && arbitrate->decisionJson.find("\"question\":\"oscillation\"") != std::string::npos && arbitrate->decisionJson.find("the output of pass 3 is the output of pass 1") != std::string::npos);
    }
    {   // 12.3 (c), without an arbitrator: rules 3 and 4 accept with the deficiency `converged`, the findings registered
        SCENARIO("loop-converged-no-arbitrator");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "4").has_value());
        p.decide.arbitrator = false;
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "the helper is still unnamed", 3)}));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f1", "the helper is still unnamed", 3)}, "tree-2"));
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && accept->decisionJson.find("\"converged\"") != std::string::npos && accept->decisionJson.find("accepted-with-deficiencies") != std::string::npos);
        CHECK(!hasDecision(acts, "arbitrate"));
    }
    {   // 12.10: an arbitration that settles what the owner meant asks the owner, non-blocking, with the decision as the default; the node proceeds with it
        SCENARIO("loop-human-inbox");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "4").has_value());
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "the helper is still unnamed", 3)}));
        acts = authorAndGate(s, "a", 2, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f1", "the helper is still unnamed", 3)}, "tree-2"));
        const auto arbitration = s.run(acts);
        s.finishJob(arbitration[0], JobState::succeeded, "{\"code\":0,\"result\":{\"arbitration\":{\"decision\":\"accept-with-deficiencies\",\"intent\":true}}}");
        acts = s.step();
        const WorkflowAction* accept = decisionOf(acts, "accept");
        CHECK(accept && accept->decisionJson.find("\"converged\"") != std::string::npos);   // the node proceeds: accepted, with what was settled named
        const auto ask = std::ranges::find_if(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::raiseRequest && a.request.from == "arbitrator"; });
        CHECK(ask != acts.end() && !ask->request.blocking && ask->request.kind == "question" && !ask->request.options.empty() && ask->request.options[0] == "accept-with-deficiencies");
        CHECK(ask != acts.end() && ask->request.detail.find("stands unless you say otherwise") != std::string::npos);
        s.run(acts);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "integrator");   // an open, non-blocking question holds nothing
    }
    for (const bool overturned : {true, false}) {   // 12.2: the author says a finding of the reviewer is wrong; the arbitrator overturns it (dropped from what is taken, counted) or upholds it
        SCENARIO(overturned ? "loop-reviewer-wrong" : "loop-reviewer-upheld");
        Sandbox sb;
        LoopProcess p = process;
        p.stop.converged = 0;   // the reviewer says f1 at two passes: that is this scenario's point, not rule 3's
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "the scene is blank", 3)}));
        CHECK(decisionOf(acts, "revise") && decisionOf(acts, "revise")->decisionJson.find("\"take\":[\"f1\"]") != std::string::npos);
        const std::string objection = "{\"code\":0,\"result\":{\"concerns\":[{\"kind\":\"wrong\",\"text\":\"finding f1 is wrong: the scene is not blank\"}]}}";
        acts = authorAndGate(s, "a", 2, s.run(acts), objection);
        const WorkflowAction* dispute = decisionOf(acts, "arbitrate");   // before the review of pass 2, the disagreement is settled
        CHECK(dispute && dispute->decisionJson.find("\"question\":\"dispute\"") != std::string::npos && dispute->decisionJson.find("\"id\":\"f1\"") != std::string::npos);
        CHECK(acts.size() == 2 && acts[1].job.role == "arbitrate" && acts[1].job.argv.back() == "dispute");
        const auto job = s.run(acts);
        Arbitration said;
        said.node = "a"; said.pass = 2; said.question = "dispute"; said.decision = overturned ? "overturn" : "uphold";
        said.findings["f1"] = said.decision;
        said.reasons = {overturned ? "the scene is not blank" : "the scene is blank at the first frame"};
        sb.write("a", 2, "arbitration.json", toJson(said));
        s.finishJob(job[0], JobState::succeeded, "{\"code\":0,\"result\":{\"arbitration\":{\"decision\":\"" + said.decision + "\",\"intent\":false}}}");
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "review" && acts[0].job.attempt == 2);   // the review is next, as ever
        acts = reviewed(s, sb, acts, reviewOfPass("a", 2, "fresh-context", {finding("f1", "the scene is blank", 3)}, "tree-2"));   // the reviewer says it again
        if (overturned) {
            const WorkflowAction* accept = decisionOf(acts, "accept");
            CHECK(accept != nullptr);
            const std::string json = accept ? accept->decisionJson : std::string{};
            CHECK(json.find("\"overturned\":[{\"id\":\"f1\",\"fp\":\"fp-f1\"}]") != std::string::npos && json.find("\"reviewerOverturned\":1") != std::string::npos);
            CHECK(json.find("\"now\":0") != std::string::npos && !hasDecision(acts, "revise"));   // dropped from what is taken: nothing is left, the node is accepted
        } else {
            const WorkflowAction* revise = decisionOf(acts, "revise");
            CHECK(revise && revise->decisionJson.find("\"take\":[\"f1\"]") != std::string::npos && revise->decisionJson.find("overturned") == std::string::npos);
        }
        CHECK_EQ(std::ranges::count_if(s.jobs.jobs(), [](const JobRecord& j) { return j.spec.role == "arbitrate"; }), 1);   // one arbitration, whatever it decided
    }
    {   // 12.2, said again later: an overturned finding stays dropped at the passes after it (the reviewer's word does not return)
        SCENARIO("loop-reviewer-wrong-stays-dropped");
        Sandbox sb;
        LoopProcess p = process;
        CHECK(p.set("budget.passes.leaf", "4").has_value());
        p.stop.converged = 0;
        p.stop.oscillation = 0;
        Sim s = startLoop(sb, p, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "the scene is blank", 3)}));
        const std::string objection = "{\"code\":0,\"result\":{\"concerns\":[{\"kind\":\"wrong\",\"text\":\"f1 is wrong\"}]}}";
        acts = authorAndGate(s, "a", 2, s.run(acts), objection);
        const auto job = s.run(acts);
        Arbitration said;
        said.node = "a"; said.pass = 2; said.question = "dispute"; said.decision = "overturn";
        sb.write("a", 2, "arbitration.json", toJson(said));   // no verdict per finding: the one decision is for every disputed finding
        s.finishJob(job[0], JobState::succeeded, "{\"code\":0,\"result\":{\"arbitration\":{\"decision\":\"overturn\",\"intent\":false}}}");
        acts = reviewed(s, sb, s.step(), reviewOfPass("a", 2, "fresh-context", {finding("f1", "the scene is blank", 3), finding("f2", "the legend is missing", 3)}, "tree-2"));
        const WorkflowAction* revise = decisionOf(acts, "revise");
        CHECK(revise && revise->decisionJson.find("\"take\":[\"f2\"]") != std::string::npos);   // f1 is dropped from what is taken, f2 is not
        acts = authorAndGate(s, "a", 3, s.run(acts));
        acts = reviewed(s, sb, acts, reviewOfPass("a", 3, "fresh-context", {finding("f1", "the scene is blank", 3), finding("f3", "the title is cut off", 3)}, "tree-3"));
        revise = decisionOf(acts, "revise");
        CHECK(revise && revise->decisionJson.find("\"take\":[\"f3\"]") != std::string::npos && revise->decisionJson.find("\"reviewerOverturned\":1") != std::string::npos);
    }
    {   // 12.6: two children of one parent ask it for a change at the same time: ONE revise job settles both, its answer goes to each, and what one asks is not applied twice
        SCENARIO("loop-contract-requests-merged");
        Sandbox sb;
        Plan plan = simPlan({{"p", "P", "goal p", {}, {}, 2}, {"p.a", "A", "goal a", {"src/calc.js"}, {}, 2}, {"p.b", "B", "goal b", {"src/ui.js"}, {}, 2}});
        Sim s = startLoop(sb, process, plan);
        const auto finishAll = [&](const std::vector<std::string>& ids) { for (const auto& id : ids) s.finishJob(id, JobState::succeeded); };
        sub0squad::Scope scope;
        scope.questions = {"is the grid 8 or 10 wide?"};
        auto ids = s.run(s.step());   // the branch's round and the first pass of both children
        CHECK(ids.size() == 3);
        finishAll(ids);
        for (const char* node : {"p.a", "p.b"}) { scope.node = node; sb.write(node, 1, "scope.json", toJson(scope)); }
        ids = s.run(s.step());   // the gates of both children
        finishAll(ids);
        auto acts = s.step();    // both are non-trivial: both are reviewed
        CHECK(std::ranges::count_if(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "review"; }) == 2);
        ids = s.run(acts);
        for (const char* node : {"p.a", "p.b"}) sb.write(node, 1, "review.json", toJson(reviewOfPass(node, 1, "fresh-context", {})));
        for (const auto& id : ids) s.finishJob(id, JobState::succeeded, reviewResult(reviewOfPass("x", 1, "fresh-context", {})));
        acts = s.step();   // each records its own askParent and raises its request
        CHECK(std::ranges::count_if(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::raiseRequest && a.request.kind == "proposal"; }) == 2);
        s.run(acts);
        acts = s.step();   // the parent's job: one, for p.a, naming the request of p.b
        const auto revises = [&] { return std::ranges::count_if(s.jobs.jobs(), [](const JobRecord& j) { return j.spec.role == "revise"; }); };
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "revise" && acts[0].job.item == "p.a");
        const auto argAt = [&](const char* flag) { const auto at = std::ranges::find(acts[0].job.argv, std::string{flag}); return at == acts[0].job.argv.end() || at + 1 == acts[0].job.argv.end() ? std::string{} : *(at + 1); };
        CHECK(!acts.empty() && argAt("--merged") == "r-2" && argAt("--request").find("'p.b' asks (r-2)") != std::string::npos && argAt("--request").find("is the grid 8 or 10 wide?") != std::string::npos);
        ids = s.run(acts);
        CHECK(s.step().empty());   // while it runs, p.b starts nothing of its own
        ContractChange change;
        change.node = "p.a"; change.pass = 1; change.decision = "revised"; change.answer = "the grid is 10 wide";
        change.changes["goal"] = FieldChange{{"goal a: a 10 wide grid"}, false};
        sb.write("p.a", 1, "contract.json", toJson(change));
        s.finishJob(ids[0], JobState::succeeded, "{\"code\":0,\"result\":{\"decision\":\"revised\",\"answer\":\"the grid is 10 wide\"}}");
        acts = s.step();
        CHECK(std::ranges::count_if(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::reviseContract; }) == 1);   // one revision, of the node whose job it was
        CHECK(std::ranges::count_if(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::answerRequest; }) == 2);   // and both requests answered
        const auto told = std::ranges::find_if(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::answerRequest && a.request.id == "r-2"; });
        CHECK(told != acts.end() && told->request.answer.find("Settled together with the request of 'p.a'") != std::string::npos);
        s.run(acts);
        acts = s.step();
        CHECK_EQ(revises(), 1);
        const WorkflowAction* revised = nullptr;
        for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::recordDecision && a.item == "p.a" && a.decisionAction == "revise") revised = &a;
        CHECK(revised != nullptr);   // p.a works to its new contract
        const WorkflowAction* declined = nullptr;
        for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::recordDecision && a.item == "p.b" && a.decisionAction == "accept") declined = &a;
        CHECK(declined && declined->decisionJson.find("contract-request-declined:r-2") != std::string::npos);   // its own contract stands: it says so
        {   // two items that own one file are no plan (as today): the collision is refused before any request can be made
            Plan overlap = simPlan({{"a", "A", "goal a", {"src/calc.js"}, {}, 1}, {"b", "B", "goal b", {"src/calc.js"}, {}, 1}});
            CHECK(!Plan::fromJson(overlap.toJson()).has_value());
        }
    }
    {   // a workflow ends with the root's hand-up
        SCENARIO("loop-root-hand-up");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf(1));
        auto acts = authorAndGate(s, "a", 1);
        s.run(acts);
        auto ids = s.run(s.step());
        CHECK(ids.size() == 1 && s.job(ids[0])->spec.role == "integrator");
        s.finishJob(ids[0], JobState::succeeded);
        acts = s.step();
        CHECK(acts.size() == 2 && acts[0].kind == WorkflowAction::Kind::recordDecision && acts[0].decisionAction == "handUp" && acts[0].item.empty());
        CHECK(acts.size() == 2 && acts[1].kind == WorkflowAction::Kind::finish && acts[1].finalState == WorkflowState::succeeded);
        CHECK(acts[0].decisionJson.find("\"outcome\":\"accepted\"") != std::string::npos);
    }
    {   // a branch whose round passed hands up
        SCENARIO("loop-branch-hand-up");
        Sandbox sb;
        Plan plan = simPlan({{"p", "P", "goal p", {}, {}, 2}, {"p.a", "A", "goal a", {"src/calc.js"}, {}, 1}, {"p.b", "B", "goal b", {"src/ui.js"}, {"p.a"}, 1}});
        Sim s = startLoop(sb, process, plan);
        auto ids = s.run(s.step());   // the branch's round and the first child start together
        CHECK(ids.size() == 2 && s.job(ids[0])->spec.role == "gate" && s.job(ids[0])->spec.item == "p" && s.job(ids[1])->spec.item == "p.a");
        s.finishJob(ids[0], JobState::succeeded);
        s.finishJob(ids[1], JobState::succeeded);
        ids = s.run(s.step());
        s.finishJob(ids[0], JobState::succeeded);   // the gate of p.a
        auto acts = s.step();
        CHECK(!hasDecision(acts, "handUp"));   // p.b is not done: nothing is handed up
        s.run(acts);
        acts = authorAndGate(s, "p.b", 1);
        s.run(acts);
        acts = s.step();
        const WorkflowAction* hand = decisionOf(acts, "handUp");
        CHECK(hand && hand->item == "p" && hand->decisionJson.find("\"children\":{\"total\":2") != std::string::npos);
    }
    {   // a pass that passed its gate is never lost: the pass a review then asked for keeps failing, and the earlier one is restored instead of the run failing
        SCENARIO("loop-revise-fails-restored");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        auto acts = authorAndGate(s, "a", 1);
        acts = reviewed(s, sb, acts, reviewOfPass("a", 1, "fresh-context", {finding("f1", "name the helper", 3)}));
        CHECK(hasDecision(acts, "revise"));
        bool restored = false, failed = false;
        for (int step = 0; step < 60 && !restored && !failed; ++step) {
            for (const auto& id : s.run(acts)) {
                const bool gate = s.job(id)->spec.role == "gate";
                s.finishJob(id, gate ? JobState::failed : JobState::succeeded, gate ? "{\"code\":1}" : "");
            }
            acts = s.step();
            restored = hasDecision(acts, "restored");
            failed = hasDecision(acts, "fail");
        }
        CHECK(restored && !failed);
        CHECK(std::ranges::none_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.item == "a"; }));   // restored is done: no pass beside it
        s.run(acts);
        acts = s.step();
        CHECK(std::ranges::any_of(acts, [](const WorkflowAction& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.role == "integrator"; }));
    }
    const auto outsideExit = [](const OutsideReach& fault) { return R"({"code":1,"result":{"verdict":{"outcome":"fail","class":"outside_reach","outside":)" + toJson(fault) + "}}}"; };
    const auto item = [](const char* id, const char* file, std::vector<std::string> deps = {}) { return WorkItem{id, id, "g", {file}, std::move(deps), 1}; };
    // Every author succeeds, every gate ends as `ends` says ("": it passes); the number of author jobs of each item.
    const auto settle = [](Sim& s, const std::function<std::string(const JobRecord&)>& ends) {
        std::map<std::string, int> authored;
        for (int step = 0; step < 60 && s.wfs.find("w-000001")->state == WorkflowState::running; ++step)
            for (const auto& id : s.run(s.step())) {
                const JobRecord& j = *s.job(id);
                if (j.spec.role == "agent") ++authored[j.spec.item];
                const std::string exit = j.spec.role == "gate" ? ends(j) : std::string{};
                s.finishJob(id, exit.empty() ? JobState::succeeded : JobState::failed, exit);
            }
        return authored;
    };
    {   // A scaffold nobody can build: one item says so, those it holds make no pass, the item that writes the broken file still works, and the run stops with
        // the reason (calc-haiku-qt-2: 18 passes charged to three testers).
        SCENARIO("loop-plan-fault-build");
        Sim s = startSim();
        s.rawGates = true;
        s.feed("workflowPlanned", wfbody::planned("w-000001", simPlan({item("a", "a.js"), item("b", "b.js"), item("c", "c.js", {"b"}), item("w", "w.js")})));
        const std::string fault = outsideExit({{"w.js"}, {"w"}, {}, true, "the build of w.js fails"});
        const auto authored = settle(s, [&](const JobRecord& j) { return j.spec.item == "w" ? std::string{} : fault; });
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK(wf.state == WorkflowState::failed);
        CHECK_EQ(std::ranges::count(wf.decisions, std::string{"fail"}, &DecisionRecord::action), 1);
        CHECK(authored.at("a") == 1 && authored.at("w") == 1 && !authored.contains("c"));
        CHECK(wf.note.contains("cannot be built as the plan stands") && wf.note.contains("the build of w.js fails") && wf.note.contains("not worked on because of it") && wf.note.contains("'b'"));
    }
    {   // A page that another item writes and that can be waited for: the edge is added and the same pass is judged again, with no other pass.
        SCENARIO("loop-plan-fault-page-waits");
        Sim s = startSim();
        s.rawGates = true;
        s.feed("workflowPlanned", wfbody::planned("w-000001", simPlan({item("a", "a.js"), item("page", "index.html")})));
        int gates = 0;
        const auto authored = settle(s, [&](const JobRecord& j) {
            return j.spec.item == "a" && ++gates == 1 ? outsideExit({{"index.html"}, {"page"}, {}, false, "a test opens a stub"}) : std::string{};
        });
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK_EQ(gates, 2);
        CHECK(authored.at("a") == 1 && wf.decisions.empty() && std::ranges::contains(wf.plan->find("a")->deps, "page"));
    }
    {   // One that waits for the item itself cannot be: the item stops at once, uncharged (calc-haiku-full-8: 8 passes against a page written after it).
        SCENARIO("loop-plan-fault-page-later");
        Sim s = startSim();
        s.rawGates = true;
        s.feed("workflowPlanned", wfbody::planned("w-000001", simPlan({item("a", "a.js"), item("page", "index.html", {"a"})})));
        const auto authored = settle(s, [&](const JobRecord&) { return outsideExit({{"index.html"}, {"page"}, {}, false, "a test opens a stub"}); });
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK(wf.state == WorkflowState::failed && wf.note.contains("a test opens a stub"));
        CHECK(authored.at("a") == 1 && !authored.contains("page"));
        // retried after a repair, it works again
        s.feed("workflowResumed", wfbody::resumed("w-000001", "", s.jobs.jobs().back().id, {"a"}));
        CHECK(!s.run(s.step()).empty());
    }
    for (const bool cleared : {true, false}) {   // calc-haiku-full-19: the wait would make a cycle, so the tests go back once; the item fails only if that does not clear it
        gScenario = cleared ? "loop-plan-fault-page-later-tests-sent-back" : "loop-plan-fault-page-later-stays";
        Sim s = startSim();
        s.rawGates = true;
        Plan plan = simPlan({item("t", "tests/t.test.mjs"), item("a", "a.js", {"t"}), item("page", "index.html", {"a"})});
        plan.items[1].gate.tests = {"tests/t.test.mjs"};
        s.feed("workflowPlanned", wfbody::planned("w-000001", plan));
        int gates = 0;
        const auto authored = settle(s, [&](const JobRecord& j) {
            return j.spec.item == "a" && (++gates == 1 || !cleared) ? outsideExit({{"index.html"}, {"page"}, {}, false, "a test opens a stub"}) : std::string{};
        });
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK_EQ(gates, 2);
        CHECK(authored.at("a") == 1 && authored.at("t") == 2);
        CHECK_EQ(std::ranges::count(wf.decisions, std::string{"disputed"}, &DecisionRecord::action), 1);
        CHECK((wf.state != WorkflowState::failed) == cleared);
        CHECK(cleared || wf.note.contains("a test opens a stub"));
    }
    // A check nobody can pass goes the way of any check (its trial: test_trial). Where that leaves it standing, only its writer can act: no strategy, division
    // or rewritten card is spent on it.
    const auto onlyTestsActed = [](const WorkflowRecord& wf) {
        return std::ranges::all_of(wf.decisions, [](const DecisionRecord& d) { return d.action == "reviseTests" || d.action == "disputed" || d.action == "fail"; });
    };
    {        SCENARIO("loop-check-fault-sent-to-tester");
        Sim s = startSim();
        s.rawGates = true;
        s.feed("workflowPlanned", wfbody::planned("w-000001", simPlan({item("t", "tests/t.test.mjs"), item("a", "a.js", {"t"})})));
        int gates = 0;
        const auto authored = settle(s, [&](const JobRecord& j) {
            return j.spec.item == "a" && ++gates == 1 ? outsideExit({{"tests/t.test.mjs"}, {"t"}, {}, false, "1 of 2 tests failed", true}) : std::string{};
        });
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK_EQ(gates, 2);
        CHECK_EQ(authored.at("t"), 2);
        CHECK_EQ(std::ranges::count(wf.decisions, std::string{"disputed"}, &DecisionRecord::action), 1);
        CHECK(onlyTestsActed(wf) && wf.state != WorkflowState::failed);
    }
    {   // tests written again that still ask it end the item: their author has had its say
        SCENARIO("loop-check-fault-stays");
        Sim s = startSim();
        s.rawGates = true;
        s.feed("workflowPlanned", wfbody::planned("w-000001", simPlan({item("t", "tests/t.test.mjs"), item("a", "a.js", {"t"})})));
        const auto authored = settle(s, [&](const JobRecord& j) {
            return j.spec.item == "a" ? outsideExit({{"tests/t.test.mjs"}, {"t"}, {}, false, "1 of 2 tests failed", true}) : std::string{};
        });
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK_EQ(authored.at("t"), 2);
        CHECK(onlyTestsActed(wf) && wf.state == WorkflowState::failed);
    }
    {   // A worker's concern of any kind that names the failing test disputes it (calc-haiku-full-18: filed as `missing`, and the worker was retried).
        const std::vector<std::string> files{"tests/a.test.mjs"};
        const std::vector<std::pair<std::string, std::string>> failing{{"tests/a.test.mjs", "the copy computes 42"}};
        const auto said = [](const char* kind, const char* text) { return std::string{R"({"result":{"concerns":[{"kind":")"} + kind + R"(","text":")" + text + R"("}]}})"; };
        CHECK(concernDisputesTests(said("missing", "the test 'the copy computes 42' opens a file nobody writes"), files, failing));
        CHECK(concernDisputesTests(said("need-tool", "tests/a.test.mjs: the copy computes 42 needs a build I cannot run"), files, failing));
        CHECK(!concernDisputesTests(said("missing", "nothing says who writes the copy computes 42 percent"), files, failing));
        CHECK(!concernDisputesTests(said("missing", "tests/a.test.mjs could cover more"), files, failing));
        CHECK(concernDisputesTests(said("wrong", "tests/a.test.mjs asserts 2"), files));
    }
    checkGoldens(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "loop-actions", "loop");
    return finish();
}
