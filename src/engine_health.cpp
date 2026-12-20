#include "sub0squad/engine_health.hpp"

#include "json_util.hpp"

#include <algorithm>

namespace sub0squad {

namespace {

bool isExhaustionFault(FailureClass fc) noexcept
{
    return fc == FailureClass::quotaExhausted || fc == FailureClass::authRequired || fc == FailureClass::adapterMissing;
}

double computeCooldownSec(int consecutiveFaults, double retryAfterSec) noexcept
{
    if (retryAfterSec > 0.0) return retryAfterSec;
    const int shift = std::clamp(consecutiveFaults - 1, 0, 4);
    const double backoff = 15.0 * static_cast<double>(1 << shift);
    return std::min(300.0, backoff);
}

}  // namespace

std::string_view toString(EngineHealthStatus s) noexcept
{
    switch (s) {
    case EngineHealthStatus::healthy: return "healthy";
    case EngineHealthStatus::cooldown: return "cooldown";
    case EngineHealthStatus::exhausted: return "exhausted";
    case EngineHealthStatus::disabled: return "disabled";
    }
    return "healthy";
}

namespace enginebody {

std::string fault(std::string_view engineId, FailureClass fc, std::string_view reason, double retryAfterSec, double startedAt)
{
    json::Writer w;
    w.beginObject()
        .kv("engineId", engineId)
        .kv("failureClass", toString(fc))
        .kv("reason", reason);
    if (retryAfterSec > 0.0) w.kv("retryAfterSec", retryAfterSec);
    if (startedAt > 0.0) w.kv("startedAt", startedAt);
    w.endObject();
    return w.take();
}

std::string recovered(std::string_view engineId)
{
    json::Writer w;
    w.beginObject().kv("engineId", engineId).endObject();
    return w.take();
}

std::string disabled(std::string_view engineId, std::string_view reason)
{
    json::Writer w;
    w.beginObject().kv("engineId", engineId).kv("reason", reason).endObject();
    return w.take();
}

}  // namespace enginebody

void EngineHealthStore::apply(const JournalRecord& rec)
{
    if (rec.type != "engine.fault" && rec.type != "engine.recovered" && rec.type != "engine.disabled" && rec.type != "engine.recheck") return;
    std::string engineId;
    std::string fcName;
    std::string reason;
    double retryAfterSec = 0.0, startedAt = 0.0;
    try {
        json::withObject(rec.body, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = field.unescaped_key();
                auto val = field.value();
                if (key == "engineId") engineId = json::toString(val);
                else if (key == "failureClass") fcName = json::toString(val);
                else if (key == "reason") reason = json::toString(val);
                else if (key == "retryAfterSec") retryAfterSec = val.get_double();
                else if (key == "startedAt") startedAt = val.get_double();
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return;
    }
    if (engineId.empty()) return;
    // Every writer goes through `enginebody::fault`, so a fault naming no known class is not a record of this system: it is skipped and counted, not read as an outage.
    std::optional<FailureClass> fault;
    if (rec.type == "engine.fault") {
        fault = parseFailureClass(fcName);
        if (!fault) { ++skippedFaults_; return; }
    }

    auto& entry = entries_[engineId];
    if (rec.type == "engine.fault" && entry.status == EngineHealthStatus::disabled) return;
    entry.engineId = engineId;
    const double previousUpdate = entry.updatedAt;
    const bool overlap = entry.consecutiveFaults > 0 && startedAt > 0.0
        && startedAt < std::max(entry.untilSec, previousUpdate);
    entry.updatedAt = rec.ts;

    if (rec.type == "engine.recovered") {
        entry.status = EngineHealthStatus::healthy;
        entry.consecutiveFaults = 0;
        entry.retryCount = 0;
        entry.untilSec = 0.0;
        entry.reason.clear();
        entry.incidentStartedAt = 0.0;
        return;
    }
    if (rec.type == "engine.recheck") {
        if (entry.status != EngineHealthStatus::disabled) {
            entry.status = EngineHealthStatus::cooldown;
            entry.untilSec = rec.ts;
        }
        return;
    }
    if (rec.type == "engine.disabled") {
        entry.status = EngineHealthStatus::disabled;
        entry.reason = reason;
        entry.untilSec = 0.0;
        return;
    }

    const FailureClass fc = *fault;
    if (entry.consecutiveFaults == 0) entry.incidentStartedAt = rec.ts;
    else if (!overlap) ++entry.retryCount;
    ++entry.consecutiveFaults;
    // Older in-flight calls belong to the same outage, not successive failed recovery trials.
    // Honour an explicit longer retry hint, but never reopen or extend an outage just because more old calls fall over.
    if (overlap && !isExhaustionFault(fc)) {
        if (entry.untilSec > 0.0 && retryAfterSec > 0.0) entry.untilSec = std::max(entry.untilSec, rec.ts + retryAfterSec);
        return;
    }
    entry.lastFault = fc;
    entry.reason = reason;
    if (isExhaustionFault(fc)) {
        entry.status = EngineHealthStatus::exhausted;
        entry.untilSec = retryAfterSec > 0.0 ? rec.ts + retryAfterSec : 0.0;
    } else {
        entry.status = EngineHealthStatus::cooldown;
        entry.untilSec = rec.ts + computeCooldownSec(entry.retryCount + 1, retryAfterSec);
    }
}

bool EngineHealthStore::isEligible(std::string_view engineId, double nowSec) const noexcept
{
    const auto it = entries_.find(std::string{engineId});
    if (it == entries_.end()) return true;
    const auto& entry = it->second;
    switch (entry.status) {
    case EngineHealthStatus::healthy:
        return true;
    case EngineHealthStatus::disabled:
        return false;
    case EngineHealthStatus::cooldown:
        return nowSec >= entry.untilSec;
    case EngineHealthStatus::exhausted:
        return entry.untilSec > 0.0 && nowSec >= entry.untilSec;
    }
    return false;
}

int EngineHealthStore::admissionLimit(std::string_view engineId, double nowSec, int configuredSlots) const noexcept
{
    if (!isEligible(engineId, nowSec)) return 0;
    const auto it = entries_.find(std::string{engineId});
    if (it != entries_.end() && it->second.status != EngineHealthStatus::healthy) return std::min(1, configuredSlots);
    return configuredSlots;
}

std::optional<EngineHealthEntry> EngineHealthStore::stateOf(std::string_view engineId) const
{
    const auto it = entries_.find(std::string{engineId});
    if (it == entries_.end()) return std::nullopt;
    return it->second;
}

std::optional<std::string> EngineHealthStore::selectCandidate(
    const LadderRung& rung,
    const OffMachineAuthorization& auth,
    const std::map<std::string, bool>& engineOffMachine,
    std::string_view dataClass,
    int offMachineCallsUsed,
    double nowSec) const
{
    for (const auto& candidate : rung.candidates) {
        const auto offIt = engineOffMachine.find(candidate);
        const bool isOffMachine = (offIt != engineOffMachine.end() && offIt->second) || rung.requiresOffMachine;
        if (!auth.permits(candidate, isOffMachine, dataClass, offMachineCallsUsed)) continue;
        if (!isEligible(candidate, nowSec)) continue;
        return candidate;
    }
    return std::nullopt;
}

}  // namespace sub0squad
