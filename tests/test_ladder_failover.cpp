#include "check.hpp"
#include "sub0squad/engine_health.hpp"
#include "sub0squad/engine_ladder.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/policy.hpp"
#include "sub0squad/workflow.hpp"

using namespace sub0squad;

int main()
{
    RulePolicy policy;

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

        const Decision dec = policy.decide(ctx);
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
        CHECK(policy.decide(ctx).action == Action::pause);

        ctx.providerHops = 0;
        ctx.nextSiblingEngine.clear();
        CHECK(policy.decide(ctx).action == Action::pause);
    }

    // 3. Harness defect pauses loudly instead of retrying or escalating to frontier.
    {
        DecisionContext ctx;
        ctx.workflow = "w-000001";
        ctx.item = "core";
        ctx.attempt = 1;
        ctx.failedRole = "gate";
        ctx.failureClass = FailureClass::harnessDefect;
        const Decision dec = policy.decide(ctx);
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
                    "developer": [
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
            const auto first = parsed->resolveEngine("developer", &health, localOnly, 100.0);
            CHECK(first.has_value() && first->name == "eng-a");

            health.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("eng-a", FailureClass::quotaExhausted, "quota empty")});
            const auto second = parsed->resolveEngine("developer", &health, localOnly, 101.0);
            CHECK(second.has_value() && second->name == "eng-b");

            health.apply(JournalRecord{2, 105.0, "engine.fault", enginebody::fault("eng-b", FailureClass::rateLimited, "429", 30.0)});
            // At t=115, eng-b is still in cooldown and eng-cloud is blocked by localOnly -> nullopt.
            CHECK(!parsed->resolveEngine("developer", &health, localOnly, 115.0).has_value());

            // At t=135, eng-b cooldown has expired and resolves again.
            const auto recovered = parsed->resolveEngine("developer", &health, localOnly, 135.0);
            CHECK(recovered.has_value() && recovered->name == "eng-b");

            // 6. Off-machine safety gate: eng-cloud requires ownerApprovedRun + matching allowlists.
            OffMachineAuthorization ownerAuth;
            ownerAuth.policy = OffMachinePolicy::ownerApprovedRun;
            ownerAuth.allowedEngines = {"eng-cloud"};
            ownerAuth.allowedDataClasses = {"synthetic"};
            ownerAuth.maxCalls = 2;

            const auto cloud = parsed->resolveEngine("developer", &health, ownerAuth, 115.0);
            CHECK(cloud.has_value() && cloud->name == "eng-cloud");

            // Private dataClass blocks eng-cloud even under ownerApprovedRun.
            WorkflowSpec privSpec = *parsed;
            privSpec.dataClass = "private";
            CHECK(!privSpec.resolveEngine("developer", &health, ownerAuth, 115.0).has_value());
        }

        // Unknown ladder candidate is rejected during WorkflowSpec validation.
        const std::string badCandidate = R"({
            "task": "custom",
            "agent": "llm",
            "engines": ["eng-a=http://127.0.0.1:8092/v1,model=m1"],
            "ladder": {
                "schema": "ladder-1",
                "roles": {
                    "developer": [
                        {"level": 0, "name": "local", "candidates": ["missing-engine"], "maxTaskAttempts": 1}
                    ]
                }
            }
        })";
        const auto bad = WorkflowSpec::fromJson(badCandidate);
        CHECK(!bad.has_value());
    }

    return finish();
}
