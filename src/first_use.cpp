#include "first_use.hpp"
#include "cli_impl.hpp"
#include "sub0squad/engine_ladder.hpp"

#include "json_util.hpp"
#include "sub0squad/build_id.hpp"

#include "sub0squad/client.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/cli_backend.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/host_guard.hpp"
#include "sub0squad/paths.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/net.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

std::string option(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i) if (a[i] == "--" + key) return a[i + 1];
    return d;
}
bool flag(const std::vector<std::string>& a, const std::string& key) { for (const auto& x : a) if (x == "--" + key) return true; return false; }

/// Collect every requested profile for both readiness and slot checks.
std::vector<std::string> engineArgs(const std::vector<std::string>& args)
{
    std::vector<std::string> engines;
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (args[i] != "--engine") continue;
        const auto& raw = args[++i];
        std::string why;
        engines.push_back(raw.starts_with("http://") ? "engine=" + raw
            : cli::resolveEngineArg(raw, RuntimePaths::fromEnvironment().stateDir, why));
    }
    return engines;
}

bool daemonAnswers(const RuntimePaths& paths)
{
    auto client = ControlClient::connect(paths);
    if (!client) return false;
    client->setReceiveTimeout(3);
    return client->request("ping").has_value();
}

/// The build id the running daemon reports ("" when none answers or it is too old to say).
std::string daemonBuild(const RuntimePaths& paths)
{
    auto client = ControlClient::connect(paths);
    if (!client) return {};
    client->setReceiveTimeout(3);
    const auto reply = client->request("ping");
    if (!reply) return {};
    const std::string key = "\"build\":\"";
    const auto at = reply->find(key);
    return at == std::string::npos ? std::string{} : reply->substr(at + key.size(), reply->find('"', at + key.size()) - at - key.size());
}

/// Other state directories next to this one that have a live daemon (GW7d): when SUB0SQUAD_HOME names a home, its sibling homes (the layout `out/runs/NAME` uses) are
/// looked at for a `state/run-info.json` whose process is still running. Nothing is scanned for the default home, whose parent is the user's own directory.
std::vector<std::string> otherLiveDaemons()
{
    std::vector<std::string> out;
    const char* home = std::getenv("SUB0SQUAD_HOME");
    if (!home || !*home) return out;
    std::error_code ec;
    const fs::path mine = fs::weakly_canonical(fs::path{home}, ec);
    for (const auto& entry : fs::directory_iterator(mine.parent_path(), ec)) {
        if (!entry.is_directory(ec) || fs::weakly_canonical(entry.path(), ec) == mine) continue;
        std::ifstream in(entry.path() / "state" / "run-info.json", std::ios::binary);
        if (!in) continue;
        std::stringstream text;
        text << in.rdbuf();
        const std::string body = text.str();
        const auto at = body.find("\"pid\":");
        if (at == std::string::npos) continue;
        const auto pid = static_cast<sub0platform::ProcessId>(std::strtoull(body.c_str() + at + 6, nullptr, 10));
        if (pid != 0 && sub0platform::processStart(pid)) out.push_back(entry.path().string() + " (pid " + std::to_string(pid) + ")");
    }
    return out;
}

/// Whether something accepts connections on `host`:`port`.
bool portInUse(const std::string& host, int port) { return sub0platform::tcpPortInUse(host, static_cast<std::uint16_t>(port)); }

/// Start `argv` detached (its own session, output appended to `log`); returns its process id, or the reason it could not start.
std::expected<sub0platform::ProcessId, std::string> startDetached(std::vector<std::string> argv, const fs::path& log)
{
    auto child = sub0platform::spawn({.argv = std::move(argv), .stdoutTo = sub0platform::ToFile{log, true}, .stderrTo = sub0platform::WithStdout{}, .newSession = true});
    if (!child) return std::unexpected(child.error().message);
    return child->id();   // not waited for: it outlives this command
}

/// How long `up` waits for the daemon to answer, and for the portal to report its port, in tenths of a second.
constexpr int kStartTenths = 100;

