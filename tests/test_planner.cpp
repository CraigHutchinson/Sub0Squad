// The planner role (docs/proving/experiments.md): a model plans from the request alone, with no blueprint. A fake engine plays the model (recorded replies); the real
// plan validator, the mechanical plan checks, the harness's scaffold compile check and the real C++ gate judge the result. The fixture is a project the
// harness has never heard of (a word counter): the plan carries its own interface and stubs, so nothing calculator-shaped is in the workspace.
#include "sub0squad/finding_route.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/part_workflow.hpp"
#include "recorded.hpp"
#include "kit_run.hpp"
#include "check.hpp"
#include "fake_engine.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/designer.hpp"
#include "sub0squad/enhance.hpp"
#include "sub0squad/enhancer.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_lint.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/reply.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/work_findings.hpp"

#include <atomic>
#include <tuple>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>

#include <atomic>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static void put(const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << t; }
static std::string data(const char* name) { return slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "plans" / name); }

// Every rendered prompt is byte for byte its golden under tests/data/planner/golden; SUB0SQUAD_WRITE_GOLDEN=1 rewrites them after an intended change.
static void golden(const std::string& name, const std::string& rendered)
{
    const fs::path file = fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "planner" / "golden" / name;
    const char* write = std::getenv("SUB0SQUAD_WRITE_GOLDEN");
    if (write && std::string_view{write} == "1") put(file, rendered);
    const bool same = slurp(file) == rendered;
    if (!same) std::fprintf(stderr, "prompt differs from %s\n", file.string().c_str());
    CHECK(same);
}

/// The C++ kit's plan-time check of the plan in `json`.
static std::string scaffoldProblems(const std::string& json)
{
    const auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    return plan ? toText(checkPlanScaffold(builtinKit("cpp/app@1"), *plan)) : plan.error();
}

static std::vector<std::string> plannerArgs(const fs::path& d, const fake::Engine& e, int turns = 4)
{
    CHECK(snapshotKits(builtinKits(), d).has_value());   // the run directory holds the kits a plan may name, as the daemon leaves it
    return {"--workflow-dir", d.string(), "--engine", e.profile(), "--request", "write a word counting library in C++", "--max-turns", std::to_string(turns), "--timeout", "30"};
}

int main()
{
    registerBuiltinRunners();
    {   // What a review may add or change: a module nobody has, a function the request names; and a finding line that cannot be read is kept, not lost.
        const std::vector<std::string> leaves{"app.arithmetic", "app.ui.hud"};
        const PlanFinding missing{"coverage", "dev-app-arithmetic", "blocking", "unowned: a `dev-app-page` card owning index.html is required, and `dev-app-ui-hud` exists"};
        CHECK_EQ(unownedNewModules(missing, leaves), (std::vector<std::string>{"app.page"}));
        CHECK(unownedNewModules({"coverage", "dev-app-arithmetic", "major", missing.text}, leaves).empty());
        CHECK(unownedNewModules({"interface", "dev-app-arithmetic", "blocking", "calls `dev-app-page`"}, leaves).empty());
        CHECK_EQ(kitOfDesign("## Kit Selection\nKit: `py/app@1`\n", "a web page", builtinKits()), std::string{"py/app@1"});
        CHECK_EQ(kitOfDesign("", "write a command line tool in C++", builtinKits()), std::string{"cpp/app@1"});
        CHECK(builtinKit("web/app@1").hostCalls.size() > 3 && builtinKit("py/app@1").modulePath == "src/{module}.py");
        CHECK(contradictedExample("f(1) returns 3", {"f(1) is 2"}).contains("f(1) is 3"));
        CHECK(contradictedExample("f(1) is 2; f(2) is 9", {"f(1) is 2", "g(2) = 1"}).empty());
        CHECK(requestNames("make startWave take a count", "startWave(n)") && requestNames("change `reset` to clear", "reset()") && requestNames("add reset() support", "reset()"));
        CHECK(!requestNames("reset the score", "reset()") && !requestNames("restartWave works", "startWave(n)"));
        const PlanReply said = readPlanReply("FINDING | interface | dev-a | blocking | ok\nFINDING | dev-a | blocking | a column is missing\nFINDING | x | y | grave | z\nVERDICT: revise\n");
        CHECK(said.findings.size() == 3 && said.findings[1].blocks() && said.findings[2].severity == "major" && said.dropped.empty());
        CHECK(readPlanReply("FINDING | nothing to say\nVERDICT: accept\n").dropped.size() == 1);
    }
    {   // a review finding is revised by the module its item names; a parent module's finding reaches its leaves; an unknown name reaches none
        const std::vector<std::string> leaves{"app.ui.menu", "app.ui.hud", "app.audio"};
        CHECK_EQ(leavesForFinding("dev-app-ui-hud", leaves), (std::vector<std::size_t>{1}));
        CHECK_EQ(leavesForFinding("app.audio", leaves), (std::vector<std::size_t>{2}));
        CHECK_EQ(leavesForFinding("dev-app-ui-theme", {"app.ui", "app.ui.theme"}), (std::vector<std::size_t>{1}));   // not its parent too
        CHECK_EQ(leavesForFinding("app.ui", leaves), (std::vector<std::size_t>{0, 1}));
        CHECK_EQ(leavesForFinding("`app.ui`", leaves), (std::vector<std::size_t>{0, 1}));
        CHECK(leavesForFinding("plan", leaves).empty());
        // What a check found is for the owner of the item it is on, not for every item it names (calc-haiku-6); a file nobody's item is named with is its writer's.
        const std::vector<std::string> ids{"app.page", "app.wiring", "app.entry"};
        const auto writerOf = [](const std::string& path) -> std::optional<std::size_t> {
            const std::vector<std::string> files{"src/app-page.js", "src/app-wiring.js", "index.html"};
            const auto at = std::ranges::find(files, path);
            return at == files.end() ? std::nullopt : std::optional{static_cast<std::size_t>(at - files.begin())};
        };
        const auto route = [&](const PlanProblem& problem) { return routeOf(problem, ids, writerOf); };
        const PlanRoute loads = route({"load-without-dependency", {"dev-app-page"}, {"dev-app-wiring", "src/app-wiring.js"}, ""});
        CHECK(loads.holders == std::vector<std::size_t>{0} && loads.beside == std::vector<std::size_t>{1} && !loads.together);
        const PlanRoute pair = route({"card-budget", {"test-app-page", "dev-app-page", "dev-app-entry"}, {}, ""});
        CHECK(pair.holders == std::vector<std::size_t>({0, 2}) && pair.together && pair.beside.empty());
        CHECK(route({"stub-compile", {}, {"src/app-wiring.js"}, ""}).holders == std::vector<std::size_t>{1});
        CHECK(route({"no-page", {}, {"index.html"}, ""}).holders == std::vector<std::size_t>{2});
        CHECK(route({"no-tester", {}, {}, "it says dev-app-page and app.wiring, and that routes nothing"}).holders.empty());
        CHECK(harnessSets("dependency-cycle") && !harnessSets("card-budget"));
        CHECK(hollowAcceptance({}));
        CHECK(hollowAcceptance({"every test in tests/a.test.mjs passes"}));
        CHECK(hollowAcceptance({"All tests in tests/a.test.mjs pass"}));
        CHECK(!hollowAcceptance({"tests pass", "a drag to the right moves the ship right"}));
        CHECK(!hollowAcceptance({"the tests pass and the score shows 10 after a hit"}));
    }
    const std::string good = data("planner-wordcount.json");
    CHECK(!good.empty());

    {   // A whole-document plan review records the exact plan it saw, just like a per-module review.
        const fs::path d = makeTempDir("planner-reviewed-provenance");
        std::string reviewedKey;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (r.all().contains("Audit this plan before workers start")) {
                reviewedKey = latestKey(d, artefact::plan);
                CHECK(!fs::exists(d / "plan.json"));
                return fake::Reply{"VERDICT: accept\n"};
            }
            return fake::Reply{good};
        });
        auto a = plannerArgs(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 0);
        const RunArtefacts record = RunArtefacts::load(d);
        const auto plan = record.latest(artefact::plan, {});
        CHECK(plan && !reviewedKey.empty() && plan->key == reviewedKey && plan->text == slurp(d / "plan.json"));
        CHECK(record.text(artefact::planReview, {}).contains("\"planKey\":\"" + reviewedKey + "\""));
        removeTree(d);
    }

    {   // A review that twice gave no verdict, after a round that judged, sends what it did find to the planner; before any judged, it holds the plan.
        for (const bool earlier : {true, false}) {
            const fs::path d = makeTempDir("planner-review-unjudged");
            int reviews = 0;
            bool told = false;
            fake::Engine engine([&](const fake::Request& r, int) {
                if (!r.all().contains("Audit this plan before workers start")) {
                    told = told || r.all().contains("an empty line is not counted");
                    return fake::Reply{good};
                }
                const int n = reviews++;
                if (earlier && n == 0) return fake::Reply{"FINDING | domain | dev-wc | major | a tab is not a space\nVERDICT: revise\n"};
                if (n < (earlier ? 3 : 2)) return fake::Reply{.content = "FINDING | domain | dev-wc | major | an empty line is not counted\n", .finish = "length"};
                return fake::Reply{"VERDICT: accept\n"};
            });
            engine.census = false;
            auto a = plannerArgs(d, engine);
            a.push_back("--plan-review");
            CHECK_EQ(runLlmPlanner(a) == 0, earlier);
            CHECK(told == earlier && reviews == (earlier ? 4 : 2));
            removeTree(d);
        }
    }

    {   // A whole-document plan goes on where the job before stopped: one held for want of a review is reviewed and not written again, ...
        const fs::path d = makeTempDir("planner-review-resumed");
        int written = 0, reviews = 0;
        bool cut = true;
        fake::Engine engine([&](const fake::Request& r, int) {
            if (!r.all().contains("Audit this plan before workers start")) { ++written; return fake::Reply{good}; }
            ++reviews;
            return cut ? fake::Reply{.content = "Tracing", .finish = "length"} : fake::Reply{"VERDICT: accept\n"};
        });
        engine.census = false;
        auto a = plannerArgs(d, engine);
        a.push_back("--plan-review");
        CHECK_EQ(runLlmPlanner(a), 1);
        cut = false;
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK(written == 1 && reviews == 3 && fs::exists(d / "plan.json"));
        removeTree(d);
    }
#ifndef _WIN32
    {   // ... and one killed as its review was being told sends what that review found, without asking for it again
        const fs::path d = makeTempDir("planner-review-killed");
        std::atomic<int> written{0}, reviews{0};
        std::atomic<bool> told{false};
        fake::Engine engine([&](const fake::Request& r, int) {
            if (r.all().contains("Audit this plan before workers start"))
                return fake::Reply{reviews++ == 0 ? "FINDING | domain | dev-wc | blocking | a tab is not a space\nFINDING | domain | dev-wc | major | an empty line is not counted\nVERDICT: revise\n"
                                                  : "PRIOR | F1, F2 | resolved | `dev-wc`\nVERDICT: accept\n"};
            ++written;
            told = told || (r.all().contains("F1 [domain] a tab is not a space") && r.all().contains("F2 [domain] an empty line"));
            return fake::Reply{good};
        });
        engine.census = false;
        auto a = plannerArgs(d, engine);
        a.push_back("--plan-review");
        std::fflush(nullptr);
        const pid_t child = fork();
        if (child == 0) {
            onFindingEntry([](const std::string&) { _exit(9); });
            _exit(runLlmPlanner(a) == 0 ? 0 : 1);
        }
        int status = 0;
        CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 9);
        CHECK_EQ(runLlmPlanner(a), 0);
        CHECK(told && written == 2 && reviews == 2);
        removeTree(d);
    }
