// The loop engine's own scenarios (docs/architecture/loop-core.md 12.1, 12.3, 12.4, 12.5, 12.8, 12.9, 12.11, 12.12, 12.13): the Sim over a journal held in memory, with the reviews written
// into a real sandbox as the review tool writes them. No model runs. Goldens: tests/data/loop-actions/<scenario>.ndjson.
#include "workflow_sim.hpp"

#include "sub0squad/review.hpp"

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
        const fs::path d = dir / "items" / node / ("attempt-" + std::to_string(pass));
        fs::create_directories(d);
        std::ofstream{d / file, std::ios::binary | std::ios::trunc} << text;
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
    spec.loopCore = true;
    spec.loop = process;
    spec.maxLocalAttempts = 2;
    spec.rootBudget.tokens = rootTokens;
    s.submit(spec);
    s.feed("workflowPlanned", wfbody::planned("w-000001", plan));
    return s;
}

LoopProcess iterative()
{
    auto p = findLoopProcess("iterative", {});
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
std::vector<WorkflowAction> authorAndGate(Sim& s, const std::string& node, int pass, std::vector<std::string> ids = {})
{
    if (ids.empty()) ids = s.run(s.step());
    const JobRecord* author = jobOf(s, ids, "agent");
    CHECK(author && author->spec.item == node && author->spec.attempt == pass);
    if (!author) return {};
    s.finishJob(ids[0], JobState::succeeded);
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
        s.run(acts);
        CHECK(std::ranges::count_if(s.jobs.jobs(), [](const JobRecord& j) { return j.spec.role == "arbitrate"; }) == 1);
    }
    for (const bool revised : {true, false}) {   // 12.4: the author's scope leaves a question open: the parent is asked, revises the contract (next pass works to it) or declines
        SCENARIO(revised ? "loop-contract-request-revised" : "loop-contract-request-declined");
        Sandbox sb;
        Sim s = startLoop(sb, process, planOf());
        Scope scope;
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
        plan.schema = 4;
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
    checkGoldens(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "loop-actions", "loop");
    return finish();
}
