#include "sub0squad/work_findings.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/cli_backend.hpp"
#include "sub0squad/failure_class.hpp"
#include "agent_impl.hpp"
#include "context_desk.hpp"
#include "laid_files.hpp"
#include "sub0squad/context_policy.hpp"
#include "sub0squad/machine_paths.hpp"
#include "sub0squad/paths.hpp"

#include "json_util.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/call_usage.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/item_checks.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/engine.hpp"
#include "text_util.hpp"
#include "view.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <system_error>
#include <utility>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

fs::path resolveExecutable(const std::string& exe)
{
    if (exe.empty()) return {};
    if (exe.find('/') != std::string::npos || exe.find('\\') != std::string::npos) {
        std::error_code ec;
        const fs::path p{exe};
        return fs::exists(p, ec) ? p : fs::path{};
    }
    return sub0platform::findOnPath(exe);
}

std::string trimWhitespace(std::string_view s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return std::string{s};
}

void writeRunStoreRecord(const fs::path& storeDir, const std::string& item, int attempt, const WorkerOutcome& outcome)
{
    if (item.empty() || attempt < 1) return;
    const std::string writerName = "cli-" + item + "-a" + std::to_string(attempt);
    RunStoreWriter writer{RunStoreWriter::segmentPath(storeDir, writerName), "workflow", writerName};
    const std::string keyBase = "cli-turn/" + item + "/a" + std::to_string(attempt);
    const std::string outcomeJson = outcome.toJson();
    const std::string outcomeBodyId = storeBody(storeDir, outcomeJson);

    json::Writer cw;
    cw.beginObject()
        .kv("part", item)
        .kv("attempt", attempt)
        .kv("vendor", outcome.identity.vendor)
        .kv("model", outcome.identity.model)
        .kv("status", outcome.ok ? "ok" : "failed");
    if (outcome.failureClass.has_value()) cw.kv("failureClass", toString(*outcome.failureClass));
    if (!outcomeBodyId.empty()) cw.kv("outcomeBodyId", outcomeBodyId);
    cw.endObject();

    sub0canvas::ItemInput ctrl;
    ctrl.item = {"control", 0, "cli-turn",
                 item + " (" + outcome.identity.vendor + "/" + outcome.identity.model + ")",
                 outcome.ok ? "ok" : outcome.errorDetail, {}, keyBase};
    ctrl.data = cw.take();
    (void)writer.putItem("control", "squad-agent", ctrl);

    json::Writer bw;
    bw.beginObject()
        .kv("part", item)
        .kv("attempt", attempt)
        .kv("vendor", outcome.identity.vendor)
        .kv("model", outcome.identity.model)
        .key("promptTokens");
    if (outcome.usage.promptTokens.has_value()) bw.num(*outcome.usage.promptTokens);
    else bw.null();
    bw.key("completionTokens");
    if (outcome.usage.completionTokens.has_value()) bw.num(*outcome.usage.completionTokens);
    else bw.null();
    bw.key("wallMs");
    if (outcome.usage.wallMs.has_value()) bw.num(*outcome.usage.wallMs);
    else bw.null();
    bw.endObject();

    sub0canvas::ItemInput bench;
    bench.item = {"bench", 0, "cli-bench",
                  item + " a" + std::to_string(attempt),
                  outcome.usage.wallMs.has_value() ? (std::to_string(*outcome.usage.wallMs) + " ms") : std::string{"unknown wallMs"},
                  {}, "bench/" + keyBase};
    bench.data = bw.take();
    (void)writer.putItem("bench", "squad-agent", bench);

    sub0canvas::ActivityTouch touch;
    touch.actor = {"agent", writerName, "agent"};
    touch.conversation = {item, "", "", attempt};
    touch.part = item;
    touch.call = keyBase;
    touch.verb = outcome.ok ? "accepted" : "failed";
    touch.outcome = outcome.ok ? "served" : "failed";
    touch.reason = outcome.ok ? "" : outcome.errorDetail;
    touch.attempt = attempt;
    sub0canvas::ActivityTarget target;
    target.item = item;
    touch.targets.push_back(std::move(target));
    (void)writer.emitActivity(touch);
}

/// Claude's `input_tokens` are only the prompt tokens read afresh: the prompt is those, the ones written to the cache and the ones read from it.
void extractClaudeUsage(simdjson::ondemand::object obj, UsageTelemetry& usage)
{
    std::int64_t fresh = 0, written = 0, read = 0;
    bool prompt = false;
    for (auto uf : obj) {
        const std::string_view uk = uf.unescaped_key();
        auto uv = uf.value();
        if (uv.type().value() != simdjson::ondemand::json_type::number) continue;
        if (uk == "input_tokens") { fresh = uv.get_int64(); prompt = true; }
        else if (uk == "output_tokens") usage.completionTokens = uv.get_int64();
        else if (uk == "cache_read_input_tokens") { read = uv.get_int64(); usage.cachedTokens = read; prompt = true; }
        else if (uk == "cache_creation_input_tokens") { written = uv.get_int64(); usage.cacheWriteTokens = written; prompt = true; }
    }
    if (prompt) usage.promptTokens = fresh + written + read;
}