#endif

    {   // The rendered prompts over the built-in kits.
        golden("system-baseline.txt", plannerSystemPrompt(0, "baseline"));
        golden("system-specialist-4.txt", plannerSystemPrompt(4, "specialist"));
        golden("system-baseline-1.txt", plannerSystemPrompt(1, "baseline"));
        golden("prose-1.txt", prosePlannerPrompt(1));
        golden("prose-3.txt", prosePlannerPrompt(3));
        golden("needs-plan.txt", needsPlanPacket("write a word counter", triage("write a word counter"), "w-000001"));
        struct Pair { const char* request; const char* guidance; };
        for (const auto& example : {Pair{"an inline SVG diagram", "assert SVG namespace"},
                                   Pair{"a 2D geometry module", "tolerances and degenerate cases"},
                                   Pair{"a 3D geometry module", "Vertices, indices and normals"}}) {
            const auto jsonPrompt = plannerSystemPrompt(1, "baseline", builtinKits(), example.request);
            const auto prosePrompt = prosePlannerPrompt(1, builtinKits(), example.request);
            const auto manual = needsPlanPacket(example.request, triage(example.request), "w-000001");
            CHECK(!plannerSystemPrompt(1).contains(example.guidance) && jsonPrompt.contains(example.guidance));
            CHECK(!prosePlannerPrompt(1).contains(example.guidance) && prosePrompt.contains(example.guidance));
            CHECK(manual.contains(example.guidance) && manual.contains("--workflow-dir"));
        }
        const fs::path d = makeTempDir("architect-golden");
        CHECK(snapshotKits(builtinKits(), d).has_value());
        recorded::put(d / "plan.json", good);
        fake::Engine engine({{"no"}, {"no"}, {"no"}});
        CHECK_EQ(runLlmArchitect({"--mode", "decompose", "--workflow-dir", d.string(), "--item", "dev-wc", "--attempt", "1", "--engine", engine.profile(), "--timeout", "30"}), 3);
        const auto rq = engine.requests();
        CHECK(!rq.empty());
        if (!rq.empty()) golden("architect-decompose.txt", rq[0].all());
    }
    {   // A repair reviewer sees the actual oracle and the complete coherent best draft.
        const fs::path d = makeTempDir("repair-review-evidence");
        CHECK(snapshotKits(builtinKits(), d).has_value());
        Plan plan;
        plan.task = "repair a module"; plan.kit = "web/app@1";
        WorkItem t; t.id = "tester"; t.files = {"tests/part.test.mjs"}; t.gate.tests = t.files;
        WorkItem a; a.id = "author"; a.files = {"src/part.js", "src/helper.js"}; a.deps = {"tester"}; a.gate.tests = t.files;
        a.card.contract = "Keep both module interfaces";
        plan.items = {t, a};
        recorded::put(d / "plan.json", plan.toJson());
        const fs::path node = d / "nodes/author";
        recorded::put(node / "pass-1/gate.txt", "GATE FAIL: 1 of 5 tests failed\n");
        put(node / "pass-1/out/src/part.js", std::string(4000, 'x') + "best draft tail");
        put(node / "pass-1/out/src/helper.js", "best helper");
        put(node / "pass-1/ws/tests/part.test.mjs", "previous test revision");
        recorded::put(node / "pass-2/gate.txt", "GATE FAIL: 3 of 5 tests failed\n");
        put(node / "pass-2/out/src/part.js", "incomplete latest draft");
        put(node / "pass-2/ws/tests/part.test.mjs", "actual gate test");
        CHECK(accept(d, "tester", {{"tests/part.test.mjs", "stale accepted test"}}, "tester").has_value());
        fake::Engine engine({{R"({"item":"author","action":"reviseTests","evidence":"inspect the actual test"})"}});
        CHECK_EQ(runLlmArchitect({"--mode", "repair-review", "--workflow-dir", d.string(), "--item", "author", "--attempt", "2",
                                  "--options", "retry,reviseTests", "--engine", engine.profile(32768), "--timeout", "30"}), 0);
        const auto requests = engine.requests();
        CHECK_EQ(requests.size(), 1u);
        if (!requests.empty()) {
            const std::string message = requests[0].all();
            CHECK(message.contains("Gate test tests/part.test.mjs (owner tester)"));
            CHECK(message.contains("actual gate test") && message.contains("previous test revision"));
            CHECK(message.contains("best draft tail") && message.contains("best helper"));
            CHECK(!message.contains("stale accepted test") && !message.contains("incomplete latest draft"));
        }
        removeTree(d);
    }
    {   // A flexible division proposes actual owners; an unknown gate is refused and is not completed by inventing a tester.
        const fs::path d = makeTempDir("flexible-division-architect");
        CHECK(snapshotKits(builtinKits(), d).has_value());
        const auto gate = [](const char* path) { GateSpec g; g.tests = {path}; g.minTests = 1; return g; };
        Plan base; base.task = "separate parts"; base.kit = "web/app@1";
        WorkItem t; t.id = "spec"; t.files = {"tests/whole.test.mjs"}; t.gate = gate("tests/whole.test.mjs");
        WorkItem parent; parent.id = "work"; parent.goal = "deliver two parts"; parent.files = {"src/a.js", "src/b.js"}; parent.deps = {"spec"}; parent.gate = gate("tests/whole.test.mjs");
        parent.card.context = "The parts have separate responsibilities.";
        parent.card.contract = "Each module exports its named operation; the whole project composes both.";
        parent.card.acceptance = {"The whole-project gate passes"};
        base.items = {t, parent};
        recorded::put(d / "plan.json", base.toJson());
        Plan fragment; fragment.task = base.task; fragment.kit = base.kit;
        WorkItem a; a.id = "a"; a.files = {"src/a.js", "tests/a.test.mjs"}; a.gate = gate("tests/a.test.mjs");
        WorkItem b; b.id = "b"; b.files = {"src/b.js", "tests/b.test.mjs"}; b.gate = gate("tests/b.test.mjs");
        fragment.items = {a, b};
        Plan unknown = fragment;
        unknown.items.back().gate = gate("tests/missing.test.mjs");
        unknown.items.back().card.include = {"tests/missing.test.mjs"};
        fake::Engine engine({{unknown.toJson()}, {fragment.toJson()}});
        CHECK_EQ(runLlmArchitect({"--mode", "decompose", "--flexible-division", "1", "--workflow-dir", d.string(), "--item", "work", "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}), 0);
        const auto requests = engine.requests();
        CHECK_EQ(requests.size(), 2u);
        CHECK(requests.size() == 2 && requests[0].all().contains("Parent-wide gate, reserved for integration") && requests[0].all().contains("Pinned reusable test evidence"));
        CHECK(requests.size() == 2 && !requests[0].all().contains("2 to 4") && requests[1].all().contains("no current pinned acceptance"));
        const auto pass = d / "nodes/work/pass-2";
        const auto accepted = Plan::fromJson(slurp(pass / "fragment.json"));
        CHECK(accepted && accepted->items.size() == 2 && workOf(accepted->items[0]) == Work::mixed && workOf(accepted->items[1]) == Work::mixed);
        CHECK(fs::exists(pass / "division-evidence.json"));
        removeTree(d);
    }
    {   // Run 8: the architect works on a hosted engine (`offmachine=1`, the planner's completion profile): a revise and a decompose job each run to completion, and a
        // command-line worker given to `llm-architect` is refused by name before any call, not with a URL error from the transport.
        const std::string hostedFlag = ",offmachine=1";
        const fs::path revised = makeTempDir("architect-hosted-revise");
        CHECK(snapshotKits(builtinKits(), revised).has_value());
        recorded::put(revised / "plan.json", slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "games-pushback" / "plan.json"));
        fake::Engine parent({{"{\"decision\":\"declined\",\"answer\":\"Test only getScore(): the ball is not part of the interface.\"}"}});
        CHECK(EngineProfile::parse(parent.profile() + hostedFlag)->leavesMachine());
        CHECK_EQ(runLlmArchitect({"--mode", "revise", "--workflow-dir", revised.string(), "--item", "dev-games", "--attempt", "1", "--request", "getBall() is missing from the interface",
                                  "--engine", parent.profile() + hostedFlag, "--timeout", "30"}), 0);
        CHECK_EQ(parent.requestCount(), static_cast<std::size_t>(1));
        CHECK(slurp(revised / "nodes" / "dev-games" / "pass-1" / "contract.json").find("\"decision\":\"declined\"") != std::string::npos);

        Plan base; base.task = "x"; base.kit = "web/app@1";
        const auto gate = [](const char* t) { GateSpec g; g.tests = {t}; g.minTests = 1; return g; };
        WorkItem tt; tt.id = "tt"; tt.files = {"tests/e.test.mjs"}; tt.gate = gate("tests/e.test.mjs");
        WorkItem eng; eng.id = "eng"; eng.files = {"src/e.js", "src/f.js"}; eng.deps = {"tt"}; eng.complexity = 3; eng.gate = gate("tests/e.test.mjs");
        base.items = {tt, eng};
        Plan fragment; fragment.task = "x"; fragment.kit = "web/app@1";
        WorkItem ft; ft.id = "t-f"; ft.files = {"tests/f.test.mjs"}; ft.gate = gate("tests/f.test.mjs");
        WorkItem fe; fe.id = "d-e"; fe.files = {"src/e.js"}; fe.deps = {"t-f"}; fe.gate = gate("tests/f.test.mjs");
        WorkItem ff; ff.id = "d-f"; ff.files = {"src/f.js"}; ff.deps = {"t-f"}; ff.gate = gate("tests/f.test.mjs");
        fragment.items = {ft, fe, ff};
        const fs::path divided = makeTempDir("architect-hosted-decompose");
        CHECK(snapshotKits(builtinKits(), divided).has_value());
        recorded::put(divided / "plan.json", base.toJson());
        fake::Engine divider({{fragment.toJson()}});
        CHECK_EQ(runLlmArchitect({"--mode", "decompose", "--workflow-dir", divided.string(), "--item", "eng", "--attempt", "1", "--engine", divider.profile() + hostedFlag, "--timeout", "30"}), 0);
        CHECK(slurp(divided / "nodes" / "eng" / "pass-1" / "fragment.json").find("\"d-f\"") != std::string::npos);

        fake::Engine untouched({{"never asked"}});
        CHECK_EQ(runLlmArchitect({"--mode", "revise", "--workflow-dir", revised.string(), "--item", "dev-games", "--attempt", "2", "--request", "x",
                                  "--engine", "cli=/opt/adapter,kind=cli-adapter,model=m" + hostedFlag, "--timeout", "30"}), 64);
        CHECK_EQ(untouched.requestCount(), static_cast<std::size_t>(0));
    }
    {   // A good plan passes every check, including the compile check of its own stub.
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            CHECK(checkPlan(*plan).empty());
            CHECK(scaffoldProblems(plan->toJson()).empty());
            CHECK_EQ(plan->scaffold.size(), static_cast<std::size_t>(2));
            auto again = Plan::fromJson(plan->toJson());   // the scaffold and the examples survive a round trip
            CHECK(again.has_value() && again->scaffold.size() == 2 && again->items[0].card.examples.size() == 4);
        }
    }
    {   // A header beside its source in src/ is the project's interface too: the build searches both folders.
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            for (auto& f : plan->scaffold)
                if (f.path.starts_with("include/")) f.path = "src/" + fs::path(f.path).filename().string();
            const auto problems = checkPlan(*plan);
            CHECK(std::ranges::none_of(problems, [](const PlanProblem& p) { return p.rule == "no-header"; }));
        }
    }
    {   // The checks name what to change: no examples, no stub for a developer's file, no tester dependency, a stub that does not compile.
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            {   // The gate counts are the harness's: a count no worker can reach is lowered, a tester's is at least 3, and a developer's card gets its tests.
                Plan m = *plan;
                m.items[0].gate.minTests = 20;
                m.items[1].card.include.clear();
                (void)mendPlan(m);
                CHECK_EQ(m.items[0].gate.minTests, static_cast<int>(m.items[0].card.examples.size()));
                CHECK(!m.items[1].card.include.empty() && m.items[1].card.include.front() == m.items[1].gate.tests.front());
                Plan bare = *plan;
                for (auto& item : bare.items) item.gate.minTests = 1;
                deriveGateCounts(bare);
                CHECK_EQ(bare.items[0].gate.minTests, 3);
            }
            Plan p = *plan;
            p.items[0].card.examples.clear();
            const auto problems = checkPlan(p);
            CHECK(!problems.empty() && problems[0].rule == "worked-examples" && problems[0].items == std::vector<std::string>{p.items[0].id});
            Plan q = *plan;
            q.scaffold.pop_back();   // the stub of src/wc.cpp
            const auto noStub = checkPlan(q);
            CHECK(!noStub.empty() && noStub[0].rule == "stub-missing" && noStub[0].items == std::vector<std::string>{q.items[1].id} && noStub[0].over == std::vector<std::string>{"src/wc.cpp"});
            Plan r = *plan;
            r.items[1].deps.clear();
            bool sawDeps = false;
            for (const auto& s : checkPlan(r)) sawDeps = sawDeps || (s.rule == "no-tester" && s.items == std::vector<std::string>{r.items[1].id});
            CHECK(sawDeps);
            Plan broken = *plan;
            broken.scaffold[1].content = "#include \"wc/wc.hpp\"\nnamespace wc { std::size_t countWords(const std::string& t) { return 0 } }\n";
            const std::string bad = scaffoldProblems(broken.toJson());
            CHECK(bad.find("does not compile") != std::string::npos && bad.find("src/wc.cpp") != std::string::npos);
            const auto stubs = checkPlanScaffold(builtinKit("cpp/app@1"), broken);
            CHECK(stubs.size() == 1 && stubs[0].rule == "stub-compile" && stubs[0].items.empty() && stubs[0].over == std::vector<std::string>{"src/wc.cpp"});   // whoever writes the file puts it right
            // The kit's account of a plan's own scaffold names no project's files (the calculator's fixture brief does, test_kit).
            CHECK(workerBrief(builtinKit("cpp/app@1"), *plan).find("calc") == std::string::npos && workerBrief(builtinKit("cpp/app@1"), *plan).find("helpers/app.hpp") != std::string::npos);
            // A plan may not supply the kit's instruments or a tester's files.
            Plan hijack = *plan;
            hijack.scaffold.push_back({"CMakeLists.txt", "x"});
            CHECK(!hijack.validate().has_value());
        }
    }
    {   // Slot fill (plan-lint): the scalar for "does the plan keep the slots busy when item sizes are unknown". Deterministic (a fixed-seed Monte Carlo).
        const auto item = [](const std::string& id, std::vector<std::string> deps) {
            WorkItem w; w.id = id; w.complexity = 3; w.deps = std::move(deps); w.files = {"src/" + id + ".cpp"};
            return w;
        };
        Plan chain;   // six items in a line: one slot works, the others never can
        for (int i = 0; i < 6; ++i) chain.items.push_back(item("dev-c" + std::to_string(i), i ? std::vector<std::string>{"dev-c" + std::to_string(i - 1)} : std::vector<std::string>{}));
        Plan wide;    // twelve independent items: always something to take
        for (int i = 0; i < 12; ++i) wide.items.push_back(item("dev-w" + std::to_string(i), {}));
        Plan exact;   // four independent items on four slots: no spare work, so the slot that finishes first idles while the biggest runs on
        for (int i = 0; i < 4; ++i) exact.items.push_back(item("dev-e" + std::to_string(i), {}));
        const PlanLint lc = lintPlan(chain, 5.0, 4), lw = lintPlan(wide, 5.0, 4), le = lintPlan(exact, 5.0, 4), lw2 = lintPlan(wide, 5.0, 4);
        CHECK(lc.fill > 0.2 && lc.fill < 0.3);                       // 1 of 4 slots
        CHECK(lw.fill > 0.8);                                         // over-allocated: backfilled until the tail
        CHECK(le.fill < lw.fill);                                     // allocating exactly one item per slot under-uses them when sizes differ
        CHECK(lw.backfillRate > 0.6 && lc.backfillRate < 0.01);
        CHECK(lw.fill == lw2.fill && lw.fillP10 == lw2.fillP10);      // deterministic
        CHECK(lw.fillP10 <= lw.fill && lw.expectedSpeedup <= 4.0 + 1e-9 && lc.boundSpeedup < 1.01 && lw.widthRatio == 3.0);
        bool warned = false;
        for (const auto& w : lc.warnings) warned = warned || w.find("keep them") != std::string::npos;
        CHECK(warned && lw.warnings.empty());
        CHECK(lintPlan(chain, 5.0).slots == 0);                       // off unless asked
    }
    {   // llm-designer: one call for each module that divides, a child's Split deciding; a division that restates its parent goes back once.
        const auto child = [](const std::string& id, const std::string& split) {
            return "## " + id + "\nProvides: " + id + "()\nObservable: " + id + " works\nCheck: unit tests\nSize: 2000\nSplit: " + split + "\n\n";
        };
        std::string racer;
        for (const char* part : {"world", "vehicle", "camera", "render", "input", "hud", "loop"}) racer += child(std::string{"app.games.racer."} + part, "write");
        const std::string root = child("app.shell", "write") + child("app.games", "divide - two games") + child("app.page", "write");
        const std::string games = "Here are the parts.\n" + child("app.games.racer", "divide") + child("app.games.second", "write");
        const std::string restated = "## app.games.racer.all\nProvides: app.games.racer()\nObservable: app.games.racer works\nCheck: unit tests\nSplit: write\n";
        const fs::path d = makeTempDir("designer");
        fake::Engine engine({{root}, {games}, {restated}, {racer}});
        const std::vector<std::string> args = {"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "write a browser desktop with a racing game", "--timeout", "30"};
        CHECK_EQ(runLlmDesigner(args), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(4));
        const auto rq = engine.requests();
        if (rq.size() == 4) {
            CHECK(rq[0].last().find("racing game") != std::string::npos && rq[0].last().find("app") != std::string::npos);
            CHECK(rq[2].last().find("app.games.racer") != std::string::npos);
            CHECK(rq[3].last().find("restates") != std::string::npos);
        }
        const auto projected = projectDesign(slurp(d / "design.md"));
        CHECK(projected && projected->modules.size() == 12);   // shell, page, second, seven racer parts, and the racer and the games, which name something of their own
        // The call lever stops dividing and says so; the design is still written.
        const fs::path d2 = makeTempDir("designer-calls");
        fake::Engine one({{root}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d2.string(), "--engine", one.profile(), "--request", "x", "--max-calls", "1", "--timeout", "30"}), 0);
        CHECK_EQ(one.requestCount(), static_cast<std::size_t>(1));
        CHECK(slurp(d2 / "design-deficiencies.txt").find("app.games: stopped-by-guard design.maxCalls") != std::string::npos);
        // Round 5: a hosted job that lost a call (a used-up cap) and is run again is not charged twice for what it was already answered.
        const fs::path d3 = makeTempDir("designer-replay");
        fake::Engine capped({{root}, {.content = "spend cap, call limit or bucket used up", .status = 402}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d3.string(), "--engine", capped.profile() + ",offmachine=1", "--request", "write a browser desktop with a racing game", "--timeout", "30"}), 2);
        fake::Engine raised({{games}, {restated}, {racer}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d3.string(), "--engine", raised.profile() + ",offmachine=1", "--request", "write a browser desktop with a racing game", "--timeout", "30"}), 0);
        CHECK_EQ(raised.requestCount(), static_cast<std::size_t>(3));   // the first division is the one already paid for
    }
    {   // What the first real trial did: an id a level too deep (dropped silently, then needed by others) and two modules needing each other. Both go back; a
        // deep id whose short name is free is mended where it stands, one whose name another module has cannot be.
        const auto child = [](const std::string& id, const std::string& needs) {
            return "## " + id + R"(
Provides: )" + id + "()" + (needs.empty() ? std::string{} : R"(
Needs: )" + needs) + R"(
Check: unit tests
Split: write

)";
        };
        const fs::path d = makeTempDir("designer-slips");
        fake::Engine engine({{child("app.shell", "") + child("app.core", "") + child("app.games.core", "")}, {child("app.shell", "app.core") + child("app.core", "app.shell")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "x", "--timeout", "30"}), 1);
        const auto rq = engine.requests();
        CHECK(rq.size() == 2 && rq[1].last().find("app.games.core") != std::string::npos && rq[1].last().find("one level") != std::string::npos);
        const fs::path d2 = makeTempDir("designer-loop");
        fake::Engine loop({{child("app.shell", "app.core") + child("app.core", "app.shell")}, {child("app.shell", "app.core") + child("app.core", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d2.string(), "--engine", loop.profile(), "--request", "x", "--timeout", "30"}), 0);
        const auto again = loop.requests();
        CHECK(again.size() == 2 && again[1].last().find("each other") != std::string::npos);
        // One concern under two parents (a theme module, and a theme inside the page) is sent back: the two would never agree in review.
        const fs::path d4 = makeTempDir("designer-twice");
        const std::string parts = child("app.theme", "") + "## app.page\nProvides: app.page()\nCheck: unit tests\nSplit: divide - parts\n\n";
        fake::Engine twice({{parts}, {child("app.page.theme", "") + child("app.page.body", "")}, {child("app.page.body", "app.theme") + child("app.page.shell", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d4.string(), "--engine", twice.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK(twice.requestCount() == 3 && twice.requests()[2].last().find("named twice") != std::string::npos);
        const fs::path d3 = makeTempDir("designer-need");
        fake::Engine unknown({{child("app.shell", "app.nothing")}, {child("app.shell", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d3.string(), "--engine", unknown.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK_EQ(unknown.requestCount(), static_cast<std::size_t>(2));
        // Every fault is said at once, with the modules there are: the one retry cannot answer a fault it was not told of (calc-haiku-full-3).
        const fs::path d5 = makeTempDir("designer-needs");
        fake::Engine lost({{child("app.shell", "app.parse, app.view") + child("app.view", "app.format, app.parse") + child("app.view.deep", "")},
                           {child("app.shell", "app.view") + child("app.view", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d5.string(), "--engine", lost.profile(), "--request", "x", "--timeout", "30"}), 0);
        const std::string told = lost.requestCount() == 2 ? lost.requests()[1].last() : std::string{};
        CHECK(told.contains("app.view needs app.format, which is no module") && told.contains("app.shell, app.view need app.parse, which is no module"));
        CHECK(told.contains("The modules are: app.shell, app.view.") && told.contains("app.view.deep is not a child of app"));
        // A division cut off at its limit is not a smaller design, though what arrived of it reads well.
        const fs::path d6 = makeTempDir("designer-cut");
        fake::Engine cut({{child("app.shell", ""), "length"}, {child("app.shell", "") + child("app.view", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d6.string(), "--engine", cut.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK(cut.requestCount() == 2 && cut.requests()[1].last().contains("cut off at its limit") && slurp(d6 / "design.md").contains("## app.view"));
        // What the retry leaves out and the refusal did not name was forgotten: it stands. What was named is the retry's to leave out.
        const fs::path d8 = makeTempDir("designer-forgotten");
        fake::Engine forgets({{child("app.shell", "") + child("app.view", "app.nothing") + child("app.clock", "")}, {child("app.shell", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d8.string(), "--engine", forgets.profile(), "--request", "x", "--timeout", "30"}), 0);
        const std::string kept = slurp(d8 / "design.md");
        CHECK(kept.contains("## app.shell") && kept.contains("## app.clock") && !kept.contains("## app.view"));
        CHECK(slurp(d8 / "design-deficiencies.txt").contains("app.clock: left out of the second reply"));
        // A loop that closes across divisions is refused at the division that closes it, not found when every call has been made: the part needs a module
        // that needs the whole it is a part of.
        const fs::path d9 = makeTempDir("designer-loop-across");
        const std::string two = child("app.combat", "") + "## app.ship\nProvides: app.ship()\nNeeds: app.combat\nCheck: unit tests\nSize: 2000\nSplit: write\n\n";
        const std::string split = "## app.combat\nProvides: app.combat()\nCheck: unit tests\nSize: 2000\nSplit: divide - two parts\n\n";
        fake::Engine across({{split + child("app.ship", "app.combat")},
                             {child("app.combat.aim", "") + child("app.combat.deflect", "app.ship")},
                             {child("app.combat.aim", "") + child("app.combat.deflect", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d9.string(), "--engine", across.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK_EQ(across.requestCount(), std::size_t{3});
        const std::string looped = across.requestCount() == 3 ? across.requests()[2].last() : std::string{};
        CHECK(looped.contains("need each other in a loop") && looped.contains("app.ship needs app.combat") && looped.contains("app.combat.deflect needs app.ship"));
        CHECK(projectDesign(slurp(d9 / "design.md")).has_value());
        // A module estimated under half the divide lever stays whole, whatever its Split says: its responsibilities are functions of it.
        const fs::path d10 = makeTempDir("designer-small");
        fake::Engine small({{"## app.page\nProvides: app.page()\nCheck: x\nSize: 1200\nSplit: divide - three things to test\n"}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d10.string(), "--engine", small.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK_EQ(small.requestCount(), std::size_t{1});
        CHECK(small.requestCount() == 1 && small.requests()[0].all().contains("1750 tokens or more"));
        // A design that failed is not begun again from nothing: what was answered whole before the division (the brief) is not asked for twice.
        const fs::path d11 = makeTempDir("designer-again");
        const std::vector<std::string> again11{"--workflow-dir", d11.string(), "--request", "a calculator web page", "--timeout", "30", "--frame", "--engine"};
        const auto run11 = [&](const fake::Engine& engine) { auto args = again11; args.push_back(engine.profile()); return runLlmDesigner(args); };
        fake::Engine failing({{"## Kit Selection\nKit: web/app@1\nA page.\n"}, {"no sections"}, {"none here either"}});
        CHECK_EQ(run11(failing), 1);
        fake::Engine retried({{child("app.page", "")}});
        // The same server address is another run of it: the request, not the port, says what was answered.
        CHECK_EQ(run11(retried), 0);
        CHECK_EQ(retried.requestCount(), std::size_t{1});
        CHECK(slurp(d11 / "design-brief.md").contains("A page."));
        // Nor is a design brief.
        const fs::path d7 = makeTempDir("designer-brief-cut");
        fake::Engine half({{"## Kit Selection\nKit: web/app@1\n", "length"}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d7.string(), "--engine", half.profile(), "--request", "x", "--timeout", "30", "--frame"}), 2);
        CHECK(!fs::exists(d7 / "design-brief.md"));
    }
    {   // Every design role is told what the kit fixes, from one place: before the brief names a kit, the one the request suggests; then the brief's.
        const fs::path d = makeTempDir("designer-kit-facts");
        const std::string brief = "## Kit Selection\nKit: web/3d@1\nA scene.\n";
        fake::Engine engine({{"## Axis: one\n- an idea\n"}, {"## Core Obligations (Must Deliver)\n- a page\n"}, {brief}, {"## app.page\nProvides: index.html\nCheck: x\nSplit: write\n"}, {"NONE"}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "a calculator web page", "--timeout", "30", "--frame", "--design-polish",
                                 "--ideation-rounds", "1", "--scope-level", "ambitious"}), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), std::size_t{5});
        for (std::size_t i = 0; i < rq.size(); ++i) {
            CHECK(rq[i].last().contains(i < 3 ? "# Kit brief (web/app@1, the kit this request suggests)" : "# Kit brief (web/3d@1)\n"));
            CHECK(rq[i].last().contains(builtinKit(i < 3 ? "web/app@1" : "web/3d@1").brief));
        }
    }
    {   // The polish puts right what the design says against the brief: it saw such a line and could only revise the brief (calc-haiku-qt-3).
        const fs::path d = makeTempDir("designer-polish-design");
        const std::string brief = "## Kit Selection\nKit: web/app@1\nA page that shows `enter two numbers` for a wrong field.\n";
        fake::Engine engine({{brief}, {"## app.page\nProvides: index.html\nObservable: a wrong field shows `invalid input`\nCheck: x\nSplit: write\n"},
                             {"REPLACE | shows `invalid input` | shows `enter two numbers`\nREPLACE | Check: x | Check: 99 times\nNONE"}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "a calculator web page", "--timeout", "30", "--frame", "--design-polish",
                                 "--scope-level", "ambitious"}), 0);
        CHECK_EQ(engine.requestCount(), std::size_t{3});
        const std::string design = slurp(d / "design.md");
        CHECK(design.contains("Observable: a wrong field shows `enter two numbers`\nCheck: x\n") && slurp(d / "design-brief.md").starts_with(brief));
        CHECK(slurp(d / "design-deficiencies.txt").contains("the design brief does not state `99`"));
    }
    {   // Polish asks for edits. A round that hardly changes the brief is the last; what could not be made is told once first (calc-haiku-full-25: six rounds, each
        // the whole brief again).
        std::string rules;
        for (int i = 0; i < 60; ++i) rules += "- rule number " + std::to_string(i) + " says one thing\n";
        const std::string brief = "## Kit Selection\nKit: web/app@1\nA page.\n## Rules\n" + rules, design = "## app.page\nProvides: index.html\nCheck: x\nSplit: write\n";
        const auto run = [&](const std::vector<fake::Reply>& polish, std::string& kept) {
            const fs::path d = makeTempDir("designer-polish-edits");
            std::vector<fake::Reply> replies{{brief}, {design}};
            replies.insert(replies.end(), polish.begin(), polish.end());
            fake::Engine engine(replies);
            engine.census = false;
            CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "a calculator web page", "--timeout", "30", "--frame", "--design-polish-rounds", "6",
                                     "--scope-level", "ambitious"}), 0);
            kept = slurp(d / "design-brief.md");
            return engine.requests();
        };
        std::string kept, much;
        for (int i = 0; i < 20; ++i) much += "ADD | Rules | a new line about matter " + std::to_string(i) + "\n";
        auto asked = run({{much}, {"BRIEF | A page. | A page that works offline.\n"}, {"NONE"}}, kept);
        CHECK_EQ(asked.size(), std::size_t{4});   // the second round changed four words: there is no third
        CHECK(kept.contains("A page that works offline.") && kept.contains("- a new line about matter 19") && kept.contains("- rule number 59 says one thing\n- a new line"));
        asked = run({{"BRIEF | A sheet. | A page that works offline.\n"}, {"BRIEF | A page. | A page that works offline.\n"}, {"NONE"}}, kept);
        CHECK(asked.size() == 4 && asked.back().last().contains("# Edits Not Made Last Round\n- design-brief.md: an edit was not made: A sheet. | ") && kept.contains("works offline"));
        asked = run({{brief + "It works offline.\n"}, {brief}, {"NONE"}}, kept);   // the whole document is no edit
        CHECK(asked.size() == 4 && asked.back().last().contains("the reply held no edit line") && !kept.contains("works offline"));
    }
    {   // A part that only tests is left out without asking again; a refusal is answered from the reply it refused, so its good parts are not lost.
        const auto part = [](const std::string& id, const std::string& needs) {
            return "## " + id + "\nProvides: " + id + "()\n" + (needs.empty() ? std::string{} : "Needs: " + needs + "\n") + "Check: unit tests\nSplit: write\n\n";
        };
        const fs::path d = makeTempDir("designer-tests-part");
        fake::Engine engine({{part("app.arithmetic", "") + part("app.test", "app.arithmetic") + part("app.page", "app.arithmetic")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "a calculator page", "--timeout", "30"}), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
        const std::string written = slurp(d / "design.md");
        CHECK(written.find("## app.test") == std::string::npos && written.find("## app.page") != std::string::npos);
        // The design is kept with the harness's file names in every part of it: a card pasted its prose beside them, and named two files for one module
        // (calc-haiku-14). What the request says, a directive quotes as it is.
        const fs::path d3 = makeTempDir("designer-own-names");
        fake::Engine named({{"## app.arithmetic\nProvides: add(a, b) in src/arithmetic.js\nObservable: arithmetic.js adds\nCheck: tests/arithmetic.test.mjs\nSplit: write\nThe sums, in src/arithmetic.js.\n\n"
                             "## app.page\nProvides: index.html\nNeeds: app.arithmetic\nCheck: the page works\nSplit: write\nsrc/page.js imports './arithmetic.js' and serve.mjs serves it.\n"}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d3.string(), "--engine", named.profile(), "--request", "a calculator page", "--timeout", "30"}), 0);
        const std::string own = slurp(d3 / "design.md");
        CHECK(own.contains("add(a, b) in src/app-arithmetic.js") && own.contains("app-arithmetic.js adds") && own.contains("The sums, in src/app-arithmetic.js."));
        CHECK(own.contains("src/app-page.js imports './app-arithmetic.js' and serve.mjs serves it") && !own.contains("src/arithmetic.js") && !own.contains("tests/arithmetic"));
        if (!own.contains("'./app-arithmetic.js'")) std::fprintf(stderr, "%s\n", own.c_str());
        const fs::path d2 = makeTempDir("designer-retry-sees");
        fake::Engine again({{part("app.page", "app.nothing")}, {part("app.page", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d2.string(), "--engine", again.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK(again.requestCount() == 2 && again.requests()[1].last().find("It was:\n## app.page") != std::string::npos);
    }
    {   // single-script-is-a-directive: a delivery clause is adopted by the root, shown to later calls as decided, and is never a reason not to divide.
        const std::string root = "Directive: delivery - \"contained within a single script\"\n\n## app.games\nCheck: both play\nSplit: write - the result must be one script\n\n"
                                 "## app.clock\nCheck: it ticks\nSplit: write - one file is enough; a single widget\n";
        const std::string games = "## app.games.racer\nCheck: unit tests\nSplit: write\n";
        const fs::path d = makeTempDir("designer-directive");
        fake::Engine engine({{root}, {games}});
        const std::string request = "A browser desktop with games and a clock. The result must be contained within a single script.";
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", request, "--timeout", "30", "--directives"}), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        if (rq.size() == 2) {
            CHECK(rq[0].last().find("Directive:") != std::string::npos);
            CHECK(rq[1].last().find("whole deliverable") != std::string::npos && rq[1].last().find("- delivery") != std::string::npos);
        }
        const std::string written = slurp(d / "design.md");
        const auto first = written.find("Directive: delivery");
        CHECK(first != std::string::npos && first < written.find("## app.games") && written.find("Directive:", first + 1) == std::string::npos);
        CHECK(slurp(d / "design-deficiencies.txt").find("app.games: directive-cited") != std::string::npos);
        CHECK(slurp(d / "design-deficiencies.txt").find("app.clock") == std::string::npos);
        // A directive that quotes no clause of the request is invented: sent back.
        const fs::path d2 = makeTempDir("designer-invented");
        fake::Engine invented({{"Directive: stack - \"must use WebGL\"\n\n## app.one\nCheck: x\nSplit: write\n"}, {"## app.one\nCheck: x\nSplit: write\n"}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d2.string(), "--engine", invented.profile(), "--request", request, "--timeout", "30", "--directives"}), 0);
        CHECK(invented.requestCount() == 2 && invented.requests()[1].last().find("quotes no clause") != std::string::npos);
    }
    {   // brief-obligations-have-owners: each obligation of the framed brief is named by a root module's Covers line, asked once; a leaf carries what its
        // divided ancestor covers (calc-haiku-8: "HTML, CSS and plain JavaScript" reached no module, and the page shipped with no style)
        const std::string brief = "## Kit Selection\nKit: web/app@1\nA page.\n\n## Obligations\n- R1: one page in HTML, CSS and plain JavaScript\n- **R2:** two number inputs\n"
                                  "- R3: a result line\n\n## End-to-End Flows\n1. Load.\n";
        const auto root = [](const std::string& pageCovers) {
            return "## app.page\nProvides: index.html\nObservable: the page shows two inputs\nCovers: " + pageCovers + "\nCheck: x\nSplit: write\n\n"
                   "## app.calc\nProvides: add(a, b); sub(a, b)\nObservable: 6 plus 3 is 9\nCovers: R3\nCheck: x\nSplit: divide - two parts\n";
        };
        const std::string calc = "## app.calc.add\nProvides: add(a, b)\nObservable: 6 plus 3 is 9\nCheck: x\nSplit: write\n\n"
                                 "## app.calc.sub\nProvides: sub(a, b)\nObservable: 6 minus 3 is 3\nCheck: x\nSplit: write\n";
        const fs::path d = makeTempDir("designer-obligations");
        fake::Engine engine({{brief}, {root("R2")}, {root("R1, R2")}, {calc}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "a calculator page", "--timeout", "30", "--frame"}), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(4));
        if (rq.size() == 4) {
            CHECK(rq[1].last().contains("`Covers:` line") && !rq[3].last().contains("`Covers:` line"));   // asked at the root, where the brief is shown
            CHECK(rq[2].last().contains("names R1 of the design brief"));
        }
        CHECK(obligationsOf(brief).size() == 3 && obligationsOf(brief)[1].id == "R2" && obligationsOf(brief)[1].text == "two number inputs");
        CHECK((coveredIds("R1, R12 and r3, PR4, R5x, `R6`") == std::vector<std::string>{"R1", "R12", "R6"}));
        const auto projected = projectDesign(slurp(d / "design.md"));
        CHECK(projected && projected->modules.size() == 3);
        if (projected && projected->modules.size() == 3)
            for (const auto& leaf : projected->modules) CHECK(leaf.covers == (leaf.id == "app.page" ? "R1, R2" : "R3"));
        CHECK(unownedObligations(obligationsOf(brief), {"R1", "R2, R3"}).empty() && unownedObligations(obligationsOf(brief), {"R2"}) == std::vector<std::string>({"R1", "R3"}));
        // still unowned after the one retry: the design goes on, and the deficiencies name it
        const fs::path d2 = makeTempDir("designer-obligations-unowned");
        fake::Engine twice({{brief}, {root("R2")}, {root("R2")}, {calc}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d2.string(), "--engine", twice.profile(), "--request", "a calculator page", "--timeout", "30", "--frame"}), 0);
        CHECK(slurp(d2 / "design-deficiencies.txt").contains("obligations-unowned: R1"));
    }
    {   // The third trial's slips: a note where there is no need ("(omitted - standalone)", "(none)") is no module, and a kind copied as the whole list is refused.
        const fs::path d = makeTempDir("designer-notes");
        const std::string reply = "## app.a\nNeeds: (omitted - standalone, app embeds it)\nCheck: x\nSplit: write\n\n## app.b\nNeeds: app.a, (none)\nCheck: x\nSplit: write\n";
        fake::Engine engine({{"Directive: delivery|stack - \"a single script\"\n\n" + reply}, {"Directive: delivery - \"a single script\"\n\n" + reply}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "make a single script", "--timeout", "30", "--directives"}), 0);
        CHECK(engine.requestCount() == 2 && engine.requests()[1].last().find("one kind") != std::string::npos);
        const auto projected = projectDesign(slurp(d / "design.md"));
        CHECK(projected && projected->modules.size() == 2 && projected->modules[0].needs.empty() && projected->modules[1].needs.size() == 1);
    }
    {   // core-before-features: with --core the root names its shared core, no function is offered twice, the core needs no feature, and it comes first
        const auto child = [](const std::string& id, const std::string& more) { return "## " + id + "\n" + more + "Check: unit tests\nSplit: write\n\n"; };
        const std::string without = child("app.racer", "Provides: drive()\n") + child("app.second", "Provides: play()\n");
        const std::string twice = child("app.core", "Provides: events()\n") + child("app.racer", "Provides: startLoop(f)\n") + child("app.second", "Provides: startLoop(g), play()\n");
        const std::string upward = child("app.core", "Provides: events()\nNeeds: app.racer\n") + child("app.racer", "Provides: drive()\n");
        const std::string good = child("app.racer", "Provides: drive()\n") + child("app.core", "Provides: startLoop(f)\n");
        const auto run = [&](const fs::path& d, fake::Engine& e) { return runLlmDesigner({"--workflow-dir", d.string(), "--engine", e.profile(), "--request", "x", "--timeout", "30", "--core"}); };
        const fs::path d = makeTempDir("designer-core");
        fake::Engine first({{without}, {twice}});
        CHECK_EQ(run(d, first), 1);
        CHECK(first.requestCount() == 2 && first.requests()[1].last().find("app.core") != std::string::npos);
        const fs::path d2 = makeTempDir("designer-core-twice");
        fake::Engine second({{twice}, {upward}});
        CHECK_EQ(run(d2, second), 1);
        CHECK(second.requestCount() == 2 && second.requests()[1].last().find("startLoop") != std::string::npos && second.requests()[1].last().find("app.second") != std::string::npos);
        const fs::path d3 = makeTempDir("designer-core-good");
        fake::Engine third({{upward}, {good}});
        CHECK_EQ(run(d3, third), 0);
        CHECK(third.requestCount() == 2 && third.requests()[1].last().find("never needs a feature") != std::string::npos);
        const auto projected = projectDesign(slurp(d3 / "design.md"));
        CHECK(projected && projected->modules.size() == 2 && projected->modules.front().id == "app.core");
        // A project with nothing shared may say so.
        const fs::path d5 = makeTempDir("designer-nested-test");   // calc-13: a test part a level too deep refused the whole root
        fake::Engine nested({{child("app.calc", "") + child("app.calc.test", "")}});
        CHECK_EQ(runLlmDesigner({"--workflow-dir", d5.string(), "--engine", nested.profile(), "--request", "x", "--timeout", "30"}), 0);
        CHECK_EQ(nested.requestCount(), static_cast<std::size_t>(1));
        const fs::path d4 = makeTempDir("designer-core-none");
        fake::Engine none({{"## app.core\nCheck: none\nSplit: write - no shared service, one counter\n\n" + child("app.count", "Provides: count()\n")}});
        CHECK_EQ(run(d4, none), 0);
    }
    {   // The planner offers the snapshot's kits and writes a plan-4, checked against them.
        auto three = Plan::fromJson(good);
        CHECK(three.has_value());
        if (three) {
            const std::string reply = three->toJson();
            CHECK(reply.find("\"schema\":\"plan-4\"") != std::string::npos && reply.find("\"harness\"") == std::string::npos && reply.find("mustFailOnStub") == std::string::npos);
            Plan stray = *three;
            stray.kit = "rust/app@1";

            const fs::path d = makeTempDir("planner-kits");
            fake::Engine engine({{stray.toJson()}, {reply}});
            CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
            const auto rq = engine.requests();
            CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
            if (rq.size() == 2) {
                const std::string system = rq[0].messages.front().second;
                for (const char* part : {"ONE JSON object in `plan-4` form", "KITS (set \"kit\"", "- \"cpp/app@1\"", "- \"web/app@1\"", "Its plan must supply: ", "\"limitations\"",
                                         "HARNESS LIMITS", "chosen kit", "AMBITION AND DESIGN", "REUSABLE WORK PACKAGES"}) CHECK(system.find(part) != std::string::npos);
                CHECK(system.find("PROJECT HARNESSES") == std::string::npos && system.find("mustFailOnStub") == std::string::npos);
                CHECK(rq[1].last().find("'rust/app@1' is not installed") != std::string::npos);
            }
            const auto written = Plan::fromJson(slurp(d / "plan.json"));
            CHECK(written.has_value() && written->kit == "cpp/app@1");

            // A reply in the retired form goes back with the reason, and the plan-4 that follows is the one written.
            std::string older = reply;
            older.replace(older.find("plan-4"), 6, "plan-2");
            const fs::path retired = makeTempDir("planner-kits-older");
            fake::Engine two({{older}, {reply}});
            CHECK_EQ(runLlmPlanner(plannerArgs(retired, two)), 0);
            const auto asks = two.requests();
            CHECK(asks.size() == 2 && asks[1].last().find("plan-2 is retired") != std::string::npos);
            CHECK(Plan::fromJson(slurp(retired / "plan.json")).has_value());

            // The architect divides an item into parts in the same form, told the item's kit.
            fake::Engine no({{"no"}, {"no"}, {"no"}});
            CHECK_EQ(runLlmArchitect({"--mode", "decompose", "--workflow-dir", d.string(), "--item", "dev-wc", "--attempt", "1", "--engine", no.profile(), "--timeout", "30"}), 3);
            const auto asked = no.requests();
            CHECK(!asked.empty() && asked[0].all().find("\"schema\":\"plan-4\"") != std::string::npos && asked[0].all().find("\"kit\":\"cpp/app@1\"") != std::string::npos);
            CHECK(!asked.empty() && asked[0].all().find("- \"cpp/app@1\" (test files end in ") != std::string::npos && asked[0].all().find("mustFailOnStub") == std::string::npos);

            const KitCatalogue& kits = builtinKits();
            CHECK(prosePlannerPrompt(1, kits).find("- py/app@1: ") != std::string::npos);
            const std::string packet = needsPlanPacket("write a word counter", triage("write a word counter", kits), "w-000001", kits);
            CHECK(packet.find("`plan-4`") != std::string::npos && packet.find("- py/app@1: ") != std::string::npos && packet.find("\"kind\"") == std::string::npos);
        }
    }
    {   // With --design the planner is told the design's modules, and a plan that leaves one without its items goes back.
        const fs::path d = makeTempDir("planner-design");
        recorded::put(d / "design.md", "## wc\n\n## wc.count\nProvides: countWords(text)\nObservable: two words count as 2\nCheck: unit tests\n");
        fake::Engine engine({{good}, {good}});
        auto args = plannerArgs(d, engine, 2);
        args.push_back("--design");
        CHECK(runLlmPlanner(args) != 0);
        const auto rq = engine.requests();
        CHECK(rq.size() == 2 && rq[0].last().find("wc.count: provides countWords(text)") != std::string::npos && rq[1].last().find("test-wc-count") != std::string::npos);
    }
    {   // The planner repairs: the first reply (fenced, with chatter) has no worked examples; the problem list reaches the model; the second is accepted.
        const fs::path d = makeTempDir("planner-repair");
        auto draft = Plan::fromJson(good);
        CHECK(draft.has_value());
        if (draft) draft->items[0].card.examples.clear();   // the tester's examples only: one place to repair
        const std::string firstDraft = "Here is the plan:\n```json\n" + (draft ? draft->toJson() : std::string{}) + "\n```\n";
        CHECK(firstDraft != good);
        // The repair is an EDIT of the document the model is shown (not a second plan): a search block adds the three examples.
        const std::string edit = "=== EDIT: plan.json ===\n<<<<<<< SEARCH\n\"examples\": []\n=======\n\"examples\": [\"a b = 2\", \"a = 1\", \"a b c = 3\"]\n>>>>>>> REPLACE\n=== END EDIT ===\n";
        fake::Engine engine({{firstDraft}, {edit}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(2));
        const auto rq = engine.requests();
        if (rq.size() == 2) {
            CHECK(rq[0].messages.front().second.find("PLANNER") != std::string::npos && rq[0].last().find("write a word counting library in C++") != std::string::npos);
            const std::string again = rq[1].last();
            CHECK(again.find("worked examples") != std::string::npos && again.find("SMALLEST edits") != std::string::npos && again.find("=== plan.json ===") != std::string::npos);
            CHECK(again.find("\"complexity\"") != std::string::npos);   // the document is shown...
            CHECK(rq[1].messages.size() == 2);                          // ...and no history is carried
            CHECK(fs::exists(d / "planner" / "doc" / "turn-1" / "plan.json"));   // the document is kept on disk
        }
        auto written = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(written.has_value() && written->project == "wordcount");
        const std::string record = slurp(d / "planner.json");
        CHECK(record.find("\"valid\":true") != std::string::npos && record.find("\"turns\":2") != std::string::npos);
        CHECK(record.find("\"kinds\":[\"plan\",\"edit\"]") != std::string::npos && record.find("\"mends\":[") != std::string::npos);   // what the portal shows per turn
        CHECK(!fs::exists(d / "planner" / "turn-1.txt") && !fs::exists(d / "planner" / "conversation.md"));
        CHECK(coverageOf(d).calls == 2 && coverageOf(d).unaccounted.empty());
    }
    {   // An edit that does not apply changes nothing and the original problems stand: the next turn is shown the same document and both messages.
        const fs::path d = makeTempDir("planner-badedit");
        auto draft = Plan::fromJson(good);
        if (draft) draft->items[0].card.examples.clear();
        const std::string bad = "=== EDIT: plan.json ===\n<<<<<<< SEARCH\nthis text is not in the document\n=======\nx\n>>>>>>> REPLACE\n=== END EDIT ===\n";
        const std::string fixed = "=== EDIT: plan.json ===\n<<<<<<< SEARCH\n\"examples\": []\n=======\n\"examples\": [\"a b = 2\", \"a = 1\", \"a b c = 3\"]\n>>>>>>> REPLACE\n=== END EDIT ===\n";
        fake::Engine engine({{draft ? draft->toJson() : std::string{}}, {bad}, {fixed}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(3));
        if (rq.size() == 3) CHECK(rq[2].last().find("your edits were not applied") != std::string::npos && rq[2].last().find("worked examples") != std::string::npos);
    }
    {   // The reply budget is derived (docs/sessions/unified-workflow.md 7.1): min(the engine's reply limit, the window less the prompt and a margin, the
        // run's --max-tokens). No constant clamps a first turn or an edit turn (they were 7000 and 3500 whatever the window was).
        auto draft = Plan::fromJson(good);
        if (draft) draft->items[0].card.examples.clear();
        const std::string first = draft ? draft->toJson() : std::string{};
        const std::string edit = "=== EDIT: plan.json ===\n<<<<<<< SEARCH\n\"examples\": []\n=======\n\"examples\": [\"a b = 2\", \"a = 1\", \"a b c = 3\"]\n>>>>>>> REPLACE\n=== END EDIT ===\n";
        const auto budgets = [&](const char* tag, int ctx, const std::string& keys, const char* runCap) {
            const fs::path d = makeTempDir(tag);
            CHECK(snapshotKits(builtinKits(), d).has_value());
            fake::Engine engine({{first}, {edit}});
            std::vector<std::string> args = {"--workflow-dir", d.string(), "--engine", engine.profile(ctx) + keys, "--request", "write a word counting library in C++", "--max-turns", "2", "--timeout", "30"};
            if (runCap) { args.push_back("--max-tokens"); args.push_back(runCap); }
            CHECK_EQ(runLlmPlanner(args), 0);
            std::vector<long> sent;
            for (const auto& q : engine.requests()) {
                sent.push_back(q.maxTokens);
                CHECK(q.maxTokens + static_cast<long>(q.all().size() / 4) < ctx);   // the reply and the prompt fit the window
            }
            CHECK_EQ(sent.size(), static_cast<std::size_t>(2));
            sent.resize(2, 0);
            return std::pair{sent, slurp(d / "planner.json")};
        };
        const auto capped = budgets("planner-budget-run", 94208, "", "24000");
        CHECK_EQ(capped.first[0], 48000L);   // the run's cap divides a worker's item; a planner's is a failsafe (longReplyCap)
        CHECK_EQ(capped.first[1], 48000L);   // an edit turn's budget is the first turn's
        CHECK(capped.second.find("\"budgets\":[{\"turn\":1,\"replyTokens\":48000,\"boundBy\":\"run\",\"ctx\":94208") != std::string::npos);
        const auto limited = budgets("planner-budget-reply", 94208, ",reply=4000", "24000");
        CHECK_EQ(limited.first[0], 4000L);
        CHECK(limited.second.find("\"boundBy\":\"reply\"") != std::string::npos);
        const auto open = budgets("planner-budget-window", 94208, "", nullptr);
        CHECK(open.first[0] > capped.first[0] && open.first[1] > capped.first[1]);   // bounded by the window, above any cap (the exact figure moves with the prompt's length)
        CHECK(open.second.find("\"boundBy\":\"window\"") != std::string::npos);
        const auto small = budgets("planner-budget-small", 16384, "", nullptr);
        // A small window still leaves the reply most of what the prompt does not take (the figure moves with the prompt: the kits' supplied files' index
        // took it from just over 7000 to just under, the window kit to just under 6000).
        if (!(small.first[0] > 5500 && small.first[1] > 3000)) std::fprintf(stderr, "a 16384 window gave reply budgets %ld and %ld\n", small.first[0], small.first[1]);
        CHECK(small.first[0] > 5500 && small.first[1] > 3000);
    }
    {   // READ in the planner (the local1 run): the repair prompt offers read requests, so one is answered from the plan document and is not a turn.
        const fs::path fixture = fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "planner" / "local1";
        const std::string theirPlan = slurp(fixture / "plan.json"), theirRead = slurp(fixture / "turn-4.txt");
        CHECK(!theirPlan.empty() && theirRead.rfind("=== READ: plan.json LINES 418-520 ===", 0) == 0);
        const fs::path d = makeTempDir("planner-read");
        fake::Engine engine({{theirPlan}, {theirRead}, {"=== READ: plan.json LINES 2-3 ===\n=== READ: plan.json LINES 5-5 ===\n=== READ: nowhere.js LINES 1-2 ==="}, {good}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine, 2)), 0);   // two turns: the first plan and the whole new one; the two reads cost none
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(4));
        if (rq.size() == 4) {
            CHECK(rq[1].last().find("The lines you asked to read") == std::string::npos);
            const std::string second = rq[2].last();
            CHECK(second.find("The lines you asked to read") != std::string::npos && second.find("plan.json lines 418-") != std::string::npos);
            CHECK(second.find("SMALLEST edits") != std::string::npos);   // still the same repair, with its problems
            const std::string third = rq[3].last();                      // every answer since the last turn is kept: no history is carried
            CHECK(third.find("plan.json lines 418-") != std::string::npos && third.find("plan.json lines 2-3") != std::string::npos && third.find("plan.json lines 5-5") != std::string::npos);
            CHECK(third.find("nowhere.js: no such file in the project: nobody has recorded it") != std::string::npos);
        }
        const std::string record = slurp(d / "planner.json");
        CHECK(record.find("\"turns\":2") != std::string::npos && record.find("\"reads\":2") != std::string::npos && record.find("\"readAllowanceSpent\":false") != std::string::npos);
        CHECK(record.find("no edit blocks") == std::string::npos);
        CHECK(!fs::exists(d / "planner" / "turn-2-read-1.txt") && !fs::exists(d / "planner" / "turn-2.txt"));
        CHECK(coverageOf(d).calls == 4 && coverageOf(d).unaccounted.empty());
    }
    {   // Free reads are bounded by what they show (context_desk.hpp): the same lines are free once more, then a read is a turn like any reply, and it is said.
        const fs::path d = makeTempDir("planner-read-bound");
        auto draft = Plan::fromJson(good);
        if (draft) draft->items[0].card.examples.clear();
        const std::string read = "=== READ: plan.json LINES 1-4 ===";
        fake::Engine engine({{draft ? draft->toJson() : std::string{}}, {read}, {read}, {read}, {read}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine, 2)), 1);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(4));
        const std::string record = slurp(d / "planner.json");
        CHECK(record.find("\"reads\":2") != std::string::npos && record.find("\"readAllowanceSpent\":true") != std::string::npos);
        CHECK(record.find("the read allowance is spent") != std::string::npos);
    }
    {   // Discover and select a user kit from the frozen catalogue before the first plan.
        const fs::path d = makeTempDir("planner-discover-kit");
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            plan->kit = "cpp/word-tools@1";
            KitManifest custom = builtinKit("cpp/app@1");
            custom.id.kind = "word-tools";
            custom.tasks = {"word counting"};
            custom.themes = {"tokenization"};
            custom.discoveryBrief = "WORD-TOOLS-SNAPSHOT-GUIDANCE " + std::string(2700, 'x');
            fake::Engine engine({{"=== READ: kit-catalogue SYMBOL list task=word counting;runner=ctest;query=tokenization ==="},
                                 {"=== READ: kit-catalogue SYMBOL show cpp/word-tools@1 ==="}, {plan->toJson()}});
            auto args = plannerArgs(d, engine, 2);
            CHECK(writeKitDir(custom, kitSnapshotDir(d) / "cpp" / "word-tools@1").has_value());
            args.push_back("--kit-discovery");
            CHECK_EQ(runLlmPlanner(args), 0);
            const auto calls = engine.requests();
            CHECK_EQ(calls.size(), std::size_t{3});
            if (calls.size() == 3) {
                const auto& system = calls[0].messages.front().second;
                CHECK(system.contains("cpp/word-tools@1 (inspect the full detail)"));
                CHECK(!system.contains("WORD-TOOLS-SNAPSHOT-GUIDANCE"));
                CHECK(calls[1].last().contains("cpp/word-tools@1") && !calls[1].last().contains("- cpp/app@1"));
                CHECK(calls[2].last().contains("WORD-TOOLS-SNAPSHOT-GUIDANCE"));
                CHECK(calls[2].last().contains("Its plan must supply") && calls[2].last().contains("Needs: cmake, ninja, cxx"));
            }
            const auto saved = Plan::fromJson(slurp(d / "plan.json"));
            CHECK(saved && saved->kit == custom.id.str());
            CHECK(slurp(d / "planner.json").contains("\"reads\":2"));
        }
    }
    {   // A real planner's scaffold whose main calls `calc::run`, declared in a header and defined in no stub: it compiles file by file and does not link.
        const std::string bad = scaffoldProblems(data("planner-unlinked.json"));
        CHECK(bad.find("do not link together") != std::string::npos && bad.find("calc::run") != std::string::npos);
        if (bad.find("do not link together") == std::string::npos) std::fprintf(stderr, "scaffold check said: %s\n", bad.c_str());
    }
    {   // The contract says calc::evaluate, the header declares a global evaluate (a real plan; the build then fails to link).
        auto plan = Plan::fromJson(data("planner-nsmismatch.json"));
        CHECK(plan.has_value());
        bool said = false;
        if (plan) for (const auto& x : checkPlan(*plan)) said = said || (x.rule == "undeclared-name" && x.over == std::vector<std::string>{"calc"});
        CHECK(said);
    }
    {   // The parallelism bar: a valid but serial plan goes back to the planner as a problem; when no turn reaches the bar the best valid plan stands and the record says so.
        const fs::path d = makeTempDir("planner-bar");
        auto large = Plan::fromJson(good);   // one item large enough to divide: a better plan is there to ask for (a small one is taken as it is, below)
        CHECK(large.has_value());
        if (large) large->items.back().complexity = 3;
        const std::string serial = large ? large->toJson() : good;
        fake::Engine engine({{serial}, {serial}});
        auto args = plannerArgs(d, engine, 4);   // asked once: the second serial plan is taken, not asked about again
        args.push_back("--slots"); args.push_back("4");
        args.push_back("--min-speedup"); args.push_back("3.5");
        CHECK_EQ(runLlmPlanner(args), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        if (rq.size() == 2) CHECK(rq[1].last().find("too serial") != std::string::npos && rq[1].last().find("INDEPENDENT") != std::string::npos);
        const std::string record = slurp(d / "planner.json");
        CHECK(record.find("\"barMet\":false") != std::string::npos && record.find("\"minSpeedup\":3.5") != std::string::npos && fs::exists(d / "plan.json"));
        const fs::path d2 = makeTempDir("planner-bar-met");   // a bar the plan meets is not a problem: one turn
        fake::Engine engine2({{good}});
        auto args2 = plannerArgs(d2, engine2, 2);
        args2.push_back("--slots"); args2.push_back("1");
        args2.push_back("--min-speedup"); args2.push_back("0.9");
        CHECK_EQ(runLlmPlanner(args2), 0);
        CHECK_EQ(engine2.requestCount(), static_cast<std::size_t>(1));
        CHECK(slurp(d2 / "planner.json").find("\"barMet\":true") != std::string::npos);
    }
    {   // The first hosted planner run (element E1, 2026-12-16), replayed from its recorded replies. A tiny request whose plan cannot reach the bar is taken at once;
        // the reply shapes that were refused are read; a plan that is serial only by its own dependencies still goes back.
        const auto e1 = [](const char* name) { return slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "planner" / "e1" / name); };
        const std::string first = e1("turn-1.txt");
        CHECK(!first.empty());
        const auto replay = [&](const char* dir, const std::vector<fake::Reply>& replies, const char* bar) {
            const fs::path d = makeTempDir(dir);
            fake::Engine engine(replies);
            auto args = plannerArgs(d, engine, static_cast<int>(replies.size()));
            args.insert(args.end(), {"--slots", "4", "--min-speedup", bar});
            CHECK_EQ(runLlmPlanner(args), 0);
            CHECK_EQ(engine.requestCount(), replies.size());
            const auto plan = Plan::fromJson(slurp(d / "plan.json"));
            CHECK(plan.has_value());
            return std::tuple{slurp(d / "planner.json"), plan ? *plan : Plan{}, engine.requests()};
        };
        {   // the run's own bar: the first plan is the plan, and the record says why the bar was not applied
            const auto [record, plan, rq] = replay("planner-e1-small", {{first}}, "2.0");
            CHECK_EQ(plan.items.size(), static_cast<std::size_t>(4));
            CHECK(record.find("\"barMet\":false") != std::string::npos && record.find("\"barWaived\":\"serial because the work is small") != std::string::npos);
        }
        // The later turns need a refusal to repair: a bar the two deliverables could reach without the page's dependency (1.5x).
        {   // turn 2: FILE blocks after EDIT blocks
            const auto [record, plan, rq] = replay("planner-e1-files", {{first}, {e1("turn-2.txt")}}, "1.5");
            CHECK_EQ(plan.items.size(), static_cast<std::size_t>(10));
            CHECK(record.find("\"kinds\":[\"plan\",\"edit\"]") != std::string::npos && record.find("edits were not applied") == std::string::npos);
            if (rq.size() == 2)   // the repair message shows one reply with an edit and a new file side by side
                CHECK(rq[1].last().find("=== END EDIT ===\n\n=== FILE: src/labels.hpp ===") != std::string::npos);
        }
        {   // turn 3: the chatter NAMES the FILE form in a sentence, which opened a block that swallowed the reply
            const auto [record, plan, rq] = replay("planner-e1-prose", {{first}, {e1("turn-3.txt")}}, "1.5");
            CHECK_EQ(plan.items.size(), static_cast<std::size_t>(10));
            CHECK(record.find("edits were not applied") == std::string::npos);
        }
        {   // turn 4: each new file text wrapped in an EDIT as a FILE block of the same path, over the whole file. The reply is read, so what comes back is a
            // finding about the edited plan (the page it wrote loads a module it does not depend on), and the run's next reply ends the plan.
            const auto [record, plan, rq] = replay("planner-e1-wrapped", {{first}, {e1("turn-4.txt")}, {e1("turn-5.txt")}}, "1.5");
            CHECK(record.find("edits were not applied") == std::string::npos);
            CHECK_EQ(plan.items.size(), static_cast<std::size_t>(10));
            if (rq.size() == 3) {
                CHECK(rq[2].last().find("does not depend on item 'dev-arith'") != std::string::npos);
                CHECK(rq[2].last().find("edits were not applied") == std::string::npos);
            }
        }
        {   // the other side: the accepted ten-item plan with its four modules chained one after another, which only its own dependencies make serial
            std::string rest;
            const auto files = extractFileBlocks(e1("turn-5.txt"), rest);
            auto chained = Plan::fromJson(jsonObject(rest));
            CHECK(chained.has_value());
            if (chained) {
                chained->scaffold = files;
                const char* before = "";
                for (auto& item : chained->items)
                    for (const char* dev : {"dev-add", "dev-sub", "dev-mul", "dev-div"})
                        if (item.id == dev) { if (*before) item.deps.push_back(before); before = dev; }
                const std::string serial = chained->toJson();
                const auto [record, plan, rq] = replay("planner-e1-chained", {{serial}, {serial}}, "2.0");
                CHECK(record.find("\"barWaived\":\"\"") != std::string::npos && record.find("too serial") != std::string::npos);
                CHECK(rq.size() == 2 && rq[1].last().find("too serial") != std::string::npos);
            }
        }
    }
    {   // An engine that does not say how many slots it has (any server but llama-server: no /slots) keeps the number configured, not 1; and the bar is never
        // one those slots cannot reach (a run was held to 2.00x on "1 slot" and spent every planning turn).
        const fs::path d = makeTempDir("planner-slots-unknown");
        fake::Engine engine({{good}, {good}});
        auto args = plannerArgs(d, engine, 2);
        args.push_back("--slots"); args.push_back("2");
        args.push_back("--min-speedup"); args.push_back("2.0");
        CHECK_EQ(runLlmPlanner(args), 0);
        const std::string record = slurp(d / "planner.json");
        CHECK(record.find("\"slots\":2") != std::string::npos && record.find("\"bar\":1.5") != std::string::npos);
        const fs::path one = makeTempDir("planner-one-slot");   // one slot: nothing can run beside anything, so there is no bar
        fake::Engine engine1({{good}});
        auto args1 = plannerArgs(one, engine1, 2);
        args1.push_back("--slots"); args1.push_back("1");
        args1.push_back("--min-speedup"); args1.push_back("2.0");
        CHECK_EQ(runLlmPlanner(args1), 0);
        CHECK_EQ(engine1.requestCount(), static_cast<std::size_t>(1));
        CHECK(slurp(one / "planner.json").find("\"barMet\":true") != std::string::npos);
    }
    {   // Division has no limit on the number of items or of stubs: a large request is meant to become many small, detailed ones (owner, 2026-12-01).
        auto many = Plan::fromJson(good);
        CHECK(many.has_value());
        if (many) {
            const auto items = many->items;
            const auto stubs = many->scaffold;
            for (int n = 0; n < 20; ++n) {
                const std::string tag = "-m" + std::to_string(n);
                for (WorkItem item : items) {
                    item.id += tag;
                    for (auto& dep : item.deps) dep += tag;
                    for (auto* list : {&item.files, &item.gate.tests, &item.card.include}) for (auto& f : *list) f.insert(f.rfind('/') + 1, "m" + std::to_string(n) + "_");
                    many->items.push_back(item);
                }
                many->scaffold.push_back({"src/m" + std::to_string(n) + "_stub.cpp", stubs.back().content});
            }
            CHECK(many->items.size() > 32 && many->scaffold.size() > 8);
            const auto parsed = Plan::fromJson(many->toJson());
            CHECK(parsed.has_value());
            if (!parsed) std::fprintf(stderr, "%s\n", parsed.error().c_str());
            // Nor on its length: asked to be shorter, a planner deletes detail, or sends the same plan until its turns are gone (the fourth browser OS run: all
            // 8 turns refused for the size alone).
            CHECK(many->toJson().size() > 16000);
            for (const auto& problem : checkPlan(*many)) CHECK(!problem.text.contains("items; use at most") && !problem.text.contains("bytes; keep it under"));
        }
        for (const int slots : {0, 2}) {
            const std::string prompt = plannerSystemPrompt(slots, "baseline");
            for (const char* limit : {"At most 8 items", "more than 6 items", "At most 32 items", "Few items"}) CHECK(prompt.find(limit) == std::string::npos);
        }
    }
    {   // The prompt agrees with itself and with the checks: it asks for full detail, so nothing in it asks for a short reply, and the one size it states is the
        // one the plan check enforces.
        std::vector<std::string> prompts = {prosePlannerPrompt(2)};
        for (const int slots : {0, 4})
            for (const char* stance : {"baseline", "specialist"}) prompts.push_back(plannerSystemPrompt(slots, stance));
        for (const auto& prompt : prompts)
            for (const char* squeeze : {"2500", "SMALL", "under about", "Few items", "and short", "must be exact and short", "about an hour", "briefly"}) {
                CHECK(prompt.find(squeeze) == std::string::npos);
                if (prompt.find(squeeze) != std::string::npos) std::fprintf(stderr, "a prompt still says '%s'\n", squeeze);
            }
        const std::string system = plannerSystemPrompt(0, "baseline");
        CHECK(system.find("more small items with full detail are wanted") != std::string::npos);
        CHECK(system.find("at most about " + std::to_string(Plan::kCardBudgetTokens) + " tokens") != std::string::npos);
        // A reply cut off at the limit is not answered with a request for less detail.
        const fs::path d = makeTempDir("planner-cut");
        fake::Engine engine({{"{\"schema\":\"plan-4\",", "length"}, {good}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        if (rq.size() == 2) {
            const std::string again = rq[1].last();
            CHECK(again.find("cut off") != std::string::npos);
            for (const char* squeeze : {"make the plan smaller", "fewer or shorter"}) CHECK(again.find(squeeze) == std::string::npos);
        }
    }
    {   // A planner's reply is visible while it is written, its thinking included, and so is the transcript the portal shows it under (a reasoning model
        // thought for minutes and "watch live" opened an empty file).
        const fs::path d = makeTempDir("planner-live");
        fake::Reply slow{good};
        slow.reasoning = "THINKING-ABOUT-THE-SPLIT " + std::string(600, 'x');
        slow.pauseMs = 25;
        fake::Engine engine({slow});
        std::atomic<bool> done{false};
        bool sawThinking = false;
        std::thread watcher([&] {
            while (!done) {
                std::error_code ec;
                if (fs::is_directory(d / "store" / "feeds", ec)) {
                    for (const auto& e : fs::directory_iterator(d / "store" / "feeds", ec)) {
                        if (e.is_regular_file(ec) && slurp(e.path()).find("THINKING-ABOUT-THE-SPLIT") != std::string::npos) sawThinking = true;
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        done = true;
        watcher.join();
        CHECK(sawThinking);
        const std::string convo = recallLastConversation(d, "planner", 200000);
        CHECK(convo.find("THINKING-ABOUT-THE-SPLIT") != std::string::npos);
        CHECK(convo.find("PLANNER") != std::string::npos);
        CHECK(!fs::exists(d / "planner" / "live.txt"));
        CHECK(!fs::exists(d / "planner" / "conversation.md"));
        CHECK(coverageOf(d).unaccounted.empty());
    }
    {   // A supplied plan is not re-planned (the engine is never called) but goes through the same mends and checks.
        const fs::path d = makeTempDir("planner-supplied");
        recorded::put(d / "plan.json", good);
        put(d / "plan.supplied", "1\n");
        fake::Engine engine({{"never used"}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(0));
        CHECK(Plan::fromJson(slurp(d / "plan.json")).has_value() && slurp(d / "planner.json").find("\"supplied\":true") != std::string::npos);
        recorded::put(d / "plan.json", "{\"schema\":\"plan-4\"}");
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 1);   // a supplied plan that is not a plan is refused
    }
    {   // Prose first (docs/proving/experiments.md): the lead's prose is kept on disk and given to the formatter, which turns it into the plan.
        const fs::path d = makeTempDir("planner-prose");
        const std::string lead = "PROJECT: wordcount, a C++ library.\nSPLIT: one library, so one tester item and one developer item.\nITEM test-wc (tester): tests for countWords, tests/wc.test.cpp.\nITEM dev-wc (developer): implements countWords in src/wc.cpp.\nINTERFACE: size_t wc::countWords(const std::string&).\nEXAMPLES: hello world = 2; a = 1; empty = 0; a b c = 3.\n";
        fake::Engine engine({{lead}, {good}});
        auto args = plannerArgs(d, engine);
        args.push_back("--prose");
        CHECK_EQ(runLlmPlanner(args), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        if (rq.size() == 2) {
            CHECK(rq[0].messages.front().second.find("PLANNING LEAD") != std::string::npos);
            CHECK(rq[1].messages.front().second.find("PLANNER of a small software squad") != std::string::npos && rq[1].last().find("ITEM test-wc (tester)") != std::string::npos);
        }
        CHECK(slurp(d / "planner" / "prose.md").find("PROJECT: wordcount") != std::string::npos);
        const fs::path discoveryDir = makeTempDir("planner-prose-discovery");
        fake::Engine discovery({{"=== READ: kit-catalogue SYMBOL show cpp/app@1 ==="}, {lead}, {good}});
        auto discoveryArgs = plannerArgs(discoveryDir, discovery, 1);
        discoveryArgs.insert(discoveryArgs.end(), {"--prose", "--kit-discovery"});
        CHECK_EQ(runLlmPlanner(discoveryArgs), 0);
        const auto discoveryCalls = discovery.requests();
        CHECK_EQ(discoveryCalls.size(), std::size_t{3});
        if (discoveryCalls.size() == 3) {
            CHECK(discoveryCalls[1].last().contains("Kit catalogue (show cpp/app@1)") && discoveryCalls[1].last().contains("Its plan must supply"));
            CHECK(discoveryCalls[2].last().contains("PROJECT: wordcount"));
            CHECK(discoveryCalls[2].last().contains("Kit catalogue (show cpp/app@1)") && discoveryCalls[2].last().contains("Its plan must supply"));
        }
        // A matching purpose alone is insufficient. The C++ plan records the local ES module it declined.
        const fs::path local = makeTempDir("planner-local-parts");
        LocalParts catalogue(local / "personal", {});
        PartPackage package;
        auto& revision = package.revision;
        revision.ref = PartRef::parse("team/count@1");
        revision.kit = "web/library@1";
        revision.kitHash = builtinKit(revision.kit).contentHash;
        revision.targets = {"browser", "node"};
        revision.origin = "in-house";
        revision.purpose = "Count words";
        revision.contract = "count(text) returns the number of words";
        revision.tests = 1;
        package.add("src/count.js", "source", "export function count(s) { return s.split(' ').length; }");
        package.add("tests/count.test.mjs", "test", "import { count } from '../src/count.js'; if (count('a b') !== 2) throw Error();");
        catalogue.retain(package);
        const auto frozen = freezeParts(catalogue, local);
        auto planned = Plan::fromJson(good);
        CHECK(frozen && planned);
        if (frozen && planned) {
            auto& choice = planned->items.back().parts.emplace_back();
            choice.module = "src/wc.cpp";
            choice.origin = "project";
            choice.decision = "build";
            choice.contract = planned->items.back().card.contract;
            choice.reason = "Native C++ required";
            choice.rejected = {"team/count@1 requires JavaScript"};
            fake::Engine picker({{"=== READ: @brief/parts.md ==="}, {lead + choice.rejected.front()}, {planned->toJson()}});
            auto localArgs = plannerArgs(local, picker, 1);
            localArgs.insert(localArgs.end(), {"--prose", "--parts-id", *frozen});
            CHECK_EQ(runLlmPlanner(localArgs), 0);
            const auto requests = picker.requests();
            CHECK(requests.size() == 3 && requests[1].last().contains(revision.digest()));
            const auto saved = Plan::fromJson(slurp(local / "plan.json"));
            CHECK(saved && saved->items.back().parts == planned->items.back().parts);
            CHECK(!fs::exists(local / "parts.lock.json"));

            // A per-module planner must not invent a stub over the predecessor or reuse its test filename.
            const fs::path derivative = makeTempDir("planner-part-fork");
            const auto id = freezeParts(catalogue, derivative);
            CHECK(id);
            recorded::put(derivative / "design.md", "## count\nProvides: count(text)\nObservable: counts words\nCheck: splits spaces\nSplit: write\n");
            const std::string cards = R"({"items":[{"id":"test-count","files":["tests/change.test.mjs"],"title":"Test","goal":"Check spaces"},
                {"id":"dev-count","title":"Count","goal":"Handle spaces","files":["src/count.js"],
                 "card":{"contract":"Count words","acceptance":["Repeated spaces separate words"],
                         "examples":["one gives 1","one two gives 2","empty gives 0"]},
                 "parts":[{"module":"src/count.js","decision":"fork","origin":"local","ref":"team/count@1","outputRef":"other/count@1",
                           "contract":"Count words","examples":["one gives 1","one two gives 2","empty gives 0"],"test":"tests/change.test.mjs",
                           "reason":"Support repeated spaces","migration":"Check runs of spaces","sha256":")" + revision.digest() + "\"}]}]}";
            fake::Engine author(std::vector<fake::Reply>{{cards}});
            auto args = plannerArgs(derivative, author, 2);
            args[5] = "Fork a JavaScript word counter";
            args.insert(args.end(), {"--parts-id", id.value(), "--design", "--per-module", "--kit", "web/library@1"});
            CHECK_EQ(runLlmPlanner(args), 0);
            const auto forked = Plan::fromJson(slurp(derivative / "plan.json"));
            CHECK(forked && forked->scaffold.empty() && forked->find("test-count") &&
                  forked->find("test-count")->files == std::vector<std::string>{"tests/change.test.mjs"});
            removeTree(derivative);
        }
    }
    {   // The scaffold as plain FILE blocks after the JSON (no escaping to get wrong): the same plan results, and the blocks fill in what the JSON leaves out.
        const fs::path d = makeTempDir("planner-blocks");
        auto base = Plan::fromJson(good);
        CHECK(base.has_value());
        std::string reply;
        if (base) {
            Plan bare = *base;
            bare.scaffold.clear();
            reply = bare.toJson() + "\n";
            for (const auto& f : base->scaffold) reply += "=== FILE: " + f.path + " ===\n" + f.content + "=== END FILE ===\n";
        }
        fake::Engine engine({{reply}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        auto written = Plan::fromJson(slurp(d / "plan.json"));
        CHECK(written.has_value() && written->scaffold.size() == 2 && written->scaffold[0].content.find("countWords") != std::string::npos);
        std::string rest;
        const auto blocks = extractFileBlocks(reply, rest);
        CHECK(blocks.size() == 2 && rest.find("=== FILE") == std::string::npos && rest.find("\"schema\"") != std::string::npos);
        CHECK(slurp(d / "planner.json").find("slot fill") != std::string::npos);   // the plan-lint scalars are kept with the record
    }
    {   // A reply continued over turns begins the cut file again: the later whole block stands, the files before it are kept, and no header is read as text.
        std::string rest;
        std::vector<std::string> cut;
        const std::string first = "=== FILE: a.h ===\nint a();\n=== END FILE ===\n", half = "=== FILE: b.h ===\nint b();\nint", whole = "=== FILE: b.h ===\nint b();\nint c();\n=== END FILE ===\n";
        const auto again = extractFileBlocks(first + half + "\n" + whole, rest, &cut);
        CHECK(again.size() == 2 && again[0].content == "int a();\n" && again[1].path == "b.h" && again[1].content == "int b();\nint c();\n");
        CHECK(cut.empty() && rest.find("===") == std::string::npos);
        // Part of a file never replaces the whole one; a file that was never ended is named, wherever it stands.
        const auto kept = extractFileBlocks(whole + "=== FILE: d.h ===\nint d\n" + first + half, rest, &cut);
        CHECK(kept.size() == 3 && kept[0].content == "int b();\nint c();\n" && kept[1].content == "int d\n" && kept[2].content == "int a();\n");
        CHECK(cut == std::vector<std::string>{"d.h"});
    }
    {   // A long refused reply is not put back into the conversation (no stand-in the model could copy: it did, in the first real probe): the request is
        // asked again with the reasons, in a conversation of a system and a user message only.
        const fs::path d = makeTempDir("planner-long");
        fake::Engine engine({{std::string(3500, 'x')}, {good}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        if (rq.size() == 2) {
            bool assistant = false;
            for (const auto& m : rq[1].messages) assistant = assistant || m.first == "assistant";
            CHECK(!assistant && rq[1].messages.size() == 2);
            CHECK(rq[1].last().find("write a word counting library") != std::string::npos && rq[1].last().find("no JSON object") != std::string::npos);
        }
    }
    {   // A planner that never produces a valid plan leaves no plan behind and says so.
        const fs::path d = makeTempDir("planner-fail");
        fake::Engine engine({{"I cannot do that."}, {"{\"schema\":\"plan-4\"}"}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine, 2)), 1);
        CHECK(!fs::exists(d / "plan.json"));
        CHECK(slurp(d / "planner.json").find("\"valid\":false") != std::string::npos);
    }
    {   // A reply cut off at the token limit is not parsed as a plan: the planner is told to make it smaller.
        const fs::path d = makeTempDir("planner-cut");
        fake::Engine engine({{good.substr(0, good.size() / 2), "length"}, {good}});
        CHECK_EQ(runLlmPlanner(plannerArgs(d, engine)), 0);
        const auto rq = engine.requests();
        CHECK(rq.size() == 2 && rq[1].last().find("cut off at the token limit") != std::string::npos);
    }
    {   // The plan's own scaffold drives the real gate: the tester's tests fail against the plan's stub (as a tester's must), the developer's file passes them,
        // and the calculator-shaped stubs of the kit's fixture are not in the workspace (no src/calc.cpp, no include/calc).
        const fs::path d = makeTempDir("planner-gate");
        recorded::put(d / "plan.json", good);
        adoptKits(d);
        put(d / "nodes" / "test-wc" / "pass-1" / "out" / "tests" / "wc.test.cpp", data("planner-wordcount.test.cpp"));
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", "test-wc", "--attempt", "1"}), 0);
        const fs::path ws = d / "nodes" / "test-wc" / "pass-1" / "ws";
        CHECK(fs::exists(ws / "include" / "wc" / "wc.hpp") && !fs::exists(ws / "src" / "calc.cpp") && !fs::exists(ws / "include" / "calc"));
        CHECK(fs::exists(ws / "CMakeLists.txt") && fs::exists(ws / "tests" / "helpers" / "check.hpp"));
        put(d / "nodes" / "dev-wc" / "pass-1" / "out" / "src" / "wc.cpp", data("planner-wordcount.impl.cpp"));
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", "dev-wc", "--attempt", "1"}), 0);
        // And a wrong implementation is refused with each side's own text and value (no expected/actual).
        put(d / "nodes" / "dev-wc" / "pass-2" / "out" / "src" / "wc.cpp", "#include \"wc/wc.hpp\"\nnamespace wc { std::size_t countWords(const std::string& t) { return t.empty() ? 0 : 1; } }\n");
        CHECK(kitGateCode({"--workflow-dir", d.string(), "--item", "dev-wc", "--attempt", "2", "--no-publish", "1"}) != 0);
        const std::string said = slurp(d / "nodes" / "dev-wc" / "pass-2" / "gate.txt");
        CHECK(said.find("wc::countWords(\"hello world\") is 1 but") != std::string::npos && said.find("expected:") == std::string::npos);
        // suite-ratchet-refuses-silent-removal: with --ratchet the accepted test names are kept, and a later run lacking one fails unless a decision names it.
        const fs::path dev = d / "nodes" / "dev-wc";
        put(dev / "pass-3" / "out" / "src" / "wc.cpp", data("planner-wordcount.impl.cpp"));
        const std::vector<std::string> again = {"--workflow-dir", d.string(), "--item", "dev-wc", "--attempt", "3", "--ratchet", "1"};
        CHECK_EQ(kitGateCode(again), 0);
        const std::string kept = slurp(dev / "suite.txt");
        CHECK(!kept.empty());
        put(dev / "suite.txt", kept + "counts a hyphenated word\n");
        CHECK(kitGateCode(again) != 0);
        CHECK(slurp(dev / "pass-3" / "gate.txt").find("test removed without a decision: counts a hyphenated word") != std::string::npos);
        put(dev / "suite-removals.txt", "counts a hyphenated word\n");
        CHECK_EQ(kitGateCode(again), 0);
        CHECK(slurp(dev / "suite.txt") == kept);
    }
    {   // Mechanical mends: a weak gate, a developer not tied to its tester, a missing main stub cost no repair turn.
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            Plan m = *plan;
            m.items[0].gate.minTests = 2;
            m.items[1].deps.clear();
            m.items[1].files.push_back("src/main.cpp");
            m.items[0].card.include = {"src/engine.h"};   // a path nothing writes
            const auto mends = mendPlan(m);
            CHECK(mends.size() >= 4);
            CHECK(std::none_of(m.items[0].card.include.begin(), m.items[0].card.include.end(), [](const std::string& i) { return i == "src/engine.h"; }));
            CHECK(m.items[0].gate.minTests >= 3);
            CHECK(!m.items[1].deps.empty());
            CHECK(mendPlan(m).empty());   // nothing left to mend
        }
    }
    {   // The program's item depends on every library item (else its gate links their stubs).
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            Plan m = *plan;
            WorkItem app = m.items[1];   // a developer item
            app.id = "dev-app"; app.files = {"src/main.cpp"}; app.deps = {m.items[0].id};
            m.items.push_back(app);
            bool added = false;
            for (const auto& x : mendPlan(m)) added = added || x.find("depends on 'dev-wc'") != std::string::npos;
            CHECK(added);
            CHECK(std::find(m.items.back().deps.begin(), m.items.back().deps.end(), std::string("dev-wc")) != m.items.back().deps.end());
        }
    }
    {   // A test file named another way is renamed everywhere it is mentioned.
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            Plan m = *plan;
            for (auto& it : m.items) for (auto* list : {&it.files, &it.gate.tests, &it.card.include}) for (auto& x : *list) if (x == "tests/wc.test.cpp") x = "tests/test_wc.cpp";
            (void)mendPlan(m);
            bool oldLeft = false;
            for (const auto& it : m.items) for (const auto* list : {&it.files, &it.gate.tests, &it.card.include}) for (const auto& x : *list) oldLeft = oldLeft || x == "tests/test_wc.cpp";
            CHECK(!oldLeft && m.items[0].files[0] == "tests/wc.test.cpp");
        }
    }
    {   // A stub's unread parameters are left unnamed; read ones stay.
        auto plan = Plan::fromJson(good);
        CHECK(plan.has_value());
        if (plan) {
            Plan m = *plan;
            m.scaffold.push_back({"src/zz.cpp", "#include <string>\nnamespace z {\ndouble f(const std::string& expr, int used, int argc) { return used; }\n}\n"});
            (void)mendPlan(m);
            const std::string c = m.scaffold.back().content;
            CHECK(c.find("double f(const std::string&, int used, int)") != std::string::npos);
        }
    }
    {   // The three slips a real planner made (the first end-to-end runs): an unescaped quote inside a string, and an item closed one bracket short.
        for (int n : {2, 3, 4, 5, 6, 7}) {
            std::string rest;
            const std::string reply = data(("planner-broken-" + std::to_string(n) + ".txt").c_str());
            (void)extractFileBlocks(reply, rest);
            CHECK(!Plan::fromJson(rest.substr(rest.find('{'), rest.rfind('}') + 1 - rest.find('{'))).has_value());
            const std::string fixed = jsonObject(rest);
            auto mended = Plan::fromJson(fixed);
            // Turn 4's plan is well formed once mended but still wrong in substance (two items edit one file): that is the checks' to say, not the mend's.
            CHECK(mended.has_value() || mended.error().find("not valid JSON") == std::string::npos);
        }
        // Trailing commas before ] or } (caught live on Emberwake dev-app-index/dev-app-combat replies) are stripped cleanly.
        const std::string trailing =
            "{\"schema\":\"plan-4\",\"task\":\"t\",\"kit\":\"web/app@1\",\"project\":\"app\",\"reasons\":[\"m\",],\"items\":["
            "{\"id\":\"dev-a\",\"title\":\"A\",\"goal\":\"g\",\"files\":[\"src/a.js\",],\"deps\":[],\"complexity\":2,"
            "\"card\":{\"context\":\"c\",\"contract\":\"k\",\"acceptance\":[\"ok\",],\"notes\":[],\"examples\":[\"a -> b\",],},\"gate\":{\"tests\":[\"tests/a.test.mjs\",],},},\n]}";
        CHECK(!Plan::read(trailing).has_value());
        const auto repairedTrailing = Plan::read(jsonObject(trailing));
        CHECK(repairedTrailing.has_value() && repairedTrailing->items.size() == 1 && repairedTrailing->items[0].card.examples == std::vector<std::string>{"a -> b"});
    }
    {   // The prompt agrees with the validator (docs/proving/prompt-review.md): its worked example is a plan the checks accept as written, with nothing to mend,
        // and the one minTests its form shows is the floor every gate accepts.
        const std::string system = plannerSystemPrompt(0, "baseline");
        const auto from = system.find("The whole reply:\n"), to = system.find("=== END FILE ===\n", from);
        CHECK(from != std::string::npos && to != std::string::npos);
        if (from != std::string::npos && to != std::string::npos) {
            std::string rest;   // the JSON object and the FILE block, its END line included
            const auto files = extractFileBlocks(system.substr(from + 17, to - from), rest);
            auto example = Plan::fromJson(jsonObject(rest));
            if (!example) std::fprintf(stderr, "the worked example does not parse: %s\n", example.error().c_str());
            CHECK(example.has_value() && files.size() == 1);
            if (example) {
                example->scaffold = files;
                CHECK(mendPlan(*example).empty());
                const auto problems = checkPlan(*example);
                for (const auto& p : problems) std::fprintf(stderr, "the worked example: %s\n", p.text.c_str());
                CHECK(problems.empty());
            }
        }
        for (const std::string& prompt : {system, needsPlanPacket("write a word counter", triage("write a word counter"), "w-000001")}) {
            CHECK(prompt.find("minTests") == std::string::npos);   // the harness's own count: no model is asked for it
            CHECK(prompt.find("\"blocking\":true") == std::string::npos);
        }
    }
    {   // A craft critique that could not be had is a fault on the harness's record, not silence.
        const fs::path d = makeTempDir("uncritiqued");
        Plan plan;
        plan.task = "t"; plan.kit = "web/app@1";
        WorkItem item;
        item.id = "dev-app"; item.title = "App"; item.goal = "g"; item.files = {"src/app.js"}; item.gate.tests = {"tests/app.test.mjs"};
        plan.items = {item};
        recorded::put(d / "plan.json", plan.toJson());
        CHECK_EQ(runEnhancer({"--workflow-dir", d.string(), "--engine", "worker=/bin/false,kind=cli-adapter", "--polish", "high"}), 0);
        const auto faults = harnessReportGroups(d);
        CHECK(std::ranges::any_of(faults, [](const HarnessReportGroup& g) {
            return g.subject == "craft critique" && g.roles.contains("craft-critic") && !g.texts.empty() && g.texts.front().contains("the product was not critiqued");
        }));
        CHECK(recordWithdrawnVisual(d, "- VISUAL_FINDING | minor | drive.png | faint", "it meets the contrast rule").has_value());
        std::string asked;   // the critic is told what a dispute withdrew, so it does not ask for it again
        fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply { asked = r.all(); return {"POLISH_VERDICT: converged\n"}; });
        engine.census = false;
        CHECK_EQ(runEnhancer({"--workflow-dir", d.string(), "--engine", engine.profile(), "--polish", "high"}), 0);
        CHECK(asked.contains("# Findings Withdrawn On Dispute") && asked.contains("it meets the contrast rule") && !asked.contains("# Targeted Findings"));
        // What a round worked on is shown with the source as it is now, and one said again without words of it is on record, not open.
        const std::string text = "craft critique (drive.png): the result text is inset from the labels above it by twelve pixels";
        Enhancement worked;
        worked.round = 1;
        worked.registered.push_back({.node = "dev-app", .key = "dev-app|craft-1", .text = text, .anchor = "drive.png", .screenshot = "drive.png"});
        worked.taken = {"dev-app|craft-1"};
        CHECK(saveEnhancement(d, worked, "test").has_value());
        recorded::put(d / "product" / "src" / "app.js", "const css = '.result { padding: 0 }';\n");
        fake::Engine second([&](const fake::Request& r, int) -> fake::Reply {
            asked = r.all();
            return {"CRAFT_SCORE: 6\nPOLISH_VERDICT: improve\nCRAFT_FINDING | 2 | S | dev-app | drive.png | tweak | the result text is inset from the labels above by twelve pixels\nSTILL_THERE | T1 | padding: 12px\n"};
        });
        second.census = false;
        CHECK_EQ(runEnhancer({"--workflow-dir", d.string(), "--engine", second.profile(), "--polish", "high"}), 0);
        CHECK(asked.contains("- T1 `dev-app`: craft critique (drive.png)") && asked.contains("=== src/app.js ===\nconst css = '.result { padding: 0 }';"));
        const Enhancement judged = loadEnhancement(d);
        CHECK(judged.registered.size() == 2 && judged.pending.empty() && std::ranges::any_of(judged.registered, [](const RegisteredFinding& f) { return f.recordOnly.starts_with("targeted before"); }));
        removeTree(d);
    }
    return finish();
}
