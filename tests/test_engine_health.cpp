#include "check.hpp"
#include "sub0squad/engine_health.hpp"

using namespace sub0squad;

int main()
{
    EngineHealthStore health;
    CHECK(health.isEligible("eng-a", 100.0));
    CHECK(!health.stateOf("eng-a").has_value());

    // Rate-limit exponential cooldown (15s on 1st fault, 30s on 2nd) and explicit retryAfterSec override.
    health.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("eng-a", FailureClass::rateLimited, "429")});
    auto s = health.stateOf("eng-a");
    CHECK(s.has_value());
    if (s) {
        CHECK(s->status == EngineHealthStatus::cooldown);
        CHECK_EQ(s->consecutiveFaults, 1);
        CHECK(s->lastFault == FailureClass::rateLimited);
    }
    CHECK(!health.isEligible("eng-a", 110.0));
    CHECK(health.isEligible("eng-a", 115.0));
    CHECK_EQ(health.admissionLimit("eng-a", 110.0, 4), 0);
    CHECK_EQ(health.admissionLimit("eng-a", 115.0, 4), 1);

    health.apply(JournalRecord{2, 120.0, "engine.fault", enginebody::fault("eng-a", FailureClass::rateLimited, "429 again")});
    CHECK(!health.isEligible("eng-a", 145.0));
    CHECK(health.isEligible("eng-a", 150.0));

    health.apply(JournalRecord{3, 200.0, "engine.fault", enginebody::fault("eng-a", FailureClass::rateLimited, "retry-after", 45.0)});
    CHECK(!health.isEligible("eng-a", 240.0));
    CHECK(health.isEligible("eng-a", 245.0));

    // Four concurrent failures are one incident, not four sequential failed recovery trials.
    {
        EngineHealthStore concurrent;
        concurrent.apply(JournalRecord{1, 100.0, "engine.fault", enginebody::fault("cloud", FailureClass::engineUnavailable, "503", 0, 95)});
        concurrent.apply(JournalRecord{2, 101.0, "engine.fault", enginebody::fault("cloud", FailureClass::engineUnavailable, "503", 0, 96)});
        concurrent.apply(JournalRecord{3, 102.0, "engine.fault", enginebody::fault("cloud", FailureClass::engineUnavailable, "503", 0, 97)});
        auto state = concurrent.stateOf("cloud");
        CHECK(state && state->consecutiveFaults == 3);
        CHECK(state && state->retryCount == 0);
        CHECK(state && state->untilSec == 115.0);
        concurrent.apply(JournalRecord{4, 116.0, "engine.fault", enginebody::fault("cloud", FailureClass::engineUnavailable, "503", 0, 115)});
        state = concurrent.stateOf("cloud");
        CHECK(state && state->retryCount == 1);
        CHECK(state && state->untilSec == 146.0);
    }

    // Recovery resets faults and cooldown.
    health.apply(JournalRecord{4, 246.0, "engine.recovered", enginebody::recovered("eng-a")});
    s = health.stateOf("eng-a");
    CHECK(s.has_value() && s->status == EngineHealthStatus::healthy && s->consecutiveFaults == 0);
    CHECK(health.isEligible("eng-a", 246.0));
    CHECK_EQ(health.admissionLimit("eng-a", 246.0, 4), 4);

    // Quota exhaustion latches until reset or retryAfterSec expires.
    health.apply(JournalRecord{5, 300.0, "engine.fault", enginebody::fault("eng-a", FailureClass::quotaExhausted, "out of quota")});
    s = health.stateOf("eng-a");
    CHECK(s.has_value() && s->status == EngineHealthStatus::exhausted);
    CHECK(!health.isEligible("eng-a", 99999.0));

    // Operator recheck does not declare recovery: it admits at most one authorised trial.
    auto rechecked = health;
    rechecked.apply(JournalRecord{6, 301.0, "engine.recheck", enginebody::recovered("eng-a")});
    const auto recheckState = rechecked.stateOf("eng-a");
    CHECK(recheckState && recheckState->status == EngineHealthStatus::cooldown);
    CHECK_EQ(rechecked.admissionLimit("eng-a", 301.0, 4), 1);

    // Disabled stays ineligible regardless of time.
    health.apply(JournalRecord{6, 310.0, "engine.disabled", enginebody::disabled("eng-b", "operator disabled")});
    CHECK(!health.isEligible("eng-b", 99999.0));

    // Horizontal candidate selection with health + OffMachineAuthorization.
    LadderRung rung;
    rung.level = 2;
    rung.name = "frontier-mid";
    rung.requiresOffMachine = true;
    rung.candidates = {"eng-a", "eng-c", "eng-d"};

    const std::map<std::string, bool> locality{
        {"eng-a", true},
        {"eng-c", true},
        {"eng-d", true},
    };

    OffMachineAuthorization auth;
    auth.policy = OffMachinePolicy::off;
    CHECK(!health.selectCandidate(rung, auth, locality, "synthetic", 0, 400.0).has_value());

    auth.policy = OffMachinePolicy::ownerApprovedRun;
    auth.allowedEngines = {"eng-a", "eng-c", "eng-d"};
    auth.allowedDataClasses = {"synthetic"};
    auth.maxCalls = 5;

    // eng-a is quota-exhausted, so horizontal failover picks eng-c.
    const auto picked = health.selectCandidate(rung, auth, locality, "synthetic", 0, 400.0);
    CHECK(picked.has_value() && *picked == "eng-c");

    // If eng-c is disabled too, picks eng-d.
    health.apply(JournalRecord{7, 401.0, "engine.disabled", enginebody::disabled("eng-c", "bad key")});
    const auto picked2 = health.selectCandidate(rung, auth, locality, "synthetic", 0, 402.0);
    CHECK(picked2.has_value() && *picked2 == "eng-d");

    // If eng-d enters cooldown, none remain until cooldown expires.
    health.apply(JournalRecord{8, 403.0, "engine.fault", enginebody::fault("eng-d", FailureClass::engineUnavailable, "503", 10.0)});
    CHECK(!health.selectCandidate(rung, auth, locality, "synthetic", 0, 410.0).has_value());
    const auto pickedAfter = health.selectCandidate(rung, auth, locality, "synthetic", 0, 413.0);
    CHECK(pickedAfter.has_value() && *pickedAfter == "eng-d");

    // A fault reported by an in-flight job preserves the operator's disable.
    health.apply(JournalRecord{9, 420.0, "engine.fault", enginebody::fault("eng-b", FailureClass::rateLimited, "late failure", 5.0)});
    s = health.stateOf("eng-b");
    CHECK(s.has_value() && s->status == EngineHealthStatus::disabled && s->reason == "operator disabled" && s->updatedAt == 310.0);
    CHECK(!health.isEligible("eng-b", 99999.0));
    health.apply(JournalRecord{10, 426.0, "engine.recovered", enginebody::recovered("eng-b")});
    CHECK(health.isEligible("eng-b", 426.0));

    // Pins the rule that runs: the daemon records an `engine.fault` for every provider-category class, so a timeout or a protocol error cools the engine down as
    // an outage does (owner question in docs/core/backlog.md: should timeouts not trip the breaker?).
    for (const FailureClass timeoutLike : {FailureClass::engineTimeout, FailureClass::protocolError}) {
        CHECK(failureCategory(timeoutLike) == FailureCategory::provider);
        EngineHealthStore fresh;
        fresh.apply(JournalRecord{1, 500.0, "engine.fault", enginebody::fault("eng-t", timeoutLike, "timed out")});
        const auto t = fresh.stateOf("eng-t");
        CHECK(t.has_value() && t->status == EngineHealthStatus::cooldown && t->lastFault == timeoutLike && t->consecutiveFaults == 1);
        CHECK(!fresh.isEligible("eng-t", 501.0));
    }

    // A fault record naming no known class is skipped and counted, not read as an outage of the engine.
    {
        EngineHealthStore store;
        store.apply(JournalRecord{1, 600.0, "engine.fault", R"({"engineId":"eng-u","failureClass":"no_such_class","reason":"x"})"});
        store.apply(JournalRecord{2, 601.0, "engine.fault", R"({"engineId":"eng-u","reason":"no class at all"})"});
        CHECK(!store.stateOf("eng-u").has_value());
        CHECK(store.isEligible("eng-u", 602.0));
        CHECK_EQ(store.skippedFaults(), 2);
        store.apply(JournalRecord{3, 603.0, "engine.fault", enginebody::fault("eng-u", FailureClass::engineUnavailable, "503")});
        CHECK(store.stateOf("eng-u").has_value() && store.skippedFaults() == 2);
    }

    return finish();
}
