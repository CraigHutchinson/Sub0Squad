// Front door F1 portal & provider tests: embedded Sub0Canvas shell + extension assets, path safety, POST /rpc `canvas-event-provider-1`,
// and live loopback HTTP server checks (when sub0squad binary path is supplied as argv[1]).
#include "check.hpp"
#include "recorded.hpp"
#include "e2e.hpp"
#include "portal_impl.hpp"
#include "portal_provider.hpp"
#include "portal_work.hpp"

#include "sub0platform/file.hpp"
#include "sub0platform/net.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"
#include "sub0canvas/claims.hpp"
#include "sub0squad/client.hpp"
#include "sub0squad/daemon.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/runner.hpp"
#include <print>
#include "sub0squad/orchestration_layer.hpp"
#include "sub0squad/run_store.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace sub0squad;
using namespace sub0squad::portal;

namespace {

void put(const fs::path& p, const std::string& text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

bool contains(std::string_view hay, std::string_view needle) { return hay.find(needle) != std::string_view::npos; }

std::string httpExchange(std::uint16_t port, std::string_view req)
{
    auto stream = sub0platform::connectTcp("127.0.0.1", port);
    if (!stream) return {};
    if (!stream->writeAll(req)) return {};
    std::string reply;
    char buf[4096];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (std::chrono::steady_clock::now() < deadline) {
        auto n = stream->readSome(buf, sizeof buf, std::chrono::milliseconds(500));
        if (!n) break;
        if (!*n) {
            if (!reply.empty()) break;
            continue;
        }
        if (**n == 0) break;
        reply.append(buf, **n);
    }
    return reply;
}

std::string jsonField(std::string_view json, std::string_view key)
{
    const std::string pat = "\"" + std::string{key} + "\":\"";
    const auto p = json.find(pat);
    if (p == std::string_view::npos) return {};
    const auto s = p + pat.size();
    auto e = s;
    while (e < json.size()) {
        if (json[e] == '\\' && e + 1 < json.size()) { e += 2; continue; }
        if (json[e] == '"') break;
        ++e;
    }
    return e >= json.size() ? std::string{} : std::string{json.substr(s, e - s)};
}

#ifndef _WIN32

/// Stops the isolated fixture processes after their dependent test state has been checked.
template<class Process>
struct ChildGuard
{
    Process& process;
    ~ChildGuard()
    {
        if (process.id() <= 0) return;
        (void)sub0platform::terminateProcess(process.id());
        (void)process.wait();
    }
};

/// Runs the daemon with a test-owned mock adapter and a simulated owner confirmation.
int runMockControlDaemon(char** argv)
{
    registerBuiltinRunners();
    DaemonOptions options;
    options.paths = RuntimePaths::fromEnvironment();
    options.exe = fs::absolute(argv[2]);
    options.mockAdapter = fs::absolute(argv[3]);
    options.exitWith = std::stoll(argv[4]);
    options.maxJobs = 1;
    options.confirmMockControl = [](const MockControl& control) { return control.engine != "denied"; };
    auto daemon = Daemon::create(std::move(options));
    if (!daemon) {
        std::fprintf(stderr, "%s\n", daemon.error().c_str());
        return 1;
    }
    return (*daemon)->run();
}

/// Exercises the portal's real prepare/run RPC path against a daemon with only synthetic model dispatch.
void checkMockOwnerControls(const std::string& testExe, const std::string& squadExe)
{
    e2e::Squad sq(squadExe, "sub0squad-portal-engine-control");
    const fs::path adapter = sq.home() / "mock-adapter";
    const fs::path models = sq.home() / "models.log";
    const fs::path ladder = sq.home() / "ladder.json";
    const fs::path plan = sq.home() / "plan.json";
    std::ostringstream script;
    script << R"(#!/usr/bin/env python3
import json, subprocess, sys
from pathlib import Path
task = json.loads(Path(sys.argv[3]).read_text())
attempt = Path(task['artifactsDir'])
with Path(__file__).with_name('models.log').open('a') as log:
    print(task['model'], file=log)
subprocess.run([)" << std::quoted(squadExe) << R"(, 'mock-agent', '--workflow-dir', str(attempt.parents[2]),
                '--item', attempt.parent.name, '--tier', 'local', '--attempt', attempt.name.split('-')[-1],
                '--delay-ms', '0'], cwd=attempt, check=True)
Path(sys.argv[5]).write_text(json.dumps(dict(schema='agent-outcome-1', status='ok',
    identity=dict(vendor='fixture', model=task['model']))))
)";
    put(adapter, script.str());
    fs::permissions(adapter, fs::perms::owner_exec, fs::perm_options::add);
    put(ladder, R"({"schema":"ladder-1","roles":{"default":[{"level":0,"name":"test remote","requiresOffMachine":true,"candidates":["remote"],"maxTaskAttempts":1},{"level":1,"name":"local","candidates":["local"],"maxTaskAttempts":1}]}})");
    const auto blueprint = sq.cli({"blueprint", "calculator-py"}, true);
    CHECK_EQ(blueprint.exitCode, 0);
    if (blueprint.exitCode != 0) return;
    put(plan, blueprint.out);

    auto daemon = sub0platform::spawn({
        .argv = {testExe, "--mock-control-daemon", sq.exe(), adapter.string(), std::to_string(sub0platform::currentProcess())},
        .stdoutTo = sub0platform::ToFile{sq.home() / "daemon.log", true},
        .stderrTo = sub0platform::WithStdout{},
    });
    CHECK(daemon.has_value());
    if (!daemon) return;
    ChildGuard daemonGuard{*daemon};
    bool ready = false;
    for (int i = 0; i < 300 && !ready; ++i) {
        ready = sq.cli({"ping"}).exitCode == 0;
        if (!ready) e2e::sleepMs(20);
    }
    CHECK(ready);
    if (!ready) return;

    const std::string profile = adapter.string() + ",kind=cli-adapter";
    const auto submitted = sq.cli({"project", "submit", "--allow-build-mismatch", "--task", "custom", "--agent", "llm", "--data-class", "synthetic",
                                   "--allow-off-machine", "--engine", "local=" + profile + ",model=local",
                                   "--engine", "remote=" + profile + ",model=remote,offmachine=1",
                                   "--engine", "denied=" + profile + ",model=denied,offmachine=1", "--ladder", ladder.string()}, true);
    CHECK_EQ(submitted.exitCode, 0);
    if (submitted.exitCode != 0) { std::println(stderr, "fixture submission failed: {}", submitted.out); return; }

    const fs::path portFile = sq.home() / "portal.port";
    auto portal = sub0platform::spawn({
        .argv = {sq.exe(), "portal", "--port", "0", "--port-file", portFile.string()},
        .stdoutTo = sub0platform::ToFile{sq.home() / "portal.out", true},
        .stderrTo = sub0platform::WithStdout{},
    });
    CHECK(portal.has_value());
    if (!portal) return;
    ChildGuard portalGuard{*portal};
    int port = 0;
    for (int i = 0; i < 200 && port == 0; ++i) {
        std::ifstream in(portFile);
        if (!(in >> port)) port = 0;
        if (port == 0) e2e::sleepMs(20);
    }
    CHECK(port > 0);
    if (port <= 0) return;
    const std::string host = "127.0.0.1:" + std::to_string(port);
    const auto post = [&](const std::string& body) {
        return httpExchange(static_cast<std::uint16_t>(port),
            "POST /rpc HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://" + host +
            "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) +
            "\r\nConnection: close\r\n\r\n" + body);
    };
    const auto control = [&](const std::string& command, const std::string& requestId, const std::string& request) {
        const std::string prep = post(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p","command":")" +
            command + R"(","requestId":")" + requestId + R"(","request":)" + request + "}");
        const std::string token = jsonField(prep, "confirmation");
        if (token.empty()) return prep;
        return post(R"({"schema":"canvas-event-provider-1","op":"run","id":"r","requestId":")" +
            requestId + R"(","confirmation":")" + token + "\"}");
    };
    std::string commands;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < deadline) {
        commands = post(R"({"schema":"canvas-event-provider-1","op":"commands","id":"c"})");
        if (contains(commands, "\"engine.arm\"")) break;
        e2e::sleepMs(20);
    }
    CHECK(contains(commands, "\"engine.arm\""));

    const auto malformed = control("engine.arm", "malformed", R"({"workflow":"w-000001","engine":"remote","maxCalls":0})");
    CHECK(contains(malformed, "\"ok\":false") && jsonField(malformed, "confirmation").empty());
    const auto refused = control("engine.arm", "deny", R"({"workflow":"w-000001","engine":"denied","maxCalls":1})");
    CHECK(contains(refused, "\"ok\":false") && contains(refused, "\"code\":\"refused\""));
    CHECK(contains(refused, "independent mock confirmation refused"));
    const auto initialArm = control("engine.arm", "initial-arm", R"({"workflow":"w-000001","engine":"remote","maxCalls":1})");
    CHECK(contains(initialArm, "\"ok\":true"));
    CHECK(contains(control("engine.disarm", "early-disarm", R"({"workflow":"w-000001"})"), "\"ok\":true"));
    const auto disarmedStatus = sq.cli({"project", "status", "w-000001", "--json"}).out;
    CHECK(!contains(disarmedStatus, "\"policy\":\"owner_approved_run\"") && !fs::exists(models));
    CHECK(contains(control("engine.disable", "disable", R"({"workflow":"w-000001","engine":"remote"})"), "\"ok\":true"));
    CHECK(contains(sq.cli({"project", "status", "w-000001", "--json"}).out, R"("remote":{"status":"disabled")"));
    CHECK(contains(control("engine.reset", "reset", R"({"workflow":"w-000001","engine":"remote"})"), "\"ok\":true"));
    CHECK(contains(sq.cli({"project", "status", "w-000001", "--json"}).out, R"("remote":{"status":"healthy")"));
    const auto armed = control("engine.arm", "arm", R"({"workflow":"w-000001","engine":"remote","maxCalls":1})");
    CHECK(contains(armed, "\"ok\":true"));
    const auto armedStatus = sq.cli({"project", "status", "w-000001", "--json"}).out;
    CHECK(contains(armedStatus, "\"ownerControls\":true") && contains(armedStatus, "\"policy\":\"owner_approved_run\""));
    CHECK(contains(armedStatus, "\"maxCalls\":1") && contains(armedStatus, "\"reservedCalls\":0"));
    const auto planned = sq.cli({"project", "plan", "w-000001", "--file", plan.string()}, true);
    CHECK_EQ(planned.exitCode, 0);
    if (planned.exitCode != 0) return;
    const auto finished = sq.cli({"project", "wait", "w-000001", "--timeout", "45"}, true);
    CHECK_EQ(finished.exitCode, 0);
    const auto status = sq.cli({"project", "status", "w-000001", "--json"}).out;
    CHECK(contains(status, "\"state\":\"succeeded\"") && contains(status, "\"reservedCalls\":1"));
    if (auto client = ControlClient::connect(RuntimePaths{sq.home() / "state", sq.home() / "run"})) {
        const auto summary = client->request("portalStatus");
        CHECK(summary && contains(*summary, "\"state\":\"succeeded\"") && contains(*summary, "\"tokensIn\"") &&
              !contains(*summary, "\"decisions\"") && contains(*summary, "\"jobs\":[]"));
    } else CHECK(false);
    std::ifstream observed(models);
    std::string model;
    CHECK(std::getline(observed, model) && model == "remote");
    int localCalls = 0;
    while (std::getline(observed, model)) {
        CHECK_EQ(model, "local");
        ++localCalls;
    }
    CHECK(localCalls > 0);
}

