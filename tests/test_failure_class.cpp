#include "check.hpp"
#include "sub0squad/failure_class.hpp"

#include <array>

using namespace sub0squad;

int main()
{
    constexpr std::array<FailureClass, 18> kAllClasses{{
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
        FailureClass::harnessDefect,
        FailureClass::workspaceCorrupt,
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
    CHECK(triggersCircuitBreaker(FailureClass::quotaExhausted));
    CHECK(triggersCircuitBreaker(FailureClass::rateLimited));
    CHECK(triggersCircuitBreaker(FailureClass::authRequired));
    CHECK(triggersCircuitBreaker(FailureClass::engineUnavailable));
    CHECK(triggersCircuitBreaker(FailureClass::adapterMissing));
    CHECK(!triggersCircuitBreaker(FailureClass::engineTimeout));
    CHECK(!triggersCircuitBreaker(FailureClass::protocolError));

    CHECK(failureCategory(FailureClass::compileError) == FailureCategory::task);
    CHECK(burnsTaskAttempt(FailureClass::compileError));
    CHECK(!triggersCircuitBreaker(FailureClass::compileError));

    CHECK(failureCategory(FailureClass::harnessDefect) == FailureCategory::harness);
    CHECK(!burnsTaskAttempt(FailureClass::harnessDefect));
    CHECK(!triggersCircuitBreaker(FailureClass::harnessDefect));

    CHECK(classifyLegacyFailureKind("engine") == FailureClass::engineUnavailable);
    CHECK(classifyLegacyFailureKind("oversize") == FailureClass::oversize);
    CHECK(classifyLegacyFailureKind("compile") == FailureClass::compileError);
    CHECK(classifyLegacyFailureKind("compile-outside-sections") == FailureClass::compileError);
    CHECK(classifyLegacyFailureKind("tests") == FailureClass::testFailure);
    CHECK(classifyLegacyFailureKind("gate") == FailureClass::testFailure);
    CHECK(classifyLegacyFailureKind("format") == FailureClass::formatError);
    CHECK(classifyLegacyFailureKind("budget") == FailureClass::engineTimeout);
    CHECK(classifyLegacyFailureKind("sections-missing") == FailureClass::unacceptedSection);
    CHECK(classifyLegacyFailureKind("skeleton") == FailureClass::unacceptedSection);
    CHECK(!classifyLegacyFailureKind("unknown").has_value());

    return finish();
}
