#include "check.hpp"
#include "recorded.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"
#include "sub0squad/cli_backend.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/run_record.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;
using namespace sub0squad;

int main(int argc, char** argv)
{
    // The hosted adapter's real outcome is one this contract accepts (it once reported `ok` where `status` is required, so no hosted result was ever used).
    {
        const fs::path dir = fs::temp_directory_path() / "sub0squad-hosted-adapter";
        fs::remove_all(dir);
        fs::create_directories(dir / "nodes" / "dev-a" / "pass-1" / "out");
        const fs::path wrapper = dir / "fake_provider.py";
        (void)sub0platform::writeFile(wrapper,
            "import sys\n"
            "sys.path.insert(0, sys.argv.pop(1))\n"
            "import squad_adapter as adapter\n"
            "adapter.PROVIDERS['fake'] = lambda model, prompt: ('=== CONCERN: wrong ===\\nExample tests/a.test.mjs expects a contradictory value.\\n=== END CONCERN ===\\n=== FILE: a.txt ===\\nhi\\n=== END ===\\n', {'promptTokens': 3, 'completionTokens': 2})\n"
            "sys.exit(adapter.main(sys.argv[1:]))\n");
#ifdef _WIN32
        const char* python = "python";
#else
        const char* python = "python3";
#endif
        ExternalAdapterBackend backend("adapter", {python, wrapper.string(), std::string{SUB0SQUAD_SOURCE_DIR} + "/validation/antigravity_sandbox"});
        WorkerTask task;
        task.artifactsDir = (dir / "nodes" / "dev-a" / "pass-1").string();
        task.workspaceDir = task.artifactsDir + "/out";
        task.promptText = "write a.txt";
        task.allowedWritePaths = {"a.txt"};
        task.model = "fake-model";
        task.timeoutSec = 60;
        // Unapproved to leave the machine, the adapter sends nothing.
        const WorkerOutcome unapproved = backend.run(task);
        CHECK(!unapproved.ok && unapproved.errorDetail.contains("not approved to leave"));
        task.offMachine = true;
        const WorkerOutcome done = backend.run(task);
        CHECK(done.ok);
        CHECK_EQ(done.errorDetail, std::string{});
        CHECK(done.concerns.size() == 1 && done.concerns.front().kind == "wrong" && done.concerns.front().text.find("tests/a.test.mjs") != std::string::npos);
        task.allowedWritePaths = {"a.txt", "b.txt"};
        const WorkerOutcome short_ = backend.run(task);
        CHECK(!short_.ok);
        CHECK(short_.failureClass == std::optional<FailureClass>{FailureClass::formatError});
        CHECK(short_.failureClass && burnsTaskAttempt(*short_.failureClass));
        CHECK(short_.errorDetail.find("b.txt") != std::string::npos);
        // A reply the model ended itself is whole without its last END line; one cut at the token limit is not.
        for (const char* finish : {"stop", "continued", "length"}) {
            (void)sub0platform::writeFile(wrapper,
                std::string{"import sys\n"
                "sys.path.insert(0, sys.argv.pop(1))\n"
                "import squad_adapter as adapter\n"
                "adapter.PROVIDERS['fake'] = lambda model, prompt: ('=== FILE: a.txt ===\\nhi\\n', {'finish': '"} + finish + "'})\n"
                "sys.exit(adapter.main(sys.argv[1:]))\n");
            task.allowedWritePaths = {"a.txt"};
            const WorkerOutcome unclosed = backend.run(task);
            CHECK_EQ(unclosed.ok, std::string_view{finish} != "length");
            CHECK_EQ(unclosed.usage.finish, std::string{finish});   // the ledger is told how it ended, not left to guess it from the error's words
            CHECK(unclosed.ok || unclosed.errorDetail.find("cut off") != std::string::npos);
        }
        // A bridge whose slots are all taken refuses with 429 and charges nothing: the job waits and asks again, and the refusal is not its outcome.
        (void)sub0platform::writeFile(wrapper,
            "import io, sys, urllib.error\n"
            "sys.path.insert(0, sys.argv.pop(1))\n"
            "import squad_adapter as adapter\n"
            "adapter.time.sleep = lambda seconds: None\n"
            "asked = []\n"
            "def busy(model, prompt):\n"
            "    asked.append(prompt)\n"
            "    if len(asked) < int(model.split('-')[1]): raise urllib.error.HTTPError('u', 429, 'busy', {}, io.BytesIO(b'{\"error\": \"all bridge slots busy\"}'))\n"
            "    return '=== FILE: a.txt ===\\nhi\\n=== END ===\\n', {}\n"
            "adapter.PROVIDERS['fake'] = busy\n"
            "sys.exit(adapter.main(sys.argv[1:]))\n");
        task.model = "fake-3";
        CHECK(backend.run(task).ok);
        task.model = "fake-1000";   // never free: the wait is bounded and the refusal is then the outcome
        const WorkerOutcome refused = backend.run(task);
        CHECK(!refused.ok && refused.failureClass == std::optional<FailureClass>{FailureClass::rateLimited});
        // A provider's own 429 is not repeated, and what it said still reaches the outcome.
        (void)sub0platform::writeFile(wrapper,
            "import io, sys, urllib.error\n"
            "sys.path.insert(0, sys.argv.pop(1))\n"
            "import squad_adapter as adapter\n"
            "asked = []\n"
            "def spent(model, prompt):\n"
            "    asked.append(prompt)\n"
            "    code = 'insufficient_quota' if len(asked) == 1 else 'asked_twice'\n"
            "    raise urllib.error.HTTPError('u', 429, 'no', {}, io.BytesIO(('{\"error\": \"%s\"}' % code).encode()))\n"
            "adapter.PROVIDERS['fake'] = spent\n"
            "sys.exit(adapter.main(sys.argv[1:]))\n");
        const WorkerOutcome spent = backend.run(task);
        CHECK(!spent.ok && spent.failureClass == std::optional<FailureClass>{FailureClass::quotaExhausted});
        fs::remove_all(dir);
    }

    // 1. AdapterProbe, WorkerTask, and WorkerOutcome JSON round-trips with nullopt preservation.
    {
        AdapterProbe p;
        p.vendor = "claude";
        p.ready = true;
        p.version = "2.1.322";
        p.capabilities["mcp"] = true;
        const auto reparsed = AdapterProbe::fromJson(p.toJson());
        CHECK(reparsed.has_value());
        if (reparsed) {
            CHECK_EQ(reparsed->vendor, std::string{"claude"});
            CHECK(reparsed->ready);
            CHECK(reparsed->version == std::optional<std::string>{"2.1.322"});
            CHECK(reparsed->capabilities.at("mcp"));
        }

        WorkerTask t;
        t.workspaceDir = "/tmp/ws";
        t.artifactsDir = "/tmp/art";
        t.promptText = "Fix bug";
        t.model = "ok";
        t.allowedWritePaths = {"src/a.cpp"};
        t.timeoutSec = 45;
        t.currentFiles = {{"src/a.cpp", "int a;\n"}};
        const auto tBack = WorkerTask::fromJson(t.toJson());
        CHECK(tBack.has_value() && tBack->currentFiles == t.currentFiles);
        CHECK(tBack.has_value() && tBack->timeoutSec == 45 && tBack->model == "ok" && !tBack->offMachine && !t.toJson().contains("offMachine"));
        // The owner's approval for the prompt to leave the machine reaches the adapter, which refuses a hosted call without it.
        t.offMachine = true;
        const auto hosted = WorkerTask::fromJson(t.toJson());
        CHECK(hosted.has_value() && hosted->offMachine);

        WorkerOutcome unknownUsage;
        unknownUsage.ok = true;
        unknownUsage.identity = {"mock", "1.0", "1.0", "unknown_telemetry", "fp"};
        unknownUsage.usage.wallMs = 15;
        const std::string json = unknownUsage.toJson();
        CHECK(json.find("\"promptTokens\":null") != std::string::npos);
        CHECK(json.find("\"costUsd\":null") != std::string::npos);
        const auto oBack = WorkerOutcome::fromJson(json);
        CHECK(oBack.has_value());
        if (oBack) {
            CHECK(oBack->ok);
            CHECK(!oBack->usage.promptTokens.has_value());
            CHECK(!oBack->usage.completionTokens.has_value());
            CHECK(!oBack->usage.costUsd.has_value());
            CHECK(oBack->usage.wallMs == std::optional<std::int64_t>{15});
        }
    }

    // 2. ExternalAdapterBackend against mock_adapter.py via Sub0Platform process supervision.
    {
        const fs::path pythonExe = sub0platform::findOnPath("python3");
        CHECK(!pythonExe.empty());
        const fs::path mockScript = fs::path{SUB0SQUAD_SOURCE_DIR} / "validation" / "antigravity_sandbox" / "mock_adapter.py";
        CHECK(fs::exists(mockScript));

        ExternalAdapterBackend backend{"mock", {pythonExe.string(), mockScript.string()}};
        const AdapterProbe probe = backend.probe();
        CHECK(probe.ready);
        CHECK_EQ(probe.vendor, std::string{"mock"});

        const fs::path tempRoot = fs::temp_directory_path() / ("sub0squad_cli_backend_" + std::to_string(sub0platform::currentProcess()));
        fs::remove_all(tempRoot);
        fs::create_directories(tempRoot / "ws");

        struct Case { const char* mode; bool ok; std::optional<FailureClass> fc; };
        const Case cases[] = {
            {"ok", true, std::nullopt},
            {"unknown_telemetry", true, std::nullopt},
            {"compile_error", false, FailureClass::compileError},
            {"quota_exhausted", false, FailureClass::quotaExhausted},
            {"rate_limited", false, FailureClass::rateLimited},
            {"auth_required", false, FailureClass::authRequired},
            {"engine_timeout", false, FailureClass::engineTimeout},
        };
        for (const auto& c : cases) {
            WorkerTask task;
            task.workspaceDir = (tempRoot / "ws").string();
            task.artifactsDir = (tempRoot / c.mode / "artifacts").string();
            task.promptText = "Implement feature";
            task.model = c.mode;
            task.allowedWritePaths = {"app.py"};
            task.timeoutSec = 30;

            const WorkerOutcome out = backend.run(task);
            CHECK(out.ok == c.ok);
            CHECK(out.failureClass == c.fc);
            CHECK(fs::exists(fs::path{task.artifactsDir} / "native.log"));
            if (std::string_view{c.mode} == "unknown_telemetry") {
                CHECK(!out.usage.promptTokens.has_value());
                CHECK(!out.usage.completionTokens.has_value());
                CHECK(!out.usage.costUsd.has_value());
                CHECK(out.usage.wallMs.has_value());
            }
            if (std::string_view{c.mode} == "rate_limited") {
                CHECK(out.retryAfterSec == std::optional<double>{30.0});
            }
        }
        fs::remove_all(tempRoot);
    }

    // 3. Missing executable reports probe.ready == false and FailureClass::adapterMissing.
    {
        ExternalAdapterBackend missing{"missing", {"/nonexistent/sub0squad/missing_adapter_bin"}};
        const AdapterProbe probe = missing.probe();
        CHECK(!probe.ready);
        CHECK(!probe.missingPrereqs.empty());

        const fs::path tempArt = fs::temp_directory_path() / ("sub0squad_missing_art_" + std::to_string(sub0platform::currentProcess()));
        WorkerTask task;
        task.workspaceDir = tempArt.string();
        task.artifactsDir = tempArt.string();
        task.promptText = "hello";
        task.timeoutSec = 5;
        const WorkerOutcome out = missing.run(task);
        CHECK(!out.ok);
        CHECK(out.failureClass == FailureClass::adapterMissing);
        fs::remove_all(tempArt);
    }

    // 4. buildClaudeCliArgs emits M0-verified headless/containment flags.
    {
        WorkerTask task;
        task.model = "claude-sonnet-4-6";
        task.promptText = "Implement add()";
        const auto args = buildClaudeCliArgs(task, "/tmp/mcp.json", true, {"canvas"});
        auto has = [&](std::string_view needle) {
            for (const auto& a : args) if (a == needle) return true;
            return false;
        };
        CHECK(!args.empty() && args[0] == "claude");
        CHECK(has("-p"));
        CHECK(!has("--bare"));   // --bare reads only an API key, so a signed-in machine could not run a worker
        CHECK(has("--setting-sources"));
        CHECK(has("--no-session-persistence"));
        CHECK(has("--restricted"));
        CHECK(has("--strict-mcp-config"));
        CHECK(has("--mcp-config"));
        CHECK(has("/tmp/mcp.json"));
        CHECK(has("--tools"));
        CHECK(has("--model"));
        CHECK(!has("Implement add()"));   // the prompt goes on stdin, so a long card is not refused as too long an argument
        const auto after = [](const std::vector<std::string>& v, std::string_view flag) {
            const auto at = std::ranges::find(v, flag);
            return at == v.end() || at + 1 == v.end() ? std::string{} : *(at + 1);
        };
        CHECK_EQ(after(args, "--allowedTools"), std::string{"mcp__canvas"});   // only the canvas server's tools, and no built-in one
        CHECK_EQ(after(args, "--tools"), std::string{});
        CHECK_EQ(after(args, "--permission-prompts"), std::string{"none"});
        const auto files = buildClaudeCliArgs(task, "", true);
        CHECK_EQ(after(files, "--allowedTools"), std::string{"Read,Write,Edit,Glob,Grep"});   // a headless worker may write, inside the workspace
    }

    // 4b. A server is locked in its own `env`, whatever the command-line passes on; a configuration that cannot be locked is refused.
    {
        const auto locked = lockedMcpConfig(R"({"mcpServers":{"canvas":{"command":"python3","args":["s.py"],"env":{"A":"1","SUB0CANVAS_WORKSPACE_LOCKED":"0"}}}})", "/w/out");
        CHECK(locked.has_value());
        CHECK_EQ(*locked, std::string{R"({"mcpServers":{"canvas":{"command":"python3","args":["s.py"],"env":{"A":"1","SUB0CANVAS_WORKSPACE":"/w/out","SUB0CANVAS_WORKSPACE_LOCKED":"1"}}}})"});
        CHECK(!lockedMcpConfig("not json", "/w/out").has_value());
        CHECK(!lockedMcpConfig(R"({"mcpServers":{"canvas":3}})", "/w/out").has_value());
        const auto bare = buildClaudeCliArgs(WorkerTask{}, "", true);
        CHECK(std::ranges::find(bare, "--strict-mcp-config") != bare.end());
    }

    // 5. parseClaudeStreamJson extracts telemetry and classifies provider errors.
    {
        const std::string okStream =
            "{\"type\":\"assistant\",\"message\":{\"usage\":{\"input_tokens\":150,\"output_tokens\":45,\"cache_read_input_tokens\":100}}}\n"
            "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"total_cost_usd\":0.0125,\"usage\":{\"input_tokens\":150,\"output_tokens\":45,\"cache_read_input_tokens\":100,\"cache_creation_input_tokens\":30}}\n";
        const WorkerOutcome okOut = parseClaudeStreamJson(okStream, "claude-sonnet-4-6", 0, 820);
        CHECK(okOut.ok);
        CHECK(!okOut.failureClass.has_value());
        CHECK(okOut.usage.promptTokens == std::optional<std::int64_t>{280});   // fresh, written to the cache and read from it
        CHECK(okOut.usage.cacheWriteTokens == std::optional<std::int64_t>{30});
        CHECK(okOut.usage.completionTokens == std::optional<std::int64_t>{45});
        CHECK(okOut.usage.cachedTokens == std::optional<std::int64_t>{100});
        CHECK(!okOut.usage.reviewerTokens.has_value());
        CHECK(okOut.usage.wallMs == std::optional<std::int64_t>{820});
        CHECK(okOut.usage.costUsd.has_value() && *okOut.usage.costUsd > 0.01);

        const std::string rateStream = "{\"type\":\"result\",\"is_error\":true,\"result\":\"API Error: 429 Too Many Requests (rate_limit_error)\"}\n";
        const WorkerOutcome rateOut = parseClaudeStreamJson(rateStream, "claude-sonnet-4-6", 1, 200);
        CHECK(!rateOut.ok && rateOut.failureClass == FailureClass::rateLimited);

        const std::string quotaStream = "{\"type\":\"error\",\"error\":{\"message\":\"Credit balance too low / usage quota exceeded\"}}\n";
        const WorkerOutcome quotaOut = parseClaudeStreamJson(quotaStream, "claude-sonnet-4-6", 1, 100);
        CHECK(!quotaOut.ok && quotaOut.failureClass == FailureClass::quotaExhausted);

        const std::string authStream = "{\"type\":\"result\",\"is_error\":true,\"result\":\"401 Unauthorized: invalid API key\"}\n";
        const WorkerOutcome authOut = parseClaudeStreamJson(authStream, "claude-sonnet-4-6", 1, 90);
        CHECK(!authOut.ok && authOut.failureClass == FailureClass::authRequired);
    }

    // 6. parseCodexJsonl extracts usage telemetry and classifies provider errors.
    {
        const std::string okJsonl =
            "{\"type\":\"thread.started\",\"thread_id\":\"t1\"}\n"
            "{\"type\":\"turn.completed\",\"usage\":{\"input_tokens\":210,\"cached_input_tokens\":80,\"output_tokens\":64}}\n";
        const WorkerOutcome okOut = parseCodexJsonl(okJsonl, "codex-medium", 0, 950);
        CHECK(okOut.ok);
        CHECK_EQ(okOut.identity.vendor, std::string{"codex"});
        CHECK_EQ(okOut.identity.model, std::string{"codex-medium"});
        CHECK(okOut.usage.promptTokens == std::optional<std::int64_t>{210});
        CHECK(okOut.usage.cachedTokens == std::optional<std::int64_t>{80});
        CHECK(okOut.usage.completionTokens == std::optional<std::int64_t>{64});
        CHECK(!okOut.usage.costUsd.has_value());
        CHECK(!okOut.usage.reviewerTokens.has_value());
        CHECK(okOut.usage.wallMs == std::optional<std::int64_t>{950});

        const std::string rateJsonl = "{\"type\":\"turn.failed\",\"error\":{\"message\":\"429 rate limit exceeded\"}}\n";
        const WorkerOutcome rateOut = parseCodexJsonl(rateJsonl, "codex-medium", 1, 100);
        CHECK(!rateOut.ok && rateOut.failureClass == FailureClass::rateLimited);

        const std::string quotaJsonl = "{\"type\":\"error\",\"message\":\"Usage quota exceeded for account\"}\n";
        const WorkerOutcome quotaOut = parseCodexJsonl(quotaJsonl, "codex-medium", 1, 100);
        CHECK(!quotaOut.ok && quotaOut.failureClass == FailureClass::quotaExhausted);

        const std::string authJsonl = "{\"type\":\"error\",\"message\":\"401 Unauthorized API key\"}\n";
        const WorkerOutcome authOut = parseCodexJsonl(authJsonl, "codex-medium", 1, 100);
        CHECK(!authOut.ok && authOut.failureClass == FailureClass::authRequired);
    }

    // 7. ClaudeCliBackend::probe handles missing executable gracefully.
    {
        ClaudeCliBackend missingClaude{"", true, "/nonexistent/sub0squad/no_claude"};
        const AdapterProbe p = missingClaude.probe();
        CHECK(!p.ready);
        CHECK_EQ(p.vendor, std::string{"claude"});
        CHECK(!p.missingPrereqs.empty());
    }

    // 8. End-to-end `sub0squad cli-agent` binary invocation (--probe, failure.json, outcome.json, clear on ok).
    if (argc > 1) {
        const std::string exe = argv[1];
        const fs::path pythonExe = sub0platform::findOnPath("python3");
        const fs::path mockScript = fs::path{SUB0SQUAD_SOURCE_DIR} / "validation" / "antigravity_sandbox" / "mock_adapter.py";

        {
            sub0platform::ProcessSpec sp;
            sp.argv = {exe, "cli-agent", "--backend", "adapter", "--adapter-cmd", pythonExe.string(), "--adapter-cmd", mockScript.string(), "--probe"};
            sp.stderrTo = sub0platform::Piped{};
            sp.newSession = true;
            const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
            if (cap) {
                const auto p = AdapterProbe::fromJson(cap->output);
                CHECK(p.has_value() && p->ready && p->vendor == "mock");
            }
        }

        const fs::path wfDir = fs::temp_directory_path() / ("sub0squad_cli_agent_e2e_" + std::to_string(sub0platform::currentProcess()));
        fs::remove_all(wfDir);
        fs::create_directories(wfDir / "product");
        fs::create_directories(wfDir / "store");

        {
            sub0platform::ProcessSpec sp;
            sp.argv = {
                exe, "cli-agent",
                "--backend", "adapter",
                "--adapter-cmd", pythonExe.string(),
                "--adapter-cmd", mockScript.string(),
                "--workflow-dir", wfDir.string(),
                "--item", "core",
                "--attempt", "1",
                "--model", "quota_exhausted",
                "--prompt", "Implement add()",
            };
            sp.stderrTo = sub0platform::Piped{};
            sp.newSession = true;
            const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 1);
            const std::string failJson = sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-1" / "failure.json");
            CHECK(failJson.find("\"kind\":\"quota_exhausted\"") != std::string::npos);
            const auto out = WorkerOutcome::fromJson(sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-1" / "outcome.json"));
            CHECK(out.has_value() && !out->ok && out->failureClass == FailureClass::quotaExhausted);
        }

        // What was said about the node reaches a hosted worker: the dispute once, the owner's requirement on the card.
        recorded::put(wfDir / "plan.json", R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"p","reasons":["r"],"scaffold":[],)"
                  R"("items":[{"id":"core","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"k","acceptance":["a"]},)"
                  R"("gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/a.js"],"deps":[],"rev":1}]})");
        fs::create_directories(wfDir / "nodes" / "core");
        recorded::ask(wfDir, "core", "DISPUTED-LINE");
        recorded::put(wfDir / "nodes" / "core" / "owner-requirements.txt", "OWNER-LINE");

        {
            sub0platform::ProcessSpec sp;
            sp.argv = {
                exe, "cli-agent",
                "--backend", "adapter",
                "--adapter-cmd", pythonExe.string(),
                "--adapter-cmd", mockScript.string(),
                "--workflow-dir", wfDir.string(),
                "--item", "core",
                "--attempt", "2",
                "--model", "ok",
                "--prompt", "Implement add()",
            };
            sp.stderrTo = sub0platform::Piped{};
            sp.newSession = true;
            const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
            const auto out = WorkerOutcome::fromJson(sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-2" / "outcome.json"));
            CHECK(out.has_value() && out->ok && !out->failureClass.has_value());
            CHECK(!fs::exists(wfDir / "nodes" / "core" / "pass-2" / "failure.json"));
            const std::string sent = sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-2" / "task.json");
            CHECK(sent.find("DISPUTED-LINE") != std::string::npos && sent.find("OWNER-LINE") != std::string::npos);
            // The same pass run again (the first job was lost or refused by the engine) is still told what was disputed, and a reply is given the time it needs.
            const auto again = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(again.has_value() && again->status.exited() && again->status.code == 0);
            const std::string resent = sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-2" / "task.json");
            CHECK(resent.find("DISPUTED-LINE") != std::string::npos);
            const auto task = WorkerTask::fromJson(resent);
            CHECK(task.has_value() && task->timeoutSec >= 1200);
        }

        {   // With the canvas server, a large provided file is shown folded and is whole in the workspace only while the worker runs; without it, pasted whole.
            std::string large = "export const first = 1;\n";
            for (int i = 0; i < 700; ++i) large += "export function f" + std::to_string(i) + "(x) {\n    return x + " + std::to_string(i) + ";\n}\n";
            std::string escaped;
            for (const char c : large) escaped += c == '\n' ? std::string{"\\n"} : std::string{c};
            recorded::put(wfDir / "plan.json", R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"p","reasons":["r"],"scaffold":[{"path":"src/big.js","content":")" + escaped + R"("}],)"
                      R"("items":[{"id":"core","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"k","acceptance":["a"],"include":["src/big.js"]},)"
                      R"("gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/a.js"],"deps":[],"rev":1}]})");
            const fs::path claude = wfDir / "claude.py", got = wfDir / "claude-saw.txt";
            CHECK(sub0platform::writeFile(claude, "#!" + pythonExe.string() + "\nimport os, sys, json\nif '--version' in sys.argv: print('1.0'); sys.exit(0)\n"
                      "prompt = sys.stdin.read()\nopen(r'" + got.string() + "', 'w').write(str(os.path.exists('src/big.js')) + '\\n' + prompt)\n"
                      "print(json.dumps({'type': 'result', 'subtype': 'success', 'is_error': False, 'usage': {'input_tokens': 1, 'output_tokens': 1}}))\n").has_value());
            fs::permissions(claude, fs::perms::owner_all, fs::perm_options::add);
            const fs::path mcp = wfDir / "mcp.json";
            CHECK(sub0platform::writeFile(mcp, R"({"mcpServers":{"sub0canvas":{"command":"true"}}})").has_value());
            const auto run = [&](const char* attempt, bool views) {
                sub0platform::ProcessSpec sp;
                sp.argv = {exe, "cli-agent", "--backend", "claude", "--claude-exe", claude.string(), "--workflow-dir", wfDir.string(), "--item", "core",
                           "--attempt", attempt, "--model", "ok", "--prompt", "Implement add()"};
                if (views) sp.argv.insert(sp.argv.end(), {"--mcp-config", mcp.string()});
                sp.stderrTo = sub0platform::Piped{};
                sp.newSession = true;
                const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
                if (!cap || cap->status.code != 0) std::fprintf(stderr, "cli-agent: %s\n%s\n", cap ? cap->output.c_str() : "not run", cap ? cap->errorOutput.c_str() : "");
                return sub0platform::readFileText(got);
            };
            const std::string folded = run("7", true), pasted = run("8", false);
            CHECK(folded.starts_with("True\n") && folded.find("canvas_zoom") != std::string::npos && folded.find("return x + 650;") == std::string::npos);
            CHECK(!fs::exists(wfDir / "nodes" / "core" / "pass-7" / "out" / "src"));   // nothing provided is left to be judged or accepted
            CHECK(pasted.starts_with("False\n") && pasted.find("return x + 650;") != std::string::npos);
        }

        {   // With `context.ask=all` all it may see is laid, read only, for the time it runs: with a canvas server or without, its own files never, and nothing that
            // says where this machine keeps the run. What a killed job laid is taken out by the next.
            CHECK(snapshotKits(builtinKits(), wfDir).has_value());
            recorded::put(wfDir / "nodes" / "core" / "pass-1" / "gate.txt", "GATE FAIL: x\n" + fs::weakly_canonical(wfDir).string() + "/nodes/core/ws/a.cpp:1: error\n");
            const fs::path claude = wfDir / "claude-all.py", got = wfDir / "claude-all.txt";
            CHECK(sub0platform::writeFile(claude, "#!" + pythonExe.string() + "\nimport os, sys, json\nif '--version' in sys.argv: print('1.0'); sys.exit(0)\n"
                      "prompt = sys.stdin.read()\ngate = '@passes/core/p1/gate.txt'\nsaid = open(gate).read() if os.path.exists(gate) else 'none'\n"
                      "saw = [os.path.exists('@plan/core.md'), os.path.exists('src/a.js'), os.path.exists('stale.md'), os.access('@plan/core.md', os.W_OK)]\n"
                      "open(r'" + got.string() + "', 'w').write(json.dumps(saw) + '\\n' + said + '\\n=====\\n' + prompt)\n"
                      "os.makedirs('src', exist_ok=True); open('src/a.js', 'w').write('//\\n')\n"
                      "print(json.dumps({'type': 'assistant', 'message': {'content': [{'type': 'tool_use', 'name': 'Read', 'input': {'file_path': os.path.abspath('@plan/core.md')}}]}}))\n"
                      "print(json.dumps({'type': 'result', 'subtype': 'success', 'is_error': False, 'usage': {'input_tokens': 1, 'output_tokens': 1}}))\n").has_value());
            fs::permissions(claude, fs::perms::owner_all, fs::perm_options::add);
            const fs::path pass = wfDir / "nodes" / "core" / "pass-21";
            CHECK(sub0platform::writeFile(pass / "laid.txt", "stale.md\n../kept.md\n").has_value() && sub0platform::writeFile(pass / "out" / "stale.md", "x").has_value() &&
                  sub0platform::writeFile(pass / "kept.md", "x").has_value());
            for (const bool views : {false, true}) {
                sub0platform::ProcessSpec sp;
                sp.argv = {exe, "cli-agent", "--backend", "claude", "--claude-exe", claude.string(), "--workflow-dir", wfDir.string(), "--item", "core",
                           "--attempt", views ? "22" : "21", "--model", "ok", "--prompt", "Implement add()", "--allow-write", "src/a.js", "--context", "ask=all"};
                if (views) sp.argv.insert(sp.argv.end(), {"--mcp-config", (wfDir / "mcp.json").string()});
                sp.cwd = wfDir;
                sp.stderrTo = sub0platform::Piped{};
                sp.newSession = true;
                const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
                CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
                const std::string saw = sub0platform::readFileText(got);
                CHECK(saw.starts_with("[true, false, false, false]\n"));
                CHECK(saw.contains("a.cpp:1: error") && !saw.contains(fs::weakly_canonical(wfDir).string()));
                CHECK(saw.contains("## What Else You May Read") && saw.contains("`@plan/`") && saw.contains("=== CONCERN ==="));
                const fs::path out = wfDir / "nodes" / "core" / (views ? "pass-22" : "pass-21") / "out";
                int left = 0;
                for (const auto& e : fs::recursive_directory_iterator(out)) if (e.is_regular_file()) ++left;
                CHECK(left == 1 && fs::exists(out / "src" / "a.js"));   // the worker's own file, and nothing that was laid
            }
            CHECK(fs::exists(pass / "kept.md") && !fs::exists(pass / "laid.txt"));
            const auto loaded = loadRunStore(wfDir / "store");
            const auto* opened = loaded.store.item("context/call/core/a21/cli/opened/@plan/core.md");
            CHECK(opened && opened->data.contains("\"answered\":\"opened\""));
        }

        {   // A canvas MCP server a hosted worker starts is locked to its attempt's directory: the variables it reads are set for the worker's process.
            const fs::path seen = wfDir / "seen-env.txt", probe = wfDir / "env_adapter.py";
            CHECK(sub0platform::writeFile(probe, "import os, sys\nopen(r'" + seen.string() + "', 'w').write(os.environ.get('SUB0CANVAS_WORKSPACE', '') + '|' + os.environ.get('SUB0CANVAS_WORKSPACE_LOCKED', ''))\n"
                                                 "os.execv(sys.executable, [sys.executable, r'" + mockScript.string() + "'] + sys.argv[1:])\n").has_value());
            sub0platform::ProcessSpec sp;
            sp.argv = {exe, "cli-agent", "--backend", "adapter", "--adapter-cmd", pythonExe.string(), "--adapter-cmd", probe.string(), "--workflow-dir", wfDir.string(),
                       "--item", "core", "--attempt", "3", "--model", "ok", "--prompt", "Implement add()"};
            sp.stderrTo = sub0platform::Piped{};
            sp.newSession = true;
            const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
            CHECK_EQ(sub0platform::readFileText(seen), fs::absolute(wfDir / "nodes" / "core" / "pass-3" / "out").string() + "|1");
        }

        {   // A node redone though its last pass passed its check (a review, an enhancement) is not told that the pass failed.
            recorded::put(wfDir / "nodes" / "core" / "pass-3" / "gate.txt", "GATE PASS: core attempt 3\n");
            sub0platform::ProcessSpec sp;
            sp.argv = {exe, "cli-agent", "--backend", "adapter", "--adapter-cmd", pythonExe.string(), "--adapter-cmd", mockScript.string(), "--workflow-dir", wfDir.string(),
                       "--item", "core", "--attempt", "4", "--model", "ok", "--prompt", "Implement add()"};
            sp.stderrTo = sub0platform::Piped{};
            sp.newSession = true;
            const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
            const std::string sent = sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-4" / "task.json");
            CHECK(!sent.empty() && sent.find("failed its check") == std::string::npos);
        }

        {   // The hosted worker's prompt says each thing once: Squad's command line builds the card, its files and the last failure, and the adapter sends it as it is.
            recorded::put(wfDir / "plan.json", R"({"schema":"plan-4","task":"t","kit":"web/app@1","project":"p","reasons":["r"],"scaffold":[],)"
                      R"("given":[{"path":"tests/a.test.mjs","content":"// GIVEN-TEST-ONCE\n"}],)"
                      R"("items":[{"id":"core","title":"t","goal":"g","complexity":1,"card":{"context":"CONTEXT-ONCE","contract":"CONTRACT-ONCE","acceptance":["ACCEPT-ONCE"],)"
                      R"("notes":["NOTE-ONCE"],"include":["tests/a.test.mjs"]},"gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/a.js"],"deps":[],"rev":1}]})");
            recorded::put(wfDir / "nodes" / "core" / "pass-4" / "gate.txt", "GATE FAIL: FAILURE-ONCE\n" + fs::weakly_canonical(wfDir).string() + "/nodes/core/ws/a.cpp:1: error\n");
            CHECK(snapshotKits(builtinKits(), wfDir).has_value());   // the kit's brief, which every worker of the kit is told
            const fs::path wrapper = wfDir / "once_adapter.py";
            CHECK(sub0platform::writeFile(wrapper, "import sys\nsys.path.insert(0, sys.argv.pop(1))\nimport squad_adapter as adapter\n"
                      "adapter.PROVIDERS['qwen'] = lambda model, prompt: ('=== FILE: src/a.js ===\\n//\\n=== END ===\\n', {})\n"
                      "sys.exit(adapter.main(sys.argv[1:]))\n").has_value());
            sub0platform::ProcessSpec sp;
            sp.argv = {exe, "cli-agent", "--backend", "adapter", "--adapter-cmd", pythonExe.string(), "--adapter-cmd", wrapper.string(),
                       "--adapter-cmd", std::string{SUB0SQUAD_SOURCE_DIR} + "/validation/antigravity_sandbox", "--workflow-dir", wfDir.string(),
                       "--item", "core", "--attempt", "5", "--model", "qwen-x", "--off-machine", "--prompt", "Implement add()", "--allow-write", "src/a.js"};
            sp.cwd = wfDir;   // where the daemon runs every job
            sp.stderrTo = sub0platform::Piped{};
            sp.newSession = true;
            const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
            CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
            const std::string prompt = sub0platform::readFileText(wfDir / "nodes" / "core" / "pass-5" / "prompt.txt");
            for (const char* said : {"CONTEXT-ONCE", "CONTRACT-ONCE", "ACCEPT-ONCE", "NOTE-ONCE", "GIVEN-TEST-ONCE", "FAILURE-ONCE"}) {
                std::size_t n = 0;
                for (auto at = prompt.find(said); at != std::string::npos; at = prompt.find(said, at + 1)) ++n;
                if (n != 1) std::fprintf(stderr, "%s: %zu\n", said, n);
                CHECK_EQ(n, std::size_t{1});
            }
            // It leaves the machine, so it does not say where the run is kept (machine_paths.hpp).
            CHECK(prompt.contains("\nnodes/core/ws/a.cpp:1: error") && !prompt.contains(fs::weakly_canonical(wfDir).string()));
            // What every worker of the kit shares comes before what is this worker's own, so the provider's prompt cache keeps it (calc-haiku-3).
            const std::size_t brief = prompt.find("The project type:"), stance = prompt.find("You are the"), card = prompt.find("CONTRACT-ONCE");
            CHECK(brief != std::string::npos && stance != std::string::npos && card != std::string::npos && brief < stance && stance < card);
        }

        {   // Tests larger than the room leave every module its exports with their signatures, and one request is told of no read it could make
            // (emberwake-qwen-max-polish-3: 16 modules as a line count each, and three replies that were the read they were offered). The engine's window sizes the room.
            const fs::path wf = wfDir / "large-tests";
            std::string tests = "// the tests\\n", modules, deps;
            for (int i = 0; i < 4000; ++i) tests += "// a line of a long test file " + std::to_string(i) + "\\n";
            for (const char* id : {"ship", "world", "story"}) {
                const std::string name{id};
                modules += R"({"id":")" + name + R"(","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"k","acceptance":["a"]},"gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/)" + name + R"(.js"],"deps":[],"rev":1},)";
                deps += (deps.empty() ? "\"" : ",\"") + name + "\"";
            }
            recorded::put(wf / "plan.json", R"({"schema":"plan-4","task":"T","kit":"web/app@1","project":"p","reasons":["r"],"scaffold":[],"given":[{"path":"tests/a.test.mjs","content":")" + tests + R"("}],"items":[)" + modules +
                      R"({"id":"core","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"k","acceptance":["a"]},"gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/a.js"],"deps":[)" + deps + R"(],"rev":1}]})");
            CHECK(Plan::fromJson(readArtefact(wf, artefact::plan, {})).has_value());
            for (const std::string id : {"ship", "world", "story"}) {
                std::string source;
                for (const char* what : {"create", "step", "draw"}) source += "export function " + std::string{what} + "_" + id + "(state, seconds) {\n    const body = 'BODY';\n" + std::string(600, ' ') + "\n    return body;\n}\n";
                CHECK(accept(wf, id, {{"src/" + id + ".js", source}}, id).has_value());
            }
            CHECK(snapshotKits(builtinKits(), wf).has_value());
            const auto prompt = [&](std::vector<std::string> extra) {
                sub0platform::ProcessSpec sp;
                sp.argv = {exe, "cli-agent", "--backend", "adapter", "--adapter-cmd", pythonExe.string(), "--adapter-cmd", mockScript.string(), "--workflow-dir", wf.string(),
                           "--item", "core", "--attempt", "1", "--model", "ok", "--prompt", "Implement a"};
                sp.argv.insert(sp.argv.end(), extra.begin(), extra.end());
                sp.stderrTo = sub0platform::Piped{};
                sp.newSession = true;
                const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
                CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
                return WorkerTask::fromJson(sub0platform::readFileText(wf / "nodes" / "core" / "pass-1" / "task.json")).value_or(WorkerTask{}).promptText;
            };
            const std::string tight = prompt({}), roomy = prompt({"--prompt-tokens", "107000"});
            CHECK(tight.contains("a line of a long test file 3999") && !tight.contains("=== READ") && !tight.contains("BODY"));
            for (const char* id : {"ship", "world", "story"})
                for (const char* what : {"create", "step", "draw"}) CHECK(tight.contains(std::string{what} + "_" + id + "(state, seconds)"));
            CHECK(roomy.contains("BODY") && !roomy.contains("folded to its shape"));
        }
        {   // One view of the project, the gate's: the draft the failure is about as the current file, never the stub beside it, what the item is built with as
            // accepted, and nothing accepted that its gate does not use (calc-haiku-full-6).
            const fs::path wf = wfDir / "one-view";
            recorded::put(wf / "plan.json", R"({"schema":"plan-4","task":"THE-REQUEST","kit":"web/app@1","project":"p","reasons":["r"],)"
                      R"("scaffold":[{"path":"src/a.js","content":"// STUB-A\n"},{"path":"src/lib.js","content":"// STUB-LIB\n"},{"path":"index.html","content":"STUB-PAGE"}],"items":[)"
                      R"({"id":"lib","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"k","acceptance":["a"]},"gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/lib.js"],"deps":[],"rev":1},)"
                      R"({"id":"page","title":"t","goal":"g","complexity":1,"card":{"context":"c","contract":"k","acceptance":["a"]},"gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["index.html"],"deps":[],"rev":1},)"
                      R"({"id":"core","title":"t","goal":"g","complexity":1,"card":{"context":"src/a.js and index.html","contract":"k","acceptance":["a"]},"gate":{"tests":["tests/a.test.mjs"],"minTests":1},"files":["src/a.js"],"deps":["lib"],"rev":1}]})");
            CHECK(accept(wf, "lib", {{"src/lib.js", "export const lib = 'ACCEPTED-LIB';\n"}}, "lib").has_value());
            CHECK(accept(wf, "page", {{"index.html", "ACCEPTED-PAGE"}}, "page").has_value());
            CHECK(snapshotKits(builtinKits(), wf).has_value());
            const auto sent = [&](const char* attempt) {
                sub0platform::ProcessSpec sp;
                sp.argv = {exe, "cli-agent", "--backend", "adapter", "--adapter-cmd", pythonExe.string(), "--adapter-cmd", mockScript.string(), "--workflow-dir", wf.string(),
                           "--item", "core", "--attempt", attempt, "--model", "ok", "--prompt", "Implement a"};
                sp.stderrTo = sub0platform::Piped{};
                sp.newSession = true;
                const auto cap = sub0platform::runCaptured(sp, {.timeout = std::chrono::seconds{15}});
                CHECK(cap.has_value() && cap->status.exited() && cap->status.code == 0);
                return WorkerTask::fromJson(sub0platform::readFileText(wf / "nodes" / "core" / (std::string{"pass-"} + attempt) / "task.json")).value_or(WorkerTask{});
            };
            const fs::path node = wf / "nodes" / "core";
            const WorkerTask first = sent("1");
            CHECK(first.promptText.contains("THE-REQUEST") && first.promptText.contains("ACCEPTED-LIB") && !first.promptText.contains("STUB-LIB"));
            CHECK(!first.promptText.contains("ACCEPTED-PAGE") && !first.promptText.contains("STUB-PAGE"));
            CHECK(first.currentFiles == (std::map<std::string, std::string>{{"src/a.js", "// STUB-A\n"}}) && first.promptText.contains("STUB-A"));
            CHECK(first.earlierWork.empty());   // a stub is not the worker's
            CHECK(first.allowedWritePaths == std::vector<std::string>{"src/a.js"});
            // The best draft and why that one failed, not a later one that is further off; the latest of equals.
            fs::remove_all(node / "pass-1");
            const auto pass = [&](int n, const std::string& failed) {
                recorded::put(node / ("pass-" + std::to_string(n)) / "out" / "src" / "a.js", "// DRAFT-" + std::to_string(n) + "\n");
                recorded::put(node / ("pass-" + std::to_string(n)) / "gate.txt", "GATE FAIL: " + failed + " of 9 tests failed\nWHY-" + std::to_string(n) + "\n");
            };
            pass(1, "2");
            pass(2, "5");
            const WorkerTask third = sent("3");
            CHECK(third.currentFiles == (std::map<std::string, std::string>{{"src/a.js", "// DRAFT-1\n"}}) && third.earlierWork == std::vector<std::string>{"src/a.js"});
            CHECK(third.promptText.contains("DRAFT-1") && third.promptText.contains("WHY-1") && third.promptText.contains("the best so far"));
            CHECK(!third.promptText.contains("DRAFT-2") && !third.promptText.contains("WHY-2") && !third.promptText.contains("STUB-A"));
            // A draft that fails no test, and is refused by its page's drive, is closer than one that fails any (calc-haiku-full-9).
            recorded::put(node / "pass-2" / "gate.txt", "GATE FAIL: 0 of 9 tests failed, but the page fails in the browser: WHY-2\n");
            CHECK(sent("3").currentFiles == (std::map<std::string, std::string>{{"src/a.js", "// DRAFT-2\n"}}));
            // Begun again: the passes start from 1, the work from where it stood.
            fs::remove_all(node);
            recorded::put(node / "prior-retry-2" / "pass-5" / "out" / "src" / "a.js", "// OLD-2\n");
            recorded::put(node / "prior-retry-10" / "pass-5" / "out" / "src" / "a.js", "// OLD-10\n");
            const WorkerTask again = sent("1");
            CHECK(again.currentFiles == (std::map<std::string, std::string>{{"src/a.js", "// OLD-10\n"}}) && !again.promptText.contains("STUB-A"));
            // More than the prompt has room for: every source keeps its declarations, folded, and the prompt stays within its room.
            fs::remove_all(node);
            std::string body = "export function longOne() {\n";
            for (int i = 0; i < 9000; ++i) body += "    // implementation detail " + std::to_string(i) + "\n";
            CHECK(accept(wf, "lib", {{"src/lib.js", body + "}\n"}}, "lib").has_value());
            const WorkerTask large = sent("1");
            CHECK(large.promptText.contains("function longOne") && large.promptText.contains("folded to its shape") && large.promptText.size() < 130000);
            // What was accepted of the item is its worker's own too: a reply that leaves it out keeps it (calc-haiku-full-15).
            CHECK(accept(wf, "core", {{"src/a.js", "// ACCEPTED-A\n"}}, "core").has_value());
            const WorkerTask revised = sent("2");
            CHECK(revised.currentFiles == (std::map<std::string, std::string>{{"src/a.js", "// ACCEPTED-A\n"}}) && revised.earlierWork == std::vector<std::string>{"src/a.js"});
        }

        fs::remove_all(wfDir);
    }

    return finish();
}