int portalPort(const std::vector<std::string>& args)
{
    if (const std::string p = option(args, "portal-port"); !p.empty()) return std::atoi(p.c_str());
    if (const char* env = std::getenv("SUB0SQUAD_PORTAL_PORT"); env && *env) return std::atoi(env);
    return 8780;
}

std::string configuredPortalHost(const fs::path& stateDir)
{
    if (stateDir.empty()) return {};
    std::error_code ec;
    const fs::path cfg = stateDir / "portal.json";
    if (!fs::is_regular_file(cfg, ec)) return {};
    const auto text = sub0platform::readFile(cfg);
    if (!text) return {};
    const std::size_t key = text->find("\"host\"");
    if (key == std::string::npos) return {};
    const std::size_t colon = text->find(':', key + 6);
    if (colon == std::string::npos) return {};
    const std::size_t q1 = text->find('"', colon + 1);
    const std::size_t q2 = q1 == std::string::npos ? std::string::npos : text->find('"', q1 + 1);
    return (q1 != std::string::npos && q2 != std::string::npos && q2 > q1 + 1) ? text->substr(q1 + 1, q2 - q1 - 1) : std::string{};
}

std::expected<std::string, std::string> parsePortalHost(const std::vector<std::string>& args, const fs::path& stateDir = {})
{
    std::string host = configuredPortalHost(stateDir);
    if (host.empty()) host = "127.0.0.1";
    if (const char* env = std::getenv("SUB0SQUAD_PORTAL_HOST"); env && *env) host = env;
    bool sawLan = false, sawHost = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--portal-lan") {
            if (sawHost && host != "0.0.0.0") return std::unexpected("pass either --portal-lan or --portal-host, not both");
            sawLan = true;
            host = "0.0.0.0";
        } else if (args[i] == "--portal-host" || args[i] == "--portal-bind") {
            if (i + 1 >= args.size() || args[i + 1].empty()) return std::unexpected(args[i] + " requires a non-empty address");
            if (sawLan && args[i + 1] != "0.0.0.0") return std::unexpected("pass either --portal-lan or --portal-host, not both");
            sawHost = true;
            host = args[++i];
        }
    }
    return host;
}

bool isLoopbackHost(std::string_view host)
{
    std::string lower{host};
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower == "127.0.0.1" || lower == "localhost" || lower == "::1" || lower == "[::1]";
}

std::string urlHost(std::string_view host)
{
    if (host.find(':') != std::string_view::npos && !host.starts_with('[')) return "[" + std::string{host} + "]";
    return std::string{host};
}

}  // namespace

std::string resolveProgram(const char* argv0)
{
    const std::string name = argv0 ? argv0 : "";
    if (name.empty()) return {};
    std::error_code ec;
    if (name.find_first_of("/\\") == std::string::npos) return sub0platform::findOnPath(name).string();
    const fs::path found = fs::absolute(name, ec);
    return !ec && sub0platform::isExecutable(found) ? found.string() : std::string{};
}

