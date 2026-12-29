#pragma once
/// @file worker_contract.hpp
/// Unified L4 worker execution contract (`adapter-probe-1`, `agent-task-1`, `agent-outcome-1`) shared across C++23 completion and CLI backends.

#include "sub0squad/failure_class.hpp"
#include "sub0squad/stance.hpp"

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Honest usage telemetry for one worker run; unavailable metrics remain `std::nullopt` (`null` in JSON, never `0`).
struct UsageTelemetry
{
    std::optional<std::int64_t> promptTokens;
    std::optional<std::int64_t> completionTokens;
    std::optional<std::int64_t> cachedTokens;      ///< prompt tokens read from the provider's prompt cache (part of promptTokens)
    std::optional<std::int64_t> cacheWriteTokens;  ///< prompt tokens written to the provider's prompt cache (part of promptTokens, priced above input)
    std::optional<std::int64_t> reasoningTokens;
    std::optional<std::int64_t> reviewerTokens;
    std::optional<std::int64_t> wallMs;
    std::optional<double> costUsd;
    std::string finish;                            ///< how the reply ended, as the provider said it (`replyEnd`); "" when it did not
};

/// Non-secret engine and adapter provenance recorded with an outcome.
struct WorkerIdentity
{
    std::string vendor;
    std::string adapterVersion;
    std::string cliVersion;
    std::string model;
    std::string settingsFingerprint;
};

/// Normalized tool invocation recorded during a worker run.
struct WorkerToolCall
{
    std::string kind;
    std::string name;
    std::string target;
    bool ok = true;
};

/// Result of probing an engine backend's readiness without spending model tokens (`adapter-probe-1`).
struct AdapterProbe
{
    std::string vendor;
    bool ready = false;
    std::optional<std::string> version;
    std::map<std::string, bool> capabilities;
    std::vector<std::string> missingPrereqs;

    /// Serializes this probe result as `adapter-probe-1` JSON.
    [[nodiscard]] std::string toJson() const;

    /// Parses and validates an `adapter-probe-1` JSON payload.
    [[nodiscard]] static std::expected<AdapterProbe, std::string> fromJson(std::string_view text);
};

/// Input task passed to a worker backend (`agent-task-1`).
struct WorkerTask
{
    std::string workspaceDir;
    std::string artifactsDir;
    std::string promptText;   ///< All the worker is told of its work: an adapter adds only how its reply is to be written.
    std::map<std::string, std::string> currentFiles;  ///< The files to write as `promptText` shows them, whole: what an edit in a reply applies to. Never to be shown again.
    std::vector<std::string> earlierWork;   ///< Those of `currentFiles` this worker wrote on an earlier pass, in its draft or as accepted: a finished reply that leaves one out keeps it as it is. Never a stub.
    std::string model;
    std::vector<std::string> allowedWritePaths;
    std::vector<std::string> readOnlyPaths;
    int timeoutSec = 300;
    std::map<std::string, std::string> env;
    bool offMachine = false;  ///< The owner approved this task's prompt leaving the machine: an adapter that sends to a hosted model refuses a task without it.

    /// Serializes this task as `agent-task-1` JSON.
    [[nodiscard]] std::string toJson() const;

    /// Parses and validates an `agent-task-1` JSON payload.
    [[nodiscard]] static std::expected<WorkerTask, std::string> fromJson(std::string_view text);
};

/// Normalized result returned by any worker backend (`agent-outcome-1`).
struct WorkerOutcome
{
    bool ok = false;
    std::optional<FailureClass> failureClass;
    std::optional<double> retryAfterSec;
    WorkerIdentity identity;
    UsageTelemetry usage;
    std::vector<WorkerToolCall> toolCalls;
    std::vector<std::string> nativeArtifacts;
    std::vector<Concern> concerns;  ///< Optional worker push-back, routed by the normal workflow.
    std::string errorDetail;

    /// Serializes this outcome as `agent-outcome-1` JSON.
    [[nodiscard]] std::string toJson() const;

    /// Parses and validates an `agent-outcome-1` JSON payload.
    [[nodiscard]] static std::expected<WorkerOutcome, std::string> fromJson(std::string_view text);
};

/// Abstract interface implemented by completion and CLI worker backends.
class IWorkerBackend
{
public:
    virtual ~IWorkerBackend() = default;

    /// Stable backend identifier.
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;

    /// Checks readiness and capabilities without making billable model calls.
    [[nodiscard]] virtual AdapterProbe probe() const = 0;

    /// Executes one supervised worker task and returns its normalized outcome.
    [[nodiscard]] virtual WorkerOutcome run(const WorkerTask& task) const = 0;
};

}  // namespace sub0squad
