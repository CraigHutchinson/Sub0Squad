#include "check.hpp"
#include "fake_engine.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/engine_ladder.hpp"
#include "sub0squad/failure_class.hpp"

#include <chrono>

using namespace sub0squad;

int main()
{
    CHECK_EQ(toString(OffMachinePolicy::off), std::string_view{"off"});
    CHECK_EQ(toString(OffMachinePolicy::stub), std::string_view{"stub"});
    CHECK_EQ(toString(OffMachinePolicy::ownerApprovedRun), std::string_view{"owner_approved_run"});
    CHECK(parseOffMachinePolicy("off") == OffMachinePolicy::off);
    CHECK(parseOffMachinePolicy("stub") == OffMachinePolicy::stub);
    CHECK(parseOffMachinePolicy("owner_approved_run") == OffMachinePolicy::ownerApprovedRun);
    CHECK(!parseOffMachinePolicy("invalid").has_value());

    // Local engines are always permitted; off-machine requires explicit ownerApprovedRun + allowlists + budget.
    OffMachineAuthorization auth;
    CHECK(auth.permits("basalt", false, "private", 100));
    CHECK(!auth.permits("codex-mid", true, "synthetic", 0));

    auth.policy = OffMachinePolicy::stub;
    CHECK(!auth.permits("codex-mid", true, "synthetic", 0));

    auth.policy = OffMachinePolicy::ownerApprovedRun;
    auth.allowedEngines = {"codex-mid", "claude-sonnet"};
    auth.allowedDataClasses = {"public", "synthetic"};
    CHECK(!auth.permits("codex-mid", true, "synthetic", 0));
    auth.maxCalls = 2;
    CHECK(!auth.permits("codex-mid", true, "synthetic", -1));
    CHECK(auth.forWorkflow("w-1").policy == OffMachinePolicy::off);
    auth.workflowId = "w-1";
    CHECK(auth.forWorkflow("w-1").policy == OffMachinePolicy::ownerApprovedRun);
    CHECK(auth.forWorkflow("w-2").policy == OffMachinePolicy::off);
    CHECK(auth.permits("codex-mid", true, "synthetic", 0));
    CHECK(auth.permits("claude-sonnet", true, "public", 1));
    CHECK(!auth.permits("codex-mid", true, "private", 0));      // private data class denied
    CHECK(!auth.permits("gemini-pro", true, "synthetic", 0));   // engine not allowlisted
    CHECK(!auth.permits("codex-mid", true, "synthetic", 2));    // budget exhausted

    // A one-rung local ladder (what a single-engine run needs): parse, check the rung, and round-trip through JSON.
    const auto single = LadderSpec::fromJson(R"({"schema":"ladder-1","roles":{"default":[{"level":0,"name":"local-default","requiresOffMachine":false,
        "candidates":["basalt-35b"],"maxTaskAttempts":3}]}})");
    CHECK(single.has_value());
    if (single) {
        const auto defRound = LadderSpec::fromJson(single->toJson());
        CHECK(defRound.has_value());
        const auto* rungs = defRound ? defRound->rungsFor("default") : nullptr;
        CHECK(rungs != nullptr && rungs->size() == 1);
        if (rungs && !rungs->empty()) {
            CHECK_EQ((*rungs)[0].level, 0);
            CHECK_EQ((*rungs)[0].candidates[0], std::string{"basalt-35b"});
            CHECK_EQ((*rungs)[0].maxTaskAttempts, 3);
            CHECK(!(*rungs)[0].requiresOffMachine);
        }
    }

    // Multi-rung ladder JSON round-trip.
    const std::string sample = R"({
        "schema": "ladder-1",
        "defaults": {
            "maxProviderHopsPerAttempt": 4,
            "allowDegradeOnExhaustion": false,
            "pauseWhenAllExhausted": true
        },
        "roles": {
            "author": [
                {"level": 0, "name": "local-fast", "requiresOffMachine": false, "candidates": ["basalt"], "maxTaskAttempts": 2},
                {"level": 1, "name": "frontier-mid", "requiresOffMachine": true, "candidates": ["codex", "claude"], "maxTaskAttempts": 1}
            ]
        }
    })";
    const auto parsed = LadderSpec::fromJson(sample);
    CHECK(parsed.has_value());
    if (parsed) {
        CHECK_EQ(parsed->maxProviderHopsPerAttempt, 4);
        CHECK(!parsed->allowDegradeOnExhaustion);
        CHECK(parsed->pauseWhenAllExhausted);
        const auto* dev = parsed->rungsFor("author");
        CHECK(dev != nullptr && dev->size() == 2);
        if (dev && dev->size() == 2) {
            CHECK((*dev)[1].requiresOffMachine);
            // Each rung takes its task attempts in turn; the last takes the rest.
            CHECK_EQ(LadderSpec::rungAfter(*dev, 0), std::size_t{0});
            CHECK_EQ(LadderSpec::rungAfter(*dev, 1), std::size_t{0});
            CHECK_EQ(LadderSpec::rungAfter(*dev, 2), std::size_t{1});
            CHECK_EQ(LadderSpec::rungAfter(*dev, 9), std::size_t{1});
        }
        const auto reparsed = LadderSpec::fromJson(parsed->toJson());
        CHECK(reparsed.has_value() && reparsed->toJson() == parsed->toJson());
        // A role that completes chat takes its own rungs, else the planner's, else the default ones; a worker role takes its own, else the default ones.
        auto roles = *parsed;
        roles.roles["planner"] = roles.roles["author"];
        roles.roles["default"] = {roles.roles["author"].front()};
        for (const char* chat : {"designer", "validator", "architect", "arbitrator", "reviewer", "enhancer"}) CHECK(roles.rungsOf(chat) == roles.rungsFor("planner"));
        CHECK(roles.rungsOf("test-author") == roles.rungsFor("default"));
        CHECK(roles.rungsOf("author") == roles.rungsFor("author"));
    }

    // Multi-rung Gemini ladder: hydrogen -> helium -> neon for workers, plan-hydrogen -> plan-neon for chat roles.
    const std::string geminiSample = R"({
        "schema": "ladder-1",
        "roles": {
            "default": [
                {"level": 0, "name": "hydrogen", "requiresOffMachine": true, "candidates": ["hydrogen"], "maxTaskAttempts": 2},
                {"level": 1, "name": "helium", "requiresOffMachine": true, "candidates": ["helium"], "maxTaskAttempts": 2},
                {"level": 2, "name": "neon", "requiresOffMachine": true, "candidates": ["neon"]}
            ],
            "planner": [
                {"level": 0, "name": "hydrogen", "requiresOffMachine": true, "candidates": ["plan-hydrogen"], "maxTaskAttempts": 1},
                {"level": 1, "name": "neon", "requiresOffMachine": true, "candidates": ["plan-neon"]}
            ]
        }
    })";
    const auto geminiLadder = LadderSpec::fromJson(geminiSample);
    CHECK(geminiLadder.has_value());
    if (geminiLadder) {
        const auto geminiRound = LadderSpec::fromJson(geminiLadder->toJson());
        CHECK(geminiRound.has_value() && geminiRound->toJson() == geminiLadder->toJson());
        const auto* workers = geminiLadder->rungsOf("author");
        CHECK(workers != nullptr && workers->size() == 3);
        if (workers && workers->size() == 3) {
            CHECK_EQ(LadderSpec::rungAfter(*workers, 0), std::size_t{0});
            CHECK_EQ(LadderSpec::rungAfter(*workers, 1), std::size_t{0});
            CHECK_EQ(LadderSpec::rungAfter(*workers, 2), std::size_t{1});
            CHECK_EQ(LadderSpec::rungAfter(*workers, 3), std::size_t{1});
            CHECK_EQ(LadderSpec::rungAfter(*workers, 4), std::size_t{2});
            CHECK_EQ(LadderSpec::rungAfter(*workers, 9), std::size_t{2});
        }
        CHECK(geminiLadder->rungsOf("test-author") == geminiLadder->rungsFor("default"));
        for (const char* chat : {"designer", "planner", "validator", "architect", "arbitrator", "reviewer", "enhancer"})
            CHECK(geminiLadder->rungsOf(chat) == geminiLadder->rungsFor("planner"));
        OffMachineAuthorization geminiAuth;
        geminiAuth.policy = OffMachinePolicy::ownerApprovedRun;
        geminiAuth.workflowId = "w-gemini";
        geminiAuth.allowedEngines = {"hydrogen", "helium", "neon", "plan-hydrogen", "plan-neon"};
        geminiAuth.allowedDataClasses = {"public", "synthetic"};
        geminiAuth.maxCalls = 10;
        CHECK(geminiAuth.forWorkflow("w-gemini").permits("hydrogen", true, "public", 0));
        CHECK(geminiAuth.forWorkflow("w-gemini").permits("helium", true, "synthetic", 1));
        CHECK(geminiAuth.forWorkflow("w-gemini").permits("plan-neon", true, "public", 9));
        CHECK(!geminiAuth.forWorkflow("w-gemini").permits("hydrogen", true, "private", 0));
        CHECK(!geminiAuth.forWorkflow("w-gemini").permits("neon", true, "public", 10));
    }

    // Validation failures.
    CHECK(!LadderSpec::fromJson("not json").has_value());
    CHECK(!LadderSpec::fromJson(R"({"schema":"ladder-9","roles":{"d":[{"level":0,"candidates":["a"]}]}})").has_value());
    CHECK(!LadderSpec::fromJson(R"({"schema":"ladder-1","roles":{}})").has_value());
    CHECK(!LadderSpec::fromJson(R"({"schema":"ladder-1","roles":{"d":[{"level":1,"candidates":["a"]},{"level":1,"candidates":["b"]}]}})").has_value());
    CHECK(!LadderSpec::fromJson(R"({"schema":"ladder-1","roles":{"d":[{"level":0,"candidates":[]}]}})").has_value());
    // A field that does nothing is refused, so a typo or a retired setting cannot pass for one that runs.
    for (const char* unknown : {R"({"schema":"ladder-1","roles":{"d":[{"level":0,"candidates":["a"],"selection":"ordered"}]}})",
                                R"({"schema":"ladder-1","roles":{"d":[{"level":0,"candidates":["a"],"enterOn":["escalate"]}]}})",
                                R"({"schema":"ladder-1","roles":{"d":[{"level":0,"candidates":["a"],"maxTaskAttempt":2}]}})",
                                R"({"schema":"ladder-1","defaults":{"maxTotalProviderFaultsPerWorkflow":12},"roles":{"d":[{"level":0,"candidates":["a"]}]}})",
                                R"({"schema":"ladder-1","role":{},"roles":{"d":[{"level":0,"candidates":["a"]}]}})"}) {
        const auto refused = LadderSpec::fromJson(unknown);
        CHECK(!refused.has_value() && refused.error().contains("has no field"));
    }
    CHECK(!LadderSpec::fromJson(R"({"schema":"ladder-1","roles":{"d":[{"level":0,"candidates":["a"],"maxTaskAttempts":0}]}})").has_value());

    // Owner consent for one hosted run: complete or refused, never private data, and off unless asked for.
    const auto consent = parseOffMachineConsent({"--frontier", "owner_approved_run", "--approve-workflow", "w-000001", "--approve-engine", "qwen=/opt/adapter",
                                                 "--approve-data", "public", "--approve-calls", "5"});
    CHECK(consent.has_value());
    if (consent) {
        CHECK(consent->forWorkflow("w-000001").permits("qwen", true, "public", 4));
        CHECK(!consent->forWorkflow("w-000001").permits("qwen", true, "public", 5));
        CHECK(!consent->forWorkflow("w-000001").permits("other", true, "public", 0));
        CHECK(!consent->forWorkflow("w-000001").permits("qwen", true, "private", 0));
        CHECK(!consent->forWorkflow("w-000002").permits("qwen", true, "public", 0));
        CHECK(consent->bindsTo("qwen", "/opt/adapter"));
        CHECK(!consent->bindsTo("qwen", "/opt/other") && !consent->bindsTo("other", "/opt/adapter"));
    }
    CHECK(!parseOffMachineConsent({"--frontier", "owner_approved_run"}).has_value());
    CHECK(!parseOffMachineConsent({"--frontier", "owner_approved_run", "--approve-data", "private"}).has_value());
    CHECK(!parseOffMachineConsent({"--approve-engine", "qwen"}).has_value());
    CHECK(!parseOffMachineConsent({"--frontier", "owner_approved_run", "--approve-engine", "qwen"}).has_value());
    CHECK(!parseOffMachineConsent({"--frontier", "live"}).has_value());
    CHECK(!parseOffMachineConsent({"--frontier", "off"})->permits("qwen", true, "public", 0));
    {
        const std::string digest(64, 'a');
        const std::string pin = "demo:owner/name@1=" + digest;
        const auto approval = [](const std::vector<std::string>& pins) {
            std::vector<std::string> args{"--frontier", "owner_approved_run", "--approve-workflow", "w-000001",
                "--approve-engine", "worker=/opt/worker", "--approve-data", "synthetic", "--approve-calls", "1"};
            for (const auto& value : pins) args.insert(args.end(), {"--approve-part", value});
            return parseOffMachineConsent(args);
        };
        const auto granted = approval({pin, "demo:owner/helper@1=" + digest});
        CHECK(granted && granted->partProject == "demo" && granted->partPins.size() == 2);
        CHECK(granted && granted->forWorkflow("w-000002").partPins.empty());
        CHECK(!approval({pin, pin}));
        CHECK(!approval({pin, "other:owner/helper@1=" + digest}));
        CHECK(!approval({"demo:name=" + digest}));
        CHECK(!approval({"demo:owner/name=" + digest}));
        CHECK(!approval({":owner/name@1=" + digest}));
        CHECK(!approval({"../:owner/name@1=" + digest}));
        CHECK(!approval({pin + "a"}));
        CHECK(!approval({"demo:owner/name@1=" + std::string(64, 'A')}));
    }

    // D3: providerStop is the one source of truth for non-retryable provider stops across engine.cpp and planner_slices.cpp.
    {
        CHECK(providerStop("engine returned HTTP 422: provider_refused") == FailureClass::providerRefused);
        CHECK(providerStop("Learn more: https://www.anthropic.com/legal/aup") == FailureClass::providerRefused);
        CHECK(providerStop("the model declined the request (refusal)") == FailureClass::providerRefused);
        CHECK(providerStop("engine returned HTTP 502: You've hit your 5-hour limit · resets 12:30am") == FailureClass::quotaExhausted);
        CHECK(providerStop("engine returned HTTP 402: spend cap") == FailureClass::quotaExhausted);
        CHECK(providerStop("engine returned HTTP 401: invalid key") == FailureClass::authRequired);
        CHECK(providerStop("engine returned HTTP 403: forbidden") == FailureClass::authRequired);

        // Hosted chatCompleteMessages must not sleep/retry (5s+20s) on spent-limit 502, refusal 422/500, or auth 403.
        struct StopCase { int status; const char* body; FailureClass expected; };
        const StopCase cases[] = {
            {502, "You've hit your 5-hour limit \u00b7 resets 12:30am", FailureClass::quotaExhausted},
            {422, "provider_refused: policy", FailureClass::providerRefused},
            {500, "the model declined the request (refusal)", FailureClass::providerRefused},
            {403, "forbidden", FailureClass::authRequired},
        };
        for (const StopCase& tc : cases) {
            fake::Engine server({fake::Reply{.content = tc.body, .status = tc.status}});
            server.census = false;
            auto profile = EngineProfile::parse(server.profile() + ",offmachine=1");
            CHECK(profile.has_value() && profile->leavesMachine());
            if (!profile) continue;
            const auto t0 = std::chrono::steady_clock::now();
            const auto reply = chatCompleteMessages(*profile, {{"user", "ping"}}, 32, 10);
            const auto elapsed = std::chrono::steady_clock::now() - t0;
            CHECK(!reply.has_value());
            if (!reply) CHECK(providerStop(reply.error()) == tc.expected);
            CHECK_EQ(server.requestCount(), std::size_t{1});
            CHECK(elapsed < std::chrono::seconds{4});
        }
    }

    return finish();
}
