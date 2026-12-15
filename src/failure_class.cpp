#include "sub0squad/failure_class.hpp"

#include <array>

namespace sub0squad {

namespace {

struct FailureClassMeta
{
    FailureClass value;
    std::string_view name;
    FailureCategory category;
    bool circuitBreaker;
};

constexpr std::array<FailureClassMeta, 22> kFailureTable{{
    {FailureClass::quotaExhausted, "quota_exhausted", FailureCategory::provider, true},
    {FailureClass::rateLimited, "rate_limited", FailureCategory::provider, true},
    {FailureClass::authRequired, "auth_required", FailureCategory::provider, true},
    {FailureClass::engineUnavailable, "engine_unavailable", FailureCategory::provider, true},
    {FailureClass::engineTimeout, "engine_timeout", FailureCategory::provider, false},
    {FailureClass::protocolError, "protocol_error", FailureCategory::provider, false},
    {FailureClass::adapterMissing, "adapter_missing", FailureCategory::provider, true},
    {FailureClass::compileError, "compile_error", FailureCategory::task, false},
    {FailureClass::testFailure, "test_failure", FailureCategory::task, false},
    {FailureClass::interfaceGap, "interface_gap", FailureCategory::task, false},
    {FailureClass::nearPass, "near_pass", FailureCategory::task, false},
    {FailureClass::stuckNearPass, "stuck_near_pass", FailureCategory::task, false},
    {FailureClass::sameFailures, "same_failures", FailureCategory::task, false},
    {FailureClass::oversize, "oversize", FailureCategory::task, false},
    {FailureClass::formatError, "format_error", FailureCategory::task, false},
    {FailureClass::scopeViolation, "scope_violation", FailureCategory::task, false},
    {FailureClass::unacceptedSection, "unaccepted_section", FailureCategory::task, false},
    {FailureClass::intentMismatch, "intent_mismatch", FailureCategory::task, false},
    {FailureClass::harnessDefect, "harness_defect", FailureCategory::harness, false},
    {FailureClass::workspaceCorrupt, "workspace_corrupt", FailureCategory::harness, false},
    {FailureClass::toolMissing, "tool_missing", FailureCategory::harness, false},
    {FailureClass::gateLost, "gate_lost", FailureCategory::harness, false},
}};

struct LegacyFailureMapping
{
    std::string_view legacyKind;
    FailureClass mapped;
};

constexpr std::array<LegacyFailureMapping, 10> kLegacyTable{{
    {"engine", FailureClass::engineUnavailable},
    {"oversize", FailureClass::oversize},
    {"compile", FailureClass::compileError},
    {"compile-outside-sections", FailureClass::compileError},
    {"tests", FailureClass::testFailure},
    {"gate", FailureClass::testFailure},
    {"format", FailureClass::formatError},
    {"budget", FailureClass::engineTimeout},
    {"sections-missing", FailureClass::unacceptedSection},
    {"skeleton", FailureClass::unacceptedSection},
}};

const FailureClassMeta& metaFor(FailureClass fc) noexcept
{
    for (const auto& entry : kFailureTable) {
        if (entry.value == fc) return entry;
    }
    return kFailureTable[0];
}

}  // namespace

FailureCategory failureCategory(FailureClass fc) noexcept
{
    return metaFor(fc).category;
}

bool burnsTaskAttempt(FailureClass fc) noexcept
{
    return failureCategory(fc) == FailureCategory::task;
}

bool triggersCircuitBreaker(FailureClass fc) noexcept
{
    return metaFor(fc).circuitBreaker;
}

std::string_view toString(FailureCategory cat) noexcept
{
    switch (cat) {
    case FailureCategory::provider: return "provider";
    case FailureCategory::task: return "task";
    case FailureCategory::harness: return "harness";
    }
    return "provider";
}

std::string_view toString(FailureClass fc) noexcept
{
    return metaFor(fc).name;
}

std::optional<FailureClass> parseFailureClass(std::string_view text) noexcept
{
    for (const auto& entry : kFailureTable) {
        if (entry.name == text) return entry.value;
    }
    return std::nullopt;
}

std::optional<FailureClass> classifyLegacyFailureKind(std::string_view kind) noexcept
{
    for (const auto& entry : kLegacyTable) {
        if (entry.legacyKind == kind) return entry.mapped;
    }
    return std::nullopt;
}

}  // namespace sub0squad
