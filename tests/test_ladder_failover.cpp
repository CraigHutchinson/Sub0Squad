#include "check.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/engine_health.hpp"
#include "sub0squad/engine_ladder.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/moves.hpp"
#include "sub0squad/policy.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include <algorithm>
#include <filesystem>
#include <iterator>

using namespace sub0squad;
namespace fs = std::filesystem;

int main()
{
    registerBuiltinRunners();

    // 1. Provider quota exhaustion hops horizontally to sibling engine without consuming a task attempt.
    {
        DecisionContext ctx;
        ctx.workflow = "w-000001";
        ctx.item = "core";
        ctx.attempt = 1;
        ctx.failedRole = "agent";
        ctx.failureClass = FailureClass::quotaExhausted;
        ctx.nextSiblingEngine = "claude-sonnet";
        ctx.providerHops = 0;
        ctx.maxProviderHops = 3;

        const Decision dec = chooseMove(ctx, allMoves());
        CHECK(dec.action == Action::failover);
        CHECK_EQ(dec.targetEngine, std::string{"claude-sonnet"});
        CHECK_EQ(dec.tier, std::string{"local"});
        const std::string json = toJson(ctx, dec);
        CHECK(json.find("\"action\":\"failover\"") != std::string::npos);
        CHECK(json.find("\"targetEngine\":\"claude-sonnet\"") != std::string::npos);
        CHECK(json.find("\"failureClass\":\"quota_exhausted\"") != std::string::npos);
    }

    // 2. Rate-limit / exhaustion pauses when hop budget is spent or no healthy sibling remains.
    {
        DecisionContext ctx;
        ctx.workflow = "w-000001";
        ctx.item = "core";
        ctx.attempt = 1;
        ctx.failedRole = "agent";
        ctx.failureClass = FailureClass::rateLimited;
        ctx.nextSiblingEngine = "claude-sonnet";
        ctx.providerHops = 3;
        ctx.maxProviderHops = 3;
        CHECK(chooseMove(ctx, allMoves()).action == Action::pause);

        ctx.providerHops = 0;
        ctx.nextSiblingEngine.clear();
        CHECK(chooseMove(ctx, allMoves()).action == Action::pause);
    }

    // 3. Harness defect pauses loudly instead of retrying or escalating to frontier.
    {
        DecisionContext ctx;
        ctx.workflow = "w-000001";
        ctx.item = "core";
        ctx.attempt = 1;
        ctx.failedRole = "gate";
        ctx.failureClass = FailureClass::harnessDefect;
        const Decision dec = chooseMove(ctx, allMoves());
        CHECK(dec.action == Action::pause);
    }

    // 4. WorkflowSpec::fromJson/toJson round-trip with ladder + dataClass, and unknown candidate rejection.
    {
        const std::string raw = R"({
            "task": "custom",
            "agent": "llm",
            "dataClass": "synthetic",
            "engines": [
                "eng-a=http://127.0.0.1:8092/v1,model=m1",
                "eng-b=http://127.0.0.1:8093/v1,model=m2",
                "eng-cloud=http://127.0.0.1:8094/v1,model=m3,offmachine=1"
            ],
            "ladder": {
                "schema": "ladder-1",
                "roles": {
                    "author": [
                        {"level": 0, "name": "local-pool", "requiresOffMachine": false, "candidates": ["eng-a", "eng-b"], "selection": "ordered", "maxTaskAttempts": 2},
                        {"level": 1, "name": "cloud-mid", "requiresOffMachine": true, "candidates": ["eng-cloud"], "selection": "ordered", "maxTaskAttempts": 1}
                    ]
                }
            }
        })";
        const auto parsed = WorkflowSpec::fromJson(raw);
        CHECK(parsed.has_value());
        if (parsed) {
            CHECK_EQ(parsed->dataClass, std::string{"synthetic"});
            CHECK(parsed->ladder.has_value());
            const auto reparsed = WorkflowSpec::fromJson(parsed->toJson());
            CHECK(reparsed.has_value());
            if (reparsed) {
                CHECK_EQ(reparsed->dataClass, std::string{"synthetic"});
                CHECK(reparsed->ladder.has_value());
            }

            // 5. Horizontal failover across local pool via EngineHealthStore + resolveEngine.
            EngineHealthStore health;
            OffMachineAuthorization localOnly;
            const auto first = parsed->resolveEngine("author", &health, localOnly, 100.0);
            CHECK(first.has_value() && first->name == "eng-a");

            health.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("eng-a", FailureClass::quotaExhausted, "quota empty")});
            const auto second = parsed->resolveEngine("author", &health, localOnly, 101.0);
            CHECK(second.has_value() && second->name == "eng-b");

            health.apply(JournalRecord{2, 105.0, "engine.fault", enginebody::fault("eng-b", FailureClass::rateLimited, "429", 30.0)});
            // At t=115, eng-b is still in cooldown and eng-cloud is blocked by localOnly -> nullopt.
            CHECK(!parsed->resolveEngine("author", &health, localOnly, 115.0).has_value());

            // At t=135, eng-b cooldown has expired and resolves again.
            const auto recovered = parsed->resolveEngine("author", &health, localOnly, 135.0);
            CHECK(recovered.has_value() && recovered->name == "eng-b");

            // 6. Off-machine safety gate: eng-cloud requires ownerApprovedRun + matching allowlists.
            OffMachineAuthorization ownerAuth;
            ownerAuth.policy = OffMachinePolicy::ownerApprovedRun;
            ownerAuth.allowedEngines = {"eng-cloud"};
            ownerAuth.allowedDataClasses = {"synthetic"};
            ownerAuth.maxCalls = 2;

            const auto cloud = parsed->resolveEngine("author", &health, ownerAuth, 115.0);
            CHECK(cloud.has_value() && cloud->name == "eng-cloud");

            // Private dataClass blocks eng-cloud even under ownerApprovedRun.
            WorkflowSpec privSpec = *parsed;
            privSpec.dataClass = "private";
            CHECK(!privSpec.resolveEngine("author", &health, ownerAuth, 115.0).has_value());
        }

        // Unknown ladder candidate is rejected during WorkflowSpec validation.
        const std::string badCandidate = R"({
            "task": "custom",
            "agent": "llm",
            "engines": ["eng-a=http://127.0.0.1:8092/v1,model=m1"],
            "ladder": {
                "schema": "ladder-1",
                "roles": {
                    "author": [
                        {"level": 0, "name": "local", "candidates": ["missing-engine"], "maxTaskAttempts": 1}
                    ]
                }
            }
        })";
        const auto bad = WorkflowSpec::fromJson(badCandidate);
        CHECK(!bad.has_value());

        // The persona words are retired as ladder roles and route keys: the error names the key that replaces each.
        const auto retiredLadder = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["eng-a=http://127.0.0.1:8092/v1,model=m1"],
            "ladder":{"schema":"ladder-1","roles":{"developer":[{"level":0,"name":"local","candidates":["eng-a"],"maxTaskAttempts":1}]}}})");
        CHECK(!retiredLadder.has_value() && retiredLadder.error().find("'developer' is retired") != std::string::npos && retiredLadder.error().find("'author'") != std::string::npos);
        const auto retiredRoute = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["eng-a=http://127.0.0.1:8092/v1,model=m1"],"route":{"tester":"eng-a"}})");
        CHECK(!retiredRoute.has_value() && retiredRoute.error().find("'tester' is retired") != std::string::npos && retiredRoute.error().find("'test-author'") != std::string::npos);
        const auto routed = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["eng-a=http://127.0.0.1:8092/v1,model=m1","eng-b=http://127.0.0.1:8093/v1,model=m2"],"route":{"test-author":"eng-b"}})");
        CHECK(routed.has_value() && routed->engineFor("test-author") && routed->engineFor("test-author")->name == "eng-b" && routed->engineFor("author")->name == "eng-a");
        // A ladder chooses the planning roles too: its own rungs, else the planner's, else the default ones; a route given by name still wins.
        const std::string two = R"("engines":["local=http://127.0.0.1:8092/v1,model=m1","claude=http://127.0.0.1:8193/v1,model=claude-haiku-5-5,offmachine=1"])";
        const auto laddered = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm",)" + two + R"(,"ladder":{"schema":"ladder-1","roles":{
            "default":[{"level":0,"name":"local","candidates":["local"]}],"planner":[{"level":0,"name":"hosted","requiresOffMachine":true,"candidates":["claude"]}]}}})");
        CHECK(laddered.has_value());
        if (laddered) {
            for (const char* role : {"planner", "architect", "arbitrator"}) CHECK(laddered->engineFor(role) && laddered->engineFor(role)->name == "claude" && laddered->engineFor(role)->leavesMachine());
            auto named = *laddered;
            named.route["planner"] = "local";
            CHECK(named.engineFor("planner") && named.engineFor("planner")->name == "local");
        }

        // Run 8: hosted command-line workers first, the planner's completion engine second. The architect and the arbitrator complete chat messages, so they take the
        // planner's engine unrouted and never the worker's program path; a route given by name still wins; with no completion engine at all they keep the first engine.
        const std::string hostedCli = R"("cli=/opt/adapter,kind=cli-adapter,model=q,offmachine=1")", planEngine = R"("plan=http://127.0.0.1:8095/v1,model=q,offmachine=1")";
        const auto hosted = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":[)" + hostedCli + "," + planEngine + R"(],"route":{"planner":"plan"}})");
        CHECK(hosted.has_value());
        if (hosted) {
            CHECK(hosted->engineFor("author") && hosted->engineFor("author")->isCli());
            for (const char* role : {"architect", "arbitrator", "planner"}) CHECK(hosted->engineFor(role) && hosted->engineFor(role)->name == "plan" && !hosted->engineFor(role)->isCli());
            WorkflowRecord wf;
            wf.spec = *hosted;
            wf.spec.sandboxDir = "/sb";
            WorkflowSettings st;
            st.exe = "/bin/sub0squad";
            WorkItem item;
            item.id = "dev-calc";
            for (const char* mode : {"revise", "decompose", "answer", "rearchitect"}) {
                const JobSpec job = architectJob(wf, st, item, 1, mode, WallParams{});
                CHECK_EQ(job.tool, std::string{"llm-architect"});
                const auto at = std::ranges::find(job.argv, std::string{"--engine"});
                CHECK(at != job.argv.end() && std::next(at) != job.argv.end() && std::next(at)->starts_with("plan=http://127.0.0.1:8095/v1"));
                CHECK(job.leaseResource == "http://127.0.0.1:8095/v1");
            }
            const JobSpec arbitrate = arbitrateJob(wf, st, "dev-calc", 1, "ceiling", WallParams{});
            CHECK_EQ(arbitrate.tool, std::string{"llm-architect"});
            const auto engineAt = std::ranges::find(arbitrate.argv, std::string{"--engine"});
            CHECK(engineAt != arbitrate.argv.end() && std::next(engineAt) != arbitrate.argv.end() && std::next(engineAt)->starts_with("plan=http://127.0.0.1:8095/v1"));
        }
        const auto named = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":[)" + hostedCli + "," + planEngine + R"(,"other=http://127.0.0.1:8096/v1,model=o"],"route":{"architect":"other","planner":"plan"}})");
        CHECK(named.has_value() && named->engineFor("architect")->name == "other" && named->engineFor("arbitrator")->name == "plan");
        const auto onlyCli = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":[)" + hostedCli + "]}");
        CHECK(onlyCli.has_value() && onlyCli->engineFor("architect") && onlyCli->engineFor("architect")->isCli());
    }

    // An opt-in asset author and a configured independent reviewer take their own ladder routes.
    {
        const fs::path root = makeTempDir("asset-role-routes");
        KitManifest kit = builtinKit("web/library@1");
        kit.authorDiscipline = "modelling";
        CHECK(writeKitDir(kit, kitSnapshotDir(root) / "web" / "library@1").has_value());
        const auto spec = WorkflowSpec::fromJson(R"({
            "task":"prop","agent":"llm",
            "engines":["first=http://127.0.0.1:8001/v1","mesh=http://127.0.0.1:8002/v1",
                       "check=http://127.0.0.1:8003/v1","review=http://127.0.0.1:8004/v1"],
            "ladder":{"schema":"ladder-1","roles":{
                "author":[{"level":0,"candidates":["first"]}],
                "author.modelling":[{"level":0,"candidates":["mesh"]}],
                "test-author":[{"level":0,"candidates":["check"]}],
                "reviewer":[{"level":0,"candidates":["mesh","review"]}]
            }}
        })");
        CHECK(spec.has_value());
        if (spec) {
            WorkflowRecord wf;
            wf.spec = *spec;
            wf.spec.sandboxDir = root.string();
            wf.plan = Plan{};
            wf.plan->kit = kit.id.str();
            WorkItem author;
            author.id = "prop";
            author.files = {"src/prop.js"};
            WorkItem test;
            test.id = "checks";
            test.files = {"tests/prop.test.mjs"};
            wf.plan->items = {author, test};
            WorkflowSettings settings;
            settings.exe = "/bin/sub0squad";
            const auto a = agentJob(wf, settings, wf.plan->items[0], 1, "local", AuthorParams{}, WallParams{});
            const auto t = agentJob(wf, settings, wf.plan->items[1], 1, "local", AuthorParams{}, WallParams{});
            CHECK(a && actorOf(*a) == "author:mesh");
            CHECK(t && actorOf(*t) == "author:check");
            const auto review = reviewJob(wf, settings, wf.plan->items[0], 1, "other-engine", "mesh",
                                          CritiqueParams{}, WallParams{}, 1);
            CHECK(review && actorOf(*review) == "reviewer:review");
            CHECK(independenceFor(wf, settings, {"other-engine"}, "mesh") == "other-engine");
        }
    }

    // 7. Full advance() loop: eng-a quota_exhausted -> horizontal failover to eng-b -> eng-b rate_limited -> pause blocker.
    {
        const fs::path sb = fs::temp_directory_path() / ("sub0squad_ladder_loop_" + std::to_string(sub0platform::currentProcess()));
        fs::remove_all(sb);
        fs::create_directories(sb);

        const std::string wfSpecJson = R"({
            "task": "custom",
            "sandbox": ")" + sb.string() + R"(",
            "agent": "llm",
            "maxLocalAttempts": 2,
            "engines": [
                "eng-a=http://127.0.0.1:8092/v1,model=m1",
                "eng-b=http://127.0.0.1:8093/v1,model=m2"
            ],
            "ladder": {
                "schema": "ladder-1",
                "defaults": {"maxProviderHopsPerAttempt": 3, "maxTotalProviderFaultsPerWorkflow": 12, "allowDegradeOnExhaustion": true, "pauseWhenAllExhausted": true},
                "roles": {
                    "author": [
                        {"level": 0, "name": "local-pool", "requiresOffMachine": false, "candidates": ["eng-a", "eng-b"], "selection": "ordered", "maxTaskAttempts": 2}
                    ]
                }
            }
        })";
        const auto spec = WorkflowSpec::fromJson(wfSpecJson);
        CHECK(spec.has_value());

        Plan plan;
        plan.task = "custom";
        plan.kit = "web/app@1";
        WorkItem core;
        core.id = "core";
        core.title = "Core";
        core.goal = "Implement core";
       
        core.files = {"src/core.js"};
        core.gate.tests = {"tests/eval.test.mjs"};
        plan.items = {core};

        if (spec) {
            JobStore jobs;
            WorkflowStore wfs;
            EngineHealthStore health;
            std::uint64_t seq = 0;
            auto feed = [&](const char* type, const std::string& body, double ts = 1000.0) {
                JournalRecord r{++seq, ts, type, body};
                jobs.apply(r);
                wfs.apply(r);
                health.apply(r);
            };
            feed("workflowSubmitted", wfbody::submitted("w-000001", *spec), 1000.0);
            feed("workflowPlanned", wfbody::planned("w-000001", plan), 1001.0);
            CHECK(wfs.find("w-000001")->plan.has_value());

            WorkflowSettings st;
            st.exe = "/bin/sub0squad";
            st.offMachine.policy = OffMachinePolicy::off;
            st.engineHealth = &health;
            st.nowSec = 1002.0;

            // A single grant covers one hosted dispatch across concurrent items and replay.
            // An executable path is only data in this scheduler test. No worker is started.
            {
                auto run = *wfs.find("w-000001");
                run.spec.dataClass = "synthetic";
                run.spec.engines = {"remote=" + (sb / "fixture").string() + ",kind=cli-adapter",
                                    "local=http://127.0.0.1:9/v1"};
                auto& rungs = run.spec.ladder->roles["author"];
                rungs.front().requiresOffMachine = true;
                rungs.front().candidates = {"remote"};
                auto& local = rungs.emplace_back();
                local.level = 1;
                local.candidates = {"local"};
                auto sibling = core;
                sibling.id = "other";
                sibling.files = {"src/other.js"};
                run.plan->items.push_back(sibling);
                auto armed = st;
                armed.offMachine = {OffMachinePolicy::ownerApprovedRun, {"remote"}, {"synthetic"}, 1, run.id};
                const auto batch = advance(run, jobs, armed);
                CHECK(batch.size() == 2);
                if (batch.size() == 2) {
                    CHECK(batch[0].job.reservesOffMachineCall);
                    CHECK_EQ(batch[0].job.leaseResource, std::string{"engine:remote"});
                    CHECK(!batch[1].job.reservesOffMachineCall);
                    CHECK_EQ(batch[1].job.leaseResource, std::string{"engine:local"});
                    JobStore replay;
                    replay.apply(JournalRecord{1, 1002.0, "jobSubmitted", journalbody::submitted("j-000001", batch[0].job)});
                    const auto next = advance(run, replay, armed);
                    CHECK(next.size() == 1 && next.front().job.leaseResource == "engine:local");
                }
                run.id = "w-000002";
                const auto denied = advance(run, jobs, armed);
                CHECK(denied.size() == 2 && denied.front().job.leaseResource == "engine:local");
            }

            // Step A: initial advance queues attempt 1 on eng-a.
            auto acts = advance(*wfs.find("w-000001"), jobs, st);
            CHECK(acts.size() == 1);
            if (!acts.empty()) {
                CHECK(acts[0].kind == WorkflowAction::Kind::startJob);
                CHECK_EQ(acts[0].job.leaseResource, std::string{"engine:eng-a"});
                const std::string j1 = jobs.nextId();
                feed("jobSubmitted", journalbody::submitted(j1, acts[0].job), 1002.0);
                // The class is in the author job's own result (the journal), not read back from pass-1/failure.json: no such file exists here, and a daemon that
                // restarts decides the same (H8).
                feed("jobFinished", journalbody::finished(j1, 1, JobState::failed, R"({"code":1,"result":{"failureClass":"quota_exhausted"}})", "quota empty"), 1003.0);
                CHECK(!fs::exists(sb / "nodes" / "core" / "pass-1" / "failure.json"));
                feed("engine.fault", enginebody::fault("eng-a", FailureClass::quotaExhausted, "out of quota"), 1003.0);

                // Step B: advance emits failover decision + attempt 2 on eng-b.
                st.nowSec = 1004.0;
                acts = advance(*wfs.find("w-000001"), jobs, st);
                CHECK(acts.size() == 2);
                if (acts.size() == 2) {
                    CHECK(acts[0].kind == WorkflowAction::Kind::recordDecision && acts[0].decisionAction == "failover");
                    CHECK(acts[1].kind == WorkflowAction::Kind::startJob && acts[1].job.attempt == 2 && acts[1].job.leaseResource == "engine:eng-b");

                    feed("workflowDecision", wfbody::decision("w-000001", acts[0].item, acts[0].attempt, acts[0].decisionAction, acts[0].decisionTier, acts[0].decisionJson), 1004.0);
                    const std::string j2 = jobs.nextId();
                    feed("jobSubmitted", journalbody::submitted(j2, acts[1].job), 1004.0);
                    feed("jobFinished", journalbody::finished(j2, 1, JobState::failed, R"({"code":1,"result":{"failureClass":"rate_limited"}})", "429"), 1005.0);
                    feed("engine.fault", enginebody::fault("eng-b", FailureClass::rateLimited, "429 rate limited", 30.0), 1005.0);

                    // Step C: queue one retry of the same logical pass. The daemon's half-open
                    // admission waits for eng-b's cooldown, without another repair decision.
                    st.nowSec = 1015.0;
                    acts = advance(*wfs.find("w-000001"), jobs, st);
                    CHECK(acts.size() == 1);
                    if (acts.size() == 1) {
                        CHECK(acts[0].kind == WorkflowAction::Kind::startJob);
                        CHECK_EQ(acts[0].job.attempt, 2);
                        CHECK_EQ(acts[0].job.leaseResource, std::string{"engine:eng-b"});
                        const auto view = viewOf(*wfs.find("w-000001")->plan->find("core"), jobsOf(*wfs.find("w-000001"), jobs), *wfs.find("w-000001"));
                        CHECK_EQ(view.taskAttempts, 0);
                        CHECK_EQ(view.localAttempts, 0);
                        CHECK_EQ(view.voidedAttempts, 2);
                        const std::string retry = jobs.nextId();
                        feed("jobSubmitted", journalbody::submitted(retry, acts[0].job), 1015.0);
                        feed("jobFinished", journalbody::finished(retry, 1, JobState::succeeded, "", ""), 1036.0);
                        const auto repaired = viewOf(*wfs.find("w-000001")->plan->find("core"), jobsOf(*wfs.find("w-000001"), jobs), *wfs.find("w-000001"));
                        CHECK_EQ(repaired.taskAttempts, 1);
                        CHECK_EQ(repaired.localAttempts, 1);
                        CHECK_EQ(repaired.voidedAttempts, 2);
                    }
                }
            }
        }

        fs::remove_all(sb);
    }

    return finish();
}
