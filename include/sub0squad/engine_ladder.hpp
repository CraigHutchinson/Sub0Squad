#pragma once
/// @file engine_ladder.hpp
/// Configurable multi-engine escalation/fallback ladders (`ladder-1`) and owner-gated off-machine admission policy.

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Controls whether prompts or data may leave the local machine.
enum class OffMachinePolicy
{
    off,
    stub,
    ownerApprovedRun,
};

/// Returns the canonical string form of an OffMachinePolicy.
[[nodiscard]] std::string_view toString(OffMachinePolicy p) noexcept;

/// Parses an OffMachinePolicy name ("off", "stub", "owner_approved_run").
[[nodiscard]] std::optional<OffMachinePolicy> parseOffMachinePolicy(std::string_view text) noexcept;

/// Explicit owner-controlled authorization scoping which off-machine engines and data classes may run.
struct OffMachineAuthorization
{
    OffMachinePolicy policy = OffMachinePolicy::off;
    std::vector<std::string> allowedEngines;
    std::vector<std::string> allowedDataClasses;
    int maxCalls = 0;
    std::string workflowId{};  ///< Owner-selected workflow. Empty never arms a live run.
    std::map<std::string, std::string, std::less<>> engineEndpoints{};  ///< Engine name to the program or URL the owner approved for it.

    /// Whether the owner approved exactly this program or URL under this engine name: a name alone confers nothing.
    [[nodiscard]] bool bindsTo(std::string_view engineId, std::string_view endpoint) const;

    /// Return a local-only policy outside the owner-selected run.
    [[nodiscard]] OffMachineAuthorization forWorkflow(std::string_view id) const;

    /// Returns true if an engine call is permitted under the active off-machine policy, allowlists, and call budget.
    [[nodiscard]] bool permits(std::string_view engineId, bool offMachine, std::string_view dataClass, int callsUsed) const noexcept;
};

/// Parse the owner's consent for one run from a daemon's arguments: `--frontier off|stub|owner_approved_run`, and for the last
/// `--approve-workflow ID`, `--approve-engine NAME=ENDPOINT` (repeatable: the engine and the exact program or URL), `--approve-data public|synthetic` and `--approve-calls N`.
/// Private data is never accepted here, and an incomplete consent is an error rather than a narrower one.
[[nodiscard]] std::expected<OffMachineAuthorization, std::string> parseOffMachineConsent(const std::vector<std::string>& args);

/// One capability level in a role's ladder, holding ordered or round-robin sibling engine candidates.
struct LadderRung
{
    int level = 0;
    std::string name;
    bool requiresOffMachine = false;
    std::vector<std::string> candidates;
    std::string selection = "ordered";
    int maxTaskAttempts = 1;
    std::vector<std::string> enterOn;
};

/// Per-role ladder configuration (`ladder-1` JSON schema) and failover limits.
struct LadderSpec
{
    int maxProviderHopsPerAttempt = 3;
    int maxTotalProviderFaultsPerWorkflow = 12;
    bool allowDegradeOnExhaustion = true;
    bool pauseWhenAllExhausted = true;
    std::map<std::string, std::vector<LadderRung>> roles;

    /// Returns the ordered rungs configured for `role`, or nullptr if none are present.
    [[nodiscard]] const std::vector<LadderRung>* rungsFor(std::string_view role) const noexcept;

    /// Serializes this ladder specification as `ladder-1` JSON.
    [[nodiscard]] std::string toJson() const;

    /// Parses and validates a `ladder-1` JSON payload.
    [[nodiscard]] static std::expected<LadderSpec, std::string> fromJson(std::string_view text);

    /// Builds a single-rung local default ladder for backwards compatibility with single-engine CLI runs.
    [[nodiscard]] static LadderSpec defaultLocal(std::string engineName, int maxLocalAttempts = 2);
};

}  // namespace sub0squad
