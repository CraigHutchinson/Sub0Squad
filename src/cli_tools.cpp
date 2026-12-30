// Commands that are tools around a run: serve (the daemon), portal, replay, qa, recall, plan-lint.
#include "cli_impl.hpp"
#include "portal_work.hpp"

#include "sub0squad/client.hpp"
#include "cmd_archive.hpp"
#include "cmd_process.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/build_id.hpp"
#include "sub0squad/paths.hpp"
#include "json_util.hpp"
#include "sub0squad/daemon.hpp"
#include "sub0squad/finding_replay.hpp"
#include "sub0squad/frame.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/portal.hpp"
#include "sub0squad/qa.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/plan_replay.hpp"
#include "sub0squad/replay.hpp"
#include "sub0squad/run_folder.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/job_store.hpp"
#include "sub0squad/journal.hpp"
#include "sub0squad/status.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_status.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <print>

namespace sub0squad::cli {

int cmdServe(const RuntimePaths& paths, int argc, char** argv)
{
    DaemonOptions opts;
    opts.paths = paths;
    const auto self = sub0platform::selfExecutable();
    opts.exe = self.empty() ? std::filesystem::path{argv[0]} : self;
    // SUB0SQUAD_EXIT_WITH is --exit-with for a daemon started by `up` on a test's behalf; the flag wins.
    if (const char* exitWith = std::getenv("SUB0SQUAD_EXIT_WITH"); exitWith && *exitWith) opts.exitWith = std::atoll(exitWith);
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::string_view{argv[i]} == "--mem-shed-mib") opts.memShedMiB = std::max(0, std::atoi(argv[i + 1]));
        if (std::string_view{argv[i]} == "--max-jobs") opts.maxJobs = std::max(1, std::atoi(argv[i + 1]));
        if (std::string_view{argv[i]} == "--exit-with") opts.exitWith = std::atoll(argv[i + 1]);
    }
    const auto consent = parseOffMachineConsent({argv + 2, argv + argc});
    if (!consent) { std::println(stderr, "serve: {}", consent.error()); return 2; }
    opts.offMachine = *consent;
    auto daemon = Daemon::create(std::move(opts));
    if (!daemon) { std::println(stderr, "sub0squad serve: {}", daemon.error()); return 1; }
    return (*daemon)->run();
}

/// audit a plan's parallelism before running it: sub0squad plan-lint FILE [--tps N] [--slots N [--sigma X]]
int cmdPlanLint(const RuntimePaths& /*paths*/, int argc, char** argv)
{
    if (argc < 3) { std::fputs(kUsage, stderr); return 2; }
    double tps = 5.0, sigma = 0.6;
    int slots = 0;
    for (int i = 3; i + 1 < argc; ++i) {
        if (std::string_view{argv[i]} == "--tps") tps = std::atof(argv[i + 1]);
        else if (std::string_view{argv[i]} == "--slots") slots = std::atoi(argv[i + 1]);
        else if (std::string_view{argv[i]} == "--sigma") sigma = std::atof(argv[i + 1]);
    }
    const std::string text = slurpFile(argv[2]);
    auto plan = Plan::fromJson(text);
    if (!plan) { std::println(stderr, "plan rejected: {}", plan.error()); return 1; }
    std::fputs(lintPlan(*plan, tps, slots, sigma).toText().c_str(), stdout);
    return 0;
}

