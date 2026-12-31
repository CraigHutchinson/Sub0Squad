#include "sub0squad/failure_class.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <string>

namespace sub0squad {

namespace {

struct FailureClassMeta
{
    FailureClass value;
    std::string_view name;
    FailureCategory category;
};

constexpr std::array<FailureClassMeta, 24> kFailureTable{{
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
    {FailureClass::outsideReach, "outside_reach", FailureCategory::plan},
    {FailureClass::harnessDefect, "harness_defect", FailureCategory::harness},
    {FailureClass::workspaceCorrupt, "workspace_corrupt", FailureCategory::harness},
    {FailureClass::toolMissing, "tool_missing", FailureCategory::harness},
    {FailureClass::gateLost, "gate_lost", FailureCategory::harness},
    {FailureClass::providerRefused, "provider_refused", FailureCategory::harness},
}};

const FailureClassMeta& metaFor(FailureClass fc) noexcept
{
    for (const auto& entry : kFailureTable) {
        if (entry.value == fc) return entry;
    }
    return kFailureTable[0];
}

std::string lowered(std::string_view text)
{
    std::string out{text};
    std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool hasAny(const std::string& text, std::initializer_list<std::string_view> needles)
{
    return std::ranges::any_of(needles, [&](std::string_view needle) { return text.contains(needle); });
}

/// A provider declining a request under its usage policy: the bridge's own class word, the adapter's wording, or the link the provider's message carries.
bool policyRefusal(const std::string& lower) { return hasAny(lower, {"provider_refused", "anthropic.com/legal/aup", "declined the request (refusal)"}); }

/// A subscription's spent allowance, as the providers' command lines say it ("You've hit your 5-hour limit · resets 12:30am", "weekly limit reached").
bool spentLimit(const std::string& lower)
{
    if (hasAny(lower, {"usage limit", "out of extra usage"})) return true;
    if (!lower.contains("limit")) return false;
    return hasAny(lower, {"hit your ", "reached your ", "exceeded your "}) || (hasAny(lower, {"-hour limit", "five hour limit", "weekly limit", "daily limit", "session limit"}) && hasAny(lower, {"reset", "remaining", "reached"}));
}

}  // namespace

FailureClass classifyProviderError(std::string_view message)
{
    const std::string lower = lowered(message);
    if (policyRefusal(lower)) return FailureClass::providerRefused;
    if (spentLimit(lower)) return FailureClass::quotaExhausted;
    if (hasAny(lower, {"rate_limit", "rate limit", "429", "too many requests"})) return FailureClass::rateLimited;
    if (hasAny(lower, {"quota", "credit", "billing", "resource_exhausted"})) return FailureClass::quotaExhausted;
    if (hasAny(lower, {"auth", "401", "unauthorized", "api key", "invalid x-api-key"})) return FailureClass::authRequired;
    return FailureClass::engineUnavailable;
}

std::optional<FailureClass> providerStop(std::string_view error)
{
    const std::string lower = lowered(error);
    if (policyRefusal(lower)) return FailureClass::providerRefused;
    if (hasAny(lower, {"http 402", "quota", "resource_exhausted"}) || spentLimit(lower)) return FailureClass::quotaExhausted;
    if (hasAny(lower, {"http 401", "http 403"})) return FailureClass::authRequired;
    return std::nullopt;
}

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
    case FailureCategory::plan: return "plan";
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

}  // namespace sub0squad
