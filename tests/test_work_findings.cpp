// The findings of a run's work, told as the run goes (work_findings.hpp): a recorded first failure driven through the engine in a run folder of its own. What a
// tester is told, what may be asked again, and the desk being the same however often the history is told: step by step, all at once, or by a daemon killed after
// any entry.
#include "workflow_sim.hpp"
#include "recorded.hpp"
#include "kit_run.hpp"
#include "sub0squad/enhance.hpp"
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

/// Every finding of the desk `writer` of `run`: its state, who has it, and each entry by its cause.
std::vector<std::string> toldOf(const fs::path& run, std::string_view writer)
{
    std::vector<std::string> out;
    const auto desk = FindingDesk::read(run, writer);
    CHECK(desk.has_value());
    if (!desk) return out;
    for (const FindingRecord& record : desk->all()) {
        std::string line = record.id + " " + std::to_string(static_cast<int>(record.state)) + " " + (record.holder ? toString(*record.holder) : std::string{"-"});
        for (const ToldEntry& entry : record.history) line += "; " + desk->causeOf(entry.entry) + " " + std::string{toString(entry.entry.event)} + (entry.refusal ? " refused" : "");
        out.push_back(std::move(line));
    }
    return out;
}
std::vector<std::string> told(const fs::path& run) { return toldOf(run, kWorkDesk); }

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
    {   // Settled node-review findings live on the findings desk (`kReviewDesk`), never in `review-settled.json`, and are kill-safe after any entry.
        gScenario = "work-findings-review-desk";
        const fs::path dir = makeTempDir("work-findings-review");
        const fs::path segment = dir / "store" / "segments" / "findings-review.ndjson";
        Finding fTake{"f1", "handle division by zero", "src/a.js:12", "a1", "", Question::wrong, 3, 'S', Disposition::now};
        Finding fReg{"f2", "rename helper", "src/a.js:4", "extra", "", Question::more, 1, 'S', Disposition::registered};
        Finding fOver{"f3", "reject empty", "src/a.js:8", "a2", "", Question::gap, 2, 'S', Disposition::now};
        Finding fRuled{"f4", "test checks old contract", "src/a.js:1", "contract", "", Question::constraint, 2, 'S', Disposition::now};
        ReviewSettlement p1;
        p1.node = "dev-a"; p1.pass = 1; p1.artefact = "tree-1"; p1.reviewer = "reviewer:x"; p1.independence = "other-engine";
        p1.taken = {fTake}; p1.registered = {fReg}; p1.overturned = {fOver}; p1.ruled = {fRuled};
        ReviewSettlement p2;
        p2.node = "dev-a"; p2.pass = 2; p2.artefact = "tree-2"; p2.reviewer = "reviewer:x"; p2.independence = "other-engine";
        p2.overturned = {fOver};

        CHECK(recordSettledReview(dir, p1).has_value());
        CHECK(recordSettledReview(dir, p2).has_value());
        const auto r1 = settledReviewOf(dir, "dev-a", 1);
        const auto r2 = settledReviewOf(dir, "dev-a", 2);
        CHECK(r1 && r1->verdict == "revise" && r1->findings.size() == 1 && r1->findings[0].id == "f1" && r1->findings[0].anchor == "src/a.js:12");
        CHECK(r2 && r2->verdict == "accept" && r2->findings.empty());
        CHECK(!fs::exists(dir / "nodes/dev-a/pass-1/review-settled.json"));

        const std::vector<std::string> live = toldOf(dir, kReviewDesk);
        const std::string kept = sub0platform::readFileText(segment);
        CHECK(recordSettledReview(dir, p1).has_value() && recordSettledReview(dir, p2).has_value());
        CHECK(sub0platform::readFileText(segment) == kept);

        std::size_t entries = 0;
        fs::remove(segment);
        onFindingEntry([&](const std::string&) { ++entries; });
        CHECK(recordSettledReview(dir, p1).has_value() && recordSettledReview(dir, p2).has_value());
        onFindingEntry({});
        CHECK(entries >= 5 && toldOf(dir, kReviewDesk) == live);
        for (std::size_t last = 1; last <= entries; ++last) {
            fs::remove(segment);
            std::size_t at = 0;
            onFindingEntry([&](const std::string&) { if (++at == last) throw Killed{}; });
            bool killed = false;
            try {
                CHECK(recordSettledReview(dir, p1).has_value());
                CHECK(recordSettledReview(dir, p2).has_value());
            } catch (const Killed&) { killed = true; }
            onFindingEntry({});
            CHECK(killed && recordSettledReview(dir, p1).has_value() && recordSettledReview(dir, p2).has_value());
            CHECK(toldOf(dir, kReviewDesk) == live);
        }
        removeTree(dir);
    }
    {   // Enhancement finding lifecycle lives on the findings desk (`kEnhanceDesk`), with zero JSON list persistence and kill-safety after any entry.
        gScenario = "work-findings-enhance-desk";
        const fs::path dir = makeTempDir("work-findings-enhance");
        const fs::path segment = dir / "store" / "segments" / "findings-enhance.ndjson";
        const RegisteredFinding page{"dev-a", "dev-a|p1", "index.html shows no error", "", 2, "", {"index.html"}};
        const RegisteredFinding total{"dev-b", "dev-b|p2", "show the total", "", 3, "", {"src/b.js"}};
        const RegisteredFinding fresh{"dev-a", "dev-a|p3", "a.js reads no empty case", "", 2, "", {"src/a.js"}};

        const auto runFlow = [&] {
            Enhancement r1 = nextRound({}, {page, total}, 3, 1);
            r1.reopened = {{"dev-a", 4}, {"dev-b", 2}};
            CHECK(saveEnhancement(dir, r1, "enhance").has_value());
            // Daemon applies round 1: clears pending in enhancement.json without touching the desk.
            Enhancement applied = Enhancement::fromJson(readArtefact(dir, artefact::enhancement, {}));
            applied.pending.clear();
            CHECK(writeArtefact(dir, artefact::enhancement, {}, applied.toJson(), "daemon").has_value());
            // Round 2: dev-a put back (pass 4), dev-b improved (pass 3), fresh finding taken in round 2, then rolled back.
            Enhancement settled = settledRound(loadEnhancement(dir), [](const std::string& n) { return n == "dev-a" ? 4 : 3; });
            Enhancement r2 = nextRound(settled, {page, total, fresh}, 3, 1);
            r2.reopened = {{"dev-a", 4}};
            CHECK(saveEnhancement(dir, r2, "enhance").has_value());
            noteEnhancementRolledBack(dir);
        };

        std::size_t entries = 0;
        onFindingEntry([&](const std::string&) { ++entries; });
        runFlow();
        onFindingEntry({});
        const std::vector<std::string> live = toldOf(dir, kEnhanceDesk);
        const Enhancement finalView = loadEnhancement(dir);
        const std::string enhJson = readArtefact(dir, artefact::enhancement, {});
        CHECK(entries >= 6 && fs::exists(segment) && !live.empty());
        CHECK(!enhJson.contains("\"registered\"") && !enhJson.contains("\"taken\"") && !enhJson.contains("\"latest\"") && !enhJson.contains("\"rolledBack\"") && !enhJson.contains("\"unlanded\""));
        CHECK(finalView.ended && finalView.taken.size() == 3 && finalView.rolledBack == std::set<std::string>{"dev-a|p3"});
        CHECK(finalView.unlanded.at("dev-a").contains("index.html") && finalView.unlanded.at("dev-a").contains("src/a.js"));

        // Killed after any entry of saveEnhancement during round 1 -> restart produces the exact same desk and round.
        const fs::path killDir = makeTempDir("work-findings-enhance-kill");
        const fs::path killSeg = killDir / "store" / "segments" / "findings-enhance.ndjson";
        Enhancement r1 = nextRound({}, {page, total}, 3, 1);
        r1.reopened = {{"dev-a", 4}, {"dev-b", 2}};
        std::size_t r1Entries = 0;
        onFindingEntry([&](const std::string&) { ++r1Entries; });
        CHECK(saveEnhancement(killDir, r1, "enhance").has_value());
        onFindingEntry({});
        const std::vector<std::string> r1Live = toldOf(killDir, kEnhanceDesk);
        CHECK(r1Entries >= 4);
        for (std::size_t last = 1; last <= r1Entries; ++last) {
            removeTree(killDir);
            fs::create_directories(killDir);
            std::size_t at = 0;
            onFindingEntry([&](const std::string&) { if (++at == last) throw Killed{}; });
            bool killed = false;
            try { (void)saveEnhancement(killDir, r1, "enhance"); } catch (const Killed&) { killed = true; }
            onFindingEntry({});
            CHECK(killed);
            // Before commit, loadEnhancement still sees round 0 (nothing committed yet), so nextRound selects the exact same round 1.
            Enhancement rerun = nextRound(loadEnhancement(killDir), {page, total}, 3, 1);
            rerun.reopened = {{"dev-a", 4}, {"dev-b", 2}};
            CHECK(rerun.round == 1 && rerun.taken == r1.taken && rerun.latest == r1.latest);
            CHECK(saveEnhancement(killDir, rerun, "enhance").has_value());
            CHECK(toldOf(killDir, kEnhanceDesk) == r1Live);
            CHECK(fs::exists(killSeg));
        }

        // Helper to seed a committed round-1 state (round 1 saved + pending cleared by daemon).
        const auto seedRound1 = [&](const fs::path& target) {
            removeTree(target);
            fs::create_directories(target);
            Enhancement s1 = nextRound({}, {page, total}, 3, 1);
            s1.reopened = {{"dev-a", 4}, {"dev-b", 2}};
            CHECK(saveEnhancement(target, s1, "enhance").has_value());
            Enhancement applied = Enhancement::fromJson(readArtefact(target, artefact::enhancement, {}));
            applied.pending.clear();
            CHECK(writeArtefact(target, artefact::enhancement, {}, applied.toJson(), "daemon").has_value());
        };
        const auto runRound2 = [&](const fs::path& target) {
            Enhancement settled = settledRound(loadEnhancement(target), [](const std::string& n) { return n == "dev-a" ? 4 : 3; });
            Enhancement r2 = nextRound(settled, {page, total, fresh}, 3, 1);
            r2.reopened = {{"dev-a", 4}};
            return saveEnhancement(target, r2, "enhance");
        };
        const auto sameEnhancement = [](const Enhancement& a, const Enhancement& b) {
            return a.round == b.round && a.ended == b.ended && a.taken == b.taken && a.latest == b.latest &&
                   a.rolledBack == b.rolledBack && a.unlanded == b.unlanded && a.reopened == b.reopened;
        };

        // Killed after any desk entry of round-2 saveEnhancement -> restart matches uninterrupted round-2 state.
        seedRound1(killDir);
        std::size_t r2Entries = 0;
        onFindingEntry([&](const std::string&) { ++r2Entries; });
        CHECK(runRound2(killDir).has_value());
        onFindingEntry({});
        const std::vector<std::string> r2Live = toldOf(killDir, kEnhanceDesk);
        const Enhancement r2Final = loadEnhancement(killDir);
        CHECK(r2Entries >= 3);
        for (std::size_t last = 1; last <= r2Entries; ++last) {
            seedRound1(killDir);
            std::size_t at = 0;
            onFindingEntry([&](const std::string&) { if (++at == last) throw Killed{}; });
            bool killed = false;
            try { (void)runRound2(killDir); } catch (const Killed&) { killed = true; }
            onFindingEntry({});
            CHECK(killed);
            CHECK(runRound2(killDir).has_value());
            CHECK(sameEnhancement(loadEnhancement(killDir), r2Final));
            CHECK(toldOf(killDir, kEnhanceDesk) == r2Live);
        }

        // Killed after any desk entry of noteEnhancementRolledBack -> restart matches uninterrupted final state.
        seedRound1(killDir);
        CHECK(runRound2(killDir).has_value());
        std::size_t rbEntries = 0;
        onFindingEntry([&](const std::string&) { ++rbEntries; });
        noteEnhancementRolledBack(killDir);
        onFindingEntry({});
        CHECK(rbEntries >= 1);
        CHECK(sameEnhancement(loadEnhancement(killDir), finalView));
        CHECK(toldOf(killDir, kEnhanceDesk) == live);
        for (std::size_t last = 1; last <= rbEntries; ++last) {
            seedRound1(killDir);
            CHECK(runRound2(killDir).has_value());
            std::size_t at = 0;
            onFindingEntry([&](const std::string&) { if (++at == last) throw Killed{}; });
            bool killed = false;
            try { noteEnhancementRolledBack(killDir); } catch (const Killed&) { killed = true; }
            onFindingEntry({});
            CHECK(killed);
            noteEnhancementRolledBack(killDir);
            CHECK(sameEnhancement(loadEnhancement(killDir), finalView));
            CHECK(toldOf(killDir, kEnhanceDesk) == live);
        }
        removeTree(killDir);
        removeTree(dir);
    }
    {   // Code-review regressions on `kReviewDesk`: (1) two nodes raising identical text/anchor stay isolated, (2) `withdrawSettledReviews` resets
        // a node's epoch cleanly on `project retry`, and (3) a finding repeating across 3+ passes still delivers its settled pass-3 hand-off.
        gScenario = "work-findings-review-regressions";
        const fs::path dir = makeTempDir("work-findings-review-reg");
        const Finding shared{"f1", "handle division by zero", "src/math.js:12", "a1", "", Question::wrong, 3, 'S', Disposition::now};

        const auto makeSettlement = [](std::string node, int pass, std::string artefact, std::vector<Finding> taken = {}) {
            ReviewSettlement s;
            s.node = std::move(node);
            s.pass = pass;
            s.artefact = std::move(artefact);
            s.reviewer = "r";
            s.independence = "other-engine";
            s.taken = std::move(taken);
            return s;
        };

        // 1. Cross-node isolation for identical text/anchor
        const ReviewSettlement a1 = makeSettlement("dev-a", 1, "a-1", {shared});
        const ReviewSettlement b1 = makeSettlement("dev-b", 1, "b-1", {shared});
        CHECK(recordSettledReview(dir, a1).has_value());
        CHECK(recordSettledReview(dir, b1).has_value());
        const auto ra1 = settledReviewOf(dir, "dev-a", 1);
        const auto rb1 = settledReviewOf(dir, "dev-b", 1);
        CHECK(ra1 && ra1->verdict == "revise" && ra1->findings.size() == 1);
        CHECK(rb1 && rb1->verdict == "revise" && rb1->findings.size() == 1);
        const auto desk1 = FindingDesk::read(dir, kReviewDesk);
        CHECK(desk1 && desk1->all().size() == 2);

        // 2. Pass-3+ repeat of the same finding on `dev-a` (heardAlready refusal on pass 3 still delivers settled finding to `dev-a`)
        const ReviewSettlement a2 = makeSettlement("dev-a", 2, "a-2", {shared});
        const ReviewSettlement a3 = makeSettlement("dev-a", 3, "a-3", {shared});
        CHECK(recordSettledReview(dir, a2).has_value());
        CHECK(recordSettledReview(dir, a3).has_value());
        const auto ra3 = settledReviewOf(dir, "dev-a", 3);
        CHECK(ra3 && ra3->verdict == "revise" && ra3->findings.size() == 1 && ra3->findings[0].id == "f1");

        // 3. `withdrawSettledReviews` on `dev-a` clears stale pass-1 findings without touching `dev-b`, and fresh pass-1 accept stays empty
        CHECK(withdrawSettledReviews(dir, "dev-a").has_value());
        CHECK(!settledReviewOf(dir, "dev-a", 1).has_value());
        CHECK(settledReviewOf(dir, "dev-b", 1).has_value());
        const auto deskAfterWithdraw = FindingDesk::read(dir, kReviewDesk);
        CHECK(deskAfterWithdraw && deskAfterWithdraw->all().size() == 2);
        if (deskAfterWithdraw) {
            const Actor authA{"author", "dev-a"}, authB{"author", "dev-b"};
            const bool aClosed = std::ranges::any_of(deskAfterWithdraw->all(), [&](const FindingRecord& r) {
                return r.first().by == Actor{"reviewer", "dev-a"} && !isOpen(r) && !r.holder;
            });
            const bool bOpen = std::ranges::any_of(deskAfterWithdraw->all(), [&](const FindingRecord& r) {
                return r.first().by == Actor{"reviewer", "dev-b"} && isOpen(r) && r.holder == authB;
            });
            CHECK(aClosed && bOpen && !std::ranges::any_of(deskAfterWithdraw->all(), [&](const FindingRecord& r) { return r.holder == authA; }));
        }
        const ReviewSettlement aFreshAccept = makeSettlement("dev-a", 1, "a-fresh-1");
        CHECK(recordSettledReview(dir, aFreshAccept).has_value());
        const auto raFresh = settledReviewOf(dir, "dev-a", 1);
        CHECK(raFresh && raFresh->verdict == "accept" && raFresh->findings.empty());
        removeTree(dir);
    }
    return finish();
}