int cmdPortal(const RuntimePaths& paths, int argc, char** argv)
{
    int port = 8780;
    std::string bindHost = "127.0.0.1";
    if (const char* envHost = std::getenv("SUB0SQUAD_PORTAL_HOST"); envHost && *envHost) bindHost = envHost;
    bool sawLan = false, sawHost = false;
    std::filesystem::path portFile, workRegistry;
    std::vector<std::string> engines;
    for (int i = 2; i < argc; ++i) {
        const std::string_view arg = argv[i];
        auto needValue = [&](const char* name) -> const char* {
            if (i + 1 >= argc || std::string_view{argv[i + 1]}.empty()) {
                std::println(stderr, "portal: {} requires a non-empty value", name);
                return nullptr;
            }
            return argv[++i];
        };
        if (arg == "--lan") {
            if (sawHost && bindHost != "0.0.0.0") { std::println(stderr, "portal: pass either --lan or --host, not both"); return 2; }
            sawLan = true;
            bindHost = "0.0.0.0";
        } else if (arg == "--host" || arg == "--bind") {
            const char* v = needValue(arg == "--host" ? "--host" : "--bind");
            if (!v) return 2;
            if (sawLan && std::string_view{v} != "0.0.0.0") { std::println(stderr, "portal: pass either --lan or --host, not both"); return 2; }
            sawHost = true;
            bindHost = v;
        } else if (arg == "--port") {
            const char* v = needValue("--port");
            if (!v) return 2;
            char* end = nullptr;
            const long p = std::strtol(v, &end, 10);
            if (!end || *end != '\0' || p < 0 || p >= 65535) {
                std::println(stderr, "portal: invalid --port '{}' (must be 0 or 1..65534)", v);
                return 2;
            }
            port = static_cast<int>(p);
        } else if (arg == "--port-file") {
            const char* v = needValue("--port-file");
            if (!v) return 2;
            portFile = v;
        } else if (arg == "--engine-url") {
            const char* v = needValue("--engine-url");
            if (!v) return 2;
            engines.push_back(v);
        } else if (arg == "--work-registry") {
            const char* v = needValue("--work-registry");
            if (!v) return 2;
            workRegistry = std::filesystem::absolute(v);
        } else {
            std::println(stderr, "portal: unknown option '{}'", arg);
            return 2;
        }
    }
    const auto readStatus = [](const RuntimePaths& source) {
        if (auto client = ControlClient::connect(source)) {
            const auto reply = client->request("portalStatus");
            if (reply && parseReply(*reply).ok) return *reply;
            return std::string{};
        }
        bool offline = false;
        const std::string wf = workflowStatusAnyway(source, "", offline);
        auto jobs = statusAnyway(source, "", offline);
        return "{\"workflows\":" + (wf.empty() ? std::string{"{\"workflows\":[]}"} : wf) + ",\"jobs\":" + (jobs ? *jobs : std::string{"{\"jobs\":[]}"}) + "}";
    };
    return servePortal(port, [&] {
        auto local = readStatus(paths);
        if (workRegistry.empty() || local.empty()) return local;
        return portal::workOverview(workRegistry, std::move(local), [&](const std::filesystem::path& home) {
            return readStatus(RuntimePaths{home / "state", home / "run"});
        });
    }, engines, [&paths](const std::string& command, const std::string& workflow, const std::string& spec) -> std::string {
        if (command == "start") {   // the viewer's start control: the same path as `sub0squad do TEXT --agent A --defaults`
            std::string text, agent = "mock", reply;
            try {
                json::withObject(spec, [&](simdjson::ondemand::object& obj) {
                    for (auto f : obj) {
                        const auto key = json::keyOf(f);
                        if (key == "text") text = json::toString(f.value());
                        else if (key == "agent") agent = json::toString(f.value());
                    }
                });
            } catch (const simdjson::simdjson_error&) { return "{\"ok\":false,\"error\":\"unreadable start request\"}"; }
            std::vector<std::string> args{text, "--agent", agent, "--defaults"};
            std::vector<char*> argv;
            for (auto& a : args) argv.push_back(a.data());
            if (doRequest(paths, static_cast<int>(argv.size()), argv.data(), &reply) != 0 && reply.empty()) return "{\"ok\":false,\"error\":\"the daemon refused the run\"}";
            return reply;
        }
        auto client = ControlClient::connect(paths);
        if (!client) return "{\"ok\":false,\"error\":\"the daemon is not running\"}";
        auto reply = client->request(command, "\"id\":\"" + workflow + "\",\"spec\":" + spec);
        return reply ? *reply : "{\"ok\":false,\"error\":\"" + reply.error() + "\"}";
    }, portFile, workRegistry, bindHost);
}

