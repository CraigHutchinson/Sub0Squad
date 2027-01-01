#pragma once
/// @file engine_ladder.hpp
/// Configurable multi-engine escalation/fallback ladders (`ladder-1`) and owner-gated off-machine admission policy.

#include <cstddef>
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
    std::string partProject{};                  ///< Explicit in-house project, never the personal catalogue.
    std::map<std::string, std::string> partPins{}; ///< Exact canonical references and manifest digests approved for this run only.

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

/// One capability level in a role's ladder: its candidate engines, tried in order (a provider fault hops to the next), and the task attempts an item
/// spends here before it climbs to the next rung.
struct LadderRung
{
    int level = 0;
    std::string name;
    bool requiresOffMachine = false;  ///< Treat every candidate as off-machine: owner consent is needed whatever its profile says.
    std::vector<std::string> candidates;
    int maxTaskAttempts = 1;  ///< Task attempts on this rung before the next one; the last rung takes all that remain. A provider hop spends none.
};

/// Whether `role` completes chat messages (`chatCompleteMessages`) rather than running as a worker: such a role cannot use a command-line engine, and in a
/// ladder without rungs of its own it takes the planner's.
[[nodiscard]] bool completesChat(std::string_view role) noexcept;

/// Per-role ladder configuration (`ladder-1` JSON schema) and failover limits. Every field changes what runs; an unknown field is refused, so a typo
/// cannot pass for a setting.
struct LadderSpec
{
    int maxProviderHopsPerAttempt = 3;
    bool allowDegradeOnExhaustion = true;  ///< With no engine free at an item's rung or above, a lower rung serves rather than none.
    bool pauseWhenAllExhausted = true;     ///< With no engine free on any rung, the workflow pauses for the owner rather than failing.
    std::map<std::string, std::vector<LadderRung>> roles;

    /// Returns the ordered rungs configured for exactly `role`, or nullptr if none are present.
    [[nodiscard]] const std::vector<LadderRung>* rungsFor(std::string_view role) const noexcept;

    /// The rungs `role` climbs: its own, else (a role that completes chat messages) the planner's, else the `default` ones; nullptr when none apply.
    [[nodiscard]] const std::vector<LadderRung>* rungsOf(std::string_view role) const noexcept;

    /// The rung (an index into `rungs`) on which an item that has spent `taskAttempts` task attempts makes its next one: each rung takes its
    /// `maxTaskAttempts` in turn, and the last takes the rest.
    [[nodiscard]] static std::size_t rungAfter(const std::vector<LadderRung>& rungs, int taskAttempts) noexcept;

    /// Serializes this ladder specification as `ladder-1` JSON.
    [[nodiscard]] std::string toJson() const;

    /// Parses and validates a `ladder-1` JSON payload.
    [[nodiscard]] static std::expected<LadderSpec, std::string> fromJson(std::string_view text);
};

}  // namespace sub0squad