/// A provided file longer than this is shown folded to a worker that can open it: about four thousand tokens, past which pasting it whole costs more than
/// the reads it saves.
constexpr std::size_t kLargeProvided = 16000;
/// The tokens a worker's prompt is kept to, by folding what it is built on, when nobody said what its engine takes (`--prompt-tokens`).
constexpr std::size_t kPromptTokens = kHostedWindow - kHostedReply;
/// A cautious number of characters for each of them.
constexpr std::size_t kTokenChars = 3;

/// `source` in about `share` characters: its shape, and what it offers with every signature, whatever the share is. Who builds on a file it knows only by its length
/// guesses what it calls (emberwake-qwen-max-polish-3: 16 modules shown as a line count each, in nine passes).
std::string shapeOf(const std::string& path, const std::string& source, const std::string& focus, std::size_t share)
{
    const std::string offers = interfaceView(path, source);
    const std::string shape = agent::fileView(path, source, focus, share, false);
    const auto shown = [&](const std::string& line) {
        const std::string said = text::trimmed(line);
        return shape.contains(said.substr(0, said.find_first_of("(: ")));
    };
    if (std::ranges::all_of(text::linesOf(offers), shown)) return shape;
    return "What it offers:\n" + offers + (offers.size() + shape.size() <= share ? shape : "");
}

/// The accepted sources `item` is built with and its prompt does not hold yet: what its gate runs it with, so what it may rely on. Whole while they fit `room`
/// together (and `each`, for a worker that can open the rest), else folded (`shapeOf`): a share for each, the short ones first, so what they do not need goes to the
/// long ones.
/// `focus`, the failure, names what a fold leaves open. Those shown folded are added to `folded`.
std::string builtWith(const fs::path& dir, const Plan& plan, const WorkItem& item, const std::string& shown, const std::string& focus, std::size_t room, std::size_t each,
                      std::map<std::string, std::string>& folded)
{
    const auto closure = plan.dependencyClosure(item.id);
    std::vector<std::pair<std::string, AcceptedFile>> sources;
    for (auto& [path, file] : acceptedFiles(plan, dir, &closure)) {
        const WorkItem* owner = plan.find(file.item);
        if (std::ranges::contains(item.files, path) || (owner && workOf(*owner) == Work::tests) || shown.contains("=== FILE: " + path + " ===")) continue;
        sources.emplace_back(path, file);
    }
    std::ranges::stable_sort(sources, {}, [](const auto& source) { return source.second.text.size(); });
    std::string out;
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const auto& [path, file] = sources[i];
        const std::size_t share = std::min(each, room / (sources.size() - i));
        const bool whole = file.text.size() <= share;
        const std::string text = whole ? file.text : shapeOf(path, file.text, focus, share);
        if (!whole) folded[path] = file.text;
        out += std::format("\nBuilt with yours, accepted from '{}'{}:\n=== FILE: {} ===\n{}\n=== END FILE ===\n", file.item, whole ? "" : " (folded to its shape)", path, text);
        room -= std::min(room, text.size());
    }
    return out;
}

/// `file` as the last pass before the node was retried left it (`prior-retry-N/pass-M`): a retry begins the passes again, not the work.
std::string archivedDraft(const fs::path& nodeDir, const std::string& file)
{
    const auto newest = [](const fs::path& in, const std::string& prefix) {   // the numbered directories, the highest first
        std::map<int, fs::path, std::greater<>> found;
        std::error_code ec;
        for (fs::directory_iterator it(in, ec), end; !ec && it != end; it.increment(ec))
            if (const std::string name = it->path().filename().string(); name.starts_with(prefix)) found[std::atoi(name.c_str() + prefix.size())] = it->path();
        return found;
    };
    for (const auto& [n, archive] : newest(nodeDir, "prior-retry-"))
        for (const auto& [pass, dir] : newest(archive, "pass-"))
            if (std::string text = sub0platform::readFileText(dir / "out" / file); !text.empty()) return text;
    return {};
}

