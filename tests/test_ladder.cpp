// The fixture ladder, rung L0 (docs/sessions/unified-workflow.md 14.2, GW12): hello world, planned through today's planner with a scripted engine. The recorded
// reply is `tests/data/ladder/l0-hello.plan.json`: one tester item and one developer item. Rung L1 (function grain) is written as pending data (nothing drives it: the grain
// lever does not exist, U2); L2 and L3 (statement and expression grain) need the slot model and are not written.
//   * What passes today: the recorded plan is a valid plan whose stub compiles, and the planner takes it in ONE planning call.
//   * What U2 changes (asserted as today's behaviour, to be flipped): the plan records no grain and no justification; hello world is split into a tester item and a
//     developer item (two items) where L0 asks for `whole`, ceiling 1.
#include "sub0squad/plan_scaffold.hpp"
#include "daemon_cases.hpp"
#include "sub0squad/fixtures.hpp"
#include "check.hpp"
#include "fake_engine.hpp"
#include "kit_run.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/planner.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }

// L0 and L1 through a real daemon with the scripted tools (no model is asked anything), under `standard` and under `iterative`: the same program is built either way, and
// under `iterative` the trivial nodes of hello world cost what they cost today (loop-core.md 13): no review, no arbitration, no decision but `accept`.
static void rungsUnderBothEngines(const std::string& exe)
{
    using namespace looprun;
    for (const char* task : {"hello-cpp", "hello-cpp-fn"}) {
        std::vector<std::string> today;   // role/item of every job under `standard`
        for (const bool loop : {false, true}) {
            const std::string tag = std::string{"ladder-"} + task + (loop ? "-iterative" : "-standard");
            Squad sq(exe, tag.c_str());
            installProcess(sq);
            sq.startDaemon(4);
            std::vector<std::string> a{"project", "submit", "--task", task};
            if (loop) { a.push_back("--process"); a.push_back("iterative-scripted"); }
            const std::string out = sq.cli(a).out;
            const auto at = out.find("w-");
            CHECK(at != std::string::npos);
            if (at == std::string::npos) continue;
            const std::string wf = out.substr(at, 8);
            CHECK(waitState(sq, wf, "succeeded", 240000));
            const auto jobs = jobsOf(sq, wf);
            CHECK(std::ranges::none_of(jobs, [](const JobLine& j) { return j.tool.starts_with("llm"); }));
            std::vector<std::string> roles;
            for (const auto& j : jobs) if (j.state == "succeeded") roles.push_back(j.role + "/" + j.item);
            std::ranges::sort(roles);
            if (!loop) { today = roles; CHECK(!today.empty()); continue; }
            CHECK(roles == today);   // hello world costs what it does today
            const Status s = statusOf(sq, wf);
            CHECK(std::ranges::none_of(jobs, [](const JobLine& j) { return j.role == "review" || j.role == "arbitrate"; }));
            for (const auto& d : s.decisions) CHECK(d.action == (d.node.empty() ? "handUp" : "accept"));   // the root hands up; a node accepts, and nothing else
            for (const auto& n : s.nodes) { for (const auto& g : n.deficiencies) std::fprintf(stderr, "%s %s deficiency %s\n", task, n.id.c_str(), g.c_str()); CHECK(n.deficiencies.empty()); }   // every acceptance statement is met by a test that covers it
            for (const auto& n : s.nodes) CHECK_EQ(n.state, std::string{"accepted"});
        }
    }
}

