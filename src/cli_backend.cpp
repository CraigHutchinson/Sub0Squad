#include "sub0squad/cli_backend.hpp"

#include "json_util.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/process.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

std::string toLowerCopy(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (const char c : text) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return out;
}

bool containsAny(std::string_view haystackLower, std::initializer_list<std::string_view> needles) noexcept
{
    for (const auto needle : needles) {
        if (haystackLower.find(needle) != std::string_view::npos) return true;
    }
    return false;
}

FailureClass classifyClaudeError(std::string_view message) noexcept
{
    const std::string lower = toLowerCopy(message);
    if (containsAny(lower, {"rate_limit", "rate limit", "429", "too many requests"})) return FailureClass::rateLimited;
    if (containsAny(lower, {"quota", "credit", "usage limit", "billing"})) return FailureClass::quotaExhausted;
    if (containsAny(lower, {"auth", "401", "unauthorized", "api key", "invalid x-api-key"})) return FailureClass::authRequired;
    return FailureClass::engineUnavailable;
}

void extractClaudeUsage(simdjson::ondemand::object obj, UsageTelemetry& usage)
{
    for (auto uf : obj) {
        const std::string_view uk = uf.unescaped_key();
        auto uv = uf.value();
        if (uv.type().value() == simdjson::ondemand::json_type::null) continue;
        if (uk == "input_tokens") usage.promptTokens = uv.get_int64();
        else if (uk == "output_tokens") usage.completionTokens = uv.get_int64();
        else if (uk == "cache_read_input_tokens") usage.cachedTokens = uv.get_int64();
    }
}

}  // namespace

ExternalAdapterBackend::ExternalAdapterBackend(std::string backendName, std::vector<std::string> argvPrefix)
    : name_(std::move(backendName)), argvPrefix_(std::move(argvPrefix))
{
}

AdapterProbe ExternalAdapterBackend::probe() const
{
    AdapterProbe failed;
    failed.vendor = name_;
    failed.ready = false;
    if (argvPrefix_.empty()) {
        failed.missingPrereqs.push_back("empty adapter command");
        return failed;
    }
    sub0platform::ProcessSpec spec;
    spec.argv = argvPrefix_;
    spec.argv.push_back("probe");
    spec.stderrTo = sub0platform::Piped{};
    spec.newSession = true;

    const auto cap = sub0platform::runCaptured(spec, {.timeout = std::chrono::seconds{10}});
    if (!cap) {
        failed.missingPrereqs.push_back(cap.error().message);
        return failed;
    }
    if (!cap->status.exited() || cap->status.code != 0) {
        failed.missingPrereqs.push_back(cap->errorOutput.empty() ? "probe exited non-zero" : cap->errorOutput);
        return failed;
    }
    const auto parsed = AdapterProbe::fromJson(cap->output);
    if (!parsed) {
        failed.missingPrereqs.push_back(parsed.error());
        return failed;
    }
    return *parsed;
}

WorkerOutcome ExternalAdapterBackend::run(const WorkerTask& task) const
{
    WorkerOutcome out;
    out.identity.vendor = name_;
    out.identity.model = task.model.empty() ? name_ : task.model;

    if (argvPrefix_.empty()) {
        out.failureClass = FailureClass::adapterMissing;
        out.errorDetail = "empty adapter command";
        return out;
    }

    const fs::path artifactsDir{task.artifactsDir};
    std::error_code ec;
    fs::create_directories(artifactsDir, ec);
    if (ec) {
        out.failureClass = FailureClass::harnessDefect;
        out.errorDetail = "cannot create artifactsDir: " + ec.message();
        return out;
    }

    const fs::path taskPath = artifactsDir / "task.json";
    const fs::path outcomePath = artifactsDir / "outcome.json";
    if (const auto wr = sub0platform::writeFile(taskPath, task.toJson() + "\n"); !wr) {
        out.failureClass = FailureClass::harnessDefect;
        out.errorDetail = "cannot write task.json: " + wr.error().message;
        return out;
    }

    sub0platform::ProcessSpec spec;
    spec.argv = argvPrefix_;
    spec.argv.insert(spec.argv.end(), {"run", "--task", taskPath.string(), "--out", outcomePath.string()});
    if (!task.workspaceDir.empty() && fs::exists(task.workspaceDir, ec)) spec.cwd = task.workspaceDir;
    spec.stderrTo = sub0platform::Piped{};
    spec.newSession = true;
    for (const auto& [k, v] : task.env) spec.environment.set.emplace_back(k, v);

    const auto started = std::chrono::steady_clock::now();
    const auto cap = sub0platform::runCaptured(spec, {.timeout = std::chrono::seconds{std::max(1, task.timeoutSec)}});
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();

    if (!cap) {
        out.failureClass = FailureClass::adapterMissing;
        out.errorDetail = cap.error().message;
        out.usage.wallMs = elapsedMs;
        return out;
    }
    if (!cap->output.empty()) (void)sub0platform::writeFile(artifactsDir / "adapter-stdout.log", cap->output);
    if (!cap->errorOutput.empty()) (void)sub0platform::writeFile(artifactsDir / "adapter-stderr.log", cap->errorOutput);

    if (cap->timedOut) {
        out.failureClass = FailureClass::engineTimeout;
        out.errorDetail = "adapter exceeded timeout (" + std::to_string(task.timeoutSec) + "s)";
        out.usage.wallMs = elapsedMs;
        return out;
    }

    const std::string outcomeText = sub0platform::readFileText(outcomePath);
    if (outcomeText.empty()) {
        out.failureClass = FailureClass::protocolError;
        out.errorDetail = "adapter exited (" + std::to_string(cap->status.shellCode()) + ") without writing outcome.json";
        out.usage.wallMs = elapsedMs;
        return out;
    }

    auto parsed = WorkerOutcome::fromJson(outcomeText);
    if (!parsed) {
        out.failureClass = FailureClass::protocolError;
        out.errorDetail = parsed.error();
        out.usage.wallMs = elapsedMs;
        return out;
    }
    if (!parsed->usage.wallMs.has_value()) parsed->usage.wallMs = elapsedMs;
    return *parsed;
}