/// An owner-approved run on the real daemon: the named program runs a hosted worker once; any other program is refused.
void checkOwnerApprovedRun(const std::string& squadExe)
{
    for (const bool approved : {true, false}) {
        e2e::Squad sq(squadExe, approved ? "sub0squad-hosted-approved" : "sub0squad-hosted-other");
        const fs::path adapter = sq.home() / "adapter";
        const fs::path models = sq.home() / "models.log";
        put(sq.home() / "ladder.json", R"({"schema":"ladder-1","roles":{"default":[{"level":0,"name":"remote","requiresOffMachine":true,"candidates":["remote"],"maxTaskAttempts":1},{"level":1,"name":"local","candidates":["local"],"maxTaskAttempts":1}]}})");
        std::ostringstream script;
        script << R"(#!/usr/bin/env python3
import json, subprocess, sys
from pathlib import Path
task = json.loads(Path(sys.argv[3]).read_text())
attempt = Path(task['artifactsDir'])
with Path(__file__).with_name('models.log').open('a') as log:
    print(task['model'], file=log)
subprocess.run([)" << std::quoted(squadExe) << R"(, 'mock-agent', '--workflow-dir', str(attempt.parents[2]),
                '--item', attempt.parent.name, '--tier', 'local', '--attempt', attempt.name.split('-')[-1],
                '--delay-ms', '0'], cwd=attempt, check=True)
Path(sys.argv[5]).write_text(json.dumps(dict(schema='agent-outcome-1', status='ok',
    identity=dict(vendor='fixture', model=task['model']))))
)";
        put(adapter, script.str());
        fs::permissions(adapter, fs::perms::owner_exec, fs::perm_options::add);
        const auto blueprint = sq.cli({"blueprint", "calculator-py"}, true);
        CHECK_EQ(blueprint.exitCode, 0);
        put(sq.home() / "plan.json", blueprint.out);
        const std::string binding = "remote=" + (approved ? adapter.string() : std::string{"/bin/false"});
        CHECK_EQ(sq.cli({"up", "--no-portal", "--frontier", "owner_approved_run", "--approve-workflow", "w-000001", "--approve-engine", binding,
                         "--approve-data", "public", "--approve-calls", "1"}, true).exitCode, 0);
        const std::string profile = adapter.string() + ",kind=cli-adapter";
        const auto submitted = sq.cli({"project", "submit", "--task", "custom", "--agent", "llm", "--data-class", "public", "--allow-off-machine",
                                       "--engine", "local=" + profile + ",model=local", "--engine", "remote=" + profile + ",model=remote,offmachine=1",
                                       "--ladder", (sq.home() / "ladder.json").string()}, true);
        if (!approved) {
            CHECK(submitted.exitCode != 0 && !fs::exists(models));
        } else {
            CHECK_EQ(submitted.exitCode, 0);
            CHECK_EQ(sq.cli({"project", "plan", "w-000001", "--file", (sq.home() / "plan.json").string()}, true).exitCode, 0);
            CHECK_EQ(sq.cli({"project", "wait", "w-000001", "--timeout", "45"}, true).exitCode, 0);
            std::ifstream observed(models);
            std::string model;
            int remote = 0;
            while (std::getline(observed, model)) remote += model == "remote";
            CHECK_EQ(remote, 1);
        }
        CHECK_EQ(sq.cli({"down"}, true).exitCode, 0);
    }
}

#endif

}  // namespace

