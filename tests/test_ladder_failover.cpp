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
#include "sub0squad/workflow_status.hpp"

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
                "eng-cloud=/opt/cloud-adapter,kind=cli-adapter,model=m3,offmachine=1"
            ],
            "ladder": {
                "schema": "ladder-1",
                "roles": {
                    "author": [
                        {"level": 0, "name": "local-pool", "requiresOffMachine": false, "candidates": ["eng-a", "eng-b"], "maxTaskAttempts": 2},
                        {"level": 1, "name": "cloud-mid", "requiresOffMachine": true, "candidates": ["eng-cloud"], "maxTaskAttempts": 1}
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

        // A role's own rungs name only engines it can run: a worker reaches a hosted model through an adapter, a role that completes chat through a URL.
        const std::string mixed = R"("engines":["cli=/opt/adapter,kind=cli-adapter,model=q","hosted=http://127.0.0.1:8193/v1,model=claude-haiku-5-5","local=http://127.0.0.1:8092/v1,model=m"])";
        for (const char* role : {"author", "test-author", "author.modelling"}) {
            const auto refused = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm",)" + mixed + R"(,"ladder":{"schema":"ladder-1","roles":{")" + role + R"(":[{"level":0,"candidates":["local","hosted"]}]}}})");
            CHECK(!refused.has_value() && refused.error().contains("cannot run") && refused.error().contains("adapter"));
        }
        const auto chatOnCli = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm",)" + mixed + R"(,"ladder":{"schema":"ladder-1","roles":{"architect":[{"level":0,"candidates":["cli"]}]}}})");
        CHECK(!chatOnCli.has_value() && chatOnCli.error().contains("completion engine"));
        // The default rungs serve both: each role takes the first candidate it can run.
        const auto shared = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","dataClass":"public",)" + mixed + R"(,"ladder":{"schema":"ladder-1","roles":{"default":[{"level":0,"candidates":["hosted","cli"]}]}}})");
        CHECK(shared.has_value());
        if (shared) {
            const OffMachineAuthorization approved{OffMachinePolicy::ownerApprovedRun, {"hosted"}, {"public"}, 5, "w-000001"};
            CHECK(shared->resolveEngine("author", nullptr, approved)->name == "cli");
            CHECK(shared->resolveEngine("planner", nullptr, approved)->name == "hosted");
        }

        // The persona words are retired as ladder roles and route keys: the error names the key that replaces each.
        const auto retiredLadder = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["eng-a=http://127.0.0.1:8092/v1,model=m1"],
            "ladder":{"schema":"ladder-1","roles":{"developer":[{"level":0,"name":"local","candidates":["eng-a"],"maxTaskAttempts":1}]}}})");
        CHECK(!retiredLadder.has_value() && retiredLadder.error().find("'developer' is retired") != std::string::npos && retiredLadder.error().find("'author'") != std::string::npos);
        const auto retiredRoute = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["eng-a=http://127.0.0.1:8092/v1,model=m1"],"route":{"tester":"eng-a"}})");
        CHECK(!retiredRoute.has_value() && retiredRoute.error().find("'tester' is retired") != std::string::npos && retiredRoute.error().find("'test-author'") != std::string::npos);
        const auto routed = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["eng-a=http://127.0.0.1:8092/v1,model=m1","eng-b=http://127.0.0.1:8093/v1,model=m2"],"route":{"test-author":"eng-b"}})");
        CHECK(routed.has_value() && routed->engineFor("test-author") && routed->engineFor("test-author")->name == "eng-b" && routed->engineFor("author")->name == "eng-a");
        // A ladder chooses the roles that complete chat too (designer, planner, validator, architect, arbitrator, reviewer): their own rungs, else the
        // planner's, else the default ones, and only an engine the owner's consent permits. A hosted planner rung without consent runs nothing: the stage
        // waits for the owner (the ladder's pauseWhenAllExhausted) instead of sending the request off the machine.
        const std::string two = R"("engines":["local=http://127.0.0.1:8092/v1,model=m1","claude=http://127.0.0.1:8193/v1,model=claude-haiku-5-5,offmachine=1",
            "draw=http://127.0.0.1:8094/v1,model=m2","cli=/opt/adapter,kind=cli-adapter,model=q","hcli=/opt/hosted,kind=cli-adapter,model=claude-haiku-5-5,offmachine=1"])";
        const auto laddered = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","dataClass":"public",)" + two + R"(,"ladder":{"schema":"ladder-1","roles":{
            "default":[{"level":0,"name":"local","candidates":["cli","local"]}],"planner":[{"level":0,"name":"hosted","requiresOffMachine":true,"candidates":["claude"]}],
            "designer":[{"level":0,"name":"draw","candidates":["draw"]}]}}})");
        CHECK(laddered.has_value());
        if (laddered) {
            WorkflowRecord wf;
            wf.id = "w-000001";
            wf.spec = *laddered;
            wf.spec.sandboxDir = "/sb";
            wf.spec.process = builtinProcess("full-polish");
            WorkflowSettings st;
            st.exe = "/bin/sub0squad";
            const auto engineOf = [](const WorkflowAction& a) {
                const auto at = std::ranges::find(a.job.argv, std::string{"--engine"});
                return at == a.job.argv.end() || std::next(at) == a.job.argv.end() ? std::string{} : std::next(at)->substr(0, std::next(at)->find('='));
            };
            const auto stage = [&](const char* name, const WorkflowSettings& settings) {
                std::vector<WorkflowAction> out;
                (void)advanceJobStep(wf, Mine{}, settings, name, *wf.spec.jobStep(name), Snapshot{}, out);
                return out;
            };
            // No consent: the planner's, the validator's, the architect's and the arbitrator's rungs (the planner's) leave the machine, so none of them runs.
            for (const char* name : {"plan", "validate"}) {
                const auto out = stage(name, st);
                CHECK(out.size() == 1 && out[0].kind == WorkflowAction::Kind::finish && out[0].finalState == WorkflowState::paused && out[0].note.contains("waiting for an engine"));
            }
            WorkItem item;
            item.id = "dev-calc";
            const auto refused = architectJob(wf, st, item, 1, "decompose", WallParams{});
            CHECK(!refused && refused.error().contains("architect"));
            CHECK(start(refused).kind == WorkflowAction::Kind::finish && start(refused).finalState == WorkflowState::paused);
            CHECK(!arbitrateJob(wf, st, "dev-calc", 1, "ceiling", WallParams{}).has_value());
            // The designer's own rung runs, not the planner's.
            const auto design = stage("design", st);
            CHECK(design.size() == 1 && design[0].kind == WorkflowAction::Kind::startJob && engineOf(design[0]) == "draw" && design[0].job.leaseResource == "http://127.0.0.1:8094/v1");
            // With the owner's consent for this run, the hosted rung runs for each of them.
            WorkflowSettings armed = st;
            armed.offMachine = {OffMachinePolicy::ownerApprovedRun, {"claude"}, {"public"}, 10, wf.id};
            for (const char* name : {"plan", "validate"}) {
                const auto out = stage(name, armed);
                CHECK(out.size() == 1 && out[0].kind == WorkflowAction::Kind::startJob && engineOf(out[0]) == "claude");
            }
            const auto architect = architectJob(wf, armed, item, 1, "decompose", WallParams{});
            CHECK(architect && std::ranges::find(architect->argv, std::string{"--engine"}) != architect->argv.end());
            // A worker role takes the default rungs as they are; a role that completes chat never takes a command-line worker from them.
            CHECK(wf.spec.resolveEngine("test-author", nullptr, st.offMachine)->name == "cli");
            wf.spec.ladder->roles.erase("planner");
            CHECK(wf.spec.resolveEngine("reviewer", nullptr, st.offMachine)->name == "local");
            // A route given by name wins over the ladder, still under the owner's consent.
            auto named = *laddered;
            named.route["planner"] = "local";
            CHECK(named.resolveEngine("planner", nullptr, st.offMachine)->name == "local");
            named.route["planner"] = "claude";
            CHECK(!named.resolveEngine("planner", nullptr, st.offMachine).has_value() && named.resolveEngine("planner", nullptr, armed.offMachine)->name == "claude");
        }

        // A cooling engine still serves a role that completes chat (its job meets the fault as a worker's would) rather than pausing the run for the owner;
        // one the owner disabled does not.
        {
            const auto one = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","engines":["local=http://127.0.0.1:8092/v1,model=m1"],
                "ladder":{"schema":"ladder-1","roles":{"default":[{"level":0,"candidates":["local"]}]}}})");
            CHECK(one.has_value());
            if (one) {
                WorkflowRecord wf;
                wf.id = "w-000001";
                wf.spec = *one;
                wf.spec.sandboxDir = "/sb";
                EngineHealthStore health;
                health.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("local", FailureClass::engineTimeout, "timeout", 30.0)});
                WorkflowSettings st;
                st.exe = "/bin/sub0squad";
                st.engineHealth = &health;
                st.nowSec = 110.0;
                WorkItem item;
                item.id = "dev-calc";
                CHECK(architectJob(wf, st, item, 1, "decompose", WallParams{}).has_value());
                CHECK(independenceFor(wf, st, {"fresh-context", "mechanical"}, "local") == "fresh-context");
                health.apply(JournalRecord{2, 111.0, "engine.disabled", enginebody::disabled("local", "owner")});
                CHECK(!architectJob(wf, st, item, 1, "decompose", WallParams{}).has_value());
            }
        }

        // A reviewer rung on a hosted engine runs under the owner's consent, as every other role's does; without it the review finds no engine.
        const auto hostedReview = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","dataClass":"public",)" + two + R"(,"ladder":{"schema":"ladder-1","roles":{
            "default":[{"level":0,"name":"local","candidates":["local"]}],"reviewer":[{"level":0,"name":"hosted","candidates":["claude"]}]}}})");
        CHECK(hostedReview.has_value());
        if (hostedReview) {
            WorkflowRecord wf;
            wf.id = "w-000001";
            wf.spec = *hostedReview;
            wf.spec.sandboxDir = "/sb";
            WorkflowSettings st;
            st.exe = "/bin/sub0squad";
            WorkItem item;
            item.id = "dev-calc";
            CHECK(independenceFor(wf, st, {"other-engine", "mechanical"}, "local") == "mechanical");
            st.offMachine = {OffMachinePolicy::ownerApprovedRun, {"claude"}, {"public"}, 10, wf.id};
            CHECK(independenceFor(wf, st, {"other-engine", "mechanical"}, "local") == "other-engine");
            const auto review = reviewJob(wf, st, item, 1, "other-engine", "local", CritiqueParams{}, WallParams{}, 1);
            CHECK(review && actorOf(*review) == "reviewer:claude");
            // Without a ladder or a route the reviewer is a completion engine, never a command-line worker: `other-engine` passes over `cli`, and
            // `fresh-context` is the author's own engine; both find the same engine in `independenceFor` and in the job.
            wf.spec.ladder.reset();
            wf.spec.engines = {"cli=/opt/adapter,kind=cli-adapter,model=q", "local=http://127.0.0.1:8092/v1,model=m1", "draw=http://127.0.0.1:8094/v1,model=m2"};
            const auto other = reviewJob(wf, st, item, 1, "other-engine", "local", CritiqueParams{}, WallParams{}, 1);
            CHECK(other && actorOf(*other) == "reviewer:draw");
            const auto fresh = reviewJob(wf, st, item, 1, "fresh-context", "draw", CritiqueParams{}, WallParams{}, 1);
            CHECK(fresh && actorOf(*fresh) == "reviewer:draw");
            wf.spec.engines = {"cli=/opt/adapter,kind=cli-adapter,model=q", "local=http://127.0.0.1:8092/v1,model=m1"};
            CHECK(independenceFor(wf, st, {"other-engine", "fresh-context", "mechanical"}, "local") == "fresh-context");
        }

        // Vertical escalation: each rung takes its maxTaskAttempts, a hop to a sibling spends none, and with the rung above out of reach (no consent) a
        // lower rung serves when the ladder allows degrading, else nothing does.
        const auto climbing = WorkflowSpec::fromJson(R"({"task":"custom","agent":"llm","dataClass":"public",)" + two + R"(,"ladder":{"schema":"ladder-1","roles":{
            "author":[{"level":0,"name":"local","candidates":["local","draw"],"maxTaskAttempts":2},{"level":1,"name":"hosted","candidates":["hcli"],"maxTaskAttempts":1},
                      {"level":2,"name":"last","candidates":["draw"]}]}}})");
        CHECK(climbing.has_value());
        if (climbing) {
            WorkflowRecord wf;
            wf.id = "w-000001";
            wf.spec = *climbing;
            wf.spec.sandboxDir = "/sb";
            WorkItem item;
            item.id = "dev-calc";
            item.files = {"src/calc.js"};
            WorkflowSettings armed;
            armed.exe = "/bin/sub0squad";
            armed.offMachine = {OffMachinePolicy::ownerApprovedRun, {"hcli"}, {"public"}, 10, wf.id};
            const auto engineAt = [&](int attempt, WorkflowSettings st) {
                const auto job = agentJob(wf, st, item, attempt, "local", AuthorParams{}, WallParams{});
                return job ? actorOf(*job) : job.error();
            };
            // The owner sees what each role climbs: the run's settings name every rung, its engines, whether it leaves the machine and its attempts.
            {
                WorkflowStore wfs;
                wfs.apply(JournalRecord{1, 1.0, "workflowSubmitted", wfbody::submitted(wf.id, wf.spec)});
                const std::string status = workflowStatusJson(wfs, JobStore{}, wf.id, "test");
                CHECK(status.contains(R"({"name":"engines of author","value":"L0 local: local, draw ×2 → L1 hosted: hcli ×1 → L2 last: draw"})"));
            }
            CHECK_EQ(ladderRung(wf, "author", item.id, 1), std::size_t{0});
            CHECK_EQ(engineAt(1, armed), std::string{"author:local"});
            CHECK_EQ(engineAt(2, armed), std::string{"author:local"});
            CHECK_EQ(ladderRung(wf, "author", item.id, 3), std::size_t{1});
            CHECK_EQ(engineAt(3, armed), std::string{"author:hcli"});
            CHECK_EQ(engineAt(4, armed), std::string{"author:draw"});
            CHECK_EQ(engineAt(9, armed), std::string{"author:draw"});
            // Attempt 2 hopped to a sibling (a failover decision): attempt 3 is the second task attempt, still on the first rung.
            wf.decisions.push_back({item.id, 2, "failover", "local", ""});
            CHECK_EQ(ladderRung(wf, "author", item.id, 3), std::size_t{0});
            // The hop cap is an attempt's: a fault met later, after an attempt that ran, starts from no hops.
            CHECK_EQ(failoversApplied(wf, item.id, 3), 1);
            CHECK_EQ(failoversApplied(wf, item.id, 5), 0);
            wf.decisions.push_back({item.id, 3, "failover", "local", ""});
            CHECK_EQ(failoversApplied(wf, item.id, 4), 2);
            wf.decisions.clear();
            // An `engine` strategy climbs one rung more.
            wf.decisions.push_back({item.id, 1, "strategy", "engine", ""});
            CHECK_EQ(ladderRung(wf, "author", item.id, 2), std::size_t{1});
            wf.decisions.clear();
            // No consent: the hosted rung is out of reach, so attempt 3 climbs past it to the last rung.
            WorkflowSettings local = armed;
            local.offMachine = {};
            CHECK_EQ(engineAt(3, local), std::string{"author:draw"});
            // The last rung out of reach as well (only the hosted rung above the item): the rungs below serve when the ladder allows degrading.
            wf.spec.ladder->roles["author"].pop_back();
            CHECK_EQ(engineAt(3, local), std::string{"author:local"});
            wf.spec.ladder->allowDegradeOnExhaustion = false;
            CHECK(engineAt(3, local).contains("waiting for an engine"));
            wf.spec.ladder->pauseWhenAllExhausted = false;
            const auto failed = agentJob(wf, local, item, 3, "local", AuthorParams{}, WallParams{});
            CHECK(!failed && start(failed).finalState == WorkflowState::failed);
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
            wf.id = "w-000001";
            wf.spec.dataClass = "public";
            WorkflowSettings st;
            st.exe = "/bin/sub0squad";
            st.offMachine = {OffMachinePolicy::ownerApprovedRun, {"cli", "plan"}, {"public"}, 10, wf.id};   // both leave the machine: the owner approved them
            WorkItem item;
            item.id = "dev-calc";
            for (const char* mode : {"revise", "decompose", "answer", "rearchitect"}) {
                const JobSpec job = *architectJob(wf, st, item, 1, mode, WallParams{});
                CHECK_EQ(job.tool, std::string{"llm-architect"});
                const auto at = std::ranges::find(job.argv, std::string{"--engine"});
                CHECK(at != job.argv.end() && std::next(at) != job.argv.end() && std::next(at)->starts_with("plan=http://127.0.0.1:8095/v1"));
                CHECK(job.leaseResource == "http://127.0.0.1:8095/v1");
            }
            const JobSpec arbitrate = *arbitrateJob(wf, st, "dev-calc", 1, "ceiling", WallParams{});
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
                "defaults": {"maxProviderHopsPerAttempt": 3, "allowDegradeOnExhaustion": true, "pauseWhenAllExhausted": true},
                "roles": {
                    "author": [
                        {"level": 0, "name": "local-pool", "requiresOffMachine": false, "candidates": ["eng-a", "eng-b"], "maxTaskAttempts": 2}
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