/// The names of the servers an MCP configuration starts (empty when it cannot be read).
std::vector<std::string> mcpServerNames(std::string_view config)
{
    std::vector<std::string> names;
    simdjson::dom::parser parser;
    const simdjson::padded_string padded{config};
    simdjson::dom::object root, servers;
    if (parser.parse(padded).get(root) || root["mcpServers"].get(servers)) return names;
    for (const auto& [name, value] : servers) names.emplace_back(name);
    return names;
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

std::vector<std::string> buildClaudeCliArgs(const WorkerTask& task, std::string_view mcpConfigPath, bool restricted, const std::vector<std::string>& mcpServers)
{
    std::vector<std::string> argv{
        "claude",
        "-p",
        "--setting-sources", "",   // no user or project settings, hooks or plugins; unlike --bare this keeps the machine's sign-in
        "--disable-slash-commands",
        "--no-session-persistence",
        "--output-format",
        "stream-json",
        "--verbose",
    };
    if (restricted) argv.emplace_back("--restricted");
    argv.emplace_back("--strict-mcp-config");   // always: a server the operator's own settings name would start without the workspace lock
    // Nobody answers a prompt in a headless run, so what the worker may use is allowed up front and the rest is refused without asking: with a canvas
    // server, its tools and no built-in one; without, the file tools, which --restricted keeps inside the workspace.
    std::string allowed;
    if (!mcpConfigPath.empty()) {
        argv.insert(argv.end(), {"--mcp-config", std::string{mcpConfigPath}, "--tools", ""});
        for (const auto& server : mcpServers) allowed += (allowed.empty() ? "mcp__" : ",mcp__") + server;
    } else {
        allowed = "Read,Write,Edit,Glob,Grep";
        argv.insert(argv.end(), {"--tools", allowed});
    }
    if (!allowed.empty()) argv.insert(argv.end(), {"--allowedTools", allowed});
    argv.insert(argv.end(), {"--permission-prompts", "none"});
    if (!task.model.empty()) {
        argv.emplace_back("--model");
        argv.emplace_back(task.model);
    }
    return argv;   // the prompt goes on stdin: a whole card with its files can be longer than one argument may be
}

std::expected<std::string, std::string> lockedMcpConfig(std::string_view config, std::string_view workspace)
{
    simdjson::dom::parser parser;
    const simdjson::padded_string padded{config};
    simdjson::dom::object root, servers;
    if (parser.parse(padded).get(root) || root["mcpServers"].get(servers))
        return std::unexpected("the MCP configuration is not an object with mcpServers, so its servers cannot be locked to the attempt");
    json::Writer w;
    w.beginObject().key("mcpServers").beginObject();
    for (const auto& [name, value] : servers) {
        simdjson::dom::object server;
        if (value.get(server)) return std::unexpected("MCP server '" + std::string{name} + "' is not an object, so it cannot be locked to the attempt");
        w.key(name).beginObject();
        simdjson::dom::object env;
        for (const auto& [key, field] : server)
            if (key != "env") w.kvRaw(key, simdjson::minify(field));
        w.key("env").beginObject();
        if (!server["env"].get(env))
            for (const auto& [key, field] : env)
                if (!key.starts_with("SUB0CANVAS_WORKSPACE")) w.kvRaw(key, simdjson::minify(field));
        w.kv("SUB0CANVAS_WORKSPACE", workspace).kv("SUB0CANVAS_WORKSPACE_LOCKED", "1").endObject().endObject();
    }
    w.endObject().endObject();
    return w.take();
}

WorkerOutcome parseClaudeStreamJson(std::string_view ndjson, std::string_view model, int exitCode, std::int64_t wallMs)
{
    WorkerOutcome out;
    out.identity.vendor = "claude";
    out.identity.model = model.empty() ? std::string{"claude"} : std::string{model};
    out.usage.wallMs = wallMs;

    bool sawError = false;
    std::string errorMessage, finalText;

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

                if (type == "result") finalText = resultText;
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
        out.failureClass = classifyProviderError(out.errorDetail);
        return out;
    }

    out.ok = true;
    // The developer option (harness_diagnostics.hpp): the worker's harness reports are in its last message. Other concerns are not read from it here.
    if (harnessDiagnosticsOn())
        for (Concern& c : takeConcernsOf(finalText, kHarnessConcernKind)) out.concerns.push_back(std::move(c));
    return out;
}

ClaudeCliBackend::ClaudeCliBackend(std::string mcpConfigPath, bool restricted, std::string claudeExe)
    : mcpConfigPath_(std::move(mcpConfigPath)), restricted_(restricted), claudeExe_(std::move(claudeExe))
{
}

AdapterProbe ClaudeCliBackend::probe() const
{
    AdapterProbe out;
    out.vendor = "claude";
    const fs::path resolved = resolveExecutable(claudeExe_);
    if (resolved.empty()) {
        out.ready = false;
        out.missingPrereqs.push_back("claude CLI not found: " + claudeExe_);
        return out;
    }

    sub0platform::ProcessSpec spec;
    spec.argv = {resolved.string(), "--version"};
    spec.stderrTo = sub0platform::Piped{};
    spec.newSession = true;

    const auto cap = sub0platform::runCaptured(spec, {.timeout = std::chrono::seconds{5}});
    if (!cap) {
        out.ready = false;
        out.missingPrereqs.push_back(cap.error().message);
        return out;
    }
    if (!cap->status.exited() || cap->status.code != 0) {
        out.ready = false;
        out.missingPrereqs.push_back(cap->errorOutput.empty() ? "claude --version exited non-zero" : trimWhitespace(cap->errorOutput));
        return out;
    }
    out.ready = true;
    const std::string ver = trimWhitespace(cap->output);
    if (!ver.empty()) out.version = ver;
    out.capabilities["mcp"] = true;
    out.capabilities["workspaceContainment"] = true;
    out.capabilities["structuredTelemetry"] = true;
    return out;
}