// 12.14: hello world planned and built by a (scripted) model costs the same under `iterative` as it does today: the same jobs by role, and three requests to the engine (the
// planner and the two authors): no review, no scope, no arbitration (loop-core.md 13).
static void helloCostsWhatItDoes(const std::string& exe)
{
    using namespace looprun;
    const KitFixture* fixture = findFixture("hello-cpp");
    CHECK(fixture != nullptr);
    if (!fixture) return;
    // What a model is asked to write passes the plan checks, which want acceptance on the tests item too (the fixture's own tests nodes state none: see rungsUnderBothEngines).
    std::string planReply = fixture->plan;
    for (std::size_t at; (at = planReply.find("\"acceptance\": []")) != std::string::npos;) planReply.replace(at, 16, "\"acceptance\": [\"at least 3 tests, each checking one behaviour\"]");
    std::vector<std::string> today;
    for (const bool loop : {false, true}) {
        const std::string tag = std::string{"ladder-cost-"} + (loop ? "iterative" : "standard");
        Squad sq(exe, tag.c_str());
        sq.startDaemon(4);
        fake::Engine engine([&](const fake::Request& rq, int) -> fake::Reply {
            const std::string all = rq.all();
            if (all.find("You are the PLANNER") != std::string::npos) return {planReply};
            const char* file = all.find("Implement greeting") != std::string::npos ? "src/hello.cpp" : "tests/hello.test.cpp";
            return {std::string{"=== FILE: "} + file + " ===\n" + fixture->file(file, false) + "=== END FILE ===\n"};
        });
        std::vector<std::string> a{"do", "write a hello world program in C++", "--agent", "llm", "--process", "planned", "--engine", engine.profile(8192), "--max-tokens", "3000", "--size-budget", "0", "--defaults"};
        if (loop) { a.push_back("--process"); a.push_back("iterative"); }
        CHECK_EQ(sq.cli(a, true).exitCode, 0);
        const std::string wf = "w-000001";
        CHECK(waitState(sq, wf, "succeeded", 240000));
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(3));
        std::vector<std::string> roles;
        for (const auto& j : jobsOf(sq, wf)) if (j.state == "succeeded") roles.push_back(j.role + "/" + j.item);
        std::ranges::sort(roles);
        if (!loop) { today = roles; CHECK(!today.empty()); continue; }
        CHECK(roles == today);
        for (const auto& d : statusOf(sq, wf).decisions) CHECK(d.action == (d.node.empty() ? "handUp" : "accept"));
    }
}