/// sub0squad replay findings WF|FILE [--extract OUT]: what a finished run raised, who was asked, and what the findings core would have refused. Reads only.
static int replayRunFindings(const RuntimePaths& paths, int argc, char** argv)
{
    std::string target, extract;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--extract" && i + 1 < argc) extract = argv[++i];
        else if (target.empty() && !a.starts_with("--")) target = a;
        else { std::println(stderr, "replay findings takes a workflow, its directory or a run-history-1 file, and [--extract FILE]; not '{}'", a); return 2; }
    }
    if (target.empty()) { std::println(stderr, "replay findings: name a workflow, its directory or a run-history-1 file"); return 2; }
    std::error_code ec;
    const auto history = std::filesystem::is_regular_file(target, ec) ? historyFromNdjson(slurpFile(target)) : readHistory(paths, target);
    if (!history) { std::println(stderr, "replay findings: {}", history.error()); return 2; }
    if (!extract.empty())
        if (const auto done = sub0platform::writeFile(extract, toNdjson(*history)); !done) { std::println(stderr, "replay findings: {}: {}", extract, done.error().what()); return 1; }
    std::print("{}", toText(replayFindings(*history)));
    return 0;
}

/// sub0squad replay plan DIR --set findings.X=Y|context.X=Y... [--rounds N] [--after N] [--out DIR] [--engine PROFILE] [--review-engine PROFILE] [--prepare] [-- PLANNER ARGS]
int replayPlanReview(const RuntimePaths& paths, int argc, char** argv)
{
    PlanReplayOptions o;
    std::string target;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        const auto number = [&](int& into) {
            const std::string text = value();
            const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), into);
            if (ec == std::errc{} && end == text.data() + text.size() && into > 0) return true;
            std::println(stderr, "replay plan: {} takes a number of rounds, not '{}'", a, text);
            return false;
        };
        if (a == "--set") {
            const std::string setting = value();
            const auto dot = setting.find('.'), equals = setting.find('=');
            const std::string block = setting.substr(0, dot);
            if ((block != "findings" && block != "context") || equals == std::string::npos || equals < dot) { std::println(stderr, "replay plan: --set takes findings.NAME=WORD or context.NAME=WORD, not '{}'", setting); return 2; }
            const std::string name = setting.substr(dot + 1, equals - dot - 1), word = setting.substr(equals + 1);
            if (const auto set = block == "context" ? o.context.set(name, word) : o.policy.set(name, word); !set) { std::println(stderr, "replay plan: {}", set.error()); return 2; }
        }
        else if (a == "--rounds") { if (!number(o.rounds)) return 2; }
        else if (a == "--after") { if (!number(o.after)) return 2; }
        else if (a == "--out") o.out = value();
        else if (a == "--engine") o.engine = value();
        else if (a == "--review-engine") o.reviewEngine = value();
        else if (a == "--prepare") o.prepareOnly = true;
        else if (a == "--") { o.plannerArgs.assign(argv + i + 1, argv + argc); break; }
        else if (target.empty() && !a.starts_with("--")) target = a;
        else { std::println(stderr, "replay plan: '{}' is not understood", a); return 2; }
    }
    if (target.empty()) { std::println(stderr, "replay plan: name a run's directory (or its workflow)"); return 2; }
    std::error_code ec;
    if (std::filesystem::is_directory(target, ec)) o.dir = target;
    else if (const auto folder = runFolder(paths, target)) o.dir = *folder;
    else { std::println(stderr, "replay plan: {}", folder.error()); return 2; }
    return replayPlan(o);
}

