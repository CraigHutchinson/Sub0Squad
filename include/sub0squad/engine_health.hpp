#pragma once
/// @file engine_health.hpp
/// Journal-rebuilt engine circuit breaker (`engine.fault`, `engine.recovered`, `engine.disabled`) and candidate selection.

#include "sub0squad/engine_ladder.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/journal.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace sub0squad {

/// Circuit-breaker state of a configured engine.
enum class EngineHealthStatus
{
    healthy,
    cooldown,
    exhausted,
    disabled,
};

/// Returns the canonical lowercase name of an EngineHealthStatus.
[[nodiscard]] std::string_view toString(EngineHealthStatus s) noexcept;

/// Replayed health record for one engine id.
struct EngineHealthEntry
{
    std::string engineId;
    EngineHealthStatus status = EngineHealthStatus::healthy;
    FailureClass lastFault = FailureClass::engineUnavailable;
    std::string reason;
    double untilSec = 0.0;
    int consecutiveFaults = 0;
    int retryCount = 0;  ///< sequential recovery trials which failed, excluding concurrent faults
    double updatedAt = 0.0;
    double incidentStartedAt = 0.0;
};

/// Journal body builders for engine health transitions.
namespace enginebody {
[[nodiscard]] std::string fault(std::string_view engineId, FailureClass fc, std::string_view reason, double retryAfterSec = 0.0, double startedAt = 0.0);
[[nodiscard]] std::string recovered(std::string_view engineId);
[[nodiscard]] std::string disabled(std::string_view engineId, std::string_view reason);
}  // namespace enginebody

/// Deterministic engine circuit-breaker state projected from journal records.
class EngineHealthStore
{
public:
    /// Applies one journal record if its type is `engine.fault`, `engine.recovered`, or `engine.disabled`.
    void apply(const JournalRecord& rec);

    /// Returns true if `engineId` is eligible to serve a request at UTC timestamp `nowSec`.
    [[nodiscard]] bool isEligible(std::string_view engineId, double nowSec) const noexcept;

    /// Admission during cooldown is zero; once due, a single trial is admitted until recovery.
    [[nodiscard]] int admissionLimit(std::string_view engineId, double nowSec, int configuredSlots) const noexcept;

    /// Returns the stored health entry for `engineId`, or nullopt if never faulted/recorded.
    [[nodiscard]] std::optional<EngineHealthEntry> stateOf(std::string_view engineId) const;

    /// The `engine.fault` records skipped because they named no known failure class (shown in the workflow status when not zero).
    [[nodiscard]] int skippedFaults() const noexcept { return skippedFaults_; }

    /// Picks the first eligible candidate in `rung` that also passes `OffMachineAuthorization::permits`.
    [[nodiscard]] std::optional<std::string> selectCandidate(
        const LadderRung& rung,
        const OffMachineAuthorization& auth,
        const std::map<std::string, bool>& engineOffMachine,
        std::string_view dataClass,
        int offMachineCallsUsed,
        double nowSec) const;

private:
    std::map<std::string, EngineHealthEntry> entries_;
    int skippedFaults_ = 0;
};

}  // namespace sub0squad