WorkerOutcome ClaudeCliBackend::run(const WorkerTask& task) const
{
    WorkerOutcome out;
    out.identity.vendor = "claude";
    out.identity.model = task.model.empty() ? std::string{"claude"} : task.model;

    const fs::path resolved = resolveExecutable(claudeExe_);
    if (resolved.empty()) {
        out.failureClass = FailureClass::adapterMissing;
        out.errorDetail = "claude CLI not found: " + claudeExe_;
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

    std::string mcpConfig = mcpConfigPath_;
    std::vector<std::string> servers;
    if (!mcpConfig.empty()) {
        const auto locked = lockedMcpConfig(sub0platform::readFileText(mcpConfig), fs::absolute(task.workspaceDir).string());
        mcpConfig = fs::absolute(artifactsDir / "mcp-locked.json").string();
        if (!locked || !sub0platform::writeFile(mcpConfig, *locked + "\n")) {
            out.failureClass = FailureClass::harnessDefect;
            out.errorDetail = locked ? "cannot write " + mcpConfig : locked.error();
            return out;
        }
        servers = mcpServerNames(*locked);
    }

    sub0platform::ProcessSpec spec;
    spec.argv = buildClaudeCliArgs(task, mcpConfig, restricted_, servers);
    spec.argv[0] = resolved.string();
    spec.stdinFrom = task.promptText;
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

    std::vector<std::string> artifacts;
    if (!cap->output.empty() && sub0platform::writeFile(artifactsDir / "claude-stdout.ndjson", cap->output).has_value()) {
        artifacts.emplace_back("claude-stdout.ndjson");
    }
    if (!cap->errorOutput.empty() && sub0platform::writeFile(artifactsDir / "claude-stderr.log", cap->errorOutput).has_value()) {
        artifacts.emplace_back("claude-stderr.log");
    }

    if (cap->timedOut) {
        out.failureClass = FailureClass::engineTimeout;
        out.errorDetail = "claude exceeded timeout (" + std::to_string(task.timeoutSec) + "s)";
        out.usage.wallMs = elapsedMs;
        out.nativeArtifacts = std::move(artifacts);
        return out;
    }

    out = parseClaudeStreamJson(cap->output, task.model, cap->status.shellCode(), elapsedMs);
    if (!out.ok && out.errorDetail.find("claude exited with code") == 0 && !cap->errorOutput.empty()) {
        out.errorDetail = trimWhitespace(cap->errorOutput);
        out.failureClass = classifyProviderError(out.errorDetail);
    }
    out.nativeArtifacts = std::move(artifacts);
    return out;
}

WorkerOutcome parseCodexJsonl(std::string_view jsonl, std::string_view model, int exitCode, std::int64_t wallMs)
{
    WorkerOutcome out;
    out.identity.vendor = "codex";
    out.identity.model = model.empty() ? std::string{"codex"} : std::string{model};
    out.usage.wallMs = wallMs;

    bool sawError = false;
    std::string errorMessage;

    std::size_t pos = 0;
    while (pos < jsonl.size()) {
        const auto nl = jsonl.find('\n', pos);
        std::string_view line = nl == std::string_view::npos ? jsonl.substr(pos) : jsonl.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? jsonl.size() : nl + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
        while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
        if (line.empty()) continue;

        try {
            json::withObject(line, [&](simdjson::ondemand::object& obj) {
                std::string type;
                std::string lineErr;
                std::string msg;
                for (auto field : obj) {
                    const std::string_view key = field.unescaped_key();
                    auto val = field.value();
                    if (key == "type") {
                        type = json::toString(val);
                    } else if (key == "message" && val.type().value() == simdjson::ondemand::json_type::string) {
                        msg = json::toString(val);
                    } else if (key == "error" && val.type().value() == simdjson::ondemand::json_type::object) {
                        for (auto ef : val.get_object()) {
                            const std::string_view ek = ef.unescaped_key();
                            if (ek == "message" && ef.value().type().value() == simdjson::ondemand::json_type::string) {
                                lineErr = json::toString(ef.value());
                            }
                        }
                    } else if (key == "usage" && val.type().value() == simdjson::ondemand::json_type::object) {
                        for (auto uf : val.get_object()) {
                            const std::string_view uk = uf.unescaped_key();
                            auto uv = uf.value();
                            if (uv.type().value() == simdjson::ondemand::json_type::null) continue;
                            if (uk == "input_tokens") out.usage.promptTokens = uv.get_int64();
                            else if (uk == "cached_input_tokens") out.usage.cachedTokens = uv.get_int64();
                            else if (uk == "output_tokens") out.usage.completionTokens = uv.get_int64();
                            else if (uk == "reasoning_output_tokens") out.usage.reasoningTokens = uv.get_int64();
                        }
                    }
                }
                if (type == "error" || type == "turn.failed") {
                    sawError = true;
                    if (!lineErr.empty()) errorMessage = lineErr;
                    else if (!msg.empty()) errorMessage = msg;
                }
            });
        } catch (const simdjson::simdjson_error&) {
            continue;
        }
    }

    if (sawError || exitCode != 0) {
        out.ok = false;
        out.errorDetail = errorMessage.empty() ? ("codex exited with code " + std::to_string(exitCode)) : errorMessage;
        out.failureClass = classifyProviderError(out.errorDetail);
        return out;
    }

    out.ok = true;
    return out;
}

int runCliAgent(const std::vector<std::string>& args)
{
    // Preserve native event streams for scenario-specific replay. The command follows -- verbatim.
    if (!args.empty() && args.front() == "--supervise") {
        if (args.size() < 7 || args[5] != "--") return 64;
        const auto limit = std::chrono::milliseconds{std::max(1, std::atoi(args[1].c_str()))};
        sub0platform::ProcessSpec spec;
        spec.argv.assign(args.begin() + 6, args.end());
        spec.stdoutTo = sub0platform::ToFile{args[2]};
        spec.stderrTo = sub0platform::ToFile{args[3]};
        spec.newSession = true;
        WorkerOutcome result;
        result.identity.vendor = "process";
        result.identity.model = "unspecified";
        result.identity.adapterVersion = "1";
        const auto start = std::chrono::steady_clock::now();
        auto child = sub0platform::spawn(spec);
        int code = 127;
        if (!child) {
            result.failureClass = FailureClass::adapterMissing;
            result.errorDetail = child.error().message;
        } else {
            auto status = child->wait(limit);
            if (!status) {
                child->kill();
                status = child->wait();
                result.failureClass = FailureClass::engineTimeout;
            } else if (status->shellCode() != 0) result.failureClass = FailureClass::engineUnavailable;
            code = status->shellCode();
            result.ok = !result.failureClass;
        }
        result.usage.wallMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        if (!args[4].empty() && child && result.failureClass != FailureClass::engineTimeout)
            result = parseCodexJsonl(sub0platform::readFileText(args[2]), args[4], code, *result.usage.wallMs);
        const auto line = result.toJson() + "\n";
        std::fwrite(line.data(), 1, line.size(), stdout);
        return code;
    }
    std::string backendKind = "adapter";
    std::vector<std::string> adapterCmd;
    std::string claudeExe = "claude";
    std::string mcpConfig;
    bool restricted = true;
    bool probeOnly = false;
    std::string workflowDir;
    std::string item;
    int attempt = 1;
    std::string workspace;
    std::string artifacts;
    std::string model, engineName;
    bool offMachine = false;
    std::string prompt;
    std::string promptFile;
    ContextPolicy context;
    std::vector<std::string> allowed;
    std::size_t promptTokens = kPromptTokens;
    int timeoutSec = 1500;   // the adapter's wait for a free bridge slot (10 min) and one request (10 min): killing it sooner throws a paid reply away

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& flag = args[i];
        auto need = [&](std::string& dst) -> bool {
            if (i + 1 >= args.size()) return false;
            dst = args[++i];
            return true;
        };
        if (flag == "--probe") probeOnly = true;
        else if (flag == "--backend") { if (!need(backendKind)) return 64; }
        else if (flag == "--adapter-cmd") { std::string tok; if (!need(tok)) return 64; adapterCmd.push_back(std::move(tok)); }
        else if (flag == "--claude-exe") { if (!need(claudeExe)) return 64; }
        else if (flag == "--mcp-config") { if (!need(mcpConfig)) return 64; }
        else if (flag == "--restricted") { std::string v; if (!need(v)) return 64; restricted = !(v == "0" || v == "false"); }
        else if (flag == "--workflow-dir") { if (!need(workflowDir)) return 64; }
        else if (flag == "--item") { if (!need(item)) return 64; }
        else if (flag == "--attempt") { std::string v; if (!need(v)) return 64; attempt = std::max(1, std::atoi(v.c_str())); }
        else if (flag == "--workspace") { if (!need(workspace)) return 64; }
        else if (flag == "--artifacts") { if (!need(artifacts)) return 64; }
        else if (flag == "--model") { if (!need(model)) return 64; }
        else if (flag == "--engine-name") { if (!need(engineName)) return 64; }
        else if (flag == "--off-machine") offMachine = true;   // the daemon says so when the engine's prompts leave this machine
        else if (flag == "--prompt") { if (!need(prompt)) return 64; }
        else if (flag == "--allow-write") { if (!need(allowed.emplace_back())) return 64; }
        else if (flag == "--context") {
            std::string v;
            if (!need(v)) return 64;
            const auto read = ContextPolicy::fromArg(v);
            if (!read) { std::fputs(("cli-agent: " + read.error() + "\n").c_str(), stderr); return 64; }
            context = *read;
        }
        else if (flag == "--prompt-tokens") { std::string v; if (!need(v)) return 64; promptTokens = static_cast<std::size_t>(std::max(1, std::atoi(v.c_str()))); }
        else if (flag == "--prompt-file") { if (!need(promptFile)) return 64; }
        else if (flag == "--timeout") { std::string v; if (!need(v)) return 64; timeoutSec = std::max(1, std::atoi(v.c_str())); }
        else {
            std::fputs(("cli-agent: unknown flag '" + flag + "'\n").c_str(), stderr);
            return 64;
        }
    }

    std::unique_ptr<IWorkerBackend> backend;
    if (backendKind == "claude") {
        backend = std::make_unique<ClaudeCliBackend>(mcpConfig, restricted, claudeExe);
    } else if (backendKind == "adapter") {
        if (adapterCmd.empty()) {
            std::fputs("cli-agent: --backend adapter requires at least one --adapter-cmd\n", stderr);
            return 64;
        }
        backend = std::make_unique<ExternalAdapterBackend>("adapter", std::move(adapterCmd));
    } else {
        std::fputs(("cli-agent: unknown --backend '" + backendKind + "' (expected claude or adapter)\n").c_str(), stderr);
        return 64;
    }

    if (probeOnly) {
        const AdapterProbe p = backend->probe();
        const std::string json = p.toJson() + "\n";
        std::fwrite(json.data(), 1, json.size(), stdout);
        return p.ready ? 0 : 1;
    }

    if (prompt.empty() && !promptFile.empty()) prompt = sub0platform::readFileText(promptFile);
    if (prompt.empty()) {
        std::fputs("cli-agent: --prompt or --prompt-file is required\n", stderr);
        return 64;
    }

    const fs::path attemptDir = (!workflowDir.empty() && !item.empty())
                                    ? (WorkflowLayout{fs::path{workflowDir}}.passDir(item, attempt))
                                    : fs::path{};
    if (artifacts.empty() && !attemptDir.empty()) artifacts = attemptDir.string();
    if (workspace.empty() && !attemptDir.empty()) {
        workspace = (attemptDir / "out").string();
        std::error_code ec;
        fs::create_directories(workspace, ec);
        if (ec) return 1;
    }
    if (workspace.empty() || artifacts.empty()) {
        std::fputs("cli-agent: --workspace/--artifacts (or --workflow-dir + --item) are required\n", stderr);
        return 64;
    }

    WorkerTask task;
    task.workspaceDir = workspace;
    task.artifactsDir = artifacts;
    task.promptText = prompt;
    // A worker with the canvas server can open what is not pasted: a large provided file is then shown folded, and whole in its workspace while it runs.
    const bool hasViews = backendKind == "claude" && !mcpConfig.empty() &&
                          std::ranges::any_of(mcpServerNames(sub0platform::readFileText(mcpConfig)), [](const std::string& name) { return name.contains("canvas"); });
    std::map<std::string, std::string> provided;   // path to text of the files shown folded
    // Only a worker with tools can open a file: an adapter's is one request. What it may see is then laid whole, by the paths the harness's own roles ask for.
    const bool laysAll = backendKind == "claude" && context.everyRoleAsks();
    std::optional<agent::ContextScope> scope;
    const bool leavesMachine = offMachine || backendKind == "claude";
    // The worker gets what the built-in agent's workers get: its card, the files it edits as they are now, why the pass before failed, and the project type.
    if (!workflowDir.empty())
        if (const auto plan = Plan::fromJson(readArtefact(workflowDir, artefact::plan, {})))
            if (const WorkItem* work = plan->find(item)) {
                const ItemChecks checks{workflowDir, *plan, item};
                long testCount = 0;
                pinAccepted(*plan, *work, attempt, workflowDir);
                const SentBack dispute = askedOf(workflowDir, item);
                // The draft it goes on from and why that one failed, as it stands now. One redone for a review or an enhancement did not fail.
                const GateVerdict last = ItemVerdicts{workflowDir, item}.last(attempt);
                agent::EarlierDraft draft = agent::earlierDraft(workflowDir, *work, item, attempt);
                const GateVerdict said = draft.files.empty() ? last : draft.verdict;
                const agent::DraftStart start = draft.origin.empty() ? agent::startFrom(checks, workflowDir, item, said, draft.files, attempt, dispute.now) : agent::DraftStart{said};
                if (start.handsOn) {
                    agent::handOn(workflowDir, item, said.pass, attempt);
                    WorkerOutcome outcome;
                    outcome.ok = true;
                    const std::string json = outcome.toJson() + "\n";
                    (void)sub0platform::writeFile(fs::path{artifacts} / "outcome.json", json);
                    std::fwrite(json.data(), 1, json.size(), stdout);
                    return 0;
                }
                std::string failure = start.verdict.passed() ? std::string{} : start.verdict.told();
                if (last.pass != attempt - 1)   // the pass before reached no gate: what stopped it is what there is to say of it
                    if (const std::string stopped = attemptFailureReason(WorkflowLayout{fs::path{workflowDir}}.passDir(item, attempt - 1)); !stopped.empty())
                        failure = stopped + (failure.empty() ? "" : "\nWhat the check said of the work before it:\n" + failure);
                // What every worker of the kit is told comes first, then who this one is (that checking is part of the work and how to push back, as the
                // built-in agent's workers are told), then its own card: the text the workers share is one prefix a provider's prompt cache keeps
                // (calc-haiku-3: the kit's brief came after each card, so Claude's cache wrote about twice what it read).
                const std::string brief = checks.brief();
                task.promptText = (brief.empty() ? std::string{} : "The project type:\n" + brief + "\n\n") +
                                  (plan->task.empty() ? std::string{} : "The whole request, of which your work is one part:\n" + plan->task + "\n\n") + stanceText("baseline", workOf(*work), WorkerShape::files) +
                                  "\n\n" + task.promptText;
                task.promptText += "\n\n" + agent::buildCard(workflowDir, *plan, *work, item, "baseline", testCount, hasViews ? kLargeProvided : std::string::npos, &provided, false);
                for (const std::string& said : {dispute.text, agent::reviewFindingsFor(workflowDir, item, attempt)})
                    if (!said.empty()) task.promptText += "\n" + said + "\n";
                // Each file to write once, as the worker is to change it: the draft whose failure it is told, or the project's text when that draft was accepted or
                // there is none (calc-haiku-full-6: the draft, the scaffold's stub and an accepted file the gate does not use were all shown as current).
                const auto accepted = acceptedFiles(*plan, workflowDir);
                const auto starting = checks.startingFiles();
                std::string own;
                for (const auto& file : work->files) {
                    const auto held = accepted.find(file);
                    std::string text, whose;
                    if (const auto at = draft.files.find(file); at != draft.files.end() && !(said.passed() && held != accepted.end())) {
                        text = at->second;
                        if (draft.origin.empty()) task.earlierWork.push_back(file);
                        whose = draft.origin.empty() ? ", your draft" : ", drafted before '" + draft.origin + "' was divided";
                    }
                    else if (held != accepted.end()) {   // the item's accepted file is its worker's own as much as a draft is (calc-haiku-full-15)
                        text = held->second.text;
                        task.earlierWork.push_back(file);
                    }
                    else if (text = archivedDraft(WorkflowLayout{fs::path{workflowDir}}.nodeDir(item), file); !text.empty()) whose = ", drafted before this work was begun again";
                    else if (const auto stub = starting.find(file); stub != starting.end()) text = stub->second;
                    if (text.empty()) continue;
                    own += "\nThe current content of " + file + whose + " (change it as the contract says):\n=== FILE: " + file + " ===\n" + text + "\n=== END FILE ===\n";
                    task.currentFiles[file] = std::move(text);
                }
                if (!failure.empty()) {
                    failure = fitText(failure, 12000, laysAll ? "@gate/" + item + ".txt" : "");
                    own += (draft.files.empty() || last.pass != attempt - 1 || said.pass == last.pass ? "\nYour last attempt failed its check:\n" : "\nThat draft is the best so far. It failed its check:\n") + failure + "\n";
                }
                const std::size_t room = promptTokens * kTokenChars, taken = task.promptText.size() + own.size();
                task.promptText += builtWith(workflowDir, *plan, *work, task.promptText, failure, room - std::min(room, taken), hasViews ? kLargeProvided : std::string::npos, provided);
                task.promptText += own;
                if (hasViews && !provided.empty()) {
                    task.promptText += "\n\nProvided files shown folded above are whole in your workspace: open what is hidden with the canvas server (canvas_zoom, canvas_grep):";
                    for (const auto& [path, text] : provided) task.promptText += " " + path;
                    task.promptText += "\n";
                }
                if (allowed.empty()) allowed = work->files;
                if (laysAll) {
                    scope = agent::ContextScope::open(workflowDir, &*plan, {agent::workerRole(workOf(*work)), item, attempt});
                    task.promptText += "\n\n" + renderPrompt("worker/laid-files", {{"index", scope->index(true)}, {"route", std::string{agent::askerOf(scope->reader().role).route}}});
                }
            }
    if (!hasViews) provided.clear();   // nothing would open them
    if (harnessDiagnosticsOn()) task.promptText += "\n\n" + harnessDiagnosticsPrompt();   // the developer option: at the end, so the shared prefix is the same
    if (leavesMachine) task.promptText = promptLeavingMachine(std::move(task.promptText));
    task.allowedWritePaths = std::move(allowed);
    task.model = model;
    task.timeoutSec = timeoutSec;
    task.offMachine = offMachine;

    // A Sub0Canvas MCP server the worker starts serves this attempt's directory and refuses every other (canvas-view-adoption.md step 9): it inherits these.
    sub0platform::setEnvironment("SUB0CANVAS_WORKSPACE", fs::absolute(workspace).string());
    sub0platform::setEnvironment("SUB0CANVAS_WORKSPACE_LOCKED", "1");
    // Laid into the workspace the canvas server is locked to, and taken out again before anything reads what the worker wrote.
    agent::LaidFiles laid{workspace, fs::path{artifacts} / "laid.txt"};
    const std::set<std::string> own(task.allowedWritePaths.begin(), task.allowedWritePaths.end());
    laid.lay(provided, own, leavesMachine);
    if (scope) laid.lay(scope->everything(), own, leavesMachine);
    WorkerOutcome outcome = backend->run(task);
    if (scope)
        if (const auto opened = agent::openedIn(sub0platform::readFileText(fs::path{artifacts} / "claude-stdout.ndjson"), laid.laid()); !opened.empty()) {
            const std::string writer = "cli-" + item + "-a" + std::to_string(attempt) + "-read";
            RunStoreWriter record{RunStoreWriter::segmentPath(fs::path{workflowDir} / "store", writer), fs::path{workflowDir}.filename().string(), writer};
            agent::ContextDesk desk{*scope, record, fs::path{workflowDir} / "store"};
            for (const std::string& path : opened) desk.opened(path, "call/" + item + "/a" + std::to_string(attempt) + "/cli");
        }
    for (const std::string& path : laid.remove()) std::fputs(("cli-agent: the worker changed " + path + ", which was laid to be read: the change is dropped\n").c_str(), stderr);
    // Harness reports are the developer option's data, never a concern the workflow routes (harness_diagnostics.hpp).
    if (harnessDiagnosticsOn())
        if (const std::vector<HarnessReport> reports = takeHarnessConcerns(outcome.concerns); !reports.empty() && !workflowDir.empty())
            (void)publishHarnessReports(fs::path{workflowDir}, "cli-" + item + "-a" + std::to_string(attempt), {"agent", item, engineName}, reports);
    if (!attemptDir.empty() && !outcome.concerns.empty()) {
        (void)recordConcerns(workflowDir, item, attempt, item, 1, outcome.concerns);
        publishConcerns(outcome.concerns);
    }
    // What the provider said it used: the daemon's ledger reads these, as it does a completion job's (none said: the record stays at 0).
    if (const UsageTelemetry& u = outcome.usage; u.promptTokens || u.completionTokens) {   // one request (squad_adapter.py, or the claude command line)
        CallUsage usage;
        usage.add(static_cast<double>(u.promptTokens.value_or(0)), static_cast<double>(u.completionTokens.value_or(0)), static_cast<double>(u.cachedTokens.value_or(0)),
                  static_cast<double>(u.cacheWriteTokens.value_or(0)), u.costUsd.value_or(0.0), u.finish);
        usage.report();
    }
    (void)sub0platform::writeFile(fs::path{artifacts} / "outcome.json", outcome.toJson() + "\n");
    if (!attemptDir.empty() && !engineName.empty()) {   // who built it and where its prompts went: the report's provenance reads this
        json::Writer record;
        record.beginObject().kv("schema", "cli-agent-record-1").kv("engine", engineName).kv("model", model).kvBool("offMachine", offMachine)
            .kv("concerns", static_cast<std::int64_t>(outcome.concerns.size())).endObject();
        (void)sub0platform::writeFile(attemptDir / "agent.json", record.take() + "\n");
    }

    if (!attemptDir.empty()) {
        if (outcome.ok) {
            clearAttemptFailure(attemptDir);
        } else {
            const FailureClass kind = outcome.failureClass.value_or(FailureClass::engineUnavailable);
            recordAttemptFailure(attemptDir, "agent", kind, outcome.errorDetail.empty() ? std::string{toString(kind)} : outcome.errorDetail);
        }
        const fs::path storeDir = fs::path{workflowDir} / "store";
        std::error_code ec;
        if (fs::exists(storeDir, ec)) writeRunStoreRecord(storeDir, item, attempt, outcome);
    }

    const std::string json = outcome.toJson() + "\n";
    std::fwrite(json.data(), 1, json.size(), stdout);
    return outcome.ok ? 0 : 1;
}

}  // namespace sub0squad
