// The workflow engine as a pure function on the standard process: planning, dependency order, gates, retry, escalation, failure, cancel, the V's ascent,
// requests, governance, attribution, the manager's strategies.
#include "kit_run.hpp"
#include "sub0squad/fixtures.hpp"
#include "workflow_sim.hpp"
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
    {   // unrouted chat-completing roles take the planner's completion engine, never a command-line worker (adaptive repair needs the reviewer)
        WorkflowSpec spec;
        spec.engines = {"worker=/bin/true,kind=cli-adapter,model=m,ctx=4096,slots=1", "plan=http://127.0.0.1:1/v1,model=m,ctx=4096,slots=1"};
        spec.route["planner"] = "plan";
        for (const char* role : {"architect", "arbitrator", "reviewer"}) {
            const auto engine = spec.engineFor(role);
            CHECK(engine && engine->name == "plan");
        }
        CHECK(spec.engineFor("author") && spec.engineFor("author")->name == "worker");
    }
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    { // happy path: planner, dependency order, gates, integrator
        SCENARIO("happy-path");
        Sim s = startSim();
        auto a1 = s.step();
        CHECK(a1.size() == 1 && a1[0].kind == WorkflowAction::Kind::startJob && a1[0].job.role == "planner");
        CHECK(s.step().size() == a1.size());                                    // idempotent before the action is applied
        const auto planner = s.run(a1);
        CHECK(s.step().empty());                                                // waits while the planner is active
        s.finishJob(planner[0], JobState::succeeded);
        auto a2 = s.step();
        CHECK(a2.size() == 1 && a2[0].kind == WorkflowAction::Kind::loadPlan);
        s.feed("workflowPlanned", wfbody::planned("w-000001", makePlan()));
        auto a3 = s.step();                                                     // a and c start; b waits for a
        CHECK_EQ(a3.size(), 2u);
        const auto started = s.run(a3);
        CHECK(s.job(started[0])->spec.item == "a" && s.job(started[1])->spec.item == "c");
        s.finishJob(started[0], JobState::succeeded);                           // agent a done -> its gate starts
        auto a4 = s.step();
        CHECK(a4.size() == 1 && a4[0].job.role == "gate" && a4[0].job.item == "a");
        const auto gateA = s.run(a4);
        s.finishJob(gateA[0], JobState::succeeded);                             // a accepted -> b may start
        auto a5 = s.step();
        CHECK(a5.size() == 1 && a5[0].job.item == "b" && a5[0].job.role == "agent");
        const auto agentB = s.run(a5);
        s.finishJob(started[1], JobState::succeeded);
        s.finishJob(agentB[0], JobState::succeeded);
        for (const auto& id : s.run(s.step())) s.finishJob(id, JobState::succeeded);   // gates for b and c
        auto a6 = s.step();
        CHECK(a6.size() == 1 && a6[0].job.role == "integrator");
        const auto integ = s.run(a6);
        s.finishJob(integ[0], JobState::succeeded);
        auto a7 = s.step();
        CHECK(a7.size() == 1 && a7[0].kind == WorkflowAction::Kind::finish && a7[0].finalState == WorkflowState::succeeded);
    }
    { // the ladder for a small item (one file, complexity 1, no tester): retry, rearchitect (a dedicated job), then escalate once
        SCENARIO("ladder-small-item");
        Sim s = startSim(2, OffMachinePolicy::stub);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto ids = s.run(s.step());                                              // agent a attempt 1 local
        s.finishJob(ids[0], JobState::succeeded);
        ids = s.run(s.step());                                                   // gate 1
        s.finishJob(ids[0], JobState::failed);
        auto acts = s.step();                                                    // decision retry + agent attempt 2 local
        CHECK(acts.size() == 2 && acts[0].decisionAction == "retry" && acts[1].job.attempt == 2 && acts[1].job.tier == "local");
        ids = s.run(acts);
        s.finishJob(ids[0], JobState::failed);                                   // agent 2 fails outright
        acts = s.step();                                                         // not splittable, no tester dependency: rearchitect
        CHECK(acts.size() == 2 && acts[0].decisionAction == "rearchitect" && acts[1].job.role == "rearchitect" && acts[1].job.attempt == 3);
        ids = s.run(acts);
        s.finishJob(ids[0], JobState::succeeded);                                // the rewritten card is ready: a new local attempt follows
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].job.role == "agent" && acts[0].job.attempt == 4 && acts[0].job.tier == "local");
        ids = s.run(acts);
        s.finishJob(ids[0], JobState::failed);
        acts = s.step();                                                         // every local rung tried: escalate once
        CHECK(acts.size() == 2 && acts[0].decisionAction == "escalate" && acts[1].job.tier == "frontier-stub" && acts[1].job.attempt == 5);
        CHECK(acts[0].decisionJson.find("every local rung was tried") != std::string::npos);
        ids = s.run(acts);
        s.finishJob(ids[0], JobState::succeeded);
        ids = s.run(s.step());
        CHECK(s.job(ids[0])->spec.role == "gate" && s.job(ids[0])->spec.tier == "frontier-stub");
        s.finishJob(ids[0], JobState::succeeded);
        const auto st = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK(st.size() == 1 && st[0].status == "accepted" && st[0].attempts == 5 && st[0].tier == "frontier-stub");
        // Backbone phase 2: the same nodes as the `orchestration` layer + `runs` item + file anchors + links, derived from the same records.
        const auto layer = sub0squad::orchestrationItems(*s.wfs.find("w-000001"), s.jobs);
        CHECK_EQ(layer.size(), st.size());
        CHECK(layer.size() == 1 && layer[0].key == "a" && layer[0].kind == "accepted" && layer[0].layer == "orchestration");
        CHECK(!layer[0].anchors.empty() && !layer[0].anchors[0].path.empty());
        CHECK(layer[0].detail.find("attempts 5") != std::string::npos && layer[0].detail.find("tier frontier-stub") != std::string::npos);
        const auto file = std::filesystem::temp_directory_path() / "sub0squad-orchestration-test" / "orchestration.ndjson";
        std::filesystem::remove_all(file.parent_path());
        const long writtenCount = sub0squad::writeOrchestrationLayer(file, *s.wfs.find("w-000001"), s.jobs, 42);
        CHECK(writtenCount >= 3L);   // runs + orchestration + partOf link
        // Asked again with nothing changed, nothing is appended (a viewer following it must not see noise on every status poll).
        const auto stamp = std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
        std::filesystem::last_write_time(file, stamp);
        CHECK_EQ(sub0squad::writeOrchestrationLayer(file, *s.wfs.find("w-000001"), s.jobs, 42), writtenCount);
        CHECK(std::filesystem::last_write_time(file) < std::filesystem::file_time_type::clock::now() - std::chrono::minutes(30));   // still the hour-old stamp
        // The consumer half agrees with the producer: what is read back through a Store is what was derived.
        const auto readBack = sub0squad::readOrchestrationLayer(file);
        CHECK_EQ(readBack.size(), layer.size());
        CHECK(readBack.size() == 1 && readBack[0].key == layer[0].key && readBack[0].kind == layer[0].kind && readBack[0].title == layer[0].title && readBack[0].detail == layer[0].detail);
        CHECK(sub0squad::readOrchestrationLayer(file.parent_path() / "missing.ndjson").empty());
        {
            const auto loaded = sub0squad::loadRunStore(file.parent_path());
            const auto* node = loaded.store.state().find("a");
            CHECK(node != nullptr && node->data.find("\"lastJournalSeq\":42") != std::string::npos);
            CHECK(loaded.store.state().find("w-000001") != nullptr);
            bool hasPartOf = false;
            if (node) for (const auto& lk : node->links) if (lk.kind == "partOf" && lk.key == "w-000001") hasPartOf = true;
            CHECK(hasPartOf);
        }
        std::filesystem::remove_all(file.parent_path());
    }
    { // frontier off: the ladder still runs locally, then fails; no frontier job is ever created
        SCENARIO("frontier-off");
        Sim s = startSim(2, OffMachinePolicy::off);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        bool sawFrontier = false, sawFail = false;
        for (int guard = 0; guard < 12 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
            const auto acts = s.step();
            for (const auto& a : acts) {
                if (a.kind == WorkflowAction::Kind::startJob && a.job.tier == "frontier-stub") sawFrontier = true;
                if (a.kind == WorkflowAction::Kind::recordDecision && a.decisionAction == "fail") sawFail = true;
            }
            for (const auto& id : s.run(acts)) s.finishJob(id, s.job(id)->spec.role == "rearchitect" ? JobState::succeeded : JobState::failed);
        }
        CHECK(sawFail && !sawFrontier);
        CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
    }
    { // divide and conquer: after the local attempts the model decides the division; the parts join the plan and the item stays as their coordinator
        SCENARIO("divide-and-conquer");
        const auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 1; return g; };
        Plan base;
        base.task = "t";
        base.kit = "web/app@1";
        WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
        WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js", "src/f.js"}; a.deps = {"t"}; a.complexity = 3; a.gate = gate("tests/e.test.mjs");
        WorkItem z; z.id = "z"; z.title = "After"; z.goal = "g"; z.files = {"src/g.js"}; z.deps = {"a"}; z.gate = gate("tests/e.test.mjs");
        base.items = {t, a, z};
        const auto part = [&](const char* id, const char* file, std::vector<std::string> deps) {
            WorkItem w; w.id = id; w.title = id; w.goal = "g"; w.files = {file}; w.deps = std::move(deps); w.gate = gate("tests/f.test.mjs");
            return w;
        };
        Sim s = startSim(2, OffMachinePolicy::stub);
        s.feed("workflowPlanned", wfbody::planned("w-000001", base));
        s.fragment.task = "frag";
        s.fragment.kit = "web/app@1";
        s.fragment.items = {part("tf", "tests/f.test.mjs", {}), part("x", "src/e.js", {"tf"}), part("y", "src/f.js", {"x"})};
        // tester t accepted at once
        auto ids = s.run(s.step());
        s.finishJob(ids[0], JobState::succeeded);
        ids = s.run(s.step());
        s.finishJob(ids[0], JobState::succeeded);
        // a: two failed attempts
        ids = s.run(s.step());
        CHECK(s.job(ids[0])->spec.item == "a");
        s.finishJob(ids[0], JobState::failed);
        ids = s.run(s.step());                                                   // retry
        s.finishJob(ids[0], JobState::failed);
        auto acts = s.step();                                                    // the first rung: decompose
        CHECK(acts.size() == 2 && acts[0].decisionAction == "decompose" && acts[1].job.role == "decompose" && acts[1].job.attempt == 3);
        ids = s.run(acts);
        s.finishJob(ids[0], JobState::succeeded);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::amendPlan);
        s.run(acts);                                                             // the daemon merges the fragment
        const Plan& merged = *s.wfs.find("w-000001")->plan;
        CHECK(merged.find("a") && workOf(*merged.find("a")) == Work::compose && merged.find("a.tf") && merged.find("a.x") && merged.find("a.y"));
        CHECK(merged.find("a.tf")->deps == std::vector<std::string>{"t"});       // roots inherit the parent's dependencies
        CHECK(merged.find("a.y")->deps == std::vector<std::string>{"a.x"});
        CHECK(merged.find("a")->deps == std::vector<std::string>{"a.y"});        // the coordinator waits for the leaves
        CHECK(merged.find("z")->deps == std::vector<std::string>{"a"});          // dependants still wait for the item, now its integration
        acts = s.step();                                                         // the first part starts at once
        CHECK(acts.size() == 1 && acts[0].job.item == "a.tf" && acts[0].job.role == "agent" && acts[0].job.attempt == 1);
        // an invalid division is rejected, counts as a failed attempt, and the ladder moves on: send back to the producer
        Sim r = startSim(2, OffMachinePolicy::stub);
        r.feed("workflowPlanned", wfbody::planned("w-000001", base));
        r.fragment.task = "frag";
        r.fragment.kit = "web/app@1";
        r.fragment.items = {part("tf", "tests/f.test.mjs", {}), part("x", "src/e.js", {"tf"}), part("y", "src/h.js", {"x"})};  // does not cover src/f.js
        ids = r.run(r.step()); r.finishJob(ids[0], JobState::succeeded);
        ids = r.run(r.step()); r.finishJob(ids[0], JobState::succeeded);
        for (int i = 0; i < 2; ++i) { ids = r.run(r.step()); r.finishJob(ids[0], JobState::failed); }
        ids = r.run(r.step());                                                   // decompose job
        r.finishJob(ids[0], JobState::succeeded);
        r.run(r.step());                                                         // amendPlan -> rejected
        CHECK(r.wfs.find("w-000001")->rejectedAmends.count("a#3") == 1);
        acts = r.step();                                                         // rejected division = failed attempt 3: reviseTests
        CHECK(acts.size() >= 2 && acts[0].decisionAction == "reviseTests");
        bool dispute = false;
        for (const auto& act : acts) if (act.kind == WorkflowAction::Kind::writeDispute && act.item == "t" && act.fromItem == "a") dispute = true;
        CHECK(dispute);
        r.run(acts);
        // the tester item t is re-run (no longer accepted), then a continues with a fresh attempt
        acts = r.step();
        CHECK(acts.size() == 1 && acts[0].job.item == "t" && acts[0].job.role == "agent" && acts[0].job.attempt == 2);
        ids = r.run(acts); r.finishJob(ids[0], JobState::succeeded);
        ids = r.run(r.step()); CHECK(r.job(ids[0])->spec.role == "gate" && r.job(ids[0])->spec.item == "t"); r.finishJob(ids[0], JobState::succeeded);
        acts = r.step();
        CHECK(acts.size() == 1 && acts[0].job.item == "a" && acts[0].job.role == "agent" && acts[0].job.attempt == 4 && acts[0].job.tier == "local");
    }
    { // cancel: active jobs are cancelled, then the workflow finishes cancelled
        SCENARIO("cancel");
        Sim s = startSim();
        s.feed("workflowPlanned", wfbody::planned("w-000001", makePlan()));
        s.run(s.step());
        s.feed("workflowCancelRequested", wfbody::cancelRequested("w-000001"));
        auto acts = s.step();
        CHECK(!acts.empty() && acts[0].kind == WorkflowAction::Kind::cancelJob);
        s.run(acts);
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].finalState == WorkflowState::cancelled);
    }
    { // A job stopped by `down` (or `cancel JOB`) was not judged: it is run again as the same attempt, with no decision taken from it.
        SCENARIO("cancelled-job-keeps-its-attempt");
        Sim s = startSim();
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto ids = s.run(s.step());
        s.finishJob(ids[0], JobState::cancelled);
        const auto acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "agent" && acts[0].job.attempt == 1);
    }
    { // GW26 (10): cancelled while the integrator runs, the status says integration HAD started (a stage whose job exists is active, not waiting).
        SCENARIO("cancel-during-integration");
        Sim s = startSim(2, OffMachinePolicy::off, false);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        for (int guard = 0; guard < 20; ++guard) {
            const auto acts = s.step();
            bool integrating = false;
            for (const auto& a : acts) integrating = integrating || (a.kind == WorkflowAction::Kind::startJob && a.job.role == "integrator");
            const auto ids = s.run(acts);
            if (integrating) break;   // the integrator job now exists and is running
            for (const auto& id : ids) s.finishJob(id, JobState::succeeded);
        }
        s.feed("workflowCancelRequested", wfbody::cancelRequested("w-000001"));
        std::string stages;
        for (const auto& st : stageStatuses(*s.wfs.find("w-000001"), s.jobs)) stages += (stages.empty() ? "" : " ") + st.name + "=" + st.state;
        CHECK_EQ(stages, std::string("plan=done build=done integrate=active"));   // the status says integration had started when the cancel came
    }
    { // Row 45 through the engine: on the C++ platform a spent developer item gets a `sections` decision and its next attempt IS the fork executor.
        SCENARIO("sections-on-cpp");
        const auto sandbox = makeTempDir("sections-on-cpp");   // whether a file divides by sections is the kit's to say, read from the workflow's snapshot
        adoptKits(sandbox);
        Sim s;
        s.settings.offMachine.policy = OffMachinePolicy::off;
        WorkflowSpec spec;
        spec.task = "t"; spec.sandboxDir = sandbox.generic_string(); spec.maxLocalAttempts = 1; spec.agent = "llm"; spec.engines = {"e=http://127.0.0.1:9/v1"};
        s.submit(spec);
        Plan p = Plan::fromJson(findFixture("calculator-cpp")->plan).value();
        s.feed("workflowPlanned", wfbody::planned("w-000001", p));
        bool sawSections = false, sawDecompose = false, sawFork = false;
        int sectionsAttempt = 0;
        for (int guard = 0; guard < 40 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
            const auto acts = s.step();
            for (const auto& a : acts) {
                if (a.kind == WorkflowAction::Kind::recordDecision && a.decisionAction == "sections") { sawSections = true; sectionsAttempt = a.attempt + 1; CHECK_EQ(a.item, std::string("dev-engine")); }
                if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "decompose") sawDecompose = true;
                if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "agent" && a.job.item == "dev-engine" && a.job.argv.size() > 1) {
                    if (static_cast<int>(a.job.attempt) == sectionsAttempt) { sawFork = true; CHECK_EQ(a.job.argv[1], std::string("llm-fork")); }
                    else if (a.job.attempt == 1) CHECK_EQ(a.job.argv[1], std::string("llm-agent"));
                }
            }
            // testers pass; developers' gates fail, so dev-engine climbs its ladder
            for (const auto& id : s.run(acts)) { const auto* j = s.job(id); s.finishJob(id, j->spec.item.rfind("test-", 0) == 0 || j->spec.role == "agent" || j->spec.role == "rearchitect" ? JobState::succeeded : JobState::failed); }
        }
        CHECK(sawSections && sawFork && !sawDecompose && sectionsAttempt > 1);
        removeTree(sandbox);
    }
    { // The planned process passes the run's --max-tokens to its planner, and 0 (no cap) when the run did not set one: the spec's own default is the budget
      // of a worker's attempt and must not become the planner's.
        for (const bool given : {true, false}) {
            Sim s;
            WorkflowSpec spec;
            spec.task = "t"; spec.sandboxDir = "/sb"; spec.agent = "llm"; spec.engines = {"e=http://127.0.0.1:9/v1"}; spec.process = builtinProcess("planned");
            if (given) { spec.maxTokens = 24000; spec.maxTokensGiven = true; }
            const auto back = WorkflowSpec::fromJson(spec.toJson());
            CHECK(back && back->maxTokensGiven == given);
            s.submit(spec);
            std::string cap = "none";
            for (const auto& a : advance(*s.wfs.find("w-000001"), s.jobs, s.settings))
                if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "planner")
                    for (std::size_t k = 0; k + 1 < a.job.argv.size(); ++k) if (a.job.argv[k] == "--max-tokens") cap = a.job.argv[k + 1];
            CHECK_EQ(cap, std::string(given ? "24000" : "0"));
        }
    }
    { // The V's ascent: a coordinator integrates its parts, a failed round is sent down to a part, the part is redone, the coordinator integrates again.
        SCENARIO("v-ascent");
        Plan p; p.task = "v"; p.kit = "web/app@1";
        auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 1; return g; };
        WorkItem t; t.id = "t"; t.files = {"tests/t.test.mjs"}; t.gate = gate("tests/t.test.mjs");
        WorkItem d1; d1.id = "d1"; d1.files = {"src/a.js"}; d1.deps = {"t"}; d1.gate = gate("tests/t.test.mjs");
        WorkItem d2; d2.id = "d2"; d2.files = {"src/b.js"}; d2.deps = {"t"}; d2.gate = gate("tests/t.test.mjs");
        WorkItem co; co.id = "co"; co.deps = {"d1", "d2"}; co.gate = gate("tests/t.test.mjs");
        p.items = {t, d1, d2, co};
        CHECK(Plan::fromJson(p.toJson()).has_value());                                                   // an integrator with parts and tests is a valid item
        Plan bad = p; bad.items[3].deps.clear();
        CHECK(!Plan::fromJson(bad.toJson()).has_value());                                                // but not without parts
        Sim s = startSim();
        s.run(s.step());
        s.finishJob("j-000001", JobState::succeeded);
        s.feed("workflowPlanned", wfbody::planned("w-000001", p));
        // drive every started job to success except the coordinator's first gate
        int coGates = 0, sendDowns = 0;
        bool finished = false;
        for (int round = 0; round < 40 && !finished; ++round) {
            const auto acts = s.step();
            for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::sendDown) ++sendDowns;
            const auto started = s.run(acts);
            for (const auto& id : started) {
                const auto* j = s.job(id);
                const bool isCoGate = j->spec.role == "gate" && j->spec.item == "co";
                if (isCoGate) ++coGates;
                s.finishJob(id, isCoGate && coGates == 1 ? JobState::failed : JobState::succeeded);
            }
            for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::finish) finished = true;
        }
        CHECK(finished);
        CHECK_EQ(coGates, 2);       // round 1 failed, round 2 passed
        CHECK_EQ(sendDowns, 1);     // exactly one send-down in between
        int d2Agents = 0;
        for (const auto& id : {"j-000002","j-000003","j-000004","j-000005","j-000006","j-000007","j-000008","j-000009","j-000010","j-000011","j-000012","j-000013","j-000014","j-000015"})
            if (const auto* j = s.job(id); j && j->spec.role == "agent" && j->spec.item == "d2") ++d2Agents;
        CHECK_EQ(d2Agents, 2);      // the part pointed at was redone
    }
    { // Requests: a blocking request holds only the nodes in its scope; answering releases them.
        SCENARIO("requests");
        Sim s = startSim();
        s.feed("workflowPlanned", wfbody::planned("w-000001", makePlan()));
        RequestRecord r; r.id = "r-1"; r.kind = "question"; r.from = "a"; r.title = "which rounding?"; r.blocking = true; r.scope = {"a"};
        s.feed("workflowRequestRaised", wfbody::requestRaised("w-000001", r));
        auto first = s.run(s.step());                       // a is held; c has nothing to wait for
        CHECK_EQ(first.size(), 1u);
        CHECK(s.job(first[0])->spec.item == "c");
        s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", "r-1", "round half up", "", "user"));
        const auto released = s.run(s.step());
        bool aStarted = false;
        for (const auto& id : released) if (s.job(id)->spec.item == "a") aStarted = true;
        CHECK(aStarted);
        CHECK(s.wfs.find("w-000001")->requests.size() == 1 && s.wfs.find("w-000001")->requests[0].status == "answered");
    }
    { // Governance on: an item the ladder cannot finish is deferred to the owner (a blocking request), not failed; the owner decides.
        SCENARIO("governance-defer");
        for (const char* resolution : {"retry", "stop"}) {
            Sim s = startSim(2, OffMachinePolicy::off, true);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            bool deferred = false, raised = false;
            for (int guard = 0; guard < 14 && !raised; ++guard) {
                const auto acts = s.step();
                for (const auto& a : acts) {
                    if (a.kind == WorkflowAction::Kind::recordDecision && a.decisionAction == "deferred") deferred = true;
                    if (a.kind == WorkflowAction::Kind::raiseRequest) raised = true;
                }
                for (const auto& id : s.run(acts)) s.finishJob(id, s.job(id)->spec.role == "rearchitect" ? JobState::succeeded : JobState::failed);
            }
            CHECK(deferred && raised);
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::running);       // not failed: waiting for the owner
            CHECK(s.step().empty() || s.step().front().kind != WorkflowAction::Kind::startJob);  // and nothing new starts meanwhile
            const auto& req = s.wfs.find("w-000001")->requests.at(0);
            CHECK(req.kind == "escalation" && req.blocking && req.scope.size() == 1 && req.scope[0] == "a");
            s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", req.id, "use a simpler approach", resolution, "user"));
            const auto acts = s.step();
            if (std::string_view{resolution} == "retry") { bool started = false; for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::startJob && a.job.role == "agent") started = true; CHECK(started); }
            else { bool failed = false; for (const auto& a : acts) if (a.kind == WorkflowAction::Kind::finish && a.finalState == WorkflowState::failed) failed = true; CHECK(failed); }
        }
    }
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
            std::filesystem::create_directories(sandbox / "nodes" / "a" / "pass-3");
            { std::ofstream(sandbox / "nodes" / "a" / "pass-3" / "contract.json") << toJson(change); }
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
    {   // GW8: a ledger row remembers that its engine sent prompts off the machine, and the engine's totals say so
        const std::filesystem::path file = std::filesystem::temp_directory_path() / "sub0squad-ledger-offmachine.ndjson";
        std::filesystem::remove(file);
        LedgerRecord near_, far_;
        near_.workflow = far_.workflow = "w-000001"; near_.role = far_.role = "agent"; near_.engine = "local"; far_.engine = "hosted"; far_.offMachine = true; far_.voided = true; far_.tokensIn = 20;
        CHECK(appendLedger(file, near_) && appendLedger(file, far_));
        const LedgerSummary sum = summarise(readLedger(file), "w-000001");
        CHECK(sum.byEngine.count("local") && !sum.byEngine.at("local").offMachine);
        CHECK(sum.byEngine.count("hosted") && sum.byEngine.at("hosted").offMachine);
        CHECK_EQ(sum.byEngine.at("hosted").attempts, 0);
        CHECK_EQ(sum.byEngine.at("hosted").voidedAttempts, 1);
        CHECK_EQ(sum.byEngine.at("hosted").tokensIn, 20.0);
        std::filesystem::remove(file);

        // Unified store bench ledger round-trip (`readStoreLedger`).
        const std::filesystem::path wfStore = std::filesystem::temp_directory_path() / "sub0squad-store-ledger-test";
        std::filesystem::remove_all(wfStore);
        {
            RunStoreWriter w(RunStoreWriter::segmentPath(wfStore, "ledger"), "w-000001", "daemon-ledger");
            sub0canvas::ItemInput in1, in2;
            in1.item = {"bench", 0, "ledger", "j-1", "succeeded", {}, "ledger/j-1/r1"};
            in1.data = toJson(near_);
            in2.item = {"bench", 0, "ledger", "j-2", "succeeded", {}, "ledger/j-2/r1"};
            in2.data = toJson(far_);
            CHECK(w.putItem("bench", "daemon-ledger", in1).has_value() && w.putItem("bench", "daemon-ledger", in2).has_value());
        }
        const LedgerSummary storeSum = summarise(readStoreLedger(wfStore), "w-000001");
        CHECK(storeSum.byEngine.count("local") && !storeSum.byEngine.at("local").offMachine);
        CHECK(storeSum.byEngine.count("hosted") && storeSum.byEngine.at("hosted").offMachine);
        CHECK_EQ(storeSum.byEngine.at("hosted").voidedAttempts, 1);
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
        CHECK(s.step().empty());
        s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", "r-1", "answered", resolution, "user"));
        acts = s.step();
        if (resolution == "retry") CHECK(acts.size() == 2 && acts[0].job.role == "agent");
        else CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::finish && acts[0].finalState == WorkflowState::failed);
    }
    checkGoldens(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "actions", "engine");
    {   // Stage/node checkpointing: --stop-after pauses cleanly, workflowResumed continues, --start-from skips earlier stages, and node retry preserves accepted siblings
        WorkflowSpec spec;
        spec.task = "calculator-web";
        spec.sandboxDir = "/tmp/wf-checkpoint";
        spec.stopAfter = "plan";
        Sim s;
        s.feed("workflowSubmitted", wfbody::submitted("w-000001", spec));
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::finish && acts[0].finalState == WorkflowState::paused);
        s.feed("workflowFinished", wfbody::finished("w-000001", WorkflowState::paused, acts[0].note));
        CHECK(s.wfs.find("w-000001")->state == WorkflowState::paused);
        // Resume with no stopAfter -> proceeds to build
        s.feed("workflowResumed", wfbody::resumed("w-000001", "", "", {}));
        CHECK(s.wfs.find("w-000001")->state == WorkflowState::running);
        acts = s.step();
        CHECK(!acts.empty() && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "agent");

        // --start-from integrate skips plan and build stages directly to kit:integrate
        WorkflowSpec sfSpec;
        sfSpec.task = "calculator-web";
        sfSpec.sandboxDir = "/tmp/wf-startfrom";
        sfSpec.startFrom = "integrate";
        Sim s2;
        s2.feed("workflowSubmitted", wfbody::submitted("w-000001", sfSpec));
        s2.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto acts2 = s2.step();
        CHECK(!acts2.empty() && acts2[0].kind == WorkflowAction::Kind::startJob && acts2[0].job.tool == "kit-integrate");

        // Targeted node retry watermark ignores old jobs for retried node only
        Sim s3 = startSim(1, OffMachinePolicy::off);
        s3.feed("workflowPlanned", wfbody::planned("w-000001", makePlan()));
        for (int step = 0; step < 30 && s3.wfs.find("w-000001")->state == WorkflowState::running; ++step) {
            auto stepActs = s3.step();
            if (stepActs.empty()) break;
            for (const auto& a : stepActs) {
                if (a.kind == WorkflowAction::Kind::finish) s3.feed("workflowFinished", wfbody::finished("w-000001", a.finalState, a.note));
            }
            auto ids = s3.run(stepActs);
            for (const auto& jid : ids) {
                const JobRecord* jr = s3.jobs.find(jid);
                const bool failGate = jr && jr->spec.role == "gate" && jr->spec.item == "b";
                s3.finishJob(jid, failGate ? JobState::failed : JobState::succeeded, failGate ? "{\"code\":1}" : "");
            }
        }
        CHECK(s3.wfs.find("w-000001")->state == WorkflowState::failed);
        const std::string lastJobId = s3.jobs.jobs().back().id;
        s3.feed("workflowResumed", wfbody::resumed("w-000001", "", lastJobId, {"b"}));
        CHECK(s3.wfs.find("w-000001")->state == WorkflowState::running);
        const auto afterRetry = itemStatuses(*s3.wfs.find("w-000001"), s3.jobs);
        bool aAccepted = false, bPending = false;
        for (const auto& is : afterRetry) {
            if (is.id == "a" && is.status == "accepted") aAccepted = true;
            if (is.id == "b" && is.status == "pending") bPending = true;
        }
        CHECK(aAccepted && bPending);
    }
    { // A targeted retry forgets old attempts for scheduling but cannot replenish owner-approved hosted calls.
        Sim s;
        s.settings.offMachine = {OffMachinePolicy::ownerApprovedRun, {"cloud"}, {"public"}, 1, "w-000001"};
        WorkflowSpec spec;
        spec.task = "t"; spec.sandboxDir = "/tmp/wf-hosted-retry"; spec.agent = "llm"; spec.dataClass = "public";
        spec.engines = {"cloud=/bin/adapter,kind=cli-adapter,offmachine=1"};
        s.submit(spec);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto actions = s.step();
        CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::startJob && actions[0].job.reservesOffMachineCall);
        const auto first = s.run(actions);
        CHECK(first.size() == 1);
        s.finishJob(first[0], JobState::failed);
        s.feed("workflowFinished", wfbody::finished("w-000001", WorkflowState::failed, "test failure"));
        s.feed("workflowResumed", wfbody::resumed("w-000001", "", first[0], {"a"}));
        actions = s.step();
        CHECK(std::ranges::none_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::startJob; }));
        CHECK(std::ranges::any_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::finish && a.finalState == WorkflowState::paused; }));
        s.settings.offMachine.maxCalls = 2;
        actions = s.step();
        CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::startJob && actions[0].job.reservesOffMachineCall);
    }
    { // Single-profile workers also back off on infrastructure outages, retaining one logical pass.
        Sim s;
        EngineHealthStore health;
        s.settings.engineHealth = &health;
        s.settings.nowSec = 100.0;
        WorkflowSpec spec;
        spec.task = "t"; spec.sandboxDir = "/tmp/wf-provider-outage"; spec.agent = "llm";
        spec.maxLocalAttempts = 1;
        spec.engines = {"model=http://127.0.0.1:9/v1"};
        s.submit(spec);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto actions = s.step();
        CHECK(actions.size() == 1 && actions[0].job.attempt == 1);
        auto ids = s.run(actions);
        CHECK(ids.size() == 1);
        s.finishJob(ids[0], JobState::failed, R"({"code":1,"result":{"failureClass":"engine_unavailable"}})");
        health.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("model", FailureClass::engineUnavailable, "503")});
        s.settings.nowSec = 105.0;
        CHECK(!spec.resolveEngine("author", &health, s.settings.offMachine, s.settings.nowSec));
        actions = s.step();
        CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::startJob && actions[0].job.attempt == 1);
        ids = s.run(actions);
        CHECK(s.step().empty()); // one queued retry, regardless of how often the workflow is advanced
        s.finishJob(ids[0], JobState::failed, R"({"code":1,"result":{"failureClass":"engine_unavailable"}})");
        health.apply(JournalRecord{2, 116.0, "engine.fault", enginebody::fault("model", FailureClass::engineUnavailable, "503")});
        s.settings.nowSec = 120.0;
        auto status = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK_EQ(status[0].taskAttempts, 0);
        CHECK_EQ(status[0].voidedAttempts, 2);
        actions = s.step();
        CHECK(actions.size() == 1 && actions[0].job.attempt == 1);
        ids = s.run(actions);
        s.finishJob(ids[0], JobState::succeeded);
        health.apply(JournalRecord{3, 146.0, "engine.recovered", enginebody::recovered("model")});
        status = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK_EQ(status[0].taskAttempts, 1);
        CHECK_EQ(status[0].voidedAttempts, 2);
        actions = s.step();
        CHECK(actions.size() == 1 && actions[0].job.role == "gate" && actions[0].job.attempt == 1);
    }
    { // The state × verb table: every verb on every state, the refusals name what does act, and `resume` also re-opens a cancelled workflow.
        const WorkflowState states[] = {WorkflowState::running, WorkflowState::awaitingPlan, WorkflowState::paused, WorkflowState::succeeded, WorkflowState::failed, WorkflowState::cancelled};
        const WorkflowVerb verbs[] = {WorkflowVerb::pause, WorkflowVerb::resume, WorkflowVerb::retry, WorkflowVerb::cancel};
        for (const WorkflowState st : states) {
            for (const WorkflowVerb v : verbs) {
                const bool expected = v == WorkflowVerb::pause ? st == WorkflowState::running
                    : v == WorkflowVerb::resume ? (st == WorkflowState::paused || st == WorkflowState::cancelled)
                    : v == WorkflowVerb::retry ? (st != WorkflowState::running && st != WorkflowState::awaitingPlan)
                    : (st == WorkflowState::running || st == WorkflowState::awaitingPlan || st == WorkflowState::paused);
                CHECK_EQ(verbAllowed(st, v), expected);
                const std::string refusal = verbRefusal("w-000001", st, v);
                CHECK_EQ(refusal.empty(), expected);
                if (!expected) CHECK(refusal.find(toString(st)) != std::string::npos);
            }
            // No state is a dead end: something acts on it.
            CHECK(std::ranges::any_of(verbs, [&](WorkflowVerb v) { return verbAllowed(st, v); }));
        }
        CHECK(verbRefusal("w-000001", WorkflowState::succeeded, WorkflowVerb::resume).find("`project retry`") != std::string::npos);
    }
    { // A root step is retryable by node id: the watermark hides only the jobs of that step's role, so the step runs again and the others keep their jobs.
        Sim s = startSim();
        const WorkflowRecord& wf = *s.wfs.find("w-000001");
        std::string stepName;
        for (const auto& step : wf.spec.process.root) if (step.job.step == "planner") stepName = step.name;
        CHECK(!stepName.empty());
        auto acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "planner");
        const auto planner = s.run(acts);
        s.finishJob(planner[0], JobState::succeeded);
        CHECK(s.step().size() == 1 && s.step()[0].kind == WorkflowAction::Kind::loadPlan);   // the plan step is done: the next action loads its plan
        s.feed("workflowResumed", wfbody::resumed("w-000001", "", planner[0], {"root." + stepName}));
        acts = s.step();
        CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "planner");   // the retried step starts again
        // A node id that names no root step changes nothing for the root: it watermarks only its own item.
        Sim t = startSim();
        const auto first = t.run(t.step());
        t.finishJob(first[0], JobState::succeeded);
        t.feed("workflowResumed", wfbody::resumed("w-000001", "", first[0], {"root.no-such-step"}));
        CHECK(t.step().size() == 1 && t.step()[0].kind == WorkflowAction::Kind::loadPlan);
    }
    { // G1b: the report says how the workflow ended; stamping twice leaves one block; a failed run's deliverables say it was not delivered.
        FinishFacts f;
        f.id = "w-000001"; f.state = "failed"; f.note = "validation failed twice"; f.items = 234; f.accepted = 234; f.openBlocking = 0;
        f.failedChecks = {"**FAIL**: the page is static"};
        const std::string block = finishStatusBlock(f);
        CHECK(block.find("finished: failed") != std::string::npos && block.find("validation failed twice") != std::string::npos);
        CHECK(block.find("234 accepted of 234") != std::string::npos && block.find("the page is static") != std::string::npos);
        CHECK(block.find("not that it works") != std::string::npos);
        const std::string report = "# Project\n\nall items accepted\n";
        const std::string once = withFinishStatus(report, block);
        CHECK(once.starts_with("<!-- finish-status -->") && once.ends_with(report));
        f.state = "succeeded"; f.note = "all items accepted";
        const std::string twice = withFinishStatus(once, finishStatusBlock(f));
        CHECK(twice.find("finished: failed") == std::string::npos && twice.find("finished: succeeded") != std::string::npos && twice.ends_with(report));
        CHECK_EQ(twice.find("<!-- finish-status -->"), twice.rfind("<!-- finish-status -->"));
        CHECK(finishStatusBlock(f).find("not that it works") == std::string::npos);
        const std::string deliverables = R"({"schema":"deliverables-1","summary":"all 234 items accepted; 1764 tests pass","items":[]})";
        f.state = "failed"; f.note = "validation failed twice";
        const std::string stamped = deliverablesWithOutcome(deliverables, f);
        CHECK(stamped.find("NOT DELIVERED: workflow failed (validation failed twice) \xE2\x80\x96 all 234 items accepted") != std::string::npos);
        CHECK_EQ(deliverablesWithOutcome(stamped, f), stamped);   // stamping again changes nothing
        f.state = "succeeded";
        CHECK_EQ(deliverablesWithOutcome(stamped, f), deliverables);   // a later success removes the stamp
        f.state = "failed"; f.note = "a | b \xE2\x80\x96 c";   // a note with the old separator and the new one
        const std::string odd = deliverablesWithOutcome(deliverables, f);
        CHECK_EQ(deliverablesWithOutcome(odd, f), odd);
        f.state = "succeeded";
        CHECK_EQ(deliverablesWithOutcome(odd, f), deliverables);
        CHECK_EQ(deliverablesWithOutcome(R"({"summary":"broken\)", f), R"({"summary":"broken\)");   // a summary that is cut off is left alone, not thrown on
        {   // the validation report as the validator writes it, with the lines that used to break or mislead the parse
            const std::string vr = "# Validation\n\n## Round 1\n- Initial run: FAIL (10 tests, 2 failed)\n- Repaired on attempt 1\n\n## Final Chrome Drive Validation\n- **FAIL**:\n  - static page\n```\n# fail 2\ncheck x: FAIL\n#include <x>\n```\n#\n##\n# \n## Issues\n- **UNRESOLVED** after 3 repair attempt(s)\n";
            const auto checks = failingChecks(vr);
            CHECK_EQ(checks.size(), std::size_t{2});
            CHECK(checks.size() == 2 && checks[0] == "Final Chrome Drive Validation: **FAIL**:" && checks[1].starts_with("Issues: **UNRESOLVED** after 3"));
            CHECK(failingChecks("").empty());
        }
        {   // a body that begins with blank lines is kept as written
            const std::string body = "\n\n# Title\n";
            CHECK_EQ(withFinishStatus(withFinishStatus(body, finishStatusBlock(f)), ""), body);
        }
        f.note = "x\t\xE2\x80\x96 y"; f.state = "failed";
        const std::string tabbed = deliverablesWithOutcome(deliverables, f);
        CHECK_EQ(deliverablesWithOutcome(tabbed, f), tabbed);
        f.state = "failed"; f.hasBody = false;
        CHECK(finishStatusBlock(f).find("not that it works") == std::string::npos);   // a report with no body has no sections to caveat
        CHECK(withFinishStatus(withFinishStatus("body\n", finishStatusBlock(f)), "") == "body\n");   // clearing leaves the report as the delivery step wrote it
    }
    return finish();
}
