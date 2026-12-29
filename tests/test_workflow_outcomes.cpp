// The workflow engine on the standard process, part of test_workflow.cpp: how a workflow driven by its jobs' exit codes ends: near passes, repeated failures, attribution, engines and the integrator.
#include "kit_run.hpp"
#include "recorded.hpp"
#include "sub0squad/fixtures.hpp"
#include "workflow_sim.hpp"
#include "sub0squad/workflow_jobs.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/runner.hpp"
#include <sstream>
#include <filesystem>
#include <fstream>
#include "sub0squad/briefing.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/edits.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/overseer.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_status.hpp"
#include "sub0squad/orchestration_layer.hpp"

int main()
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    {   // Scenarios driven to their end by EXIT CODES, which the hand-driven ones above never produced (docs/architecture/process-design.md section 3: a near pass, a repeated
        // failure, an oversize verdict, an interface gap): each ladder rung is reached the way the gate and the agent reach it, and every pass is traced.
        using Outcome = std::pair<JobState, std::string>;
        const auto drive = [](Sim& s, const std::function<Outcome(const JobRecord&)>& outcome) {
            for (int guard = 0; guard < 80 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto acts = s.step();
                for (const auto& id : s.run(acts)) { const Outcome o = outcome(*s.job(id)); s.finishJob(id, o.first, o.second); }
            }
        };
        const auto count = [](Sim& s, const char* action) { int n = 0; for (const auto& d : s.wfs.find("w-000001")->decisions) if (d.action == action) ++n; return n; };
        const auto gate = [](const char* tests) { GateSpec g; g.tests = {tests}; g.minTests = 1; return g; };
        const auto ok = Outcome{JobState::succeeded, ""};
        {   // gate exit 3 (at least 10 tests, at most 15 % failing): repaired by extra local attempts, never divided
            SCENARIO("near-pass-repairs");
            Sim s = startSim(1, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(s, [&](const JobRecord& j) { return j.spec.role == "gate" && j.spec.attempt < 3 ? Outcome{JobState::failed, "{\"code\":3}"} : ok; });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "retry"), 2);
            CHECK_EQ(count(s, "decompose") + count(s, "escalate") + count(s, "fail"), 0);
        }
        {
            LoopProcess process = withoutMoves(builtinProcess("standard"), {"near-pass-retry", "rearchitect", "interface-gap"});
            process.decide.strategies.clear();
            Sim s = startSim(1, OffMachinePolicy::off, false, process);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            const auto next = [&] { return advance(*s.wfs.find("w-000001"), s.jobs, s.settings); };
            const auto agents = s.run(next());
            CHECK_EQ(agents.size(), 1u);
            s.finishJob(agents.at(0), JobState::succeeded);
            const auto gates = s.run(next());
            CHECK_EQ(gates.size(), 1u);
            s.finishJob(gates.at(0), JobState::failed, "{\"code\":3}");
            CHECK(s.run(next()).empty());   // record the exhausted attempt
            CHECK(s.run(next()).empty());   // finish the workflow
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
            CHECK_EQ(count(s, "retry"), 0);
        }
        {   // gate exit 7 (a near pass on the same files as the attempt before: stuck) on an item graded by a tester's tests: the manager's `think`
            // strategy is applied FIRST, as a recorded strategy decision; the tests are not sent back and the card is not rewritten
            SCENARIO("stuck-near-pass-thinks-first");
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            drive(s, [&](const JobRecord& j) {
                if (j.spec.role != "gate" || j.spec.item != "a") return ok;
                return j.spec.attempt == 1 ? Outcome{JobState::failed, "{\"code\":3}"} : j.spec.attempt == 2 ? Outcome{JobState::failed, "{\"code\":7}"} : ok;
            });
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "retry"), 1);      // attempt 1's near pass: an ordinary repair
            CHECK_EQ(count(s, "strategy"), 1);   // attempt 2 ended on the same files: think, recorded as the strategy it is
            CHECK_EQ(count(s, "reviseTests") + count(s, "disputed") + count(s, "rearchitect") + count(s, "decompose"), 0);
            for (const auto& d : wf.decisions) if (d.action == "strategy") { CHECK_EQ(d.tier, std::string("think")); CHECK_EQ(d.attempt, 2); CHECK(d.json.find("\"stuckNearPass\":true") != std::string::npos && d.json.find("stuck near pass") != std::string::npos); }
        }
        {   // Adaptive repair is opt-in, runs after two distinct failed gates, and keeps a near-pass node whole.
            SCENARIO("adaptive-repair-review");
            LoopProcess process = builtinProcess("standard");
            process.decide.moves.insert(process.decide.moves.begin() + 3, Move::adaptiveRepair);
            for (const std::string_view proposal : {"valid", "foreign", "malformed", "divide"}) {
                const bool owned = proposal == "valid";
                Sim s = startSim(3, OffMachinePolicy::off, false, process);
                auto p = onePlan();
                p.items.front().complexity = 3;
                s.feed("workflowPlanned", wfbody::planned("w-000001", p));
                int reviews = 0;
                const auto outcome = [&](const JobRecord& j) {
                    if (j.spec.role == "repair-review") {
                        CHECK_EQ(j.spec.attempt, 2);
                        ++reviews;
                        if (proposal == "malformed") return Outcome{JobState::succeeded, "{\"result\":{}}"};
                        return Outcome{JobState::succeeded, std::string{"{\"result\":{\"item\":\""} + (proposal == "foreign" ? "other" : "a") + "\",\"action\":\"" + (proposal == "divide" ? "decompose" : "retry") + "\",\"evidence\":\"repair one failed test\"}}"};
                    }
                    return j.spec.role == "gate" && j.spec.attempt <= 2 ? Outcome{JobState::failed, "{\"code\":3}"} : ok;
                };
                for (int round = 0; round < 20 && s.wfs.find("w-000001")->state == WorkflowState::running; ++round) {
                    const auto actions = s.step();
                    if (actions.empty()) break;
                    for (const auto& action : actions)
                        if (action.kind == WorkflowAction::Kind::recordDecision && action.attempt == 2 && owned)
                            CHECK_EQ(action.note, std::string{"repair one failed test"});
                    for (const auto& id : s.run(actions)) {
                        const auto [state, result] = outcome(*s.job(id));
                        s.finishJob(id, state, result);
                    }
                }
                CHECK_EQ(reviews, 1);
                CHECK_EQ(count(s, "decompose") + count(s, "rearchitect") + count(s, "reviseTests"), 0);
                CHECK_EQ(count(s, "retry"), 2);   // the ladder's own retry follows advice that could not be used
                CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
                CHECK_EQ(count(s, "pause"), 0);   // nobody is asked, so advice that cannot be used is set aside and the ladder goes on
            }
        }
        {   // An explicitly routed off-machine reviewer cannot consume a repair review under local-only policy.
            SCENARIO("adaptive-repair-no-reviewer");
            LoopProcess process = builtinProcess("standard");
            process.decide.moves.insert(process.decide.moves.begin() + 3, Move::adaptiveRepair);
            Sim s;
            s.settings.offMachine.policy = OffMachinePolicy::off;
            WorkflowSpec spec;
            spec.task = "t"; spec.sandboxDir = "/sb"; spec.maxLocalAttempts = 3; spec.process = process; spec.agent = "llm";
            spec.engines = {"e=http://127.0.0.1:9/v1", "r=http://127.0.0.1:9/v1,offmachine=1"};
            spec.route["reviewer"] = "r";
            s.submit(spec);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            for (int round = 0; round < 12; ++round) {
                const auto actions = s.step();
                if (actions.empty()) break;
                for (const auto& id : s.run(actions)) {
                    const auto& job = *s.job(id);
                    CHECK(job.spec.role != "repair-review");
                    if (job.spec.role == "gate") s.finishJob(id, JobState::failed, "{\"code\":3}");
                    else s.finishJob(id, JobState::succeeded);
                }
            }
            CHECK_EQ(count(s, "retry"), 1);
            CHECK_EQ(count(s, "pause"), 1);
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::running);
        }
        {   // A repeated broad failure can select a configured eligible structural action for this subject.
            SCENARIO("adaptive-repair-division");
            LoopProcess process = builtinProcess("standard");
            process.decide.moves.insert(process.decide.moves.begin() + 3, Move::adaptiveRepair);
            Sim s = startSim(3, OffMachinePolicy::off, false, process);
            auto p = onePlan();
            p.items.front().complexity = 3;
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            bool requested = false;
            for (int round = 0; round < 12 && !requested; ++round) {
                for (const auto& id : s.run(s.step())) {
                    const auto& job = *s.job(id);
                    if (job.spec.role == "decompose") { requested = true; CHECK_EQ(job.spec.attempt, 3); continue; }
                    if (job.spec.role == "repair-review") s.finishJob(id, JobState::succeeded, "{\"result\":{\"item\":\"a\",\"action\":\"decompose\",\"evidence\":\"split the independently failing parts\"}}");
                    else if (job.spec.role == "gate") s.finishJob(id, JobState::failed, "{\"code\":1}");
                    else s.finishJob(id, JobState::succeeded);
                }
            }
            CHECK(requested);
            CHECK_EQ(count(s, "retry"), 1);
            CHECK_EQ(count(s, "decompose"), 1);
        }
        {   // gate exit 8 (a fork attempt left a section unaccepted: the first cause, row 75): a retry, then `think` when the next attempt ends the
            // same way, then the item passes; no mend, no whole-file rung
            SCENARIO("unaccepted-section-is-first-cause");
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(s, [&](const JobRecord& j) { return j.spec.role == "gate" && j.spec.attempt <= 2 ? Outcome{JobState::failed, "{\"code\":8,\"result\":{\"mend\":{\"name\":\"unused-entity\",\"action\":\"silence-unused\",\"requires\":\"location\",\"symbol\":\"hasExp\",\"file\":\"src/calc.js\",\"line\":3,\"column\":4,\"error\":\"e\",\"maxPerItem\":2}}}"} : ok; });
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "retry"), 1);
            CHECK_EQ(count(s, "strategy"), 1);
            CHECK_EQ(count(s, "mend") + count(s, "rearchitect") + count(s, "decompose") + count(s, "reviseTests"), 0);   // even a mend the gate reported is not applied: it is a consequence
        }
        {   // The tests are sent back only when some of them failed (the 35B run of 2026-11-17): gates that say the tests never ran (compile errors) leave
            // the tester's accepted tests alone, and the decision says why; the same ladder with failing tests sends them back, once.
            for (const bool testsFailed : {false, true}) {
                SCENARIO(testsFailed ? "tests-failed-sends-tests-back" : "tests-never-ran-keeps-tests");
                Plan p;
                p.task = "t"; p.kit = "web/app@1";
                WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
                WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
                p.items = {t, a};
                Sim s = startSim(2, OffMachinePolicy::off);
                s.feed("workflowPlanned", wfbody::planned("w-000001", p));
                const std::string exit = testsFailed ? "{\"code\":1,\"result\":{\"testsRan\":true,\"tests\":10,\"failed\":4}}" : "{\"code\":1,\"result\":{\"testsRan\":false}}";
                drive(s, [&](const JobRecord& j) { return j.spec.role == "gate" && j.spec.item == "a" ? Outcome{JobState::failed, exit} : ok; });
                CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
                CHECK_EQ(count(s, "reviseTests"), testsFailed ? 1 : 0);
                CHECK_EQ(count(s, "disputed"), testsFailed ? 1 : 0);
                bool said = false;
                for (const auto& d : s.wfs.find("w-000001")->decisions) said = said || d.json.find("\"testsNeverFailed\":true") != std::string::npos;
                CHECK(said == !testsFailed);
            }
        }
        {   // every test passes and the finished page is refused by its drive: the tests are not sent back, though one failed before (calc-haiku-full-9)
            SCENARIO("drive-refusal-keeps-tests");
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            drive(s, [&](const JobRecord& j) {
                if (j.spec.role != "gate" || j.spec.item != "a") return ok;
                return Outcome{JobState::failed, j.spec.attempt == 1 ? "{\"code\":1,\"result\":{\"testsRan\":true,\"tests\":10,\"failed\":4}}"
                                                                     : "{\"code\":1,\"result\":{\"testsRan\":true,\"tests\":10,\"failed\":0,\"refusedByDrive\":true}}"};
            });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
            CHECK_EQ(count(s, "reviseTests"), 0);
        }
        {   // gate exit 5 (the same tests failed the same way twice) on an item graded by a tester's tests: the tests are sent back, once
            SCENARIO("repeated-failure-sends-tests-back");
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            drive(s, [&](const JobRecord& j) { return j.spec.role == "gate" && j.spec.item == "a" && j.spec.attempt == 1 ? Outcome{JobState::failed, "{\"code\":5}"} : ok; });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "reviseTests"), 1);
            CHECK_EQ(count(s, "disputed"), 1);
        }
        {   // GW29: with requests on, one concern that says the tests are wrong and names the test file sends the tests back after the FIRST failed attempt (without it: after two)
            SCENARIO("concern-disputes-tests");
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            LoopProcess withRequests = builtinProcess("standard");
            withRequests.decide.requests = true;
            Sim s = startSim(2, OffMachinePolicy::off, false, withRequests);
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            const std::string concern = "{\"schema\":\"exit-1\",\"outcome\":\"exited\",\"code\":3,\"result\":{\"concerns\":[{\"kind\":\"wrong\",\"text\":\"tests/e.test.mjs builds a RegExp that throws\"}]}}";
            drive(s, [&](const JobRecord& j) { return j.spec.role == "agent" && j.spec.item == "a" && j.spec.attempt == 1 ? Outcome{JobState::failed, concern} : ok; });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "reviseTests"), 1);
            CHECK_EQ(count(s, "disputed"), 1);
            CHECK_EQ(count(s, "retry"), 0);   // the first failure went to the tests, not to a retry
            const auto& raised = s.wfs.find("w-000001")->requests;   // the concern is closed once a draft of the item passes, not because its tests were written again
            CHECK(raised.size() == 1 && raised[0].status == "answered" && raised[0].answeredBy == "harness" && !raised[0].answer.contains("written again"));
        }
        {   // Tests written again after a dispute may be disputed once more, and no more than that
            SCENARIO("concern-disputes-rewritten-tests");
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            LoopProcess withRequests = builtinProcess("standard");
            withRequests.decide.requests = true;
            Sim s = startSim(2, OffMachinePolicy::off, false, withRequests);
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            const std::string concern = "{\"schema\":\"exit-1\",\"outcome\":\"exited\",\"code\":3,\"result\":{\"concerns\":[{\"kind\":\"wrong\",\"text\":\"tests/e.test.mjs builds a RegExp that throws\"}]}}";
            drive(s, [&](const JobRecord& j) { return j.spec.role == "agent" && j.spec.item == "a" && j.spec.attempt <= 3 ? Outcome{JobState::failed, concern} : ok; });
            CHECK_EQ(count(s, "reviseTests"), 2);
        }
        {   // A dispute gives a new brief, never a new life: at the node's lifetime what had passed stands, and no pass is started (calc-haiku-full-6)
            SCENARIO("disputed-at-its-lifetime");
            const Plan p = simPlan({{"a", "Work", "g", {"src/calc.js"}, {}, 1}, {"b", "Later", "g", {"src/ui.js"}, {"a"}, 1}});
            LoopProcess once = builtinProcess("standard");
            once.budget.leafPasses = 1;
            Sim s = startSim(2, OffMachinePolicy::off, false, once);
            for (const auto& id : s.run(s.step())) s.finishJob(id, JobState::succeeded);   // the planner
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            const auto pass = [&](int attempt, JobState judged) {   // the pass and its gate; the job of `b`, once started, stays running
                for (const char* role : {"agent", "gate"})
                    for (const auto& id : s.run(s.step()))
                        if (const JobRecord* j = s.job(id); j->spec.item == "a" && j->spec.role == role && j->spec.attempt == attempt)
                            s.finishJob(id, std::string_view{role} == "gate" ? judged : JobState::succeeded, std::string_view{role} == "gate" && judged == JobState::failed ? "{\"code\":1}" : "");
                s.run(s.step());
            };
            const auto dispute = [&](int attempt) { s.feed("workflowDecision", wfbody::decision("w-000001", "a", attempt, "disputed", "local", "{}")); };
            pass(1, JobState::succeeded);
            dispute(1);
            pass(2, JobState::failed);
            CHECK_EQ(count(s, "restored"), 1);
            dispute(2);
            const auto acts = s.step();
            CHECK(std::ranges::none_of(acts, [](const WorkflowAction& x) { return x.kind == WorkflowAction::Kind::startJob && x.job.item == "a"; }));
            s.run(acts);
            CHECK_EQ(count(s, "restored"), 2);
            CHECK(std::ranges::none_of(s.step(), [](const WorkflowAction& x) { return x.kind == WorkflowAction::Kind::startJob && x.job.item == "a"; }));
        }
        {   // A tester re-opened by a dispute has the attempts of a new brief: one that fails its gate is repaired, not given up for the disputed tests
            // (calc-haiku-full-4: its one pass fixed what was disputed and was refused for something else; the old tests came back, twice).
            SCENARIO("disputed-tests-are-repaired");
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js"}; a.deps = {"t"}; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            drive(s, [&](const JobRecord& j) {
                if (j.spec.role != "gate") return ok;
                if (j.spec.item == "t" && (j.spec.attempt == 1 || j.spec.attempt == 3)) return Outcome{JobState::failed, "{\"code\":1}"};   // spent before the dispute; the revision's first try
                return j.spec.item == "a" && j.spec.attempt == 1 ? Outcome{JobState::failed, "{\"code\":5}"} : ok;
            });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "disputed"), 1);
            CHECK_EQ(count(s, "restored") + count(s, "rearchitect"), 0);
            CHECK_EQ(count(s, "retry"), 2);
        }
        {   // agent exit 4 (the item is too big for one attempt): divided at once, and the whole division runs to the integration
            SCENARIO("oversize-divides");
            Plan base;
            base.task = "t"; base.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js", "src/f.js"}; a.deps = {"t"}; a.complexity = 3; a.gate = gate("tests/e.test.mjs");
            base.items = {t, a};
            const auto part = [&](const char* id, const char* file, std::vector<std::string> deps) {
                WorkItem w; w.id = id; w.title = id; w.goal = "g"; w.files = {file}; w.deps = std::move(deps); w.gate = gate("tests/f.test.mjs");
                return w;
            };
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", base));
            s.fragment.task = "frag";
            s.fragment.kit = "web/app@1";
            s.fragment.items = {part("tf", "tests/f.test.mjs", {}), part("x", "src/e.js", {"tf"}), part("y", "src/f.js", {"x"})};
            drive(s, [&](const JobRecord& j) { return j.spec.role == "agent" && j.spec.item == "a" && j.spec.attempt == 1 ? Outcome{JobState::failed, "{\"code\":4}"} : ok; });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "decompose"), 1);
            CHECK(s.wfs.find("w-000001")->plan->find("a.x") != nullptr);
        }
        {   // GW5: an engine failure mid-ladder (the agent exits 2: "engine call failed", a 502 or a dropped connection). Today it is an ordinary failed attempt: the ladder retries
            // and spends an attempt on it. A pause-and-resume for engine trouble (the I class, GW13) would change this: then the attempt count must not grow. Pinned as it is.
            SCENARIO("engine-failure-mid-ladder");
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(s, [&](const JobRecord& j) { return j.spec.role == "agent" && j.spec.attempt == 1 ? Outcome{JobState::failed, "{\"code\":2}"} : ok; });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "retry"), 1);
            CHECK_EQ(count(s, "rearchitect"), 0);
        }
        {   // gate exit 6 (an interface gap): the next scope up at once, the card is rewritten, then the attempt passes
            SCENARIO("interface-gap-rearchitects");
            Sim s = startSim(2, OffMachinePolicy::off);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(s, [&](const JobRecord& j) { return j.spec.role == "gate" && j.spec.attempt <= 2 ? Outcome{JobState::failed, "{\"code\":6}"} : ok; });
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "rearchitect"), 1);
            CHECK_EQ(count(s, "retry"), 1);   // one plain retry with the names first
        }
        {   // the rewritten card is a CONTRACT REVISION (loop-core.md step 9): the rearchitect job wrote pass-N/contract.json, the engine asks the daemon to apply it
            // (`reviseContract`) before the next attempt, and the node's revision rises. With no contract.json (the scenario above) nothing is revised.
            SCENARIO("interface-gap-revises-contract");
            const auto sandbox = makeTempDir("gap-revises-contract");
            Sim s;
            s.settings.offMachine.policy = OffMachinePolicy::off;
            WorkflowSpec spec;
            spec.task = "t"; spec.sandboxDir = sandbox.generic_string(); spec.maxLocalAttempts = 2;
            s.submit(spec);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            ContractChange change;
            change.node = "a"; change.pass = 3; change.decision = "revised"; change.answer = "the interface moved";
            change.changes["card.contract"].values = {"the revised contract"};
            recorded::put(sandbox / "nodes" / "a" / "pass-3" / "contract.json", toJson(change));
            drive(s, [&](const JobRecord& j) { return j.spec.role == "gate" && j.spec.attempt <= 2 ? Outcome{JobState::failed, "{\"code\":6}"} : ok; });
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.state == WorkflowState::succeeded);
            CHECK_EQ(count(s, "rearchitect"), 1);
            CHECK(wf.plan && wf.plan->find("a") && wf.plan->find("a")->rev == 2 && wf.plan->find("a")->card.contract == "the revised contract");
            std::filesystem::remove_all(sandbox);
        }
    }
    {   // Row 14: a workflow that fails names the item that failed FIRST, and lists what failed after it. (The loop used to keep whichever failing item it reached
        // LAST in plan order: with a and c both failing it named c, and once blamed a part that had never been attempted.)
        SCENARIO("first-cause-attribution");
        Plan p;
        p.task = "t"; p.kit = "web/app@1";
        WorkItem a; a.id = "a"; a.title = "A"; a.goal = "g"; a.files = {"src/calc.js"}; a.gate.tests = {"tests/eval.test.mjs"};
        WorkItem c; c.id = "c"; c.title = "C"; c.goal = "g"; c.files = {"style.css"}; c.gate = a.gate;
        p.items = {a, c};
        Sim s = startSim(1, OffMachinePolicy::off);
        s.feed("workflowPlanned", wfbody::planned("w-000001", p));
        for (int guard = 0; guard < 80 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
            const auto acts = s.step();
            for (const auto& id : s.run(acts)) s.finishJob(id, s.job(id)->spec.role == "gate" ? JobState::failed : JobState::succeeded);
        }
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK(wf.state == WorkflowState::failed);
        CHECK_EQ(firstCause(wf), std::string("a"));
        CHECK(laterFailures(wf) == std::vector<std::string>{"c"});
        CHECK(wf.note.find("item 'a' failed after the policy ran out of options (it failed first; later failures: 'c')") != std::string::npos);
        CHECK(firstCause(WorkflowRecord{}).empty());
        CHECK(wf.note.find("integration cannot return to planning") == std::string::npos);  // only an integrator's failure says it
    }
    {   // GW8: a ledger row remembers that its engine sent prompts off the machine, and the engine's totals say so. The ledger's one record is the
        // workflow store's `bench` layer (`readStoreLedger`); there is no ledger file to append to or read.
        const std::filesystem::path wfStore = std::filesystem::temp_directory_path() / "sub0squad-store-ledger-test";
        std::filesystem::remove_all(wfStore);
        LedgerRecord near_, far_;
        near_.workflow = far_.workflow = "w-000001"; near_.role = far_.role = "agent"; near_.engine = "local"; far_.engine = "hosted"; far_.offMachine = true; far_.voided = true; far_.tokensIn = 20;
        // What a priced engine's calls used survives the ledger, and its totals take every role's jobs (a reviewer's calls cost as a worker's do).
        LedgerRecord review;
        review.workflow = "w-000001"; review.role = "review"; review.engine = "hosted"; review.tokensIn = 900; review.tokensCached = 600; review.tokensCacheWrite = 200;
        review.costUsd = 0.25; review.calls = 3; review.cutOff = 1; review.refused = 1; review.replayed = 2;
        {
            RunStoreWriter w(RunStoreWriter::segmentPath(wfStore, "ledger"), "w-000001", "daemon-ledger");
            int n = 0;
            for (const LedgerRecord* r : {&near_, &far_, &review}) {
                sub0canvas::ItemInput in;
                const std::string job = "j-" + std::to_string(++n);
                in.item = {"bench", 0, "ledger", job, "succeeded", {}, "ledger/" + job + "/r1"};
                in.data = toJson(*r);
                CHECK(w.putItem("bench", "daemon-ledger", in).has_value());
            }
        }
        const auto back = readStoreLedger(wfStore);
        CHECK(back.size() == 3 && back[2].tokensCacheWrite == 200 && back[2].costUsd == 0.25 && back[2].replayed == 2 && back[2].refused == 1);
        const LedgerSummary sum = summarise(back, "w-000001");
        CHECK(sum.byEngine.count("local") && !sum.byEngine.at("local").offMachine);
        CHECK(sum.byEngine.count("hosted") && sum.byEngine.at("hosted").offMachine);
        CHECK_EQ(sum.byEngine.at("hosted").attempts, 0);
        CHECK_EQ(sum.byEngine.at("hosted").voidedAttempts, 1);
        const EngineTotals& priced = sum.byEngine.at("hosted");
        CHECK_EQ(priced.tokensCached, 600.0);
        CHECK_EQ(priced.costUsd, 0.25);
        CHECK_EQ(priced.calls, 3.0);
        CHECK_EQ(priced.cutOff, 1.0);
        CHECK_EQ(priced.tokensIn, 20.0);   // worker tokens only, as before
        std::filesystem::remove_all(wfStore);
    }
    {   // GW26 item 6: when the integrator is what failed, the note says integration cannot go back to planning in this process
        SCENARIO("integration-fails-for-good");
        Plan p; p.task = "v"; p.kit = "web/app@1";
        auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 1; return g; };
        WorkItem t; t.id = "t"; t.files = {"tests/t.test.mjs"}; t.gate = gate("tests/t.test.mjs");
        WorkItem d1; d1.id = "d1"; d1.files = {"src/a.js"}; d1.deps = {"t"}; d1.gate = gate("tests/t.test.mjs");
        WorkItem co; co.id = "co"; co.deps = {"d1"}; co.gate = gate("tests/t.test.mjs");
        p.items = {t, d1, co};
        Sim s = startSim();
        s.run(s.step());
        s.finishJob("j-000001", JobState::succeeded);
        s.feed("workflowPlanned", wfbody::planned("w-000001", p));
        for (int guard = 0; guard < 80 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
            const auto acts = s.step();
            for (const auto& id : s.run(acts)) {
                const auto* j = s.job(id);
                s.finishJob(id, j->spec.role == "gate" && j->spec.item == "co" ? JobState::failed : JobState::succeeded);
            }
        }
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        CHECK(wf.state == WorkflowState::failed);
        CHECK(wf.note.find("integration cannot return to planning in this process") != std::string::npos);
    }
    { // The manager solves before anyone is asked: a spent ladder applies strategies in order (think, then a stronger engine when configured), each once;
        SCENARIO("manager-strategies");
      // only then does the item fail (or, with --ask, go to the owner). The stronger engine is what the next attempt's job is built with.
        for (const bool withFallback : {false, true}) {
            Sim s;
            s.settings.offMachine.policy = OffMachinePolicy::off;
            WorkflowSpec spec;
            spec.task = "t"; spec.sandboxDir = "/sb"; spec.maxLocalAttempts = 1; spec.agent = "llm";
            spec.engines = {"small=http://127.0.0.1:8091/v1,model=m,slots=2", "big=http://127.0.0.1:8092/v1,model=m,slots=2"};
            if (withFallback) {
                auto& rungs = spec.ladder.emplace().roles["default"];
                rungs.emplace_back().candidates = {"small"};
                rungs.back().maxTaskAttempts = 10;   // more than the decision ladder spends: only the `engine` strategy climbs to `big`
                rungs.emplace_back().candidates = {"big"};
                rungs.back().level = 1;
                rungs.front().name = "small";
                rungs.back().name = "big";
            }
            s.submit(spec);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            std::vector<std::string> strategies, engineOfAgent;
            for (int guard = 0; guard < 40 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto acts = s.step();
                for (const auto& a : acts) {
                    if (a.kind == WorkflowAction::Kind::setStrategy) strategies.push_back(a.note);
                    if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "agent") {
                        std::string eng;
                        for (std::size_t k = 0; k + 1 < a.job.argv.size(); ++k) if (a.job.argv[k] == "--engine") eng = a.job.argv[k + 1].substr(0, a.job.argv[k + 1].find('='));
                        engineOfAgent.push_back(eng);
                    }
                }
                for (const auto& id : s.run(acts)) s.finishJob(id, s.job(id)->spec.role == "rearchitect" || s.job(id)->spec.role == "decompose" ? JobState::succeeded : JobState::failed);
            }
            CHECK(strategies.size() == (withFallback ? 2u : 1u));
            CHECK(!strategies.empty() && strategies[0] == "think");
            if (withFallback) CHECK(strategies.size() == 2 && strategies[1] == "engine" && engineOfAgent.back() == "big" && engineOfAgent.front() == "small");
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);   // after the strategies, a failed item fails the workflow (no --ask)
            CHECK(s.wfs.find("w-000001")->requests.empty());                  // and nothing was ever put to the owner
        }
    }
    // ---- every flow is two-way (docs/sessions/unified-workflow.md 3.9): the games case of a real run (tests/data/games-pushback) ----
    {
        std::ifstream planIn(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "games-pushback" / "plan.json"), askIn(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "games-pushback" / "request.txt");
        std::stringstream planText, askText;
        planText << planIn.rdbuf();
        askText << askIn.rdbuf();
        const auto games = Plan::fromJson(planText.str());
        CHECK(games.has_value());
        std::string reply = askText.str();
        const auto raised = takeConcerns(reply);
        CHECK(raised.size() == 1 && raised[0].kind == "missing");
        const std::string asked = "{\"schema\":\"exit-1\",\"outcome\":\"exited\",\"code\":3,\"result\":" + concernsResult(raised) + "}";
        const std::string included = "{\"schema\":\"exit-1\",\"outcome\":\"exited\",\"code\":0,\"result\":{\"decision\":\"included\",\"answer\":\"createPong also returns getBall()\"}}";
        LoopProcess twoWay = builtinProcess("standard");
        twoWay.decide.requests = true;
        const auto begin = [&](const LoopProcess& process) {
            Sim s = startSim(2, OffMachinePolicy::stub, false, process);
            s.feed("workflowPlanned", wfbody::planned("w-000001", *games));
            return s;
        };
        const auto has = [](const std::vector<WorkflowAction>& acts, WorkflowAction::Kind k) {
            return std::any_of(acts.begin(), acts.end(), [k](const WorkflowAction& a) { return a.kind == k; });
        };
        if (games && raised.size() == 1) {
            {   // Off (the default): the request lands in the journal and nothing else changes; the ladder spends an attempt as before.
                SCENARIO("two-way-off");
                CHECK(!builtinProcess("standard").decide.requests);
                Sim s = begin(builtinProcess("standard"));
                auto ids = s.run(s.step());
                s.finishJob(ids[0], JobState::failed, asked);
                const auto acts = s.step();
                CHECK(acts.size() == 2 && acts[0].decisionAction == "retry" && acts[1].job.role == "agent");
                CHECK(s.wfs.find("w-000001")->requests.empty());
            }
            {   // GW25: with requests on, a developer's concern goes to the planner like a tester's request (an answer job, no rung spent). Once the answers are used up (two), the
                // same concern is put in the inbox as a non-blocking proposal, once per attempt, and the ladder goes on.
                SCENARIO("developer-concern-answered");
                Sim s = startSim(2, OffMachinePolicy::stub, false, twoWay);
                s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
                int questions = 0, proposals = 0, answers = 0;
                for (int guard = 0; guard < 60 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                    const auto acts = s.step();
                    for (const auto& a : acts) {
                        if (a.kind == WorkflowAction::Kind::raiseRequest && a.request.kind == "question") ++questions;
                        if (a.kind == WorkflowAction::Kind::raiseRequest && a.request.kind == "proposal") ++proposals;
                        if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "answer") ++answers;
                    }
                    for (const auto& id : s.run(acts)) {
                        const auto* j = s.job(id);
                        s.finishJob(id, j->spec.role == "agent" ? JobState::failed : JobState::succeeded, j->spec.role == "agent" ? asked : std::string{});
                    }
                }
                CHECK_EQ(questions, 2);   // the bound: two answers per item
                CHECK_EQ(answers, 2);
                CHECK(proposals >= 1);    // the third concern is a proposal
            }
            {   // On: the tester's request goes to the planner; its answer reaches the tester's next attempt; neither spends a rung.
                SCENARIO("two-way-answered");
                Sim s = begin(twoWay);
                auto ids = s.run(s.step());
                s.finishJob(ids[0], JobState::failed, asked);
                auto acts = s.step();
                CHECK(acts.size() == 3 && acts[0].decisionAction == "request");
                CHECK(acts.size() == 3 && acts[1].kind == WorkflowAction::Kind::raiseRequest && acts[1].request.from == "test-games" && !acts[1].request.blocking);
                CHECK(acts.size() == 3 && acts[1].request.detail.find("getBall()") != std::string::npos);
                CHECK(acts.size() == 3 && acts[2].job.role == "answer" && acts[2].job.attempt == 2);
                ids = s.run(acts);
                CHECK(s.step().empty());                                                      // the part waits; nothing is spent while it does
                s.finishJob(ids[0], JobState::succeeded, included);
                acts = s.step();
                CHECK(acts.size() == 2 && acts[0].kind == WorkflowAction::Kind::answerRequest && acts[0].request.id == "r-1");
                CHECK(acts.size() == 2 && acts[0].request.answer.find("getBall()") != std::string::npos);
                CHECK(acts.size() == 2 && acts[1].job.role == "agent" && acts[1].job.attempt == 3);
                ids = s.run(acts);
                const auto* wf = s.wfs.find("w-000001");
                CHECK(wf->requests.size() == 1 && wf->requests[0].status == "answered" && wf->requests[0].answeredBy == "planner");
                s.finishJob(ids[0], JobState::failed);
                acts = s.step();
                CHECK(!acts.empty() && acts[0].decisionAction == "retry");                     // the asking attempt cost nothing: this is the first failure of two
            }
            {   // The planner cannot answer: the ladder goes on as if nothing was asked, and the run is never a clean pass.
                SCENARIO("two-way-unanswered");
                Sim s = begin(twoWay);
                auto ids = s.run(s.step());
                s.finishJob(ids[0], JobState::failed, asked);
                ids = s.run(s.step());
                s.finishJob(ids[0], JobState::failed);                                        // the answer job fails
                auto acts = s.step();
                CHECK(!acts.empty() && acts[0].decisionAction == "retry");
                CHECK(!has(acts, WorkflowAction::Kind::answerRequest));
                for (int guard = 0; guard < 30 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                    for (const auto& id : s.run(acts)) s.finishJob(id, JobState::succeeded);
                    acts = s.step();
                    if (has(acts, WorkflowAction::Kind::finish)) { s.run(acts); break; }
                }
                const auto* wf = s.wfs.find("w-000001");
                CHECK(wf->state == WorkflowState::succeeded);
                CHECK(wf->note.find("unanswered") != std::string::npos && wf->note.find("r-1") != std::string::npos);
                CHECK(wf->requests.size() == 1 && wf->requests[0].answeredBy == "harness" && wf->requests[0].answer.contains("without an answer"));   // settled by the acceptance
                CHECK(answersGivenTo(*wf, wf->requests[0].from).empty());                     // which is no answer of the planner's
            }
            {   // Bounded: after two requests from one part, the next goes to the ladder.
                SCENARIO("two-way-bounded");
                Sim s = begin(twoWay);
                auto ids = s.run(s.step());
                int answers = 0;
                std::vector<WorkflowAction> acts;
                for (int round = 0; round < 3; ++round) {
                    s.finishJob(ids[0], JobState::failed, asked);
                    acts = s.step();
                    if (acts.empty() || acts[0].decisionAction != "request") break;
                    ids = s.run(acts);
                    ++answers;
                    s.finishJob(ids[0], JobState::succeeded, included);
                    ids = s.run(s.step());
                }
                CHECK_EQ(answers, 2);
                CHECK(!acts.empty() && acts[0].decisionAction == "retry");
            }
        }
    }
    for (const std::string resolution : {"retry", "stop"}) {   // a blocking harness limitation holds the run until the owner accepts or rejects it
        if (resolution == "retry") SCENARIO("harness-limitation-accepted");
        else SCENARIO("harness-limitation-rejected");
        Sim s = startSim();
        auto plan = makePlan();
        plan.limitations = {{"3D driving game", "no rendering", "add a browser check", true}};
        const auto reread = sub0squad::Plan::fromJson(plan.toJson());
        CHECK(reread.has_value() && reread->limitations.size() == 1 && reread->limitations[0].blocking);
        s.feed("workflowPlanned", wfbody::planned("w-000001", plan));
        auto acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::raiseRequest && acts[0].request.blocking);
        if (acts.empty()) continue;
        auto request = acts[0].request;
        request.id = "r-1";
        s.feed("workflowRequestRaised", wfbody::requestRaised("w-000001", request));
        CHECK(answersGivenTo(*s.wfs.find("w-000001"), request.from).empty());   // open: nothing to pass on
        CHECK(s.step().empty());
        s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", "r-1", "answered", resolution, "user"));
        CHECK_EQ(answersGivenTo(*s.wfs.find("w-000001"), request.from), std::string{"- answered\n"});   // what a dispute carries to the owner of the disputed work
        CHECK(answersGivenTo(*s.wfs.find("w-000001"), "someone-else").empty());
        acts = s.step();
        if (resolution == "retry") CHECK(acts.size() == 2 && acts[0].job.role == "agent");
        else CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::finish && acts[0].finalState == WorkflowState::failed);
    }
    checkGoldens(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "actions", "engine");
    return finish();
}
