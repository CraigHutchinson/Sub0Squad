#pragma once
/// @file failure_class.hpp
/// Two-axis failure taxonomy separating provider/infrastructure faults from task faults and harness defects.

#include <optional>
#include <string_view>

namespace sub0squad {

/// Broad axis of a failure: provider (engine/quota/network), task (code/tests/spec), harness (tool/workspace defect), or plan (a scaffold file or a missing
/// edge that the item at work can do nothing about).
enum class FailureCategory
{
    provider,
    task,
    harness,
    plan,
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
    outsideReach,
    harnessDefect,
    workspaceCorrupt,
    toolMissing,
    gateLost,
};

/// Maps a failure class to its broad routing axis.
[[nodiscard]] FailureCategory failureCategory(FailureClass fc) noexcept;

/// Returns true when the failure represents work quality and should consume a task attempt.
[[nodiscard]] bool burnsTaskAttempt(FailureClass fc) noexcept;

/// Returns the canonical snake_case name of a failure category.
[[nodiscard]] std::string_view toString(FailureCategory cat) noexcept;

/// Returns the canonical snake_case name of a failure class.
[[nodiscard]] std::string_view toString(FailureClass fc) noexcept;

/// Parses a canonical snake_case failure class name, or returns nullopt if unknown.
[[nodiscard]] std::optional<FailureClass> parseFailureClass(std::string_view text) noexcept;

/// What an engine's or provider's error text says went wrong: a rate limit, a used-up quota (a subscription's spent 5-hour or weekly limit included), a
/// refused key, or an engine that is down.
[[nodiscard]] FailureClass classifyProviderError(std::string_view message);

/// The class of an engine error that only the owner or time can cure (`quotaExhausted`, `authRequired`): every later call would meet it too. nullopt for any
/// other error. HTTP 402 is a cap or quota, 401 and 403 a refused key; a spent limit is known by its words, whatever status carried them.
[[nodiscard]] std::optional<FailureClass> providerStop(std::string_view error);

}  // namespace sub0squad