/// sub0squad replay WF NODE [--seeds 1,2,3] [--think] [--decompose] [--engine PROFILE] [--max-tokens N] [--repair-turns N]
int cmdReplay(const RuntimePaths& paths, int argc, char** argv)
{
    if (argc > 2 && std::string_view{argv[2]} == "findings") return replayRunFindings(paths, argc, argv);
    if (argc > 2 && std::string_view{argv[2]} == "plan") return replayPlanReview(paths, argc, argv);
    if (argc < 4) { std::fputs(kUsage, stderr); return 2; }
    sub0squad::ReplayOptions ro;
    ro.node = argv[3];
    for (int i = 4; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--seeds") { ro.seeds.clear(); std::stringstream ss(val()); for (std::string x; std::getline(ss, x, ',');) if (!x.empty()) ro.seeds.push_back(std::atol(x.c_str())); }
        else if (a == "--think") ro.think = true;
        else if (a == "--decompose") ro.decompose = true;
        else if (a == "--fork") ro.fork = true;
        else if (a == "--parallel") ro.parallel = std::atoi(val().c_str());
        else if (a == "--sequential-reason") ro.sequentialReason = val();
        else if (a == "--engine") ro.engineProfile = val();
        else if (a == "--max-tokens") ro.maxTokens = std::atoi(val().c_str());
        else if (a == "--repair-turns") ro.repairTurns = std::atoi(val().c_str());
        else if (a == "--treatment") ro.treatment = val();
        else if (a == "--stance") {
            ro.stance = val();
            if (!sub0squad::isKnownStance(ro.stance)) { std::println(stderr, "--stance must be baseline or specialist"); return 2; }
        }
        else if (a == "--accepted") {
            auto ov = sub0squad::parseAcceptedOverride(val());
            if (ov.item.empty()) { std::println(stderr, "--accepted takes ITEM:FILE=PATH (a dependency, one of its accepted files, the file to take its text from)"); return 2; }
            ro.accepted.push_back(std::move(ov));
        }
    }
    if (ro.seeds.empty()) ro.seeds = {1};
    bool offline = false;
    const std::string text = workflowStatusAnyway(paths, argv[2], offline);
    std::string firstEngine;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                if (json::keyOf(f) != "workflows") continue;
                for (auto w : f.value().get_array()) for (auto wf : w.get_object()) {
                    const auto k = json::keyOf(wf);
                    if (k == "engines") { for (auto e : wf.value().get_array()) if (firstEngine.empty()) firstEngine = json::toString(e.value()); }
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    const auto folder = runFolder(paths, argv[2]);
    if (!folder) { std::println(stderr, "replay: {}", folder.error()); return 2; }
    ro.sandbox = folder->string();
    if (ro.engineProfile.empty()) ro.engineProfile = firstEngine;
    {
        const auto self = sub0platform::selfExecutable();
        ro.exe = self.empty() ? std::filesystem::path{argv[0]} : self;
    }
    return sub0squad::runReplay(ro);
}

/// sub0squad qa DIR | WORKFLOW: duplication and size findings over a source tree or a workflow's accepted outputs
int cmdQa(const RuntimePaths& paths, int argc, char** argv)
{
    if (argc < 3) { std::fputs(kUsage, stderr); return 2; }
    std::filesystem::path root = argv[2];
    std::error_code qec;
    if (!std::filesystem::is_directory(root, qec)) {
        const auto sandbox = runFolder(paths, argv[2]);
        if (!sandbox) { std::println(stderr, "qa: {}", sandbox.error()); return 2; }
        root = qaCollect(*sandbox, *sandbox / "qa-tree");
    }
    const auto findings = qaScan(root);
    std::fputs(qaText(findings).c_str(), stdout);
    return 0;
}

/// sub0squad recall WF words... [--item NODE] [--limit N]: what the workflow already did (conversations, gates, briefings)
int cmdRecall(const RuntimePaths& paths, int argc, char** argv)
{
    if (argc < 4) { std::fputs(kUsage, stderr); return 2; }
    std::string query, item;
    int limit = 20;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--item" && i + 1 < argc) item = argv[++i];
        else if (a == "--limit" && i + 1 < argc) limit = std::atoi(argv[++i]);
        else query += (query.empty() ? "" : " ") + a;
    }
    const auto sandbox = runFolder(paths, argv[2]);
    if (!sandbox) { std::println(stderr, "recall: {}", sandbox.error()); return 1; }
    const auto hits = recallSearch(*sandbox, query, limit, item);
    for (const auto& h : hits) std::println("{:<12} {}:{}  {}", h.kind, h.path, h.line, h.text);
    if (hits.empty()) std::println("nothing matched");
    return 0;
}

}  // namespace sub0squad::cli