std::vector<std::string> buildClaudeCliArgs(const WorkerTask& task, std::string_view mcpConfigPath, bool restricted)
{
    std::vector<std::string> argv{
        "claude",
        "-p",
        "--bare",
        "--no-session-persistence",
        "--output-format",
        "stream-json",
        "--verbose",
    };
    if (restricted) argv.emplace_back("--restricted");
    if (!mcpConfigPath.empty()) {
        argv.emplace_back("--strict-mcp-config");
        argv.emplace_back("--mcp-config");
        argv.emplace_back(mcpConfigPath);
        argv.emplace_back("--tools");
        argv.emplace_back("");
    }
    if (!task.model.empty()) {
        argv.emplace_back("--model");
        argv.emplace_back(task.model);
    }
    argv.push_back(task.promptText);
    return argv;
}

WorkerOutcome parseClaudeStreamJson(std::string_view ndjson, std::string_view model, int exitCode, std::int64_t wallMs)
{
    WorkerOutcome out;
    out.identity.vendor = "claude";
    out.identity.model = model.empty() ? std::string{"claude"} : std::string{model};
    out.usage.wallMs = wallMs;

    bool sawError = false;
    std::string errorMessage;

    std::size_t pos = 0;
    while (pos < ndjson.size()) {
        const auto nl = ndjson.find('\n', pos);
        std::string_view line = nl == std::string_view::npos ? ndjson.substr(pos) : ndjson.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? ndjson.size() : nl + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
        while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
        if (line.empty()) continue;

        try {
            json::withObject(line, [&](simdjson::ondemand::object& obj) {
                std::string type;
                std::string subtype;
                bool isError = false;
                std::string resultText;
                std::string lineErr;

                for (auto field : obj) {
                    const std::string_view key = field.unescaped_key();
                    auto val = field.value();
                    if (key == "type") {
                        type = json::toString(val);
                    } else if (key == "subtype") {
                        subtype = json::toString(val);
                    } else if (key == "is_error") {
                        isError = val.get_bool();
                    } else if (key == "result" && val.type().value() == simdjson::ondemand::json_type::string) {
                        resultText = json::toString(val);
                    } else if (key == "total_cost_usd" && val.type().value() == simdjson::ondemand::json_type::number) {
                        out.usage.costUsd = val.get_double();
                    } else if (key == "usage" && val.type().value() == simdjson::ondemand::json_type::object) {
                        extractClaudeUsage(val.get_object(), out.usage);
                    } else if (key == "message" && val.type().value() == simdjson::ondemand::json_type::object) {
                        for (auto mf : val.get_object()) {
                            const std::string_view mk = mf.unescaped_key();
                            if (mk == "usage" && mf.value().type().value() == simdjson::ondemand::json_type::object) {
                                extractClaudeUsage(mf.value().get_object(), out.usage);
                            }
                        }
                    } else if (key == "error") {
                        if (val.type().value() == simdjson::ondemand::json_type::string) {
                            lineErr = json::toString(val);
                        } else if (val.type().value() == simdjson::ondemand::json_type::object) {
                            for (auto ef : val.get_object()) {
                                const std::string_view ek = ef.unescaped_key();
                                if (ek == "message" && ef.value().type().value() == simdjson::ondemand::json_type::string) {
                                    lineErr = json::toString(ef.value());
                                }
                            }
                        }
                    }
                }

                if (isError || type == "error" || subtype.find("error") != std::string::npos) {
                    sawError = true;
                    if (!lineErr.empty()) errorMessage = lineErr;
                    else if (!resultText.empty()) errorMessage = resultText;
                    else if (!subtype.empty()) errorMessage = subtype;
                }
            });
        } catch (const simdjson::simdjson_error&) {
            continue;
        }
    }

    if (sawError || exitCode != 0) {
        out.ok = false;
        out.errorDetail = errorMessage.empty() ? ("claude exited with code " + std::to_string(exitCode)) : errorMessage;
        out.failureClass = classifyClaudeError(out.errorDetail);
        return out;
    }

    out.ok = true;
    return out;
}

}  // namespace sub0squad