int main(int argc, char** argv)
{
#ifndef _WIN32
    if (argc == 5 && std::string_view{argv[1]} == "--mock-control-daemon") return runMockControlDaemon(argv);
#endif
    {   // 1. Embedded Sub0Canvas viewer shell + Squad extension & boot assets.
        const std::string page = portalPage();
        CHECK(page.rfind("<!doctype html>", 0) == 0);
        CHECK(contains(page, "<title>Sub0Canvas</title>"));
        CHECK(contains(page, "src/boot.js"));
        CHECK(contains(squadExtensionJson(), "\"schema\": \"extension-1\""));
        CHECK(contains(squadBootScript(), "createHttpProvider('/rpc'"));

        std::string mime;
        std::string_view body;
        CHECK(portalAsset("/", mime, body) && contains(mime, "text/html") && body == page);
        CHECK(portalAsset("/src/view.js", mime, body) && contains(mime, "javascript") && body.size() > 50000);
        CHECK(portalAsset("/src/boot.js", mime, body) && body == squadBootScript());
        CHECK(portalAsset("/squad-extension.json", mime, body) && contains(mime, "application/json") && body == squadExtensionJson());
        CHECK(!portalAsset("/api/state", mime, body));
    }

    {   // 2. Query strings, MIME types, and sandbox path confinement.
        CHECK_EQ(urlDecode("a%20b+c%2Fd%zz"), std::string("a b c/d%zz"));
        CHECK_EQ(queryParam("/site/w-000001/index.html?wf=w-000001&p=nodes%2Fa%2Fgate.txt", "p"), std::string("nodes/a/gate.txt"));
        CHECK_EQ(queryParam("/x?wf=w-000001&p=x", "wf"), std::string("w-000001"));
        CHECK_EQ(std::string(mimeOf("a/b.mjs")), std::string("text/javascript; charset=utf-8"));
        CHECK_EQ(std::string(mimeOf("gate.txt")), std::string("text/plain; charset=utf-8"));

        const fs::path home = makeTempDir("s0q-portal-paths");
        const fs::path root = home / "state" / "workflows" / "w-000001";
        put(root / "nodes" / "a" / "gate.txt", "GATE PASS\n");
        put(home / "secret.txt", "no");
        std::error_code ec;
        fs::create_symlink(home / "secret.txt", root / "link.txt", ec);
        fs::path out;
        CHECK(insideSandbox(root, "nodes/a/gate.txt", out) && out.filename() == "gate.txt");
        CHECK(!insideSandbox(root, "/etc/passwd", out) && !insideSandbox(root, "../../secret.txt", out) && !insideSandbox(root, "", out));
        if (!ec) CHECK(!insideSandbox(root, "link.txt", out));
        removeTree(home);
    }

    {   // 3. Multi-home work overview helpers (used by cmdPortal state builder).
        const fs::path home = makeTempDir("s0q-portal-work");
        const fs::path config = home / "work.json";
        put(config,
            R"({"localProject":"primary","homes":[{"id":"east","project":"calculator","home":"east"},{"id":"west","project":"store","home":"west"}],"work":[{"id":"outline","project":"store","state":"staged","title":"Plan the outline"}],"reports":[{"id":"gate","project":"calculator","root":"results","file":"gate.json","kind":"gate"},{"id":"private","project":"store","root":"checker","file":"verdict.json"}]})");
        put(home / "results/gate.json",
            R"({"schema":"t0-gate-1","minRuns":3,"verdict":"FAIL","cases":{"repair":{"runs":3,"passed":2,"state":"FAIL"}}})");
        put(home / "checker/verdict.json", "private");
        const std::string state = workOverview(config, R"({"jobs":{"jobs":[]},"workflows":{"workflows":[]}})", [&](const fs::path& source) {
            const bool east = source.filename() == "east";
            const auto root = source / "state/workflows/w-000001";
            json::Writer w;
            return w.beginObject().key("workflows").beginObject().kv("source", east ? "live" : "journal")
                .key("workflows").beginArray().beginObject().kv("id", "w-000001").kv("sandbox", root.generic_string())
                .kv("state", east ? "running" : "succeeded").kv("jobsActive", east ? 1 : 0)
                .endObject().endArray().endObject().endObject().take();
        });
        CHECK_EQ(fs::path{sandboxOf(selectWorkSource(state, "east"), "w-000001")}.generic_string(),
                 (home / "east/state/workflows/w-000001").generic_string());
        CHECK(selectWorkSource(state, "unknown").empty() && readWorkReport(config, "private").empty());
        removeTree(home);
    }

    {   // 3b. A workflow run by the loop core shows its node tree in its row (docs/architecture/loop-core.md 4); one that was not has no `nodes` key.
        const fs::path home = makeTempDir("s0q-portal-nodes");
        const fs::path config = home / "work.json";
        put(config, R"({"localProject":"primary"})");
        const std::string node1 = R"({"id":"","parent":"","work":"compose","stage":"delegate","state":"running","outcome":"","pass":1,"passBudget":1,"rev":1,"stale":false,"deficiencies":[]})";
        const std::string node2 = R"({"id":"game","parent":"","work":"code","stage":"decide","state":"running","outcome":"","pass":2,"passBudget":3,"rev":2,"stale":true,"deficiencies":["unevidenced:a4"]})";
        const std::string local = R"({"workflows":{"source":"live","workflows":[{"id":"w-000001","state":"running","jobsActive":1,"nodes":[)" + node1 + "," + node2 +
            R"(]},{"id":"w-000002","state":"running","jobsActive":1}]},"jobs":{"jobs":[]}})";
        const std::string overview = workOverview(config, local, [](const fs::path&) { return std::string{}; });
        CHECK(contains(overview, R"("nodes":[{"id":"root","parent":"","work":"compose","stage":"delegate","state":"running","outcome":"","pass":1,"passBudget":1,"rev":1,"stale":false,"deficiencies":[]},)"));
        CHECK(contains(overview, R"({"id":"game","parent":"","work":"code","stage":"decide","state":"running","outcome":"","pass":2,"passBudget":3,"rev":2,"stale":true,"deficiencies":["unevidenced:a4"]}])"));
        const auto second = overview.find("\"workflow\":\"w-000002\"");
        CHECK(second != std::string::npos && !contains(overview.substr(second), "\"nodes\""));
        removeTree(home);
    }

    {   // 4. canvas-event-provider-1 POST /rpc handler across manifest, changes, document, state, live, and transcript.
        const fs::path sb = makeTempDir("s0q-portal-rpc");
        const fs::path storeDir = sb / "store";
        put(sb / "product" / "index.html", "<!doctype html><html><body>hi</body></html>\n");

        const std::string thinkText = "pondering edge cases";
        const std::string ansText = "function hi() { return 1; }";
        const std::string thinkId = storeBody(storeDir, thinkText);
        const std::string ansId = storeBody(storeDir, ansText);
        CHECK(!thinkId.empty() && !ansId.empty());

        {
            RunStoreWriter seg(RunStoreWriter::segmentPath(storeDir, "item-a-a1"), "w-000001", "item-a-a1");
            sub0canvas::ItemInput runIi;
            runIi.item.layer = "runs";
            runIi.item.key = "w-000001";
            runIi.item.kind = "running";
            runIi.item.title = "w-000001: web-page";
            runIi.item.detail = "state running";
            CHECK(seg.putItem("runs", "squad-daemon", runIi).has_value());

            sub0canvas::ItemInput ctrl;
            ctrl.item.layer = "control";
            ctrl.item.key = "call/a/a1/t0";
            ctrl.item.kind = "transcript";
            ctrl.item.title = "turn 0";
            ctrl.item.detail = "ok";
            ctrl.data = "{\"thinkingTextId\":\"" + thinkId + "\",\"answerTextId\":\"" + ansId + "\"}";
            CHECK(seg.putItem("control", "agent", ctrl).has_value());

            sub0canvas::ActivityTouch touch;
            touch.actor.kind = "agent";
            touch.actor.id = "a";
            touch.actor.role = "developer";
            touch.conversation.part = "a";
            touch.conversation.attempt = 1;
            touch.part = "a";
            touch.attempt = 1;
            touch.verb = "edit";
            touch.outcome = "committed";
            sub0canvas::ActivityTarget tgt;
            tgt.path = "product/index.html";
            tgt.revision = "r1";
            touch.targets.push_back(std::move(tgt));
            CHECK(seg.emitActivity(touch).has_value());
        }
        {
            LiveFeedWriter feed(storeDir, "call/a/a1/t0", "a turn 0", "call/a/a1/t0", 3000);
            feed.deltaSink()("partial answer", "thinking chunk");
            feed.finish("w-000001", "control", "call/a/a1/t0", 42);
        }
        {
            LiveFeedWriter activeFeed(storeDir, "call/b/a1/t0", "b live turn", "call/b/a1/t0", 3000);
            activeFeed.deltaSink()("live answer", "");
        }

        const std::string engineHealth = R"("engineHealth":{"local":{"status":"cooldown","consecutiveFaults":1,"untilSec":6500,"eligible":false,"lastFault":"rate_limited"}})";
        const std::string activeRung = R"("activeLadderRung":{"level":1,"name":"fallback","engineId":"ready"})";
        const std::string stateJson = "{\"workflows\":{\"workflows\":[{\"id\":\"w-000001\",\"sandbox\":\"" + sb.generic_string() +
            "\"," + engineHealth + ",\"items\":[{\"id\":\"a\"," + activeRung + "}]}]},\"jobs\":{\"jobs\":[]}}";
        Live live;
        {
            std::lock_guard lock(live.m);
            live.stateJson = stateJson;
        }

        const std::string manifest = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"manifest","id":"m1","source":"live"})", stateJson, live);
        CHECK(contains(manifest, "\"ok\":true") && contains(manifest, "\"id\":\"m1\"") && contains(manifest, "\"documents\":[{") &&
              contains(manifest, "\"feeds\":[{") && contains(manifest, "\"extensions\":[{"));
        CHECK(contains(manifest, "call/b/a1/t0") && !contains(manifest, "call/a/a1/t0"));  // stored transcripts are opened on demand
        // one document, whether or not a run wrote product files: the store's items as the layers of a turn
        CHECK(contains(manifest, "\"documents\":[{\"id\":\"squad-overview\""));
        const std::string docSeq = jsonField(manifest, "sequence");
        CHECK(!docSeq.empty());
        const std::string overview = handlePortalRpc(
            "{\"schema\":\"canvas-event-provider-1\",\"op\":\"document\",\"id\":\"d0\",\"document\":\"squad-overview\",\"sequence\":\"" + docSeq + "\"}",
            stateJson, live);
        CHECK(contains(overview, "\"ok\":true") && contains(overview, "\"path\":\"layers/turn-1.json\"") && contains(overview, "layered-doc-1"));

        const std::string changes = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"changes","id":"c1","frontier":"{\"format\":\"frontier-1\",\"writers\":[]}"})",
            stateJson, live);
        CHECK(contains(changes, "\"ok\":true") && contains(changes, "\"next\":null") && contains(changes, "\"entries\":["));
        CHECK(!contains(changes, "\"extensions\":["));

        const std::string firstPage = handlePortalRpc(   // the viewer's first page names no cursor yet
            R"({"schema":"canvas-event-provider-1","op":"changes","id":"c2","cursor":null,"frontier":"{\"format\":\"frontier-1\",\"writers\":[]}"})",
            stateJson, live);
        CHECK(contains(firstPage, "\"ok\":true") && contains(firstPage, "\"id\":\"c2\""));

        const std::string docOk = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"document","id":"d1","document":"w-000001"})",
            stateJson, live);
        CHECK(contains(docOk, "\"ok\":true") && contains(docOk, "\"path\":\"index.html\"") && contains(docOk, "<body>hi</body>"));

        const std::string docGone = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"document","id":"d2","document":"w-000001","sequence":"stale-seq"})",
            stateJson, live);
        CHECK(contains(docGone, "\"ok\":false") && contains(docGone, "\"code\":\"gone\""));

        const std::string runs = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"state","id":"s1","name":"runs"})", stateJson, live);
        CHECK(contains(runs, "\"ok\":true") && contains(runs, "\"runs\":[{") && contains(runs, "\"w-000001\"") && contains(runs, "\"telemetry\":") &&
              contains(runs, "\"revision\":"));
        CHECK(contains(runs, engineHealth) && contains(runs, activeRung));

        // Controls must be able to read the sampler without constructing any Canvas store.
        Live statusOnly;
        const auto fastStatus = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.runStatus","id":"fast"})", stateJson, statusOnly);
        CHECK(contains(fastStatus, "\"ok\":true") && contains(fastStatus, engineHealth) && !statusOnly.providerStore);
        const auto compactStatus = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.runStatus"})",
            R"({"workflows":{"source":"live","asOf":101.25,"workflows":[{"id":"w-000001","state":"running","tokensIn":123,"tokensOut":45,"requests":[{"id":"r-1","status":"open"}],"decisions":["history-to-omit"],"items":[{"id":"a","status":"running"},{"id":"b","status":"accepted","checkedBy":{"gate":"node-test","tests":2,"setAside":[{"file":"tests/a.mjs","name":"gap"}]}}]}]},"jobs":{"jobs":[{"id":"j-active","workflow":"w-000001","state":"running","progress":{"done":1,"total":2,"phase":"edit"}},{"id":"j-history","workflow":"w-000001","state":"succeeded"}]}})", statusOnly);
        CHECK(contains(compactStatus, "\"source\":\"live\"") && contains(compactStatus, "j-active") && contains(compactStatus, "\"phase\":\"edit\"") && contains(compactStatus, "r-1"));
        CHECK(!contains(compactStatus, "j-history") && !contains(compactStatus, "history-to-omit") && !statusOnly.providerStore);
        CHECK(contains(compactStatus, "\"tokensIn\":123") && contains(compactStatus, "\"tokensOut\":45") && contains(compactStatus, "\"acceptedWithGaps\":1"));

        // Appending to a segment changes the existing projection; deleting it invalidates the cached view.
        const auto incrementalPath = RunStoreWriter::segmentPath(sb / "store", "incremental");
        const auto readOverview = [&] {
            return handlePortalRpc(R"({"schema":"canvas-event-provider-1","op":"document","document":"squad-overview"})", stateJson, live);
        };
        {
            RunStoreWriter extra(incrementalPath, "w-000001", "incremental");
            sub0canvas::ItemInput ci;
            ci.item = {"issues", 0, "note", "incremental-first", "first", {}, "incremental:first"};
            CHECK(extra.putItem("issues", "agent", ci).has_value());
            CHECK(contains(readOverview(), "incremental-first"));
            ci.item.title = "incremental-second";
            ci.item.key = "incremental:second";
            CHECK(extra.putItem("issues", "agent", ci).has_value());
            const auto updated = readOverview();
            CHECK(contains(updated, "incremental-first") && contains(updated, "incremental-second"));
        }
        fs::remove(incrementalPath);
        CHECK(!contains(readOverview(), "incremental-first"));

        const std::string activity = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"state","id":"s2","name":"activity"})", stateJson, live);
        CHECK(contains(activity, "\"ok\":true") && contains(activity, "\"at\":"));

        const std::string liveReply = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"live","id":"l1","key":"call/a/a1/t0","offsets":{"thinking":0,"answer":0}})",
            stateJson, live);
        CHECK(contains(liveReply, "\"ok\":true") && contains(liveReply, "\"phase\":\"ended\"") &&
              contains(liveReply, "thinking chunk") && contains(liveReply, "partial answer"));

        const std::string trReply = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"transcript","id":"t1","key":"call/a/a1/t0","offsets":{"thinking":0,"answer":0}})",
            stateJson, live);
        CHECK(contains(trReply, "\"ok\":true") && contains(trReply, thinkText) && contains(trReply, ansText));

        const std::string badOp = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"nope","id":"e1"})", stateJson, live);
        CHECK(contains(badOp, "\"ok\":false") && contains(badOp, "\"code\":\"unknown-op\""));

        {   // F3 / SQ5 controls: commands, prepare, run (confirmed, once) through an `act` standing in for the daemon.
            std::vector<std::string> done;   // what reached the daemon: "<command>|<workflow>|<spec>"
            const PortalAct act = [&](const std::string& command, const std::string& workflow, const std::string& spec) {
                done.push_back(command + "|" + workflow + "|" + spec);
                return std::string{workflow == "w-refuse" ? R"({"ok":false,"error":"no such workflow"})" : R"({"ok":true,"id":"w-000009"})"};
            };
            const auto rpc = [&](const std::string& body, bool withAct = true) { return handlePortalRpc(body, stateJson, live, 120, nullptr, withAct ? &act : nullptr); };

            const std::string offered = rpc(R"({"schema":"canvas-event-provider-1","op":"commands","id":"k1"})");
            CHECK(contains(offered, "\"id\":\"run.start\"") && contains(offered, "\"id\":\"run.cancel\"") && contains(offered, "\"id\":\"inbox.answer\"") && contains(offered, "\"available\":true"));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"commands","id":"k2"})", false), "\"available\":false"));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p0","command":"run.cancel","requestId":"n0","request":{"workflow":"w-000001"}})", false), "\"code\":\"not-offered\""));

            // Prepare validates, shows what will happen, and runs nothing.
            const std::string prep = rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p1","command":"run.cancel","requestId":"n1","request":{"workflow":"w-000001"}})");
            const std::string token = jsonField(prep, "confirmation");
            CHECK(contains(prep, "\"ok\":true") && contains(prep, "Cancel this run?") && contains(prep, "\"run\":\"w-000001\"") && token.size() == 32 && done.empty());
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p2","command":"run.cancel","requestId":"n2","request":{"workflow":"../etc"}})"), "\"code\":\"bad-request\""));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p3","command":"rm.rf","requestId":"n3","request":{}})"), "\"code\":\"not-found\""));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p4","command":"run.start","requestId":"n4","request":{"text":"x","agent":"shell"}})"), "\"field\":\"request\""));

            // Run needs the confirmation given for that request name, and does it once.
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r0","requestId":"nope","confirmation":"x"})"), "\"code\":\"not-found\""));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r1","requestId":"n1","confirmation":"wrong"})"), "\"code\":\"bad-confirmation\"") && done.empty());
            const std::string ran = rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r2","requestId":"n1","confirmation":")" + token + R"("})");
            CHECK(contains(ran, "\"ok\":true") && contains(ran, "\"result\":{\"ok\":true,\"id\":\"w-000009\"}") && done.size() == 1 && done[0] == "workflowCancel|w-000001|{}");
            const std::string again = rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r3","requestId":"n1","confirmation":")" + token + R"("})");
            CHECK(contains(again, "\"ok\":true") && done.size() == 1);   // the answer was lost and asked again: same answer, nothing done twice

            // Answer and start reach the daemon as the CLI would send them; a daemon refusal is reported and can be corrected under a new name.
            const std::string ptoken = jsonField(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p5","command":"inbox.answer","requestId":"n5","request":{"workflow":"w-000001","rid":"r-1","answer":"base 10"}})"), "confirmation");
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r5","requestId":"n5","confirmation":")" + ptoken + R"("})"), "\"ok\":true") &&
                  done.size() == 2 && done[1] == R"(requestAnswer|w-000001|{"rid":"r-1","answer":"base 10","resolution":"","by":"user"})");
            {   // An option chosen on the page sends its resolution, and the reader confirms what it decides, not only the words.
                const std::string prepared = rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p20","command":"inbox.answer","requestId":"n20","request":{"workflow":"w-000001","rid":"r-2","answer":"uphold","resolution":"uphold"}})");
                CHECK(contains(prepared, R"("answer":"uphold","resolution":"uphold")"));
                CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r20","requestId":"n20","confirmation":")" + jsonField(prepared, "confirmation") + R"("})"), "\"ok\":true") &&
                      done.size() == 3 && done[2] == R"(requestAnswer|w-000001|{"rid":"r-2","answer":"uphold","resolution":"uphold","by":"user"})");
                if (done.size() == 3) done.pop_back();
            }
            const std::string stoken = jsonField(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p6","command":"run.start","requestId":"n6","request":{"text":"build a calculator"}})"), "confirmation");
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r6","requestId":"n6","confirmation":")" + stoken + R"("})"), "\"ok\":true") &&
                  done.size() == 3 && done[2] == R"(start||{"text":"build a calculator","agent":"mock"})");
            const std::string rtoken = jsonField(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"p7","command":"run.cancel","requestId":"n7","request":{"workflow":"w-refuse"}})"), "confirmation");
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"run","id":"r7","requestId":"n7","confirmation":")" + rtoken + R"("})"), "\"code\":\"refused\""));

            // F3 scoping preview (`scope` op).
            const std::string scoped = rpc(R"({"schema":"canvas-event-provider-1","op":"scope","id":"sc1","text":"build a scientific calculator in C++"})");
            CHECK(contains(scoped, "\"ok\":true") && contains(scoped, "\"op\":\"scope\"") && contains(scoped, "\"triage\":{") && contains(scoped, "\"projectType\":"));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"scope","id":"sc2","text":""})"), "\"code\":\"bad-request\""));

            // F4 live presence (`presence@1`) & active write claims (`peers` op).
            {
                RunStoreWriter claimWriter(RunStoreWriter::segmentPath(storeDir, "worker-1"), "w-000001", "worker-1");
                sub0canvas::ClaimRequest creq;
                creq.kind = sub0canvas::TargetKind::region;
                creq.target = "page#calc";
                creq.path = "page";
                creq.mode = "write";
                creq.ttl = 120;
                auto claimed = sub0canvas::takeClaim(claimWriter.store(), sub0canvas::ClaimPolicy::standard(), claimWriter.writer(), creq, 1000);
                CHECK(claimed.has_value());
            }
            const std::string pPub = rpc(R"({"schema":"canvas-event-provider-1","op":"presence","id":"pr1","session":"s-reader-1","actor":"person/alice","document":"w-000001","path":"src/calc.cpp","from":10,"to":20,"ttl":30,"now":1010})");
            CHECK(contains(pPub, "\"ok\":true") && contains(pPub, "\"kind\":\"presence@1\"") && contains(pPub, "\"expires\":1040"));
            const std::string peers = rpc(R"({"schema":"canvas-event-provider-1","op":"peers","id":"pe1","session":"s-reader-2","document":"w-000001","now":1020})");
            CHECK(contains(peers, "\"ok\":true") && contains(peers, "\"actor\":\"person/alice\"") && contains(peers, "\"source\":\"presence\"") &&
                  contains(peers, "\"actor\":\"worker-1\"") && contains(peers, "\"source\":\"claim\"") && contains(peers, "\"target\":\"page#calc\""));
            // Withdraw presence and confirm it disappears.
            const std::string pWd = rpc(R"({"schema":"canvas-event-provider-1","op":"presence","id":"pr2","session":"s-reader-1","document":"w-000001","path":"","now":1021})");
            CHECK(contains(pWd, "\"withdrawn\":true"));
            const std::string peersAfter = rpc(R"({"schema":"canvas-event-provider-1","op":"peers","id":"pe2","session":"s-reader-2","document":"w-000001","now":1022})");
            CHECK(!contains(peersAfter, "person/alice") && contains(peersAfter, "worker-1"));

            // F5 cross-layer deep links (`resolve` op) and read-only archive mode (`source: "archive"`).
            const std::string resolved = rpc(R"({"schema":"canvas-event-provider-1","op":"resolve","id":"rs1","key":"call/a/a1/t0"})");
            CHECK(contains(resolved, "\"ok\":true") && contains(resolved, "\"layer\":\"control\"") && contains(resolved, "\"page\":\"sub0squad/workers\"") &&
                  contains(resolved, "\"route\":\"?doc=w-000001&page=sub0squad/workers&layer=control&key=w-000001/call/a/a1/t0\""));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"resolve","id":"rs2","key":"no-such-key"})"), "\"code\":\"not-found\""));

            const std::string archCmds = rpc(R"({"schema":"canvas-event-provider-1","op":"commands","id":"a1","source":"archive"})");
            CHECK(contains(archCmds, "\"available\":false"));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"a2","source":"archive","command":"run.cancel","requestId":"an1","request":{"workflow":"w-000001"}})"), "\"code\":\"not-offered\""));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"presence","id":"a3","source":"archive","session":"s1","path":"a.cpp"})"), "\"code\":\"not-offered\""));
            CHECK(contains(rpc(R"({"schema":"canvas-event-provider-1","op":"live","id":"a4","source":"archive","key":"call/a/a1/t0"})"), "\"code\":\"not-found\""));
            const std::string archManifest = rpc(R"({"schema":"canvas-event-provider-1","op":"manifest","id":"a5","source":"archive"})");
            CHECK(contains(archManifest, "\"ok\":true") && contains(archManifest, "\"feeds\":[]"));
            const std::string archTr = rpc(R"({"schema":"canvas-event-provider-1","op":"transcript","id":"a6","source":"archive","key":"call/a/a1/t0","offsets":{"thinking":0,"answer":0}})");
            CHECK(contains(archTr, "\"ok\":true") && contains(archTr, ansText));
        }

        removeTree(sb);
    }

    {   // A manifest's large writer frontier must be accepted unchanged by the next browser poll.
        const fs::path sb = makeTempDir("s0q-portal-wide-frontier");
        const fs::path storeDir = sb / "store";
        for (int i = 0; i < 1000; ++i) {
            const std::string writer = "architect-module-with-several-components-attempt-" + std::to_string(i);
            RunStoreWriter seg(RunStoreWriter::segmentPath(storeDir, writer), "w-000001", writer);
            sub0canvas::ItemInput item;
            item.item = {"control", 0, "turn", "completed attempt", "ok", {}, writer};
            CHECK(seg.putItem("control", "agent", item).has_value());
        }
        const std::vector<WorkflowSource> sources{{"w-000001", sb}};
        const std::string state = R"({"workflows":{"workflows":[]},"jobs":{"jobs":[]}})";
        Live live;
        const auto manifest = handlePortalRpc(R"({"schema":"canvas-event-provider-1","op":"manifest"})", state, live, 120, &sources);
        std::string frontier;
        json::withObject(manifest, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) if (json::keyOf(f) == "frontier") frontier = json::toString(f.value());
        });
        CHECK(frontier.size() > (std::size_t{64} << 10));
        json::Writer request;
        request.beginObject().kv("schema", "canvas-event-provider-1").kv("op", "changes").kv("frontier", frontier).endObject();
        const auto changes = handlePortalRpc(request.view(), state, live, 120, &sources);
        CHECK(contains(changes, "\"ok\":true") && contains(changes, "\"next\":null"));
        CHECK(contains(changes, "\"entries\":[]"));
        fs::remove_all(sb);
    }

    {   // 4b. Revision stability when idle, live stage/node/job propagation, and multi-workflow writer isolation.
        const std::string idleA = R"({"workflows":{"asOf":100.5,"workflows":[{"id":"w-000001","state":"succeeded","jobsActive":0,"stages":[{"name":"execute","kind":"loop","state":"done","waitingOn":""}],"nodes":[{"id":"","work":"compose","stage":"decide","state":"accepted","pass":1,"passBudget":1,"rev":1,"stale":false}]}]},"jobs":{"asOf":100.5,"jobs":[{"id":"j-000001","state":"succeeded","workflow":"w-000001","item":"a","role":"agent","attempt":1,"elapsedSec":2.4,"lastEventAgeSec":5.0}]}})";
        const std::string idleB = R"({"workflows":{"asOf":999.9,"workflows":[{"id":"w-000001","state":"succeeded","jobsActive":0,"stages":[{"name":"execute","kind":"loop","state":"done","waitingOn":""}],"nodes":[{"id":"","work":"compose","stage":"decide","state":"accepted","pass":1,"passBudget":1,"rev":1,"stale":false}]}]},"jobs":{"asOf":999.9,"jobs":[{"id":"j-000001","state":"succeeded","workflow":"w-000001","item":"a","role":"agent","attempt":1,"elapsedSec":2.4,"lastEventAgeSec":904.4}]}})";
        CHECK_EQ(stateSnapshotHash(idleA), stateSnapshotHash(idleB));

        const std::string progressed = R"({"workflows":{"asOf":105.0,"workflows":[{"id":"w-000001","state":"running","jobsActive":1,"stages":[{"name":"execute","kind":"loop","state":"active","waitingOn":""}],"nodes":[{"id":"","work":"compose","stage":"delegate","state":"running","pass":2,"passBudget":3,"rev":1,"stale":false}]}]},"jobs":{"asOf":105.0,"jobs":[{"id":"j-000001","state":"running","workflow":"w-000001","item":"a","role":"agent","attempt":1,"elapsedSec":3.0,"progress":{"done":2,"total":4,"phase":"author"}}]}})";
        CHECK(stateSnapshotHash(progressed) != stateSnapshotHash(idleA));

        const fs::path multiRoot = makeTempDir("s0q-portal-multi");
        const fs::path sb1 = multiRoot / "w-000001";
        const fs::path sb2 = multiRoot / "w-000002";
        {
            RunStoreWriter w1(sb1 / "store" / "orchestration.ndjson", "w-000001", "daemon");
            sub0canvas::ItemInput r1;
            r1.item = {"runs", 0, "running", "w-000001: alpha", "state running", {}, "w-000001"};
            CHECK(w1.putItem("runs", "squad-daemon", r1).has_value());

            RunStoreWriter w2(sb2 / "store" / "orchestration.ndjson", "w-000002", "daemon");
            sub0canvas::ItemInput r2;
            r2.item = {"runs", 0, "running", "w-000002: beta", "state running", {}, "w-000002"};
            CHECK(w2.putItem("runs", "squad-daemon", r2).has_value());
        }
        const std::string multiState =
            std::string{R"({"workflows":{"workflows":[)"} +
            R"({"id":"w-000001","state":"running","jobsActive":1,"sandbox":")" + sb1.generic_string() +
            R"(","stages":[{"name":"execute","kind":"loop","state":"active","waitingOn":""}],"nodes":[{"id":"a","work":"code","stage":"delegate","state":"running","pass":1,"passBudget":3,"rev":1,"stale":false}]},)" +
            R"({"id":"w-000002","state":"running","jobsActive":1,"sandbox":")" + sb2.generic_string() +
            R"(","stages":[{"name":"plan","kind":"plan","state":"waiting","waitingOn":"plan"}],"nodes":[{"id":"","work":"compose","stage":"plan","state":"waiting","pass":1,"passBudget":1,"rev":1,"stale":false}]}]},)" +
            R"("jobs":{"jobs":[{"id":"j-000010","state":"running","workflow":"w-000001","item":"a","role":"author","attempt":1,"elapsedSec":4.0,"progress":{"done":1,"total":2,"phase":"edit"}}]}})";
        const std::uint64_t stampBefore = storeStampHash(multiState);
        {
            RunStoreWriter extra(RunStoreWriter::segmentPath(sb2 / "store", "extra"), "w-000002", "extra");
            sub0canvas::ItemInput ci;
            ci.item = {"control", 0, "turn", "extra turn", "ok", {}, "call/b/a1/t0"};
            CHECK(extra.putItem("control", "agent", ci).has_value());
        }
        CHECK(storeStampHash(multiState) != stampBefore);

        Live multiLive;
        const std::string ov = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"document","id":"om1","document":"squad-overview"})",
            multiState, multiLive);
        CHECK(contains(ov, "\"ok\":true") && contains(ov, "w-000001") && contains(ov, "w-000002") &&
              contains(ov, "w-000001/stage/execute") && contains(ov, "w-000002/stage/plan") &&
              contains(ov, "j-000010") && contains(ov, "delegate") && contains(ov, "pass 1/3"));
        removeTree(multiRoot);
    }

    {   // 4b2. Two runs hold the same keys: each request is answered from the run it names, and one that names none is refused, never answered from the other.
        const fs::path root = makeTempDir("s0q-portal-shared-keys");
        const std::string key = "call/planner/a1/t0";
        std::vector<WorkflowSource> sources;
        std::string state;
        for (const std::string id : {"w-000001", "w-000002"}) {
            const fs::path store = root / id / "store";
            sources.push_back({id, root / id});
            RunStoreWriter seg(RunStoreWriter::segmentPath(store, "planner"), id, "planner");
            sub0canvas::ItemInput turn;
            turn.item = {"control", 0, "transcript", "turn of " + id, "ok", {}, key};
            turn.data = R"({"answerTextId":")" + storeBody(store, "answer of " + id) + R"("})";
            CHECK(seg.putItem("control", "agent", turn).has_value());
            sub0canvas::ItemInput plan;
            plan.item = {"planning", 0, "artefact", "plan of " + id, "", {}, "planning/plan@r1"};
            CHECK(seg.putItem("planning", "agent", plan).has_value());
            sub0canvas::ItemInput node;
            node.item = {"orchestration", 0, "status-" + id, "game: of " + id, "", {}, "game"};
            CHECK(seg.putItem("orchestration", "squad-daemon", node).has_value());
            CHECK(seg.link("planning/plan@r1", "about", "game", "squad-daemon").has_value());
            LiveFeedWriter feed(store, "call/plan-reviewer/r1", "reviewer", "control/call/plan-reviewer/r1", 3000);
            feed.deltaSink()("streaming " + id, "");
            state += std::string{state.empty() ? "" : ","} + R"({"id":")" + id + R"(","state":"running","nodes":[{"id":"game","stage":"decide","state":"running"}]})";
        }
        Live live;
        const auto rpc = [&](const std::string& members, const std::string& stateJson = "{}") {
            return handlePortalRpc(R"({"schema":"canvas-event-provider-1",)" + members + "}", stateJson, live, 120, &sources);
        };
        for (const auto& source : sources) {
            const std::string id = source.id, other = id == "w-000001" ? "w-000002" : "w-000001";
            const std::string offsets = R"(,"offsets":{"thinking":0,"answer":0})";
            for (const std::string& asked : {R"("key":")" + id + "/" + key + "\"", R"("workflow":")" + id + R"(","key":")" + key + "\""}) {
                const std::string saved = rpc(R"("op":"transcript",)" + asked + offsets);
                CHECK(contains(saved, "turn of " + id) && contains(saved, "answer of " + id) && !contains(saved, "of " + other));
            }
            CHECK(contains(rpc(R"("op":"transcript","key":")" + id + "/" + key + "\"" + offsets), R"("key":")" + id + "/" + key + "\""));   // the viewer refuses a reply under another key
            const std::string plan = rpc(R"("op":"resolve","key":")" + id + R"(/planning/plan@r1")");
            CHECK(contains(plan, "plan of " + id) && contains(plan, "game: of " + id) && contains(plan, R"("key":")" + id + R"(/game")") && !contains(plan, "of " + other));
            CHECK(contains(rpc(R"("op":"squad.nodeDetail","workflow":")" + id + R"(","node":"game")"), R"("status":"status-)" + id + "\""));
            CHECK(contains(rpc(R"("op":"live","key":")" + id + R"(/call/plan-reviewer/r1")" + offsets), "streaming " + id));
        }
        for (const std::string op : {"transcript", "resolve", "live"})
            CHECK(contains(rpc(R"("op":")" + op + R"(","key":")" + key + "\""), "\"code\":\"bad-request\""));
        CHECK(contains(rpc(R"("op":"squad.nodeDetail","node":"game")"), "\"code\":\"bad-request\""));

        // The viewer refuses two feeds with one key, and draws one item where two share an id.
        const std::string manifest = rpc(R"("op":"manifest")");
        CHECK(contains(manifest, R"("key":"w-000001/call/plan-reviewer/r1")") && contains(manifest, R"("key":"w-000002/call/plan-reviewer/r1")"));
        std::string turn;
        json::withObject(rpc(R"("op":"document","document":"squad-overview")", R"({"workflows":{"workflows":[)" + state + "]}}"), [&](simdjson::ondemand::object& reply) {
            for (auto f : reply)
                if (json::keyOf(f) == "entries")
                    for (auto entry : f.value().get_array())
                        for (auto member : entry.get_object())
                            if (json::keyOf(member) == "text") turn = json::toString(member.value());
        });
        for (const auto& source : sources)
            for (const std::string& item : {key, std::string{"planning/plan@r1"}, std::string{"game"}}) {
                const std::string id = R"("id":")" + source.id + "/" + item + "\"";
                CHECK(contains(turn, id) && turn.find(id) == turn.rfind(id));   // the live node is the stored one, not a second
            }
        CHECK(contains(turn, R"("links":[{"kind":"about","key":"w-000002/game"}])"));
        removeTree(root);
    }

    {   // 4c. Work Graph inspector RPCs: squad.nodeDetail and squad.artifacts.
        const fs::path sb = makeTempDir("s0q-portal-inspector");
        const WorkflowLayout layout{sb};
        recorded::put(sb / "plan.json",
            R"JSON({"schema":"plan-4","task":"build retro game","kit":"web/app@1","project":"retro","items":[{"id":"engine","title":"Game engine","goal":"Implement physics loop","kit":"web/library@1","files":["src/engine.js"],"deps":["types"],"card":{"context":"Core update loop","contract":"export function step(dt)","acceptance":["runs at 60fps","no NaN positions"]}}]})JSON");
        recorded::put(layout.passDir("engine", 1) / "gate.txt", "GATE FAIL\nmissing step export\n");
        put(layout.passDir("engine", 1) / "failure.json", R"({"schema":"attempt-failure-1","kind":"gate","reason":"missing step export"})");
        recorded::put(layout.passDir("engine", 1) / "verdict.json", R"({"status":"fail","passed":0,"failed":1})");
        recorded::put(layout.passDir("engine", 2) / "gate.txt", "GATE PASS\n2/2 tests passed\n");
        recorded::put(layout.passDir("engine", 2) / "verdict.json", R"({"status":"pass","passed":2,"failed":0})");
        recorded::put(layout.passDir("engine", 2) / "gaps.json", R"({"setAside":[{"file":"tests/engine.test.mjs","name":"exact frame timing","id":"i","why":"it cannot pass"}]})");
        recorded::put(sb / "drive.txt", "PASS 3/3 journeys\n");
        recorded::put(sb / "validation-report.md", "# Validation Report\nAll visual checks passed.\n");
        recorded::put(sb / "project-checks.json", R"({"checks":[{"id":"boot","pass":true}]})");
        put(layout.productDir() / "project-checks.json", R"({"checks":[{"id":"stale-working-copy","pass":false}]})");   // the runner's copy: never the record
        put(layout.productDir() / "drive.png", "\x89PNG\r\n\x1a\n");
        put(layout.productDir() / "drive-gameplay.png", "\x89PNG\r\n\x1a\n");
        put(layout.productDir() / "standalone.html", "<!doctype html><html><body>playable</body></html>\n");

        const std::string stateJson =
            std::string{R"({"workflows":{"workflows":[{"id":"w-000001","state":"failed","sandbox":")"} +
            sb.generic_string() +
            R"(","stages":[{"name":"build","state":"failed"},{"name":"integrate","state":"waiting"}],"nodes":[{"id":"engine","work":"code","stage":"decide","state":"accepted","pass":2,"passBudget":3},{"id":"other","state":"failed"}],"items":[{"id":"engine","status":"accepted","checkedBy":{"gate":"node-test","tests":2,"gapCount":1,"setAside":[{"file":"tests/engine.test.mjs","name":"exact frame timing"}]}},{"id":"other","status":"failed","attempts":2}]}]},"jobs":{"jobs":[]}})";
        Live live;

        const std::string detail = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.nodeDetail","id":"nd1","workflow":"w-000001","node":"engine"})",
            stateJson, live);
        CHECK(contains(detail, "\"ok\":true") && contains(detail, "\"op\":\"squad.nodeDetail\"") &&
              contains(detail, "\"workflow\":\"w-000001\"") && contains(detail, "\"node\":\"engine\"") &&
              contains(detail, "\"kit\":\"web/library@1\"") && contains(detail, "\"status\":\"accepted-with-gaps\"") &&
              contains(detail, "\"src/engine.js\"") && contains(detail, "\"types\"") &&
              contains(detail, "\"goal\":\"Implement physics loop\"") && contains(detail, "\"context\":\"Core update loop\"") &&
              contains(detail, "\"contract\":\"export function step(dt)\"") && contains(detail, "\"runs at 60fps\"") &&
              contains(detail, "\"attempt\":1") && contains(detail, "missing step export") &&
              contains(detail, "\"attempt\":2") && contains(detail, "GATE PASS") && contains(detail, "exact frame timing"));
        const std::string gapOverview = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"document","document":"squad-overview"})", stateJson, live);
        CHECK(contains(gapOverview, "accepted-with-gaps") && contains(gapOverview, "exact frame timing") && contains(gapOverview, "deficiency"));
        CHECK(contains(gapOverview, "build (failed)") && contains(gapOverview, "other: failed"));

        const std::string detailAlt = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.nodeDetail","id":"nd2","workflowId":"w-000001","nodeId":"root"})",
            stateJson, live);
        CHECK(contains(detailAlt, "\"ok\":true") && contains(detailAlt, "\"kit\":\"web/app@1\"") &&
              contains(detailAlt, "\"goal\":\"build retro game\""));

        CHECK(contains(handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.nodeDetail","id":"nd3","workflow":"w-000001","node":"../etc"})",
            stateJson, live), "\"code\":\"bad-request\""));
        CHECK(contains(handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.nodeDetail","id":"nd4","workflow":"w-missing","node":"engine"})",
            stateJson, live), "\"code\":\"not-found\""));

        const std::string arts = handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.artifacts","id":"ar1","workflow":"w-000001"})",
            stateJson, live);
        CHECK(contains(arts, "\"ok\":true") && contains(arts, "\"op\":\"squad.artifacts\"") &&
              contains(arts, "PASS 3/3 journeys") && contains(arts, "All visual checks passed.") &&
              contains(arts, "\"projectChecks\":{\"checks\":[{\"id\":\"boot\",\"pass\":true}]}") &&
              contains(arts, "\"screenshots\":[\"drive.png\",\"drive-gameplay.png\"]") &&
              contains(arts, "\"hasStandalone\":true") && !contains(arts, "stale-working-copy"));
        {   // a drive report exists only where its writer puts it, the workflow directory: a file of that name in the product is not read in its place
            CHECK(withdrawArtefact(sb, artefact::drive, {}, "test", "taken back").has_value());
            put(layout.productDir() / "drive.txt", "PRODUCT COPY\n");
            const std::string noDrive = handlePortalRpc(R"({"schema":"canvas-event-provider-1","op":"squad.artifacts","id":"ar3","workflow":"w-000001"})", stateJson, live);
            CHECK(contains(noDrive, "\"ok\":true") && !contains(noDrive, "PRODUCT COPY"));
            // The record is what is shown: a working copy changed behind it is not, and no text names this machine's directories.
            recorded::put(sb / "validation-report.md", "# Recorded in " + sb.generic_string() + "/product\n");
            put(sb / "validation-report.md", "# Changed behind the record\n");
            const std::string recordedReply = handlePortalRpc(R"({"schema":"canvas-event-provider-1","op":"squad.artifacts","id":"ar4","workflow":"w-000001"})", stateJson, live);
            CHECK(contains(recordedReply, "# Recorded in product") && !contains(recordedReply, "Changed behind"));
        }

        CHECK(contains(handlePortalRpc(
            R"({"schema":"canvas-event-provider-1","op":"squad.artifacts","id":"ar2"})",
            stateJson, live), "\"code\":\"bad-request\""));
        removeTree(sb);
    }

    {   // 5. orchestrationJson absent check & engine probe statuses.
        const std::filesystem::path none = std::filesystem::temp_directory_path() / "sub0squad-portal-orch-none.ndjson";
        std::filesystem::remove(none);
        CHECK_EQ(sub0squad::orchestrationJson(none), std::string("{\"present\":false,\"items\":[]}"));
        CHECK_EQ(engineProbeStatus(true, 200), std::string("ok"));
        CHECK_EQ(engineProbeStatus(true, 404), std::string("not-reported"));
        CHECK_EQ(engineProbeStatus(false, 0), std::string("unreachable"));
    }

    {   // 5b. Bind-host classification and same-origin checks for loopback vs LAN bindings.
        CHECK(isLoopbackBindHost("127.0.0.1") && isLoopbackBindHost("localhost") && isLoopbackBindHost("::1") && isLoopbackBindHost("[::1]"));
        CHECK(!isLoopbackBindHost("0.0.0.0") && !isLoopbackBindHost("::") && !isLoopbackBindHost("192.168.1.50"));

        // Loopback binding rejects non-loopback Host headers and cross-origin requests.
        CHECK(isPortalSameOrigin("127.0.0.1:8780", "", 8780, "127.0.0.1"));
        CHECK(isPortalSameOrigin("127.0.0.1:8780", "http://127.0.0.1:8780", 8780, "127.0.0.1"));
        CHECK(isPortalSameOrigin("localhost:8780", "http://localhost:8780", 8780, "127.0.0.1"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780", "http://192.168.1.50:8780", 8780, "127.0.0.1"));
        CHECK(!isPortalSameOrigin("127.0.0.1:8780", "http://127.0.0.1:8781", 8780, "127.0.0.1"));
        CHECK(!isPortalSameOrigin("127.0.0.1:8780", "http://evil.example", 8780, "127.0.0.1"));
        CHECK(!isPortalSameOrigin("127.0.0.1:8780", "", 8780, "127.0.0.1", "cross-site"));

        // LAN binding allows matching Host and http://<Host> Origin, while still blocking site-port/cross-origin/malformed Host.
        CHECK(isPortalSameOrigin("192.168.1.50:8780", "", 8780, "0.0.0.0"));
        CHECK(isPortalSameOrigin("192.168.1.50:8780", "http://192.168.1.50:8780", 8780, "0.0.0.0"));
        CHECK(isPortalSameOrigin("MyBox.LAN:8780", "http://mybox.lan:8780", 8780, "0.0.0.0"));
        CHECK(isPortalSameOrigin("[fd00::1]:8780", "http://[fd00::1]:8780", 8780, "::"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780", "http://192.168.1.50:8781", 8780, "0.0.0.0"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780", "http://evil.example", 8780, "0.0.0.0"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780", "null", 8780, "0.0.0.0"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780", "https://192.168.1.50:8780", 8780, "0.0.0.0"));
        CHECK(!isPortalSameOrigin("192.168.1.50:9999", "http://192.168.1.50:9999", 8780, "0.0.0.0"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780/bad", "", 8780, "0.0.0.0"));
        CHECK(!isPortalSameOrigin("192.168.1.50:8780", "http://192.168.1.50:8780", 8780, "0.0.0.0", "cross-site"));
    }

    if (argc >= 2) {  // 6. Live loopback HTTP server check (port 0, assets, POST /rpc, cross-origin 403, legacy /api/* 404).
        const fs::path home = makeTempDir("s0q-portal-http");
        const fs::path portFile = home / "portal.port";
        sub0platform::setEnvironment("SUB0SQUAD_HOME", home.string());
        const fs::path artWf = home / "elsewhere" / "run";   // where `--sandbox` put it: the home's journal says so
        {
            WorkflowSpec art;
            art.task = "artefacts";
            art.sandboxDir = artWf.string();
            const RuntimePaths paths{home / "state", home / "run"};
            CHECK_EQ(paths.ensureDirectories(), std::string{});
            auto journal = Journal::open(paths.journalDir());
            CHECK(journal && journal->append("workflowSubmitted", wfbody::submitted("w-art1", art)));
        }

        sub0platform::ProcessSpec spec{
            .argv = {argv[1], "portal", "--port", "0", "--port-file", portFile.string()},
            .stdoutTo = sub0platform::ToFile{home / "portal.out", true},
            .stderrTo = sub0platform::WithStdout{},
        };
        auto child = sub0platform::spawn(spec);
        CHECK(child.has_value());
        if (child) {
            struct Guard
            {
                std::remove_reference_t<decltype(*child)>& proc;
                ~Guard()
                {
                    if (proc.id() > 0) {
                        (void)sub0platform::terminateProcess(proc.id());
                        (void)proc.wait();
                    }
                }
            } guard{*child};

            int port = 0;
            for (int i = 0; i < 200 && port == 0; ++i) {
                std::ifstream in(portFile);
                if (!(in >> port)) port = 0;
                if (port == 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            CHECK(port > 0);
            if (port > 0) {
                const auto p = static_cast<std::uint16_t>(port);
                const std::string host = "127.0.0.1:" + std::to_string(port);

                const std::string health = httpExchange(p, "GET /healthz HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(health, "200 OK") && contains(health, "ok\n"));

                const std::string rootHtml = httpExchange(p, "GET / HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(rootHtml, "200 OK") && contains(rootHtml, "<title>Sub0Canvas</title>"));

                const std::string extRes = httpExchange(p, "GET /squad-extension.json HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(extRes, "200 OK") && contains(extRes, "\"id\": \"sub0squad\""));

                const std::string legacyApi = httpExchange(p, "GET /api/state HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(legacyApi, "404 Not Found"));

                const std::string rpcBody = R"({"schema":"canvas-event-provider-1","op":"manifest","id":"h1","source":"live"})";
                const std::string rpcOk = httpExchange(
                    p, "POST /rpc HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://" + host +
                           "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(rpcBody.size()) +
                           "\r\nConnection: close\r\n\r\n" + rpcBody);
                CHECK(contains(rpcOk, "200 OK") && contains(rpcOk, "\"ok\":true") && contains(rpcOk, "\"id\":\"h1\""));

                const std::string crossOrigin = httpExchange(
                    p, "POST /rpc HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://127.0.0.1:" + std::to_string(port + 1) +
                           "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(rpcBody.size()) +
                           "\r\nConnection: close\r\n\r\n" + rpcBody);
                CHECK(contains(crossOrigin, "403 Forbidden"));

                const std::string sitePortRpc = httpExchange(
                    static_cast<std::uint16_t>(port + 1),
                    "POST /rpc HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port + 1) +
                        "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(rpcBody.size()) +
                        "\r\nConnection: close\r\n\r\n" + rpcBody);
                CHECK(contains(sitePortRpc, "404 Not Found"));

                // Safe read-only GET /artifacts/<workflowId>/<filename> route.
                const WorkflowLayout artLayout{artWf};
                recorded::put(artWf / "drive.txt", "DRIVE OK\n");
                recorded::put(artWf / "validation-report.md", "# Report\n");
                put(artLayout.productDir() / "drive.png", "\x89PNG\r\n\x1a\n");
                recorded::put(artWf / "project-checks.json", "{\"ok\":true}");
                put(artLayout.productDir() / "project-checks.json", "{\"stale\":true}");   // the runner's working copy is not served for the record
                put(artLayout.productDir() / "standalone.html", "<!doctype html><html><body>hi</body></html>");
                put(home / "elsewhere" / "secret.txt", "nope");
                put(home / "state" / "workflows" / "w-stray" / "drive.txt", "not a run of this home's journal");

                const std::string artPng = httpExchange(p, "GET /artifacts/w-art1/drive.png HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artPng, "200 OK") && contains(artPng, "Content-Type: image/png"));
                const std::string artTxt = httpExchange(p, "GET /artifacts/w-art1/drive.txt HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artTxt, "200 OK") && contains(artTxt, "Content-Type: text/plain") && contains(artTxt, "DRIVE OK"));
                const std::string artMd = httpExchange(p, "GET /artifacts/w-art1/validation-report.md HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artMd, "200 OK") && contains(artMd, "Content-Type: text/markdown"));
                const std::string artJson = httpExchange(p, "GET /artifacts/w-art1/project-checks.json HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artJson, "200 OK") && contains(artJson, "Content-Type: application/json") && contains(artJson, "{\"ok\":true}"));
                const std::string artHtml = httpExchange(p, "GET /artifacts/w-art1/standalone.html HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artHtml, "200 OK") && contains(artHtml, "Content-Type: text/html") && contains(artHtml, "sandbox allow-scripts"));
                const std::string artTrav = httpExchange(p, "GET /artifacts/w-art1/..%2Fsecret.txt HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artTrav, "400 Bad Request"));
                const std::string artBadExt = httpExchange(p, "GET /artifacts/w-art1/app.js HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artBadExt, "400 Bad Request"));
                const std::string artMissing = httpExchange(p, "GET /artifacts/w-art1/nope.png HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artMissing, "404 Not Found"));
                const std::string artStray = httpExchange(p, "GET /artifacts/w-stray/drive.txt HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(artStray, "404 Not Found"));
            }
        }
        removeTree(home);
    }

    if (argc >= 2) {  // 7. Controls end to end (F3 / SQ5): the viewer's POST /rpc starts a mock run and cancels it through the real daemon.
        e2e::Squad sq(argv[1], "sub0squad-portal-controls");
        sq.startDaemon(2);
        const fs::path portFile = sq.home() / "portal.port";
        sub0platform::ProcessSpec spec{
            .argv = {argv[1], "portal", "--port", "0", "--port-file", portFile.string()},
            .stdoutTo = sub0platform::ToFile{sq.home() / "portal.out", true},
            .stderrTo = sub0platform::WithStdout{},
        };
        auto child = sub0platform::spawn(spec);
        CHECK(child.has_value());
        if (child) {
            struct Guard
            {
                std::remove_reference_t<decltype(*child)>& proc;
                ~Guard()
                {
                    if (proc.id() > 0) {
                        (void)sub0platform::terminateProcess(proc.id());
                        (void)proc.wait();
                    }
                }
            } guard{*child};
            int port = 0;
            for (int i = 0; i < 200 && port == 0; ++i) {
                std::ifstream in(portFile);
                if (!(in >> port)) port = 0;
                if (port == 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            CHECK(port > 0);
            if (port > 0) {
                const auto p = static_cast<std::uint16_t>(port);
                const std::string host = "127.0.0.1:" + std::to_string(port);
                const auto post = [&](const std::string& body) {
                    return httpExchange(p, "POST /rpc HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://" + host + "\r\nContent-Type: application/json\r\nContent-Length: " +
                                               std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                };
                const auto control = [&](const std::string& command, const std::string& name, const std::string& request) {
                    const std::string prep = post(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"a","command":")" + command + R"(","requestId":")" + name + R"(","request":)" + request + "}");
                    const std::string token = jsonField(prep, "confirmation");
                    CHECK(contains(prep, "\"ok\":true") && !token.empty());
                    return post(R"({"schema":"canvas-event-provider-1","op":"run","id":"b","requestId":")" + name + R"(","confirmation":")" + token + R"("})");
                };
                CHECK(contains(post(R"({"schema":"canvas-event-provider-1","op":"commands","id":"c"})"), "\"available\":true"));

                const std::string started = control("run.start", "start-1", R"({"text":"build a calculator","agent":"mock"})");
                CHECK(contains(started, "\"ok\":true") && contains(started, "\"id\":\"w-000001\""));
                const auto status = sq.cli({"project", "status", "w-000001", "--json"});
                CHECK(contains(status.out, "w-000001"));
                CHECK(!contains(status.out, "\"ownerControls\":true"));
                const auto denied = post(R"({"schema":"canvas-event-provider-1","op":"prepare","id":"deny","command":"engine.arm","requestId":"deny-arm","request":{"workflow":"w-000001","engine":"remote","maxCalls":1}})");
                CHECK(contains(denied, "\"ok\":false") && jsonField(denied, "confirmation").empty());
                auto client = ControlClient::connect(RuntimePaths::fromEnvironment());
                CHECK(client.has_value());
                if (client) {
                    const auto direct = client->request("engine.arm", R"("id":"w-000001","spec":{"engine":"remote","maxCalls":1})");
                    CHECK(direct && contains(*direct, "\"ok\":false") && contains(*direct, "mock controls unavailable"));
                }

                const std::string cancelled = control("run.cancel", "cancel-1", R"({"workflow":"w-000001"})");
                CHECK(contains(cancelled, "\"ok\":true"));
                // A run that does not exist is refused by the daemon and the refusal reaches the viewer.
                const std::string missing = control("run.cancel", "cancel-2", R"({"workflow":"w-999999"})");
                CHECK(contains(missing, "\"ok\":false") && contains(missing, "\"code\":\"refused\""));

                // SSE `/events` pushes a revision update without a page reload when a workflow starts/changes.
                const std::string badSse = httpExchange(p, "GET /events HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://127.0.0.1:" +
                                                        std::to_string(port + 1) + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(badSse, "403 Forbidden"));

                auto sseStream = sub0platform::connectTcp("127.0.0.1", p);
                CHECK(sseStream.has_value());
                if (sseStream) {
                    const std::string sseReq = "GET /events HTTP/1.1\r\nHost: " + host + "\r\nOrigin: http://" + host + "\r\n\r\n";
                    CHECK(sseStream->writeAll(sseReq).has_value());
                    std::string sseBuf;
                    const auto readUntil = [&](std::string_view marker, int maxMs) {
                        char buf[4096];
                        const auto dl = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxMs);
                        while (std::chrono::steady_clock::now() < dl && sseBuf.find(marker) == std::string::npos) {
                            auto n = sseStream->readSome(buf, sizeof buf, std::chrono::milliseconds(50));
                            if (!n) break;
                            if (*n && **n > 0) sseBuf.append(buf, **n);
                            else if (*n && **n == 0) break;
                        }
                        return sseBuf.find(marker) != std::string::npos;
                    };
                    CHECK(readUntil("event: revision", 3000));
                    CHECK(contains(sseBuf, "HTTP/1.1 200 OK") && contains(sseBuf, "text/event-stream"));
                    const std::size_t firstEnd = sseBuf.find("\n\n");
                    CHECK(firstEnd != std::string::npos);

                    const std::string manifestBefore = post(R"({"schema":"canvas-event-provider-1","op":"manifest","id":"m-sse","source":"live"})");
                    const std::string frontierBefore = jsonField(manifestBefore, "frontier");
                    const std::string seqBefore = jsonField(manifestBefore, "sequence");

                    const std::string started2 = control("run.start", "start-sse", R"({"text":"build a clock","agent":"mock"})");
                    CHECK(contains(started2, "\"ok\":true") && contains(started2, "\"id\":\"w-000002\""));

                    // Wait for the open SSE socket to push a second `event: revision` automatically.
                    auto readSecond = [&]() {
                        char buf[4096];
                        const auto dl = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                        while (std::chrono::steady_clock::now() < dl) {
                            const auto second = sseBuf.find("event: revision", firstEnd + 2);
                            if (second != std::string::npos && sseBuf.find("\n\n", second) != std::string::npos) return true;
                            auto n = sseStream->readSome(buf, sizeof buf, std::chrono::milliseconds(50));
                            if (!n) break;
                            if (*n && **n > 0) sseBuf.append(buf, **n);
                            else if (*n && **n == 0) break;
                        }
                        return false;
                    };
                    CHECK(readSecond());

                    // Subsequent `changes` + `document` on squad-overview reflects w-000002 without reloading manifest.
                    std::string changesReply, seqAfter, overviewAfter;
                    const auto dlOverview = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                    while (std::chrono::steady_clock::now() < dlOverview) {
                        changesReply = post(
                            R"({"schema":"canvas-event-provider-1","op":"changes","id":"c-sse","frontier":")" + frontierBefore + R"("})");
                        seqAfter = jsonField(changesReply, "sequence");
                        if (!seqAfter.empty() && seqAfter != seqBefore) {
                            overviewAfter = post(
                                R"({"schema":"canvas-event-provider-1","op":"document","id":"d-sse","document":"squad-overview","sequence":")" + seqAfter + "\"}");
                            if (contains(overviewAfter, "w-000002")) break;
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                    CHECK(contains(changesReply, "\"ok\":true"));
                    CHECK(!seqAfter.empty() && seqAfter != seqBefore);
                    CHECK(contains(overviewAfter, "\"ok\":true") && contains(overviewAfter, "w-000002"));
                }
            }
        }
        sq.stopDaemon();
    }

#ifndef _WIN32
    if (argc >= 2) checkMockOwnerControls(fs::absolute(argv[0]).string(), fs::absolute(argv[1]).string());
    if (argc >= 2) checkOwnerApprovedRun(fs::absolute(argv[1]).string());
#endif

    if (argc >= 2) {  // 8. Live LAN portal (`--lan` / `0.0.0.0`), site CSP `'self'`, CLI validation, and `up --portal-lan` / `down`.
        e2e::Squad sq(argv[1], "sub0squad-portal-lan");
        CHECK_EQ(sq.cli({"portal", "--lan", "--host", "192.0.2.1"}).exitCode, 2);
        CHECK_EQ(sq.cli({"portal", "--host", ""}).exitCode, 2);
        CHECK_EQ(sq.cli({"portal", "--port", "65535"}).exitCode, 2);
        CHECK_EQ(sq.cli({"up", "--portal-lan", "--portal-host", "192.0.2.1"}).exitCode, 2);

        const fs::path portFile = sq.home() / "lan.port";
        auto child = sub0platform::spawn({
            .argv = {argv[1], "portal", "--lan", "--port", "0", "--port-file", portFile.string()},
            .stdoutTo = sub0platform::ToFile{sq.home() / "portal-lan.out", true},
            .stderrTo = sub0platform::WithStdout{},
        });
        CHECK(child.has_value());
        if (child) {
            struct Guard
            {
                std::remove_reference_t<decltype(*child)>& proc;
                ~Guard()
                {
                    if (proc.id() > 0) {
                        (void)sub0platform::terminateProcess(proc.id());
                        (void)proc.wait();
                    }
                }
            } guard{*child};
            int port = 0;
            for (int i = 0; i < 200 && port == 0; ++i) {
                std::ifstream in(portFile);
                if (!(in >> port)) port = 0;
                if (port == 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            CHECK(port > 0);
            if (port > 0) {
                const auto p = static_cast<std::uint16_t>(port);
                const std::string lanHost = "192.0.2.55:" + std::to_string(port);
                const std::string health = httpExchange(p, "GET /healthz HTTP/1.1\r\nHost: " + lanHost + "\r\nConnection: close\r\n\r\n");
                CHECK(contains(health, "200 OK") && contains(health, "ok\n"));

                const std::string rpcBody = R"({"schema":"canvas-event-provider-1","op":"manifest","id":"lan1","source":"live"})";
                const std::string rpcOk = httpExchange(
                    p, "POST /rpc HTTP/1.1\r\nHost: " + lanHost + "\r\nOrigin: http://" + lanHost +
                           "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(rpcBody.size()) +
                           "\r\nConnection: close\r\n\r\n" + rpcBody);
                CHECK(contains(rpcOk, "200 OK") && contains(rpcOk, "\"ok\":true") && contains(rpcOk, "\"id\":\"lan1\""));

                const std::string siteOriginDenied = httpExchange(
                    p, "POST /rpc HTTP/1.1\r\nHost: " + lanHost + "\r\nOrigin: http://192.0.2.55:" + std::to_string(port + 1) +
                           "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(rpcBody.size()) +
                           "\r\nConnection: close\r\n\r\n" + rpcBody);
                CHECK(contains(siteOriginDenied, "403 Forbidden"));

                const std::string evilOriginDenied = httpExchange(
                    p, "POST /rpc HTTP/1.1\r\nHost: " + lanHost + "\r\nOrigin: http://evil.example\r\nContent-Type: application/json\r\nContent-Length: " +
                           std::to_string(rpcBody.size()) + "\r\nConnection: close\r\n\r\n" + rpcBody);
                CHECK(contains(evilOriginDenied, "403 Forbidden"));
            }
        }

        // `sub0squad up --portal-lan` starts a LAN-bound portal and `down` stops both daemon and portal cleanly.
        const auto up = sq.cli({"up", "--frontier", "off", "--portal-lan", "--portal-port", "0"}, true);
        CHECK_EQ(up.exitCode, 0);
        CHECK(contains(up.out, "bound to 0.0.0.0"));
        int upPort = 0;
        {
            std::ifstream in(sq.home() / "state" / "up" / "portal.port");
            if (!(in >> upPort)) upPort = 0;
        }
        CHECK(upPort > 0);
        if (upPort > 0) {
            const std::string health = httpExchange(static_cast<std::uint16_t>(upPort),
                "GET /healthz HTTP/1.1\r\nHost: 192.0.2.55:" + std::to_string(upPort) + "\r\nConnection: close\r\n\r\n");
            CHECK(contains(health, "200 OK") && contains(health, "ok\n"));
        }
        const auto down = sq.cli({"down"}, true);
        CHECK_EQ(down.exitCode, 0);
        CHECK(contains(down.out, "portal: stopped"));
    }

    return finish();
}
