// The workflow engine on the standard process, part of test_workflow.cpp: stopping after a stage or node, resuming, skipping and retrying, and what a finished run reports.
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
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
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
    { // Round 5: a passing fault on a hosted author is retried a bounded number of times, then the owner is asked, whether or not the engine has recovered meanwhile
      // (a parallel success marks it healthy, and the node then paused for the owner at its first fault).
        Sim s;
        EngineHealthStore health;
        s.settings.engineHealth = &health;
        s.settings.nowSec = 100.0;
        WorkflowSpec spec;
        spec.task = "t"; spec.sandboxDir = "/tmp/wf-provider-bound"; spec.agent = "llm";
        spec.engines = {"model=http://127.0.0.1:9/v1"};
        s.submit(spec);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto actions = s.step();
        for (int fault = 1; fault <= 6; ++fault) {
            CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::startJob && actions[0].job.attempt == 1);
            if (actions.size() != 1 || actions[0].kind != WorkflowAction::Kind::startJob) break;
            const auto ids = s.run(actions);
            s.finishJob(ids[0], JobState::failed, R"({"code":1,"result":{"failureClass":"engine_timeout"}})");
            actions = s.step();   // no engine.fault here: the engine reads healthy
        }
        CHECK(std::ranges::none_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::startJob; }));
        CHECK(std::ranges::any_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::raiseRequest && a.request.blocking; }));
    }
    { // Round 5: a used-up cap holds the same pass and pauses the workflow, saying how to go on; it neither fails the run nor asks for a new pass.
        Sim s;
        EngineHealthStore health;
        s.settings.engineHealth = &health;
        s.settings.nowSec = 100.0;
        WorkflowSpec spec;
        spec.task = "t"; spec.sandboxDir = "/tmp/wf-provider-cap"; spec.agent = "llm";
        spec.engines = {"model=http://127.0.0.1:9/v1"};
        s.submit(spec);
        s.feed("workflowPlanned", wfbody::planned("w-000001", makePlan()));
        auto actions = s.step();
        CHECK(actions.size() == 2);   // a and c; b waits for a
        auto ids = s.run(actions);
        if (ids.size() == 2) {
            s.finishJob(ids[0], JobState::failed, R"({"code":1,"result":{"failureClass":"quota_exhausted"}})");
            health.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("model", FailureClass::quotaExhausted, "cap")});
            s.finishJob(ids[1], JobState::succeeded);
            actions = s.step();
            CHECK(std::ranges::none_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::raiseRequest || a.kind == WorkflowAction::Kind::recordDecision; }));
            CHECK(std::ranges::any_of(actions, [](const auto& a) { return a.kind == WorkflowAction::Kind::startJob && a.job.item == "a" && a.job.attempt == 1; }));
            const auto held = s.run(actions);
            // c's gate runs and passes; then nothing but the held job is left.
            for (const auto& id : held) if (s.job(id)->spec.role == "gate") s.finishJob(id, JobState::succeeded);
            actions = s.step();
            CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::finish && actions[0].finalState == WorkflowState::paused);
            CHECK(!actions.empty() && actions[0].note.find("project resume w-000001") != std::string::npos);
        }
    }
    { // Round 6: so is the planner's job on a node (an answer, a rewritten card): the cap does not spend the rung it was.
        Sim s;
        EngineHealthStore health;
        s.settings.engineHealth = &health;
        s.settings.nowSec = 100.0;
        WorkflowSpec spec;
        spec.task = "t"; spec.sandboxDir = "/tmp/wf-provider-cap-architect"; spec.agent = "llm";
        spec.engines = {"model=http://127.0.0.1:9/v1"};
        s.submit(spec);
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        auto actions = s.step();
        bool reached = false;
        for (int i = 0; i < 12 && !reached && !actions.empty(); ++i) {
            const auto ids = s.run(actions);
            for (const auto& id : ids) {
                const std::string role = s.job(id)->spec.role;
                reached = role == "rearchitect";
                if (reached) s.finishJob(id, JobState::failed, R"({"code":2,"result":{"failureClass":"quota_exhausted"}})");
                else s.finishJob(id, role == "agent" ? JobState::succeeded : JobState::failed);
            }
            actions = s.step();
        }
        CHECK(reached);
        CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::startJob && actions[0].job.role == "rearchitect");
    }
    { // Round 5: a planning job stopped by the cap pauses the run; it was run again at once and then failed the workflow, naming nothing.
        Sim s = startSim();
        auto actions = s.step();
        CHECK(actions.size() == 1 && actions[0].job.role == "planner");
        const auto ids = s.run(actions);
        if (ids.size() == 1) {
            s.finishJob(ids[0], JobState::failed, R"({"code":2,"result":{"failureClass":"quota_exhausted"}})");
            actions = s.step();
            CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::finish && actions[0].finalState == WorkflowState::paused);
            s.run(actions);
            s.feed("workflowResumed", wfbody::resumed("w-000001", "", ids[0], {"root.plan"}));
            actions = s.step();
            CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::startJob && actions[0].job.role == "planner");
        }
    }
    { // A refusal under the provider's policy is no fault of the infrastructure: the note says what was refused and that the owner decides (emberwake-haiku-full-2).
        Sim s = startSim();
        auto actions = s.step();
        const auto ids = s.run(actions);
        CHECK(ids.size() == 1);
        if (ids.size() == 1) {
            s.finishJob(ids[0], JobState::failed, R"({"code":2,"result":{"failureClass":"provider_refused","stoppedCall":"planner app.alpha"}})");
            actions = s.step();
            CHECK(actions.size() == 1 && actions[0].kind == WorkflowAction::Kind::finish && actions[0].finalState == WorkflowState::paused);
            const std::string note = actions.empty() ? std::string{} : actions[0].note;
            CHECK(note.contains("provider_refused") && note.contains("`planner app.alpha`") && note.contains("owner's decision") && !note.contains("infrastructure"));
        }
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