int runUp(const std::vector<std::string>& args, const std::string& exe)
{
    if (std::getenv("SUB0SQUAD_UP_ACTIVE")) { std::fprintf(stderr, "up: refusing to run inside a process that `up` started\n"); return 64; }
    if (exe.empty()) { std::fprintf(stderr, "up: cannot find this program's own path; run it by its full path\n"); return 64; }
    sub0platform::setEnvironment("SUB0SQUAD_UP_ACTIVE", "1");   // inherited by what is started below, so nothing started by `up` can run `up` again
    const RuntimePaths paths = RuntimePaths::fromEnvironment();
    if (const std::string err = paths.ensureDirectories(); !err.empty()) { std::fprintf(stderr, "up: %s\n", err.c_str()); return 1; }
    const fs::path upDir = paths.stateDir / "up";
    std::error_code ec;
    fs::create_directories(upDir, ec);

    const auto consent = parseOffMachineConsent(args);
    if (!consent) { std::fprintf(stderr, "up: %s\n", consent.error().c_str()); return 2; }
    if (consent->policy == OffMachinePolicy::ownerApprovedRun && daemonAnswers(paths)) { std::fprintf(stderr, "up: a daemon is already running and keeps its own policy: `sub0squad down` first\n"); return 1; }

    if (daemonAnswers(paths)) {
        // A daemon keeps running the program it was started from (catalogue row 20): after a rebuild it is an OLDER build than this command, and every
        // submit would be refused. `up` says so here, where the fix is one command away, instead of at the first submit.
        const std::string theirs = daemonBuild(paths);
        if (theirs != buildId()) std::printf("daemon: already running, but it is ANOTHER BUILD of this program (%s; this command is %s). Restart it: `sub0squad down`, then `sub0squad up`. Until then submits are refused.\n", theirs.empty() ? "it does not say which" : theirs.c_str(), buildId().c_str());
        else std::printf("daemon: already running\n");
    }
    else {
        std::vector<std::string> argv = {exe, "serve", "--max-jobs", option(args, "max-jobs", "4"), "--frontier", option(args, "frontier", "stub")};
        for (std::size_t i = 0; i + 1 < args.size(); ++i)
            if (args[i].starts_with("--approve-")) argv.insert(argv.end(), {args[i], args[i + 1]});
        if (const auto started = startDetached(argv, upDir / "daemon.log"); !started) { std::fprintf(stderr, "up: %s\n", started.error().c_str()); return 1; }
        bool up = false;
        for (int i = 0; i < kStartTenths && !up; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); up = daemonAnswers(paths); }
        if (!up) { std::fprintf(stderr, "up: the daemon did not come up; see %s\n", (upDir / "daemon.log").string().c_str()); return 1; }
        std::printf("daemon: started (log: %s)\n", (upDir / "daemon.log").string().c_str());
    }
    const auto host = parsePortalHost(args, paths.stateDir);
    if (!host) { std::fprintf(stderr, "up: %s\n", host.error().c_str()); return 2; }
    if (flag(args, "no-portal")) std::printf("portal: not started (--no-portal)\n");
    else {
        const int port = portalPort(args);   // 0: the system picks a free pair, so parallel instances never collide
        const std::string& bindHost = *host;
        const std::string displayHost = (bindHost == "0.0.0.0" || bindHost == "::" || bindHost == "[::]") ? std::string{"127.0.0.1"} : urlHost(bindHost);
        if (port != 0 && portInUse(bindHost, port))
            std::printf("portal: port %d is already in use; open http://%s:%d/ (or pick another with --portal-port N)\n", port, displayHost.c_str(), port);
        else {
            // The portal writes its port once it holds it: the URL printed is the one it serves, whether asked for or picked by the system.
            const fs::path portFile = upDir / "portal.port";
            fs::remove(portFile, ec);
            const auto pid = startDetached({exe, "portal", "--port", std::to_string(port), "--host", bindHost, "--port-file", portFile.string()}, upDir / "portal.log");
            if (!pid) { std::fprintf(stderr, "up: %s\n", pid.error().c_str()); return 1; }
            (void)sub0platform::writeFile(upDir / "portal.pid", std::to_string(*pid) + "\n");
            int serving = 0;
            for (int i = 0; i < kStartTenths && serving == 0; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                std::ifstream in(portFile);
                if (!(in >> serving)) serving = 0;
            }
            if (serving == 0) { std::fprintf(stderr, "up: the portal did not start; see %s\n", (upDir / "portal.log").string().c_str()); return 1; }
            if (isLoopbackHost(bindHost))
                std::printf("portal: http://%s:%d/  (the work graph; click a node to watch its transcript live)\n", displayHost.c_str(), serving);
            else if (bindHost == "0.0.0.0" || bindHost == "::" || bindHost == "[::]")
                std::printf("portal: http://127.0.0.1:%d/  (bound to %s; LAN-accessible at http://<this-host>:%d/)\n", serving, bindHost.c_str(), serving);
            else
                std::printf("portal: http://%s:%d/  (bound to %s; click a node to watch its transcript live)\n", displayHost.c_str(), serving, bindHost.c_str());
        }
    }
    std::printf("\nnext:\n"
                "  sub0squad do \"write a calculator in C++\"      start a project (the mock agent: no model needed)\n"
                "  sub0squad project status                      what is running; `project wait w-000001` blocks until it ends\n"
                "  results: %s/<workflow>/product and report.md\n"
                "  sub0squad down                                end every running workflow and job, then stop the daemon and the portal\n", paths.workflowsDir().string().c_str());
    return 0;
}

