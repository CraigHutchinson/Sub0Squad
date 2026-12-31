// sub0squad (WORKING TITLE): the native agent worker daemon described in DESIGN.md (archived: docs/archive.md).
// Today it is only a dependency smoke test: it proves the pinned Sub0Pipeline and Sub0Pub link and cooperate here:
// a DAG with a job that completes from another thread (deferred completion) and typed events delivered to a subscriber.
#include "sub0pipeline/sub0pipeline.hpp"
#include "sub0pub/sub0pub.hpp"
#include <simdjson.h>

#include <string_view>
#include <Version.hpp>
#include "cmd_part.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/kit_replay.hpp"
#include "sub0squad/designer.hpp"
#include "sub0squad/validator.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/enhancer.hpp"
#include "sub0squad/build_id.hpp"
#include "sub0squad/clarify.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/cli_backend.hpp"
#include "sub0squad/client.hpp"
#include "sub0squad/mock_worker.hpp"
#include "first_use.hpp"
#include "wizard.hpp"
#include "sub0squad/blocks.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/scenario.hpp"
#include "sub0squad/host_guard.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/reviewer.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/shim.hpp"
#include "sub0platform/proc.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <print>
#include <string>
#include <vector>
#include <thread>

namespace {

struct JobFinished { int id; };

class EventSource : public sub0::Publish<JobFinished> {
public:
    void emit(int id) { sub0::publish(this, JobFinished{id}); }
};

class EventCounter : public sub0::Subscribe<JobFinished> {
public:
    void receive(const JobFinished& event) noexcept { sum += event.id; ++count; }
    int sum = 0;
    int count = 0;
};

int selftest()
{
    using namespace sub0pipeline;
    std::atomic<int> finishedMask{0};
    std::jthread helper;  // completes the deferred job from a thread that is not an executor thread

    Pipeline pipe;
    auto plan = pipe.emplace([&] { finishedMask.fetch_or(1); });
    auto wait = pipe.emplaceDeferred([&](Completion done) {
        helper = std::jthread([&finishedMask, done = std::move(done)]() mutable {
            finishedMask.fetch_or(2);
            done.succeed();
        });
    });
    auto finish = pipe.emplace([&] { finishedMask.fetch_or(4); });
    wait.succeed(plan);
    finish.succeed(wait);

    PriorityExecutor executor{{.threadCount = 2}};
    const auto result = pipe.run(executor);
    pipe.joinOrphans();
    if (!result.has_value()) {
        std::println(stderr, "selftest: pipeline failed");
        return 1;
    }

    // Events are published from this one thread: the default Sub0Pub broker is unlocked.
    EventSource source;
    EventCounter counter;
    for (int bit = 0; bit < 3; ++bit)
        if (finishedMask.load() & (1 << bit)) source.emit(bit + 1);
    if (finishedMask.load() != 7 || counter.count != 3 || counter.sum != 6) {
        std::println(stderr, "selftest: mask {}, events {}, sum {}", finishedMask.load(), counter.count, counter.sum);
        return 1;
    }

    // JSON round trip: write with the builder, read with the forward on-demand parser (the family's JSON convention).
    simdjson::builder::string_builder out;
    out.start_object();
    out.append_key_value<"schema">("sub0squad-event-1");
    out.append_comma();
    out.append_key_value<"done">(3);
    out.end_object();
    std::string text;
    if (out.move_to(text) != simdjson::SUCCESS) { std::println(stderr, "selftest: json write failed"); return 1; }
    simdjson::ondemand::parser parser;
    simdjson::padded_string padded{text};
    auto doc = parser.iterate(padded);
    int64_t done = 0;
    if (doc["done"].get(done) != simdjson::SUCCESS || done != 3) { std::println(stderr, "selftest: json read failed: {}", text); return 1; }
    std::puts("selftest ok: 3 jobs ran in dependency order, one completed from another thread, 3 typed events delivered, JSON written and read");
    return 0;
}

/// List and inspect the live or pinned catalogue without modifying the workflow.
int kitCommand(const std::vector<std::string>& args)
{
    using namespace sub0squad;
    const auto usage = [] {
        std::println(stderr, "usage: sub0squad kit list [--task T] [--theme T] [--target T] [--runner R] [--query TEXT] [--workflow-dir DIR] [--json]");
        std::println(stderr, "       sub0squad kit show ID [--sources | [--workflow-dir DIR] [--json]] | kit replay DIR...");
        return 2;
    };
    if (args.empty()) return usage();
    const bool list = args.front() == "list";
    const bool show = args.front() == "show";
    if (!list && (!show || args.size() < 2 || args[1].starts_with("--"))) return usage();
    bool asJson = false, sources = false;
    std::filesystem::path workflow;
    KitQuery filters;
    for (std::size_t i = show ? 2 : 1; i < args.size(); ++i) {
        const std::string_view option = args[i];
        if (option == "--json") {
            if (asJson) return usage();
            asJson = true;
            continue;
        }
        if (option == "--sources" && show && !sources) {
            sources = true;
            continue;
        }
        if (!option.starts_with("--") || i + 1 == args.size() || args[i + 1].empty() || args[i + 1].starts_with("--")) return usage();
        const std::string& value = args[++i];
        if (option == "--workflow-dir" && workflow.empty()) workflow = value;
        else if (!list || !filters.set(option.substr(2), value)) return usage();
    }
    if (sources && (asJson || !workflow.empty())) return usage();   // a pinned kit is already resolved: every piece is its own
    const auto kits = workflow.empty() ? KitCatalogue::load(RuntimePaths::fromEnvironment().stateDir / "kits")
                                       : KitCatalogue::readSnapshot(kitSnapshotDir(workflow));
    if (!kits) {
        std::println(stderr, "kit: {}", kits.error());
        return 1;
    }
    if (!workflow.empty() && kits->all().empty()) {
        std::println(stderr, "kit: no kit snapshot in '{}'", workflow.string());
        return 1;
    }
    if (list) {
        const auto matching = kits->query(filters);
        if (!asJson && filters.task.empty() && filters.theme.empty() && filters.target.empty() && filters.runner.empty() && filters.text.empty()) {
            for (const auto* kit : matching) std::println("{:<16} {}", kit->id.str(), kit->description);
        } else {
            std::print("{}{}", kitIndex(matching, asJson), asJson ? "\n" : "");
        }
        return 0;
    }
    const auto* kit = kits->find(args[1]);
    if (!kit) {
        std::println(stderr, "kit: there is no kit '{}' (kit list)", args[1]);
        return 1;
    }
    if (sources) {
        std::print("{}", kitSources(*kit));
        return 0;
    }
    std::print("{}{}", kitDetail(*kit, asJson), asJson ? "\n" : "");
    return 0;
}

/// List and render the embedded prompts (registry/prompts): what a model is sent, with the values its tags read.
int promptsCommand(const std::vector<std::string>& args)
{
    using namespace sub0squad;
    const auto usage = [] {
        std::println(stderr, "usage: sub0squad prompts list");
        std::println(stderr, "       sub0squad prompts show ID [--set NAME=TEXT]... [--set-list NAME=A,B]... [--flag NAME]...");
        return 2;
    };
    if (args.empty()) return usage();
    if (args.front() == "list") {
        if (args.size() != 1) return usage();
        for (const PromptInfo& info : listPrompts()) {
            std::string names;
            for (const std::string& v : info.variables) names += (names.empty() ? "" : ", ") + v;
            std::println("{:<44} {}", info.id, names);
        }
        return 0;
    }
    if (args.front() != "show" || args.size() < 2 || args[1].starts_with("--")) return usage();
    PromptValues values;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const std::string_view option = args[i];
        if (i + 1 == args.size()) return usage();
        const std::string& value = args[++i];
        if (option == "--flag") { values[value] = true; continue; }
        const auto eq = value.find('=');
        if (eq == std::string::npos || (option != "--set" && option != "--set-list")) return usage();
        const std::string name = value.substr(0, eq), rest = value.substr(eq + 1);
        if (option == "--set") { values[name] = rest; continue; }
        std::vector<std::string> items;
        for (std::size_t from = 0; !rest.empty() && from <= rest.size();) {
            const auto comma = rest.find(',', from);
            items.push_back(rest.substr(from, comma == std::string::npos ? std::string::npos : comma - from));
            if (comma == std::string::npos) break;
            from = comma + 1;
        }
        values[name] = std::move(items);
    }
    try {
        std::print("{}", renderPrompt(args[1], values));
    } catch (const PromptError& e) {
        std::println(stderr, "prompts: {}", e.what());
        return 1;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv)
{
    sub0platform::useBinaryStandardStreams();   // one LF per line on every system: the tests, the logs and the portal compare bytes
    sub0squad::setBuildId(std::string(sub0squad::version::version_full));
    sub0squad::registerBuiltinRunners();   // the composition root fills the registry: every command below may ask it
    if (argc > 2 && std::strcmp(argv[1], "exec-shim") == 0) return sub0squad::runShim(argv[2]);
    if (argc > 1 && std::strcmp(argv[1], "mock-worker") == 0) return sub0squad::runMockWorker(argc - 2, argv + 2);
    if (argc > 1) {
        const std::vector<std::string> rest(argv + 2, argv + argc);
        if (std::strcmp(argv[1], "mock-designer") == 0) return sub0squad::runMockDesigner(rest);
        if (std::strcmp(argv[1], "llm-designer") == 0) return sub0squad::runLlmDesigner(rest);
        if (std::strcmp(argv[1], "llm-validate") == 0) return sub0squad::runLlmValidator(rest);
        if (std::strcmp(argv[1], "enhance") == 0) return sub0squad::runEnhancer(rest);
        if (std::strcmp(argv[1], "mock-planner") == 0) return sub0squad::runMockPlanner(rest);
        if (std::strcmp(argv[1], "llm-planner") == 0) return sub0squad::runLlmPlanner(rest);
        if (std::strcmp(argv[1], "plan-questions") == 0) return sub0squad::runPlanQuestions(rest);
        if (std::strcmp(argv[1], "mock-agent") == 0) return sub0squad::runMockAgent(rest);
        if (std::strcmp(argv[1], "guard") == 0) return sub0squad::runGuard(rest);
        if (std::strcmp(argv[1], "fetch-model") == 0) return sub0squad::runFetchModel(rest);
        if (std::strcmp(argv[1], "mock-reviewer") == 0) return sub0squad::runMockReviewer(rest);
        if (std::strcmp(argv[1], "llm-reviewer") == 0) return sub0squad::runLlmReviewer(rest);
        if (std::strcmp(argv[1], "mock-arbitrator") == 0) return sub0squad::runMockArbitrator(rest);
        if (std::strcmp(argv[1], "mock-architect") == 0) return sub0squad::runMockArchitect(rest);
        if (std::strcmp(argv[1], "llm-architect") == 0) return sub0squad::runLlmArchitect(rest);
        if (std::strcmp(argv[1], "scenario") == 0) return sub0squad::runScenarioCommand(rest);
        if (std::strcmp(argv[1], "block") == 0) return sub0squad::runBlockCommand(rest, std::string(sub0squad::version::version_full));
        if (std::strcmp(argv[1], "run") == 0 && argc >= 3 && std::strcmp(argv[2], "coverage") == 0) return sub0squad::runCoverageCommand(std::vector<std::string>(argv + 3, argv + argc));
        if (std::strcmp(argv[1], "optimize-job") == 0) return sub0squad::runOptimizeJob(rest);
        if (std::strcmp(argv[1], "llm-agent") == 0) return sub0squad::runLlmAgent(rest);
        if (std::strcmp(argv[1], "cli-agent") == 0) return sub0squad::runCliAgent(rest);
        if (std::strcmp(argv[1], "llm-fork") == 0) return sub0squad::runLlmFork(rest);
        if (std::strcmp(argv[1], "mend-apply") == 0) return sub0squad::runMendApply(rest);
        if (std::strcmp(argv[1], "kit-gate") == 0) return sub0squad::runKitGate(rest);
        if (std::strcmp(argv[1], "kit-integrate") == 0) return sub0squad::runKitIntegrate(rest);
        if (std::strcmp(argv[1], "kit") == 0 && !rest.empty() && rest.front() == "replay") return sub0squad::runKitReplay({rest.begin() + 1, rest.end()});
        if (std::strcmp(argv[1], "part") == 0) return sub0squad::runPartCommand(rest);
        if (std::strcmp(argv[1], "kit") == 0) return kitCommand(rest);
        if (std::strcmp(argv[1], "prompts") == 0) return promptsCommand(rest);
    }
    if (argc > 1 && (std::strcmp(argv[1], "up") == 0 || std::strcmp(argv[1], "down") == 0 || std::strcmp(argv[1], "doctor") == 0 || std::strcmp(argv[1], "wizard") == 0 || std::strcmp(argv[1], "preflight") == 0)) {
        const std::vector<std::string> rest(argv + 2, argv + argc);
        const std::string exe = sub0squad::resolveProgram(argv[0]);
        if (std::strcmp(argv[1], "up") == 0) return sub0squad::runUp(rest, exe);
        if (std::strcmp(argv[1], "down") == 0) return sub0squad::runDown(rest);
        if (std::strcmp(argv[1], "wizard") == 0) return sub0squad::runWizard(rest, exe, std::string(sub0squad::version::version_full));
        if (std::strcmp(argv[1], "preflight") == 0) return sub0squad::runPreflight(rest, exe, std::string(sub0squad::version::version_full));
        return sub0squad::runDoctor(rest, exe, std::string(sub0squad::version::version_full));
    }
    if (argc > 1 && std::strcmp(argv[1], "--selftest") == 0) return selftest();
    if (argc > 1 && std::strcmp(argv[1], "--version") == 0) { std::println("sub0squad {} (working title)", std::string(sub0squad::version::version_full)); return 0; }
    return sub0squad::runCli(argc, argv);
}