int main(int argc, char** argv)
{
    registerBuiltinRunners();
    const std::string recorded = slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "ladder" / "l0-hello.plan.json");
    CHECK(!recorded.empty());
    const auto plan = Plan::fromJson(recorded);
    CHECK(plan.has_value());
    if (!plan) return finish();
    CHECK(checkPlan(*plan).empty());
    CHECK(checkPlanScaffold(builtinKit("cpp/app@1"), *plan).empty());

    const fs::path d = makeTempDir("ladder-l0");
    adoptKits(d);
    fake::Engine engine({{recorded}});
    CHECK_EQ(runLlmPlanner({"--workflow-dir", d.string(), "--engine", engine.profile(), "--request", "write a hello world program in C++", "--max-turns", "4", "--timeout", "30"}), 0);
    CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));   // L0: one planning call
    CHECK(slurp(d / "planner" / "calls.ndjson").find("\"schema\":\"call-1\"") != std::string::npos);   // D3: the planning call is recorded

    const auto written = Plan::fromJson(slurp(d / "plan.json"));
    CHECK(written.has_value());
    if (written) {
        CHECK_EQ(written->project, std::string("hello"));
        // Today (U2 flips these): two items, no recorded grain or justification.
        CHECK_EQ(written->items.size(), static_cast<std::size_t>(2));
        const std::string json = written->toJson();
        CHECK(json.find("\"grain\"") == std::string::npos && json.find("\"ceiling\"") == std::string::npos);
    }
    {   // GW26 (9): on one slot the planner is not told to plan "about 1 items" of over-allocated work.
        for (const std::string& prompt : {plannerSystemPrompt(1), prosePlannerPrompt(1)}) {
            CHECK(prompt.find("about 1 items") == std::string::npos);
            CHECK(prompt.find("one after another") != std::string::npos);
        }
        CHECK(plannerSystemPrompt(4).find("about 4 items") != std::string::npos);   // several slots: unchanged
    }
    {   // L1 (function grain) is the fixture `hello-cpp-fn`: the same program, finer than L0, each function with its own tests node and code node.
        const KitFixture* l1fixture = findFixture("hello-cpp-fn");
        CHECK(l1fixture != nullptr);
        const auto l1 = l1fixture ? Plan::fromJson(l1fixture->plan) : std::unexpected(std::string{"no fixture"});
        CHECK(l1.has_value());
        if (l1) {
            // A tests node states no acceptance: its statements could only be met by a passing test, and a tester's tests fail on the stub (verdict.cpp `addEvidence`: the node
            // that consumes the tests is judged on them). The plan checks ask for acceptance on every item, so the only problems the fixture may have are those.
            for (const auto& pr : checkPlan(*l1)) {
                const bool testsNode = pr.find("item 'test-") != std::string::npos && pr.find("has no acceptance") != std::string::npos;
                if (!testsNode) std::fprintf(stderr, "L1 problem: %s\n", pr.c_str());
                CHECK(testsNode);
            }
            CHECK(checkPlanScaffold(builtinKit("cpp/app@1"), *l1).empty());
            CHECK(l1->items.size() > plan->items.size());
        }
    }
    {   // GW5: a planner reply cut off at the reply limit (local1): today the planner says so in its next message and asks for the whole plan again; one extra call, no plan from the partial text.
        const fs::path dCut = makeTempDir("ladder-l0-cut");
        adoptKits(dCut);
        fake::Reply cut;
        cut.content = recorded.substr(0, recorded.size() / 2);
        cut.finish = "length";
        fake::Engine engineCut({cut, {recorded}});
        CHECK_EQ(runLlmPlanner({"--workflow-dir", dCut.string(), "--engine", engineCut.profile(), "--request", "write a hello world program in C++", "--max-turns", "4", "--timeout", "30"}), 0);
        CHECK_EQ(engineCut.requestCount(), static_cast<std::size_t>(2));
        const auto sent = engineCut.requests();
        bool told = false;
        if (sent.size() == 2) for (const auto& m : sent[1].messages) if (m.second.find("cut off at the token limit") != std::string::npos) told = true;
        CHECK(told);
        const auto planCut = Plan::fromJson(slurp(dCut / "plan.json"));
        CHECK(planCut.has_value() && planCut->items.size() == 2u);
    }
    {   // GW5: a plan that keeps failing the checks (the fourth run's soft-check loop, with an invalid plan as the stand-in): refused twice running for the
        // same reasons, it is not asked a third time (ModelCalls::refused, calc-haiku-full-1), and the planner gives up with no plan.
        const fs::path dLoop = makeTempDir("ladder-l0-loop");
        adoptKits(dLoop);
        const std::string never = R"({"schema":"plan-4","task":"t","kit":"cpp/app@1","items":[]})";
        fake::Engine loop({{never}, {never}, {never}});
        CHECK(runLlmPlanner({"--workflow-dir", dLoop.string(), "--engine", loop.profile(), "--request", "write a hello world program in C++", "--max-turns", "3", "--timeout", "30"}) != 0);
        CHECK_EQ(loop.requestCount(), static_cast<std::size_t>(2));
        CHECK(!fs::exists(dLoop / "plan.json"));
    }
    {   // F5, an engine 502 (GW5): today the planner gives up at once (exit 2, one request, no plan); U2's I class (pause, then resume) changes it.
        const fs::path d502 = makeTempDir("ladder-l0-502");
        adoptKits(d502);
        fake::Reply bad;
        bad.status = 502;
        fake::Engine flaky({bad, {recorded}});
        const int rc = runLlmPlanner({"--workflow-dir", d502.string(), "--engine", flaky.profile(), "--request", "write a hello world program in C++", "--max-turns", "4", "--timeout", "30"});
        CHECK_EQ(rc, 2);                                   // measured 2026-12-02: the planner gives up at the first 502, with no retry and no plan
        CHECK_EQ(flaky.requestCount(), static_cast<std::size_t>(1));
        CHECK(!fs::exists(d502 / "plan.json"));
    }
    {   // A provider's refusal (the bridge's 422) is not a passing fault: a hosted engine is asked once, where a 502 would be asked three times.
        const fs::path dRefused = makeTempDir("ladder-l0-refused");
        adoptKits(dRefused);
        fake::Reply no;
        no.status = 422;
        no.content = "provider_refused: the model's provider refused this request under its usage policy";
        fake::Engine refusing({no, {recorded}});
        const int rc = runLlmPlanner({"--workflow-dir", dRefused.string(), "--engine", refusing.profile(65536) + ",offmachine=1", "--request", "write a hello world program in C++", "--max-turns", "4", "--timeout", "30"});
        CHECK_EQ(rc, 2);
        CHECK_EQ(refusing.requestCount(), static_cast<std::size_t>(1));
        CHECK(!fs::exists(dRefused / "plan.json"));
    }
    if (argc > 1) { rungsUnderBothEngines(argv[1]); helloCostsWhatItDoes(argv[1]); }
    return finish();
}