std::vector<std::pair<std::string, std::string>> statusEntries(const std::string& statusReply)
{
    std::vector<std::pair<std::string, std::string>> out;
    try {
        json::withObject(statusReply, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                auto value = field.value();
                if (value.type().value() != simdjson::ondemand::json_type::array) continue;
                for (auto element : value.get_array()) {
                    std::string id, state;
                    auto o = element.get_object();
                    if (o.error()) continue;
                    for (auto f : o.value()) {
                        const std::string_view key = f.unescaped_key();
                        if (key == "id") id = json::toString(f.value());
                        else if (key == "state") state = json::toString(f.value());
                    }
                    if (!id.empty()) out.emplace_back(std::move(id), std::move(state));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) { out.clear(); }
    return out;
}

namespace {

/// The ids with `prefix` (`j-` or `w-`) that a status reply lists whose state is one of `states`, in order, once each.
std::vector<std::string> idsInState(const std::string& text, const std::string& prefix, const std::vector<std::string>& states)
{
    std::vector<std::string> out;
    for (const auto& [id, state] : statusEntries(text))
        if (id.starts_with(prefix) && std::ranges::find(states, state) != states.end() && std::ranges::find(out, id) == out.end()) out.push_back(id);
    return out;
}

/// Stops every job that has not ended, before the daemon stops (GW7c): a job used to survive `down`, holding the engine and the build. A running workflow is
/// first paused (its engine would otherwise start the next job) so it can be resumed after the next `up`; with `cancel` it is ended by request instead, as
/// every workflow was before. A workflow awaiting a plan or the owner holds no job: it is left as it is, or cancelled with `cancel`. Every job still going is then
/// cancelled (a cancelled job never costs its node an attempt); the jobs' own teardown ends their process trees. Returns the ids of what was paused, ended or left,
/// and of the jobs that ended, and those that were still going when the wait ended.
struct Ended { std::vector<std::string> jobs, paused, workflows, left, stillRunning; };
Ended endRunningWork(ControlClient& client, bool cancel)
{
    Ended ended;
    const std::vector<std::string> active{"queued", "running", "cancelling"};
    if (auto wf = client.request("workflowStatus")) {
        const auto acted = [&](const char* verb, const std::string& id) {   // a verb the daemon refused ({"ok":false}) did not act
            const auto reply = client.request(verb, "\"id\":\"" + id + "\"");
            return reply && reply->find("\"ok\":false") == std::string::npos;
        };
        for (const auto& id : idsInState(*wf, "w-", {"running"}))
            if (acted(cancel ? "workflowCancel" : "workflowPause", id)) (cancel ? ended.workflows : ended.paused).push_back(id);
            else ended.left.push_back(id);   // refused (a cancel is already under way): reported, not hidden
        for (const auto& id : idsInState(*wf, "w-", {"awaiting-plan"}))   // it holds no job: left waiting for its plan, or cancelled
            if (!cancel) ended.left.push_back(id);
            else if (acted("workflowCancel", id)) ended.workflows.push_back(id);
        if (cancel)
            for (const auto& id : idsInState(*wf, "w-", {"paused"}))
                if (acted("workflowCancel", id)) ended.workflows.push_back(id);
    }
    std::vector<std::string> pending;
    if (auto jobs = client.request("status")) pending = idsInState(*jobs, "j-", active);
    for (const auto& id : pending) (void)client.request("cancel", "\"id\":\"" + id + "\"");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    std::vector<std::string> left = pending;
    while (!left.empty() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        left.clear();
        if (auto jobs = client.request("status")) {
            const auto now = idsInState(*jobs, "j-", active);
            for (const auto& id : pending) if (std::ranges::find(now, id) != now.end()) left.push_back(id);
        }
    }
    for (const auto& id : pending) (std::ranges::find(left, id) == left.end() ? ended.jobs : ended.stillRunning).push_back(id);
    return ended;
}

std::string joinIds(const std::vector<std::string>& ids)
{
    std::string out;
    for (const auto& id : ids) out += (out.empty() ? "" : ", ") + id;
    return out.empty() ? std::string{"none"} : out;
}

}  // namespace

int runDown(const std::vector<std::string>& args)
{
    for (const auto& a : args)
        if (a != "--cancel") { std::fprintf(stderr, "down: unknown option %s (usage: sub0squad down [--cancel])\n", a.c_str()); return 2; }
    const bool cancel = !args.empty();
    const RuntimePaths paths = RuntimePaths::fromEnvironment();
    int rc = 0;
    if (auto client = ControlClient::connect(paths)) {
        client->setReceiveTimeout(10);
        const Ended ended = endRunningWork(*client, cancel);
        if (cancel) std::printf("workflows ended: %s\n", joinIds(ended.workflows).c_str());
        else {
            std::printf("workflows paused: %s%s\n", joinIds(ended.paused).c_str(), ended.paused.empty() ? "" : " (after `sub0squad up`, `sub0squad project resume ID` continues them)");
            if (!ended.left.empty()) std::printf("workflows left as they were: %s\n", joinIds(ended.left).c_str());
        }
        std::printf("jobs ended: %s\n", joinIds(ended.jobs).c_str());
        if (!ended.stillRunning.empty()) { std::printf("jobs STILL RUNNING after 20 s: %s\n", joinIds(ended.stillRunning).c_str()); rc = 1; }
        if (client->request("shutdown")) std::printf("daemon: stopped\n"); else { std::printf("daemon: did not answer the stop request\n"); rc = 1; }
    } else std::printf("daemon: not running\n");
    const fs::path pidFile = paths.stateDir / "up" / "portal.pid";
    std::ifstream in(pidFile);
    long pid = 0;
    if (in >> pid && pid > 1) {
        // Only a process that is still this program's portal is signalled: a pid can be reused after a reboot.
        const auto args = sub0platform::commandLine(pid).value_or(std::vector<std::string>{});
        const bool isPortal = std::ranges::any_of(args, [](const std::string& a) { return a.find("sub0squad") != std::string::npos; }) &&
                              std::ranges::find(args, std::string{"portal"}) != args.end();
        if (isPortal && sub0platform::terminateProcess(pid)) std::printf("portal: stopped\n");
        else std::printf("portal: not running\n");
    } else std::printf("portal: not started by `up`\n");
    std::error_code ec;
    fs::remove(pidFile, ec);
    return rc;
}

std::vector<DoctorCheck> doctorChecks(const std::vector<std::string>& args, const std::string& exe, const std::string& version)
{
    std::vector<DoctorCheck> checks;
    const auto ok = [&](const char* id, const std::string& what) { checks.push_back({id, "ok", what}); };
    const auto note = [&](const char* id, const std::string& what) { checks.push_back({id, "note", what}); };
    const auto fix = [&](const char* id, const std::string& what) { checks.push_back({id, "fix", what}); };

    ok("binary", "sub0squad " + version + (exe.empty() ? std::string{} : " at " + exe));
    const RuntimePaths paths = RuntimePaths::fromEnvironment();
    if (const std::string err = paths.ensureDirectories(); err.empty()) ok("state", "state in " + paths.stateDir.string()); else fix("state", "the state directory cannot be created: " + err + " (set SUB0SQUAD_HOME to a writable directory)");
    if (daemonAnswers(paths)) ok("daemon", "the daemon is running"); else note("daemon", "the daemon is not running: start it with `sub0squad up`");

    const HostMemory mem = readHostMemory();
    if (mem.availableMiB >= 2048) ok("memory", std::to_string(mem.availableMiB) + " MiB of memory available (of " + std::to_string(mem.totalMiB) + ")");
    else fix("memory", "only " + std::to_string(mem.availableMiB) + " MiB of memory available: jobs are shed below 1536 MiB; close something before starting a model");
    if (const auto disk = freeDiskMiB(paths.stateDir); disk >= 1024 || disk < 0) ok("disk", "disk space for the state directory"); else fix("disk", "less than 1 GiB free where the state lives (" + paths.stateDir.string() + ")");

    // Each kit needs its tools (its `needs` and its runner's); at least one kit must be usable for any project to run.
    registerBuiltinRunners();
    const auto kits = KitCatalogue::load(paths.stateDir / "kits");
    if (!kits) fix("harness", "the kits cannot be loaded: " + kits.error());
    int usable = 0;
    for (const KitManifest& kit : (kits ? *kits : builtinKits()).all()) {
        const IRunner* runner = findRunner(kit.runner);
        std::string missing = runner ? std::string{} : "no runner is called '" + kit.runner + "'";
        if (runner) for (const Diagnostic& d : runner->probe(kit)) missing += (missing.empty() ? "" : "; ") + d.message;
        if (missing.empty()) { ok("harness", "kit " + kit.id.str() + ": its tools are on this machine"); ++usable; }
        else note("harness", "kit " + kit.id.str() + " cannot run: " + missing);
    }
    if (usable == 0) fix("harness", "no kit has its tools: install a C++ compiler with cmake and ninja, or python3, or node with Chrome or Chromium");

    const int port = portalPort(args);
    const std::string pHost = parsePortalHost(args).value_or("127.0.0.1");
    if (port == 0) ok("ports", "portal port 0: the system picks a free one when the portal starts");
    else if (portInUse(pHost, port)) note("ports", "port " + std::to_string(port) + " is in use (a portal is probably running: http://" +
                                              ((pHost == "0.0.0.0" || pHost == "::" || pHost == "[::]") ? std::string{"127.0.0.1"} : urlHost(pHost)) + ":" + std::to_string(port) + "/)");
    else ok("ports", "portal port " + std::to_string(port) + " is free");

    for (const auto& engine : engineArgs(args)) {
        auto profile = EngineProfile::parse(engine);
        if (!profile) fix("engine", "--engine: " + profile.error());
        else if (profile->isCli()) {
            const auto probe = profile->kind == "cli-claude" ? ClaudeCliBackend("", true, profile->endpoint).probe()
                : ExternalAdapterBackend(profile->name, {profile->endpoint}).probe();
            if (probe.ready) ok("engine", probe.toJson());
            else fix("engine", probe.toJson());
        }
        else if (const auto r = httpRequest("GET", profile->endpoint + "/models", "", 5); r && r->status == 200) {
            const auto slots = engineSlots(*profile);
            ok("engine", "the engine at " + profile->endpoint + " answers" + (slots ? " (" + std::to_string(slots->idle) + " of " + std::to_string(slots->total) + " slots idle)" : std::string{}));
        } else fix("engine", "the engine at " + profile->endpoint + " does not answer (" + (r ? "HTTP " + std::to_string(r->status) : r.error()) + "): start the model server, or use the mock agent (the default)");
    }
    if (!flag(args, "engine")) note("engine", "no --engine given: projects run with the mock agent (reference deliverables, no model); pass --engine NAME=http://127.0.0.1:PORT/v1 to check a model server");
    return checks;
}

int runDoctor(const std::vector<std::string>& args, const std::string& exe, const std::string& version)
{
    int fixes = 0;
    for (const DoctorCheck& c : doctorChecks(args, exe, version)) {
        std::printf("%-5s %s\n", c.level == "fix" ? "FIX" : c.level.c_str(), c.text.c_str());
        if (c.level == "fix") ++fixes;
    }
    if (fixes) std::printf("\n%d thing(s) to fix before a first run\n", fixes);
    else std::printf("\nready: `sub0squad up`, then `sub0squad do \"write a calculator in C++\"`\n");
    return fixes ? 1 : 0;
}

/// `preflight [--engine NAME=URL] [--wait SEC]` (GW7d): the checks of `doctor`, then whether the machine is FREE for a run: the running daemon is this build, no workflow
/// or job of this state directory is going, and the engine has an idle slot (waited for, bounded by --wait, else refused naming what holds it). Exit 1 when anything holds.
int runPreflight(const std::vector<std::string>& args, const std::string& exe, const std::string& version)
{
    int fixes = 0;
    const auto show = [&](const std::string& level, const std::string& text) {
        std::printf("%-5s %s\n", level == "fix" ? "FIX" : level.c_str(), text.c_str());
        if (level == "fix") ++fixes;
    };
    for (const DoctorCheck& c : doctorChecks(args, exe, version)) show(c.level, c.text);
    const RuntimePaths paths = RuntimePaths::fromEnvironment();
    if (auto client = ControlClient::connect(paths)) {
        client->setReceiveTimeout(3);
        if (const std::string theirs = daemonBuild(paths); !theirs.empty() && theirs != buildId())
            show("fix", "the running daemon is ANOTHER BUILD (" + theirs + "; this program is " + buildId() + "): `sub0squad down`, then `sub0squad up`");
        std::vector<std::string> workflows, jobs;
        if (const auto wf = client->request("workflowStatus")) workflows = idsInState(*wf, "w-", {"running", "awaiting-plan"});
        if (const auto js = client->request("status")) jobs = idsInState(*js, "j-", {"queued", "running", "cancelling"});
        if (!workflows.empty() || !jobs.empty())
            show("fix", "this state directory is busy: workflows " + joinIds(workflows) + ", jobs " + joinIds(jobs) + " (`sub0squad down` pauses running workflows and ends the jobs; `down --cancel` also cancels workflows waiting for a plan)");
        else show("ok", "no workflow or job is running in " + paths.stateDir.string());
    } else if (auto lock = sub0platform::FileLock::tryExclusive(paths.instanceLock()); lock && !*lock) {
        // Nothing answers, yet a process holds the daemon's lock: a daemon that hangs (a dead process's lock is released by the system, so this is never stale).
        show("fix", "a process holds " + paths.instanceLock().string() + " but the daemon does not answer: it is hung. End that process, then `sub0squad up`");
    } else show("ok", "no daemon holds " + paths.stateDir.string());
    for (const std::string& other : otherLiveDaemons())
        show("note", "another state directory has a live daemon: " + other + " (it may hold the engine or the machine)");
    for (const auto& engine : engineArgs(args)) {
        auto profile = EngineProfile::parse(engine);
        if (profile && !profile->isCli()) {
            const int waitSec = std::atoi(option(args, "wait", "0").c_str());
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(waitSec);
            auto slots = engineSlots(*profile);
            while (slots && slots->idle == 0 && std::chrono::steady_clock::now() < deadline) {
                std::this_thread::sleep_for(std::chrono::seconds(2));
                slots = engineSlots(*profile);
            }
            if (slots && slots->idle == 0) show("fix", "every slot of the engine at " + profile->endpoint + " is busy (another run holds it)" + (waitSec > 0 ? " after waiting " + std::to_string(waitSec) + " s" : std::string{": pass --wait SEC to wait for one"}));
            else if (slots) show("ok", std::to_string(slots->idle) + " of " + std::to_string(slots->total) + " engine slot(s) idle");
            else show("note", "the engine does not report its slots: busy or idle cannot be told");
        }
    }
    if (fixes) std::printf("\n%d thing(s) hold the machine: not free for a run\n", fixes);
    else std::printf("\nfree: the machine can take a run\n");
    return fixes ? 1 : 0;
}

}  // namespace sub0squad
