// The fixture ladder, rung L0 (docs/sessions/unified-workflow.md 14.2, GW12): hello world, planned through today's planner with a scripted engine. The recorded
// reply is `tests/data/ladder/l0-hello.plan.json`: one tester item and one developer item. Rung L1 (function grain) is written as pending data (nothing drives it: the grain
// lever does not exist, U2); L2 and L3 (statement and expression grain) need the slot model and are not written.
//   * What passes today: the recorded plan is a valid plan whose stub compiles, and the planner takes it in ONE planning call.
//   * What U2 changes (asserted as today's behaviour, to be flipped): the plan records no grain and no justification; hello world is split into a tester item and a
//     developer item (two items) where L0 asks for `whole`, ceiling 1.
#include "sub0squad/plan_scaffold.hpp"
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

int main()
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
    {   // L1 (function grain): the data is written and valid, marked pending: nothing drives it until the grain lever exists (U2). It splits the same program finer than L0.
        const auto l1 = Plan::fromJson(slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "ladder" / "l1-hello.pending.plan.json"));
        CHECK(l1.has_value());
        if (l1) {
            for (const auto& pr : checkPlan(*l1)) std::fprintf(stderr, "L1 problem: %s\n", pr.c_str());
            CHECK(checkPlan(*l1).empty());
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
    {   // GW5: a plan that keeps failing the checks (the fourth run's soft-check loop, with an invalid plan as the stand-in): today the planner repeats the same call until its turns run out, then
        // gives up with no plan. A check the plan cannot meet is the harness's to relax (H, U2); until then the loop is as long as --max-turns.
        const fs::path dLoop = makeTempDir("ladder-l0-loop");
        adoptKits(dLoop);
        const std::string never = R"({"schema":"plan-3","task":"t","kit":"cpp/app@1","items":[]})";
        fake::Engine loop({{never}, {never}, {never}});
        CHECK(runLlmPlanner({"--workflow-dir", dLoop.string(), "--engine", loop.profile(), "--request", "write a hello world program in C++", "--max-turns", "3", "--timeout", "30"}) != 0);
        CHECK_EQ(loop.requestCount(), static_cast<std::size_t>(3));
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
    return finish();
}
