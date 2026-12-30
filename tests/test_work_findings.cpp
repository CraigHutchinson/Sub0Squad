// The findings of a run's work, told as the run goes (work_findings.hpp): a recorded first failure driven through the engine in a run folder of its own. What a
// tester is told, what may be asked again, and the desk being the same however often the history is told: step by step, all at once, or by a daemon killed after
// any entry.
#include "workflow_sim.hpp"
#include "recorded.hpp"
#include "kit_run.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/sandbox.hpp"

namespace fs = std::filesystem;
using Kind = WorkflowAction::Kind;

namespace {

constexpr const char* kFailing = "negative zero as the left operand";

struct Killed {};

/// Every finding of the desk of `run`: its state, who has it, and each entry by its cause.
std::vector<std::string> told(const fs::path& run)
{
    std::vector<std::string> out;
    const auto desk = FindingDesk::read(run, kWorkDesk);
    CHECK(desk.has_value());
    if (!desk) return out;
    for (const FindingRecord& record : desk->all()) {
        std::string line = record.id + " " + std::to_string(static_cast<int>(record.state)) + " " + (record.holder ? toString(*record.holder) : std::string{"-"});
        for (const ToldEntry& entry : record.history) line += "; " + desk->causeOf(entry.entry) + " " + std::string{toString(entry.entry.event)} + (entry.refusal ? " refused" : "");
        out.push_back(std::move(line));
    }
    return out;
}

/// A tester's accepted tests and a developer whose drafts fail one of them as they did in calc-haiku-full-20.
struct Run
{
    fs::path from = fs::path{SUB0SQUAD_TEST_DATA} / "trial" / "20-dev-app-arithmetic", dir = makeTempDir("work-findings");
    Plan plan;
    std::string tests, dev, file;
    Sim sim;

    explicit Run(bool showIds = false)
    {
        adoptKits(dir);
        plan = *Plan::fromJson(sub0platform::readFileText(from / "plan.json"));
        tests = plan.items[0].id;
        dev = plan.items[1].id;
        file = plan.items[0].files.front();
        recorded::put(dir / "plan.json", plan.toJson());
        CHECK(accept(dir, tests, {{file, sub0platform::readFileText(from / "ws" / file)}}, tests).has_value());
        WorkflowSpec spec;
        spec.task = plan.task;
        spec.sandboxDir = dir.string();
        spec.agent = "llm";
        spec.engines = {"e=http://127.0.0.1:9/v1"};
        spec.process = builtinProcess("standard");
        spec.process.decide.requests = true;
        if (showIds) spec.process.findings.showIds = "on";
        sim.submit(spec);
        sim.feed("workflowPlanned", wfbody::planned("w-000001", plan));
    }
    ~Run() { removeTree(dir); }

