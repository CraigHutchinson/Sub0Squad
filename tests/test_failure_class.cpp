#include "check.hpp"
#include "sub0squad/failure_class.hpp"

#include <array>

using namespace sub0squad;

int main()
{
    {   // a spent subscription limit is a used-up quota, whatever status carried it (calc-haiku-10, calc-haiku-full-2: HTTP 502, and the runs failed)
        using sub0squad::FailureClass;
        for (const char* text : {"engine returned HTTP 502: {\"error\": \"engine_unavailable: claude reported an error: success You've hit your 5-hour limit \u00b7 resets 12:30am\"}",
                                 "You've hit your weekly limit \u00b7 resets Mon 9am", "Claude AI usage limit reached", "engine returned HTTP 402: spend cap",
                                 "RESOURCE_EXHAUSTED: quota exceeded", "Gemini Models Five Hour Limit reached \u00b7 resets 15:30"})
            CHECK(sub0squad::providerStop(text) == FailureClass::quotaExhausted);
        CHECK(sub0squad::classifyProviderError("You've hit your Opus limit") == FailureClass::quotaExhausted);
        CHECK(sub0squad::classifyProviderError("RESOURCE_EXHAUSTED: quota exceeded") == FailureClass::quotaExhausted);
        CHECK(sub0squad::classifyProviderError("Gemini Models Five Hour Limit reached \u00b7 resets 15:30") == FailureClass::quotaExhausted);
        CHECK(sub0squad::providerStop("engine returned HTTP 401: no") == FailureClass::authRequired);
        CHECK(sub0squad::providerStop("engine returned HTTP 403: forbidden") == FailureClass::authRequired);
        for (const char* text : {"engine returned HTTP 502: bad gateway", "engine returned HTTP 429: all bridge slots busy", "the reply reached its token limit", "rate limit, try later", ""})
            CHECK(!sub0squad::providerStop(text));
        CHECK(sub0squad::classifyProviderError("429 rate limit") == FailureClass::rateLimited);
        // The provider's refusal is its own class, ends the job's calls and is no passing fault, however it is worded or carried.
        for (const char* text : {"engine returned HTTP 422: {\"error\": \"provider_refused: the model's provider refused this request\"}",
                                 "API Error: the model can't help with this.\n\nLearn more: https://www.anthropic.com/legal/aup",
                                 "the model declined the request (refusal)"}) {
            CHECK(sub0squad::providerStop(text) == FailureClass::providerRefused);
            CHECK(sub0squad::classifyProviderError(text) == FailureClass::providerRefused);
        }
    }
    constexpr std::array<FailureClass, 24> kAllClasses{{
        FailureClass::quotaExhausted,
        FailureClass::rateLimited,
        FailureClass::authRequired,
        FailureClass::engineUnavailable,
        FailureClass::engineTimeout,
        FailureClass::protocolError,
        FailureClass::adapterMissing,
        FailureClass::compileError,
        FailureClass::testFailure,
        FailureClass::interfaceGap,
        FailureClass::nearPass,
        FailureClass::stuckNearPass,
        FailureClass::oversize,
        FailureClass::formatError,
        FailureClass::scopeViolation,
        FailureClass::unacceptedSection,
        FailureClass::intentMismatch,
        FailureClass::outsideReach,
        FailureClass::harnessDefect,
        FailureClass::workspaceCorrupt,
        FailureClass::sameFailures,
        FailureClass::toolMissing,
        FailureClass::gateLost,
        FailureClass::providerRefused,
    }};

    for (const FailureClass fc : kAllClasses) {
        const auto name = toString(fc);
        CHECK(!name.empty());
        const auto parsed = parseFailureClass(name);
        CHECK(parsed.has_value());
        if (parsed) CHECK(*parsed == fc);
    }

    CHECK(!parseFailureClass("not_a_failure").has_value());
    CHECK(!parseFailureClass("").has_value());

    CHECK_EQ(toString(FailureCategory::provider), std::string_view{"provider"});
    CHECK_EQ(toString(FailureCategory::task), std::string_view{"task"});
    CHECK_EQ(toString(FailureCategory::harness), std::string_view{"harness"});

    CHECK(failureCategory(FailureClass::quotaExhausted) == FailureCategory::provider);
    CHECK(!burnsTaskAttempt(FailureClass::quotaExhausted));

    CHECK_EQ(toString(FailureCategory::plan), std::string_view{"plan"});
    CHECK(failureCategory(FailureClass::outsideReach) == FailureCategory::plan && !burnsTaskAttempt(FailureClass::outsideReach));

    CHECK(failureCategory(FailureClass::compileError) == FailureCategory::task);
    CHECK(burnsTaskAttempt(FailureClass::compileError));

    CHECK(failureCategory(FailureClass::harnessDefect) == FailureCategory::harness);
    CHECK(!burnsTaskAttempt(FailureClass::harnessDefect));

    // What the kit core adds: the same tests again is the worker's; a missing tool or a lost gate is never charged to it.
    CHECK(burnsTaskAttempt(FailureClass::sameFailures));
    CHECK(failureCategory(FailureClass::toolMissing) == FailureCategory::harness);
    CHECK(failureCategory(FailureClass::gateLost) == FailureCategory::harness);
    CHECK(failureCategory(FailureClass::providerRefused) == FailureCategory::harness);
    CHECK(!burnsTaskAttempt(FailureClass::toolMissing) && !burnsTaskAttempt(FailureClass::gateLost));

    // The test-intent rule's refusal is the worker's: a test that does not do what it says spends a pass.
    CHECK(failureCategory(FailureClass::intentMismatch) == FailureCategory::task);
    CHECK(burnsTaskAttempt(FailureClass::intentMismatch));
    CHECK_EQ(toString(FailureClass::intentMismatch), std::string_view{"intent_mismatch"});

    // The words attempt records used to carry, and the daemon's own `exit`, are not failure classes.
    for (const char* word : {"engine", "compile", "tests", "gate", "format", "budget", "sections-missing", "skeleton", "exit"}) CHECK(!parseFailureClass(word).has_value());

    return finish();
}
