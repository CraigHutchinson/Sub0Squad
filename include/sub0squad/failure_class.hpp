#pragma once
/// @file failure_class.hpp
/// Two-axis failure taxonomy separating provider/infrastructure faults from task faults and harness defects.

#include <optional>
#include <string_view>

namespace sub0squad {

/// Broad axis of a failure: provider (engine/quota/network), task (code/tests/spec), or harness (tool/workspace defect).
enum class FailureCategory
{
    provider,
    task,
    harness,
};

/// Specific failure class emitted by execution backends, gates, and adapters.
enum class FailureClass
{
    quotaExhausted,
    rateLimited,
    authRequired,
    engineUnavailable,
    engineTimeout,
    protocolError,
    adapterMissing,
    compileError,
    testFailure,
    interfaceGap,
    nearPass,
    stuckNearPass,
    sameFailures,
    oversize,
    formatError,
    scopeViolation,
    unacceptedSection,
    intentMismatch,
    harnessDefect,
    workspaceCorrupt,
    toolMissing,
    gateLost,
};

/// Maps a failure class to its broad routing axis.
[[nodiscard]] FailureCategory failureCategory(FailureClass fc) noexcept;

/// Returns true when the failure represents work quality and should consume a task attempt.
[[nodiscard]] bool burnsTaskAttempt(FailureClass fc) noexcept;

/// Returns true when the failure should trip or advance the engine health circuit breaker.
[[nodiscard]] bool triggersCircuitBreaker(FailureClass fc) noexcept;

/// Returns the canonical snake_case name of a failure category.
[[nodiscard]] std::string_view toString(FailureCategory cat) noexcept;

/// Returns the canonical snake_case name of a failure class.
[[nodiscard]] std::string_view toString(FailureClass fc) noexcept;

/// Parses a canonical snake_case failure class name, or returns nullopt if unknown.
[[nodiscard]] std::optional<FailureClass> parseFailureClass(std::string_view text) noexcept;

/// Maps legacy free-form attempt_failure kinds (engine, compile, tests, ...) into FailureClass.
[[nodiscard]] std::optional<FailureClass> classifyLegacyFailureKind(std::string_view kind) noexcept;

}  // namespace sub0squad