    /// Steps the engine and ends each job it starts until `until` says so of its decisions: every gate of the developer fails as recorded, a judge's job comes
    /// to nothing, all else succeeds. `said`: a concern the developer has at each pass.
    void drive(const std::string& said, const std::function<bool(const WorkflowRecord&)>& until)
    {
        for (int step = 0; step < 40 && !until(*sim.wfs.find("w-000001")); ++step)
            for (const std::string& id : sim.run(sim.step())) {
                const JobSpec spec = sim.job(id)->spec;
                const fs::path pass = dir / "nodes" / spec.item / ("pass-" + std::to_string(spec.attempt));
                if (spec.item == dev && spec.role == "agent") {
                    recorded::put(pass / "concerns.md", "## CONCERN: wrong\n" + said + "\n");
                    sim.finishJob(id, JobState::succeeded, R"({"result":{"concerns":[{"kind":"wrong","text":")" + said + "\"}]}}");
                } else if (spec.item == dev && spec.role == "gate") {
                    CHECK(sub0platform::writeFile(pass / "ws" / file, *acceptedText(dir, tests, file)).has_value());
                    recorded::put(pass / "verdict.json", sub0platform::readFileText(from / "verdict.json"));
                    recorded::put(pass / "gate.txt", sub0platform::readFileText(from / "gate.txt"));
                    sim.finishJob(id, JobState::failed, spec.attempt == 1 ? "{\"code\":3}" : "{\"code\":5}");   // a near pass, then the same failure again
                } else {
                    if (spec.item == tests && spec.role == "agent" && spec.attempt > 1) rewrite();
                    sim.finishJob(id, spec.role == "agent" || spec.role == "gate" ? JobState::succeeded : JobState::failed);
                }
            }
        (void)sim.step();
    }
    /// The tester writes the failing test again, and asks the same of the product.
    void rewrite()
    {
        std::string text = *acceptedText(dir, tests, file);
        const auto body = text.find('\n', text.find(kFailing));
        CHECK(body != std::string::npos);
        text.insert(body + 1, "  assert.ok(calculate);\n");
        CHECK(accept(dir, tests, {{file, text}}, tests).has_value());
    }
    long decided(const std::string& node, const std::string& action) const
    {
        return std::ranges::count_if(sim.wfs.find("w-000001")->decisions, [&](const DecisionRecord& d) { return d.item == node && d.action == action; });
    }
    fs::path segment() const { return dir / "store" / "segments" / "findings-work.ndjson"; }
};

}  // namespace

