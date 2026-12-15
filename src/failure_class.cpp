#include "sub0squad/failure_class.hpp"

#include <array>

namespace sub0squad {

namespace {

struct FailureClassMeta
{
    FailureClass value;
    std::string_view name;
    FailureCategory category;
};

constexpr std::array<FailureClassMeta, 22> kFailureTable{{
    {FailureClass::quotaExhausted, "quota_exhausted", FailureCategory::provider},
    {FailureClass::rateLimited, "rate_limited", FailureCategory::provider},
    {FailureClass::authRequired, "auth_required", FailureCategory::provider},
    {FailureClass::engineUnavailable, "engine_unavailable", FailureCategory::provider},
    {FailureClass::engineTimeout, "engine_timeout", FailureCategory::provider},
    {FailureClass::protocolError, "protocol_error", FailureCategory::provider},
    {FailureClass::adapterMissing, "adapter_missing", FailureCategory::provider},
    {FailureClass::compileError, "compile_error", FailureCategory::task},
    {FailureClass::testFailure, "test_failure", FailureCategory::task},
    {FailureClass::interfaceGap, "interface_gap", FailureCategory::task},
    {FailureClass::nearPass, "near_pass", FailureCategory::task},
    {FailureClass::stuckNearPass, "stuck_near_pass", FailureCategory::task},
    {FailureClass::sameFailures, "same_failures", FailureCategory::task},
    {FailureClass::oversize, "oversize", FailureCategory::task},
    {FailureClass::formatError, "format_error", FailureCategory::task},
    {FailureClass::scopeViolation, "scope_violation", FailureCategory::task},
    {FailureClass::unacceptedSection, "unaccepted_section", FailureCategory::task},
    {FailureClass::intentMismatch, "intent_mismatch", FailureCategory::task},
    {FailureClass::harnessDefect, "harness_defect", FailureCategory::harness},
    {FailureClass::workspaceCorrupt, "workspace_corrupt", FailureCategory::harness},
    {FailureClass::toolMissing, "tool_missing", FailureCategory::harness},
    {FailureClass::gateLost, "gate_lost", FailureCategory::harness},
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
