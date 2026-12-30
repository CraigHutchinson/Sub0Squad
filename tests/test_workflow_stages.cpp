// The workflow engine on processes other than the standard one: other parameters, other stages, the same engine (docs/architecture/process-design.md section 1).
#include "workflow_sim.hpp"
#include "sub0squad/runner.hpp"
#include <sstream>
#include <filesystem>
#include <fstream>
#include "sub0squad/briefing.hpp"
#include "sub0squad/canvas.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/edits.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/overseer.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/workflow.hpp"

int main()
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    {   // Processes other than the standard one: the SAME engine, different parameters, different behaviour (docs/architecture/process-design.md). The goldens above hold the
        // standard process to what the engine did before processes were data; these drive the others.
        using Outcome = std::pair<JobState, std::string>;
        const auto drive = [](Sim& s, const std::function<Outcome(const JobRecord&)>& outcome) {
            for (int guard = 0; guard < 120 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto acts = s.step();
                for (const auto& id : s.run(acts)) { const Outcome o = outcome(*s.job(id)); s.finishJob(id, o.first, o.second); }
            }
        };
        const auto count = [](Sim& s, const char* action) { int n = 0; for (const auto& d : s.wfs.find("w-000001")->decisions) if (d.action == action) ++n; return n; };
        const auto gate = [](const char* tests) { GateSpec g; g.tests = {tests}; g.minTests = 1; return g; };
        {
            auto process = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"lease-plan\",\"root\":[{\"name\":\"plan\",\"stage\":\"shape\",\"job\":{\"step\":\"planner\",\"tool\":\"llm-planner\",\"args\":[\"--engine\",\"${engine}\"]}}]}");
            CHECK(process.has_value());
            if (process) {
                Sim s;
                WorkflowSpec spec;
                spec.task = "t"; spec.sandboxDir = "/sb"; spec.agent = "llm";
                spec.engines = {"e=http://127.0.0.1:9/v1,slots=4"}; spec.process = *process;
                s.submit(spec);
                const auto acts = advance(*s.wfs.find("w-000001"), s.jobs, s.settings);
                CHECK(acts.size() == 1);
                if (!acts.empty()) {
                    CHECK(acts[0].job.leaseResource == "http://127.0.0.1:9/v1");
                    CHECK(acts[0].job.leaseCap == 4);
                }
            }
        }
        for (const char* carry : {"none", "localised"}) {   // the planner is passed the `findings` settings that are not at their default, and nothing else changes
            auto process = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"p\",\"root\":[{\"name\":\"plan\",\"stage\":\"shape\",\"job\":{\"step\":\"planner\",\"tool\":\"llm-planner\",\"args\":[\"--engine\",\"\"]}}]}");
            const bool asks = std::string{carry} == "localised";
            CHECK(process && process->set("findings.carry", carry).has_value() && process->set("context.ask", asks ? "all" : "current").has_value());
            if (!process) continue;
            Sim s;
            WorkflowSpec spec;
            spec.task = "t"; spec.sandboxDir = "/sb"; spec.agent = "llm";
            spec.engines = {"e=http://127.0.0.1:9/v1,slots=4"}; spec.process = *process;
            s.submit(spec);
            const auto acts = advance(*s.wfs.find("w-000001"), s.jobs, s.settings);
            const std::vector<std::string> argv = acts.empty() ? std::vector<std::string>{} : acts[0].job.argv;
            const auto at = std::ranges::find(argv, "--findings");
            CHECK(!argv.empty() && (std::string{carry} == "none" ? at == argv.end() : at != argv.end() && at + 1 != argv.end() && *(at + 1) == "carry=localised"));
            const auto context = std::ranges::find(argv, "--context");
            CHECK(asks ? context != argv.end() && context + 1 != argv.end() && *(context + 1) == "ask=all" : context == argv.end());
        }
        // A tester's item and a wide developer's item that depends on it: the plan on which the processes differ.
        const auto widePlan = [&] {
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem a; a.id = "a"; a.title = "Work"; a.goal = "g"; a.files = {"src/e.js", "src/f.js"}; a.deps = {"t"}; a.complexity = 3; a.gate = gate("tests/e.test.mjs");
            p.items = {t, a};
            return p;
        };
        // everything succeeds except the developer's gate and the decompose job: the ladder climbs until it is spent
        const auto stuck = [&](const JobRecord& j) { return (j.spec.role == "gate" && j.spec.item == "a") || j.spec.role == "decompose" ? Outcome{JobState::failed, ""} : Outcome{JobState::succeeded, ""}; };
        {   // the standard process divides a stuck wide item into modules; the sections process never does, and starts it as forked sections
            SCENARIO("process-standard-divides");
            Sim s = startSim(2, OffMachinePolicy::off, false, builtinProcess("standard"), true);
            s.feed("workflowPlanned", wfbody::planned("w-000001", widePlan()));
            drive(s, stuck);
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
            CHECK_GE(count(s, "decompose"), 1);
        }
        {
            SCENARIO("process-sections-never-divides");
            Sim s = startSim(2, OffMachinePolicy::off, false, builtinProcess("sections"), true);
            s.feed("workflowPlanned", wfbody::planned("w-000001", widePlan()));
            // t first (a canvas session), then a's FIRST attempt is already the fork executor
            auto acts = s.step();
            CHECK(acts.size() == 1 && acts[0].job.item == "t" && acts[0].job.argv[1] == "llm-agent");
            CHECK(std::find(acts[0].job.argv.begin(), acts[0].job.argv.end(), "canvas") != acts[0].job.argv.end());      // a tester's item runs on the canvas
            s = startSim(2, OffMachinePolicy::off, false, builtinProcess("sections"), true);
            s.feed("workflowPlanned", wfbody::planned("w-000001", widePlan()));
            bool devStartedAsFork = false;
            for (int guard = 0; guard < 120 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto step = s.step();
                for (const auto& a : step) if (a.kind == WorkflowAction::Kind::startJob && a.job.item == "a" && a.job.role == "agent" && a.job.attempt == 1) devStartedAsFork = a.job.argv[1] == "llm-fork";
                for (const auto& id : s.run(step)) { const Outcome o = stuck(*s.job(id)); s.finishJob(id, o.first, o.second); }
            }
            CHECK(devStartedAsFork);
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
            CHECK_EQ(count(s, "decompose"), 0);                                                                         // the rung does not exist in this process
        }
        {   // a process of one's own, by parameters alone: no escalation (the stub tier would otherwise be asked), no card rewrite, and its own wall times
            SCENARIO("process-custom-parameters");
            LoopProcess mine = withoutMoves(builtinProcess("standard"), {"escalate", "rearchitect", "interface-gap"});
            mine.name = "mine";
            CHECK(mine.set("wallSeconds.gate", "45").has_value() && mine.set("integrate.job.wallSeconds", "77").has_value() && mine.set("plan.job.wallSeconds", "33").has_value());
            Sim s = startSim(2, OffMachinePolicy::stub, false, mine);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            int gateWall = 0;
            bool sawFrontier = false;
            for (int guard = 0; guard < 40 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto step = s.step();
                for (const auto& a : step) if (a.kind == WorkflowAction::Kind::startJob) { if (a.job.role == "gate") gateWall = static_cast<int>(a.job.wallSeconds); if (a.job.tier == "frontier-stub") sawFrontier = true; }
                for (const auto& id : s.run(step)) s.finishJob(id, s.job(id)->spec.role == "gate" ? JobState::failed : JobState::succeeded);
            }
            CHECK_EQ(gateWall, 45);
            CHECK(!sawFrontier);
            CHECK_EQ(count(s, "escalate"), 0);
            CHECK_EQ(count(s, "rearchitect"), 0);
            CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
            // the standard process, same plan, same outcomes: it does climb (rearchitect, then the frontier tier)
            SCENARIO("process-custom-parameters-standard-contrast");
            Sim c = startSim(2, OffMachinePolicy::stub);
            c.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(c, [](const JobRecord& j) { return j.spec.role == "gate" && j.spec.tier != "frontier-stub" ? Outcome{JobState::failed, ""} : Outcome{JobState::succeeded, ""}; });
            CHECK_EQ(count(c, "rearchitect"), 1);
            CHECK_EQ(count(c, "escalate"), 1);
        }
        {   // the planner's wall time and retries, and the integration's wall time, come from the process
            SCENARIO("process-planner-and-integration");
            LoopProcess fast = builtinProcess("standard");
            fast.name = "fast";
            CHECK(fast.set("plan.job.wallSeconds", "33").has_value() && fast.set("plan.job.retries", "0").has_value() && fast.set("integrate.job.wallSeconds", "77").has_value());
            Sim s = startSim(2, OffMachinePolicy::off, false, fast);
            auto acts = s.step();
            CHECK(acts.size() == 1 && acts[0].job.role == "planner" && acts[0].job.wallSeconds == 33);
            const auto ids = s.run(acts);
            s.finishJob(ids[0], JobState::failed);
            acts = s.step();
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::finish && acts[0].finalState == WorkflowState::failed);   // no retry
            Sim d = startSim(2, OffMachinePolicy::off);
            acts = d.step();
            const auto dids = d.run(acts);
            d.finishJob(dids[0], JobState::failed);
            acts = d.step();
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "planner" && acts[0].job.wallSeconds == 60);   // the standard process retries once
            Sim e = startSim(2, OffMachinePolicy::off, false, fast);
            e.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(e, [](const JobRecord&) { return Outcome{JobState::succeeded, ""}; });
            CHECK(e.wfs.find("w-000001")->state == WorkflowState::succeeded);
            bool integrator = false;
            for (const auto& j : e.jobs.jobs()) if (j.spec.role == "integrator") { integrator = true; CHECK_EQ(j.spec.wallSeconds, static_cast<std::int64_t>(77)); }
            CHECK(integrator);
        }
        {   // a spec's executor overrides the process for every item; a tester is never forked
            SCENARIO("process-executor-override");
            Sim s;
            s.settings.offMachine.policy = OffMachinePolicy::off;
            WorkflowSpec spec;
            spec.task = "t"; spec.sandboxDir = "/sb"; spec.agent = "llm"; spec.engines = {"e=http://127.0.0.1:9/v1"}; spec.executor = "fork";
            s.submit(spec);
            Plan p;
            p.task = "t"; p.kit = "web/app@1";
            WorkItem t; t.id = "t"; t.title = "Tests"; t.goal = "g"; t.files = {"tests/e.test.mjs"}; t.gate = gate("tests/e.test.mjs");
            WorkItem d; d.id = "d"; d.title = "Work"; d.goal = "g"; d.files = {"src/e.js"}; d.gate = gate("tests/e.test.mjs");
            p.items = {t, d};
            s.feed("workflowPlanned", wfbody::planned("w-000001", p));
            const auto acts = s.step();
            CHECK_EQ(acts.size(), static_cast<std::size_t>(2));
            for (const auto& a : acts) {
                if (a.job.item == "t") CHECK(a.job.argv[1] == "llm-agent" && std::find(a.job.argv.begin(), a.job.argv.end(), "canvas") != a.job.argv.end());
                if (a.job.item == "d") CHECK_EQ(a.job.argv[1], std::string("llm-fork"));
            }
        }
    }
    {   // Stages as data (docs/architecture/process-design.md section 1): processes whose STAGES differ from the standard one run on the same engine, which names no stage.
        using Outcome = std::pair<JobState, std::string>;
        const auto drive = [](Sim& s, const std::function<Outcome(const JobRecord&)>& outcome) {
            for (int guard = 0; guard < 60 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto acts = s.step();
                for (const auto& id : s.run(acts)) { const Outcome o = outcome(*s.job(id)); s.finishJob(id, o.first, o.second); }
            }
        };
        const auto allPass = [](const JobRecord&) { return Outcome{JobState::succeeded, ""}; };
        const auto roles = [](Sim& s) { std::string r; for (const auto& j : s.jobs.jobs()) r += (r.empty() ? "" : " ") + j.spec.role; return r; };
        const auto stages = [](Sim& s) { std::string r; for (const auto& st : stageStatuses(*s.wfs.find("w-000001"), s.jobs)) r += (r.empty() ? "" : " ") + st.name + "=" + st.state; return r; };
        const auto waitingOn = [](Sim& s, const char* name) { for (const auto& st : stageStatuses(*s.wfs.find("w-000001"), s.jobs)) if (st.name == name) return st.waitingOn; return std::string{"?"}; };
        {   // one stage MORE than the standard process: after integration the review runs a registered tool, and only then is the workflow done
            SCENARIO("stages-reviewed");
            Sim s = startSim(2, OffMachinePolicy::off, false, builtinProcess("reviewed"));
            CHECK_EQ(stages(s), std::string("plan=active build=waiting integrate=waiting review=waiting"));
            CHECK_EQ(waitingOn(s, "plan"), std::string("plan.present"));
            CHECK_EQ(waitingOn(s, "build"), std::string("stage.plan.done"));
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            CHECK_EQ(stages(s), std::string("plan=done build=active integrate=waiting review=waiting"));
            CHECK_EQ(waitingOn(s, "build"), std::string("nodes.all(accepted)"));
            drive(s, allPass);
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.state == WorkflowState::succeeded);
            CHECK_EQ(wf.note, std::string("all items accepted; integration passed; review passed"));
            CHECK_EQ(roles(s), std::string("agent gate integrator qa"));
            const JobRecord& qa = s.jobs.jobs().back();
            CHECK(qa.spec.argv == (std::vector<std::string>{"/bin/sub0squad", "qa", "/sb/product"}) && qa.spec.tool == "qa" && qa.spec.wallSeconds == 120 && qa.spec.item.empty());   // the placeholder is the workflow's sandbox
            CHECK_EQ(stages(s), std::string("plan=done build=done integrate=done review=done"));
        }
        {   // a stage BEFORE the planner: the planning questions. Its job runs; the daemon asks ONE blocking clarification; nothing else moves while it
            // is open (the engine emits nothing: no second request, no planner); the answer makes the brief, the brief changes the TASK the planner
            // is started with, and the rest is the standard process.
            SCENARIO("stages-clarified-asks-once");
            Sim s = startSim(2, OffMachinePolicy::off, false, builtinProcess("clarified"));
            ClarifyFacts facts;
            facts.taskText = "write a calculator"; facts.task = "calculator-cpp";
            s.questions = clarify(facts);
            s.questions.task = "t";   // the simulated workflow's task name; a platform answer replaces it
            CHECK_EQ(stages(s), std::string("clarify=active plan=waiting build=waiting integrate=waiting"));
            CHECK_EQ(waitingOn(s, "clarify"), std::string("brief.present"));
            auto acts = s.step();
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "clarifier" && acts[0].job.argv == (std::vector<std::string>{"/bin/sub0squad", "plan-questions", "--workflow-dir", "/sb"}));
            for (const auto& id : s.run(acts)) s.finishJob(id, JobState::succeeded, "");
            acts = s.step();
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::settleBrief);
            s.run(acts);
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.requests.size() == 1 && wf.requests[0].from == "planner" && wf.requests[0].kind == "clarification" && wf.requests[0].blocking && wf.requests[0].status == "open");
            CHECK_EQ(wf.requests[0].options.front(), std::string("go (platform cpp)"));
            for (int i = 0; i < 3; ++i) CHECK(s.step().empty());                       // open: the engine waits, and asks nothing twice
            CHECK_EQ(stages(s), std::string("clarify=active plan=waiting build=waiting integrate=waiting"));
            s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", "r-1", "platform=python", "", "user"));
            acts = s.step();
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::settleBrief);
            s.run(acts);
            CHECK(!wf.brief.empty() && wf.spec.task == "calculator-py" && wf.brief.find("\"source\":\"answer\"") != std::string::npos);
            CHECK_EQ(stages(s), std::string("clarify=done plan=active build=waiting integrate=waiting"));
            acts = s.step();
            CHECK(acts.size() == 1 && acts[0].job.role == "planner" && acts[0].job.argv[3] == "calculator-py");   // ${task} is the brief's
            for (const auto& id : s.run(acts)) s.finishJob(id, JobState::succeeded, "");
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(s, allPass);
            CHECK(wf.state == WorkflowState::succeeded);
            CHECK_EQ(wf.note, std::string("clarification passed; all items accepted; integration passed"));
            CHECK_EQ(wf.requests.size(), static_cast<std::size_t>(1));
        }
        {   // the same process when its extra stage fails: the workflow fails and says which step, with the job's note
            SCENARIO("stages-reviewed-review-fails");
            Sim s = startSim(2, OffMachinePolicy::off, false, builtinProcess("reviewed"));
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            for (int guard = 0; guard < 60 && s.wfs.find("w-000001")->state == WorkflowState::running; ++guard) {
                const auto acts = s.step();
                for (const auto& id : s.run(acts)) {
                    if (s.job(id)->spec.role == "qa") s.feed("jobFinished", journalbody::finished(id, s.job(id)->run, JobState::failed, "", "exit 2"));
                    else s.finishJob(id, JobState::succeeded);
                }
            }
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.state == WorkflowState::failed);
            CHECK_EQ(wf.note, std::string("review failed: exit 2"));
            CHECK_EQ(stages(s), std::string("plan=done build=done integrate=done review=failed"));
        }
        {   // one stage FEWER: without the integration stage the accepted items are the result
            SCENARIO("stages-no-integration");
            LoopProcess p = builtinProcess("standard");
            p.name = "items-only";
            CHECK(p.removeStep("integrate").has_value());
            Sim s = startSim(2, OffMachinePolicy::off, false, p);
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            drive(s, allPass);
            const WorkflowRecord& wf = *s.wfs.find("w-000001");
            CHECK(wf.state == WorkflowState::succeeded);
            CHECK_EQ(wf.note, std::string("all items accepted"));
            CHECK_EQ(roles(s), std::string("agent gate"));
        }
        {   // no plan and no items at all: a process of job stages, the second waiting for the first; retries are the stage's
            SCENARIO("stages-jobs-only");
            auto p = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"two-jobs\",\"root\":["
                                       "{\"name\":\"first\",\"stage\":\"frame\",\"job\":{\"step\":\"lint\",\"label\":\"the lint\",\"tool\":\"plan-lint\",\"args\":[\"/sb/a.json\"],\"retries\":2,\"wallSeconds\":30}},"
                                       "{\"name\":\"second\",\"stage\":\"shape\",\"when\":\"stage.first.done && job(lint).tries >= 2\",\"job\":{\"step\":\"scan\",\"tool\":\"qa\",\"args\":[\"/sb\"]}}]}");
            CHECK(p.has_value());
            if (p) {
                Sim s = startSim(2, OffMachinePolicy::off, false, *p);
                int lints = 0;
                drive(s, [&](const JobRecord& j) { return j.spec.role == "lint" && ++lints < 2 ? Outcome{JobState::failed, ""} : Outcome{JobState::succeeded, ""}; });   // the first try fails, the second passes
                const WorkflowRecord& wf = *s.wfs.find("w-000001");
                CHECK(wf.state == WorkflowState::succeeded);
                CHECK_EQ(wf.note, std::string("the lint passed; scan passed"));
                CHECK_EQ(roles(s), std::string("lint lint scan"));
                CHECK(s.jobs.jobs().front().spec.wallSeconds == 30 && s.jobs.jobs().front().spec.argv == (std::vector<std::string>{"/bin/sub0squad", "plan-lint", "/sb/a.json"}));
                // every try fails: three tries (two retries), then the workflow fails and counts them
                Sim f = startSim(2, OffMachinePolicy::off, false, *p);
                drive(f, [](const JobRecord&) { return Outcome{JobState::failed, ""}; });
                CHECK(f.wfs.find("w-000001")->state == WorkflowState::failed);
                CHECK_EQ(f.wfs.find("w-000001")->note, std::string("the lint failed 3 times"));
                CHECK_EQ(roles(f), std::string("lint lint lint"));
                // the first try passes: the second stage's entry also asks for two tries, so it WAITS, and the status says on what (a stall is visible, not silent)
                Sim w = startSim(2, OffMachinePolicy::off, false, *p);
                for (int k = 0; k < 3; ++k) { const auto acts = w.step(); for (const auto& id : w.run(acts)) w.finishJob(id, JobState::succeeded); }
                CHECK(w.wfs.find("w-000001")->state == WorkflowState::running);
                CHECK_EQ(stages(w), std::string("first=done second=waiting"));
                CHECK_EQ(waitingOn(w, "second"), std::string("job(lint).tries >= 2"));
                CHECK(w.step().empty());
            }
        }
        {   // Stage state is DERIVED, never stored: a dispute that voids an accepted item re-opens `build` and closes the stage that waited for it.
            SCENARIO("stages-derived-state");
            Sim s = startSim(2, OffMachinePolicy::off, false, builtinProcess("reviewed"));
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            std::string integrator;
            for (int guard = 0; guard < 20 && integrator.empty(); ++guard) {
                const auto acts = s.step();
                for (const auto& id : s.run(acts)) { if (s.job(id)->spec.role == "integrator") integrator = id; else s.finishJob(id, JobState::succeeded); }
            }
            CHECK(!integrator.empty());
            CHECK_EQ(stages(s), std::string("plan=done build=done integrate=active review=waiting"));
            s.feed("workflowDecision", wfbody::decision("w-000001", "a", 1, "disputed", "local", "{}"));
            CHECK_EQ(stages(s), std::string("plan=done build=active integrate=waiting review=waiting"));
            CHECK_EQ(waitingOn(s, "integrate"), std::string("stage.build.done"));
            s.finishJob(integrator, JobState::succeeded);
            auto acts = s.step();   // the integration that ran on the voided item does not finish the workflow: the item is redone first
            CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::startJob && acts[0].job.role == "agent" && acts[0].job.item == "a" && acts[0].job.attempt == 2);
        }
        {   // a stage that integrates the plan cannot run before there is a plan: the workflow says so instead of starting a job with no command
            SCENARIO("stages-integrate-without-plan");
            auto p = LoopProcess::fromJson("{\"schema\":\"process-2\",\"name\":\"early\",\"root\":[{\"name\":\"integrate\",\"stage\":\"integrate\",\"job\":{\"step\":\"integrator\",\"tool\":\"kit:integrate\"}}]}");
            CHECK(p.has_value());
            if (p) {
                Sim s = startSim(2, OffMachinePolicy::off, false, *p);
                const auto acts = s.step();
                CHECK(acts.size() == 1 && acts[0].kind == WorkflowAction::Kind::finish && acts[0].finalState == WorkflowState::failed);
                if (acts.size() == 1) CHECK_EQ(acts[0].note, std::string("stage 'integrate' cannot run: it integrates a plan's items, and there is no plan"));
            }
        }
        {   // the decision of a process that lacks rungs says which, so it can be explained from its own record
            SCENARIO("stages-process-lacks");
            Sim s = startSim(1, OffMachinePolicy::off, false, builtinProcess("sections"));
            s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
            for (int guard = 0; guard < 6 && s.wfs.find("w-000001")->decisions.empty(); ++guard) {
                const auto acts = s.step();
                for (const auto& id : s.run(acts)) s.finishJob(id, s.job(id)->spec.role == "gate" ? JobState::failed : JobState::succeeded);
            }
            const auto& decisions = s.wfs.find("w-000001")->decisions;
            CHECK(!decisions.empty());
            if (!decisions.empty()) CHECK(decisions[0].json.find("\"processLacks\":[\"decompose\"]") != std::string::npos);
        }
    }
    checkGoldens(std::filesystem::path{SUB0SQUAD_TEST_DATA} / "actions", "stages");
    return finish();
}