int main()
{
    registerBuiltinRunners();
    const std::string concern = "tests/app-arithmetic.test.mjs expects 0 where the contract says -0";
    {   // The tests go back to their author with the failure and what the developer said of them; once they were written again and fail alike, not a second time.
        gScenario = "work-findings";
        Run run;
        run.drive(concern, [&](const WorkflowRecord&) { return run.decided(run.tests, "disputed") == 1; });
        CHECK_EQ(run.decided(run.dev, "reviseTests"), 1);
        const SentBack asked = askedOf(run.dir, run.tests);
        CHECK(asked.now && asked.text.contains("is graded by your tests and failed them") && asked.text.contains(kFailing) && asked.text.contains(concern));
        CHECK(!asked.text.contains("Fw") && !asked.text.contains(run.dir.string()));
        CHECK(askedOf(run.dir, run.dev).text.contains("sent back") || !askedOf(run.dir, run.dev).now);

        run.drive(concern, [&](const WorkflowRecord& wf) { return wf.state != WorkflowState::running || run.decided(run.dev, "rearchitect") + run.decided(run.dev, "fail") > 0; });
        CHECK_EQ(run.decided(run.dev, "reviseTests"), 1);
        CHECK(!tellWork(*run.sim.wfs.find("w-000001"), run.sim.journal).of(run.dev).mayAsk);
        const SentBack since = askedOf(run.dir, run.tests);
        CHECK(!since.now && since.text.contains("This work was sent back for what follows") && since.text.contains(kFailing));

        // Told again, nothing is added; told all at once, or by a daemon killed after each entry in turn, the desk is the one that was told step by step.
        const WorkflowRecord& wf = *run.sim.wfs.find("w-000001");
        const std::vector<std::string> live = told(run.dir);
        const std::string kept = sub0platform::readFileText(run.segment());
        CHECK(live.size() > 1);
        CHECK(tellWork(wf, run.sim.journal).problem.empty() && sub0platform::readFileText(run.segment()) == kept);
        std::size_t entries = 0;
        fs::remove(run.segment());
        onFindingEntry([&](const std::string&) { ++entries; });
        CHECK(tellWork(wf, run.sim.journal).problem.empty());
        CHECK(told(run.dir) == live);
        for (std::size_t last = 1; last <= entries; ++last) {
            fs::remove(run.segment());
            std::size_t at = 0;
            onFindingEntry([&](const std::string&) { if (++at == last) throw Killed{}; });
            bool killed = false;
            try { (void)tellWork(wf, run.sim.journal); } catch (const Killed&) { killed = true; }
            onFindingEntry({});
            CHECK(killed && tellWork(wf, run.sim.journal).problem.empty() && told(run.dir) == live);
        }
        onFindingEntry({});
    }
    {   // With `findings.showIds` whoever is asked is told each matter's id, and a concern that names it is about that finding, whatever else it says.
        gScenario = "work-findings-ids";
        Run run{true};
        run.drive(concern, [&](const WorkflowRecord&) { return run.decided(run.tests, "disputed") == 1; });
        const std::string asked = askedOf(run.dir, run.tests).text;
        CHECK(asked.contains("- Fw1: ") && asked.contains("names its id"));
        recorded::put(run.dir / "nodes" / run.tests / "pass-2" / "concerns.md", "## CONCERN: wrong\nFw1 is the product's to put right\n");
        run.drive(concern, [&](const WorkflowRecord&) { return run.decided(run.dev, "rearchitect") + run.decided(run.dev, "fail") > 0; });
        const auto desk = FindingDesk::read(run.dir, kWorkDesk);
        const FindingRecord* first = desk ? desk->find("Fw1") : nullptr;
        CHECK(first && std::ranges::any_of(first->history, [](const ToldEntry& t) { return t.entry.event == FindingEvent::raise && t.entry.text.contains("the product's to put right"); }));
    }
    {   // An architect rewrites the contract after the failures: the tests written to the old one go back with it, before the developer works again
        // (calc-haiku-full-26: `dev-app-form` at revision 2, `test-app-form` left at 1).
        gScenario = "work-findings-revised";
        Run run;
        run.drive(concern, [&](const WorkflowRecord&) { return run.decided(run.dev, "rearchitect") > 0; });
        std::string architect;
        for (int step = 0; step < 4 && architect.empty(); ++step) {
            for (const JobRecord& job : run.sim.jobs.jobs()) if (job.spec.role == "rearchitect") architect = job.id;
            if (architect.empty()) (void)run.sim.run(run.sim.step());
        }
        CHECK(!architect.empty());
        if (architect.empty()) return finish();
        const int pass = static_cast<int>(run.sim.job(architect)->spec.attempt);
        ContractChange change;
        change.node = run.dev; change.pass = pass; change.decision = "revised"; change.answer = "the product of zero keeps no sign";
        change.changes["card.contract"] = {{"`calculate(a, b, op)` returns 0 for a product of zero, whatever the signs."}, false};
        recorded::put(run.dir / "nodes" / run.dev / ("pass-" + std::to_string(pass)) / "contract.json", toJson(change));
        run.sim.finishJob(architect, JobState::succeeded);
        const long before = run.decided(run.tests, "disputed");
        for (int step = 0; step < 6 && run.decided(run.tests, "disputed") == before; ++step) {
            const auto acts = run.sim.step();
            CHECK(std::ranges::none_of(acts, [&](const WorkflowAction& a) { return a.kind == Kind::startJob && a.job.item == run.dev && a.job.role == "agent"; }));
            (void)run.sim.run(acts);
        }
        CHECK_EQ(run.decided(run.tests, "disputed"), before + 1);
        const WorkItem *tests = run.sim.wfs.find("w-000001")->plan->find(run.tests), *dev = run.sim.wfs.find("w-000001")->plan->find(run.dev);
        CHECK(dev->rev == run.plan.items[1].rev + 1 && tests->rev == run.plan.items[0].rev + 1);
        (void)run.sim.step();
        const SentBack asked = askedOf(run.dir, run.tests);
        CHECK(asked.now && asked.text.contains("The contract these tests check was revised") && asked.text.contains("whatever the signs"));
        // Handed over again, they are accepted, and the developer works to the new contract; nobody asks the tests for this revision twice.
        run.drive(concern, [&](const WorkflowRecord&) { return std::ranges::any_of(run.sim.jobs.jobs(), [&](const JobRecord& j) { return j.spec.item == run.dev && j.spec.role == "agent" && j.spec.attempt > static_cast<unsigned>(pass); }); });
        CHECK_EQ(run.decided(run.tests, "disputed"), before + 1);
    }
    return finish();
}
