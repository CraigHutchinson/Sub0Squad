#pragma once
/// @file cli_backend.hpp
/// C++23 supervised CLI worker backends (`ExternalAdapterBackend`, Claude CLI argv builder and stream-json parser) over `Sub0Platform`.

#include "sub0squad/worker_contract.hpp"

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Executes a registered `engine-adapter-1` executable under `Sub0Platform` process-group / job-object supervision.
class ExternalAdapterBackend final : public IWorkerBackend
{
public:
    /// Constructs a backend identified by `backendName` running `argvPrefix` followed by `probe` or `run`.
    ExternalAdapterBackend(std::string backendName, std::vector<std::string> argvPrefix);

    /// Returns the backend identifier.
    [[nodiscard]] std::string_view name() const noexcept override { return name_; }

    /// Runs `<argvPrefix> probe` without spending model tokens.
    [[nodiscard]] AdapterProbe probe() const override;

    /// Writes `agent-task-1`, supervises `<argvPrefix> run`, preserves logs, and parses `agent-outcome-1`.
    [[nodiscard]] WorkerOutcome run(const WorkerTask& task) const override;

private:
    std::string name_;
    std::vector<std::string> argvPrefix_;
};

/// Executes a Claude Code CLI worker directly in C++23 (`claude -p --bare --output-format stream-json ...`).
class ClaudeCliBackend final : public IWorkerBackend
{
public:
    /// Constructs a Claude Code CLI backend with optional MCP config path, `--restricted` scoping, and executable name/path.
    explicit ClaudeCliBackend(std::string mcpConfigPath = {}, bool restricted = true, std::string claudeExe = "claude");

    /// Returns `"claude"`.
    [[nodiscard]] std::string_view name() const noexcept override { return "claude"; }

    /// Checks if the Claude CLI executable exists and responds to `--version` without making API calls.
    [[nodiscard]] AdapterProbe probe() const override;

    /// Runs `claude -p ...` under `Sub0Platform` supervision and parses stream-json into `WorkerOutcome`.
    [[nodiscard]] WorkerOutcome run(const WorkerTask& task) const override;

private:
    std::string mcpConfigPath_;
    bool restricted_ = true;
    std::string claudeExe_;
};

/// The MCP configuration a hosted worker is given: every server's own `env` locks a Sub0Canvas server to `workspace` (canvas-view-adoption.md step 9), so
/// the lock does not depend on the command-line passing its environment on. A configuration that cannot be locked is refused, never passed through.
[[nodiscard]] std::expected<std::string, std::string> lockedMcpConfig(std::string_view config, std::string_view workspace);

/// Builds a non-interactive, containment-scoped `claude` CLI argument vector (validated against Claude Code 2.1.322 flags). The prompt is not in it: it
/// goes on the process's stdin. `mcpServers` are the servers of the configuration at `mcpConfigPath`, whose tools are the only ones allowed; without a
/// configuration the file tools are, confined to the workspace by `--restricted`. No `--bare`: it reads only `ANTHROPIC_API_KEY`, never the machine's sign-in.
[[nodiscard]] std::vector<std::string> buildClaudeCliArgs(const WorkerTask& task, std::string_view mcpConfigPath, bool restricted = true,
                                                          const std::vector<std::string>& mcpServers = {});

/// Parses `claude -p --output-format stream-json --verbose` NDJSON lines into a normalized `WorkerOutcome`.
[[nodiscard]] WorkerOutcome parseClaudeStreamJson(std::string_view ndjson, std::string_view model, int exitCode, std::int64_t wallMs);

/// Parses `codex exec --json` JSONL events into a normalized `WorkerOutcome` (keeping unknown metrics `std::nullopt`).
[[nodiscard]] WorkerOutcome parseCodexJsonl(std::string_view jsonl, std::string_view model, int exitCode, std::int64_t wallMs);

/// CLI entrypoint for `sub0squad cli-agent [--probe] --backend <claude|adapter> ...`.
[[nodiscard]] int runCliAgent(const std::vector<std::string>& args);

}  // namespace sub0squad
