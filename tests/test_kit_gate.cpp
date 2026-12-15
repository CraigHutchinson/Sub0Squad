// The kit core's gate and integrator (include/sub0squad/kit_gate.hpp, docs/architecture/kit-core.md sections 5, 6, 8 and 9), and what the engine does with a
// verdict: plan-3 and its checks; every step of the flow on a real Python workspace; deadlines; leftovers; reuse; a gate that cannot judge. argv[1] is the
// program (the `kit-gate` job is run as the daemon runs it).
#include "workflow_sim.hpp"

#include "sub0squad/fixtures.hpp"
#include "sub0squad/harness_registry.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/triage.hpp"

#include <format>
#include <sstream>

namespace fs = std::filesystem;

namespace {

void put(const fs::path& p, const std::string& text)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << text;
}

std::string text(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool has(const std::string& whole, const std::string& part) { return whole.find(part) != std::string::npos; }

/// The fixture's plan as plan-3, naming its kit.
Plan planThree(const char* fixture, const char* kit)
{
    auto plan = Plan::fromJson(findFixture(fixture)->plan);
    CHECK(plan.has_value());
    Plan p = *plan;
    p.schema = 3;
    p.kit = kit;
    auto back = Plan::fromJson(p.toJson());
    CHECK(back.has_value());
    return *back;
}

/// A workflow directory with the kits' snapshot and the plan.
fs::path workflow(const fs::path& base, const char* name, const Plan& plan)
{
    const fs::path dir = base / name;
    fs::create_directories(dir);
    const auto taken = snapshotKits(builtinKits(), dir);
    CHECK(taken.has_value());
    put(dir / "plan.json", plan.toJson());
    return dir;
}

void writeAttempt(const fs::path& dir, const std::string& item, int attempt, const KitFixture& fixture, const Plan& plan, bool buggy = false)
{
    for (const auto& file : plan.find(item)->files) put(dir / "items" / item / std::format("attempt-{}", attempt) / "out" / file, fixture.file(file, buggy));
}

GateOutcome gate(const fs::path& dir, const std::string& item, int attempt, bool publish = true)
{
    GateRequest req;
    req.workflowDir = dir;
    req.itemId = item;
    req.attempt = attempt;
    req.publish = publish;
    return runGate(req);
}

void plans()
{
    CHECK_EQ(kitForLegacyHarness("web-static"), "web/app@1");
    CHECK_EQ(kitForLegacyHarness("cpp-cmake"), "cpp/app@1");
    CHECK_EQ(kitForLegacyHarness("py-unittest"), "py/app@1");
    CHECK_EQ(kitForLegacyHarness("nonsense"), "");
    CHECK_EQ(legacyHarnessForKit("py/app@1"), "py-unittest");

    const auto two = Plan::fromJson(findFixture("calculator-py")->plan);
    CHECK(two.has_value());
    CHECK_EQ(two->rootKit(), "py/app@1");
    const Plan three = planThree("calculator-py", "py/app@1");
    CHECK_EQ(three.schema, 3);
    CHECK_EQ(three.harness, "py-unittest");
    CHECK(has(three.toJson(), "\"schema\":\"plan-3\"") && has(three.toJson(), "\"kit\":\"py/app@1\""));
    CHECK(!has(three.toJson(), "\"harness\"") && !has(three.toJson(), "mustFailOnStub"));
    for (const auto& it : three.items) {
        CHECK_EQ(it.gate.kind, two->find(it.id)->gate.kind);
        CHECK_EQ(it.gate.mustFailOnStub, it.persona == "tester");
    }
    CHECK(three.validateKits(builtinKits()).has_value());
    CHECK(two->validateKits(builtinKits()).has_value());

    const auto refused = [](const std::string& json, const std::string& why) {
        const auto plan = Plan::fromJson(json);
        CHECK(!plan.has_value());
        if (!plan) CHECK(has(plan.error(), why));
    };
    std::string json = three.toJson();
    const auto swapped = [&](const std::string& from, const std::string& to) {
        std::string out = json;
        out.replace(out.find(from), from.size(), to);
        return out;
    };
    refused(swapped("\"kit\":\"py/app@1\"", "\"harness\":\"py-unittest\",\"kit\":\"py/app@1\""), "not a \"harness\"");
    {   // A kit with no project harness parses (it needs none); without the kit core nothing can gate it, and under it the kit must be installed.
        const auto tool = Plan::fromJson(swapped("\"kit\":\"py/app@1\"", "\"kit\":\"py/tool@1\""));
        CHECK(tool.has_value());
        if (tool) {
            CHECK(tool->harness.empty());
            const auto old = tool->requireHarness();
            CHECK(!old.has_value() && has(old.error(), "has no project harness: submit with --kit-core"));
            const auto ok = tool->validateKits(builtinKits());
            CHECK(!ok.has_value() && has(ok.error(), "'py/tool@1' is not installed"));
        }
        CHECK(three.requireHarness().has_value());
    }
    refused(swapped("\"kit\":\"py/app@1\"", "\"kit\":\"py\""), "the plan's kit");
    refused(swapped("\"schema\":\"plan-3\"", "\"schema\":\"plan-9\""), "unsupported plan schema");
    std::string old = two->toJson();
    old.replace(old.find("\"project\""), 0, "\"kit\":\"py/app@1\",");
    refused(old, "belongs to plan-3");

    const auto invalid = [&](Plan p, const std::string& why) {
        const auto ok = p.validateKits(builtinKits());
        CHECK(!ok.has_value());
        if (!ok) CHECK(has(ok.error(), why));
    };
    Plan p = three;
    p.items[0].kit = "web/library@1";
    invalid(p, "is not installed");
    p = three;
    p.items[0].kit = "cpp/app@1";
    invalid(p, "may contain");
    p = three;
    p.items[0].gate.tests = {"tests/eval.py"};
    invalid(p, "must end in '_test.py'");
    p = three;
    p.scaffold = {{"tests/helpers/tap.py", "x"}};
    invalid(p, "is an instrument of the kit");

    // a divided item's parts inherit its kit
    Plan whole = three;
    whole.items[1].kit = "py/app@1";
    Plan fragment = three;
    fragment.items = {{"x", "X", "g", {"calc/engine.py"}, {}, 1}, {"y", "Y", "g", {"calc/extra.py"}, {}, 1}};
    for (auto& it : fragment.items) it.gate = whole.items[1].gate;
    fragment.items[0].gate.tests = {"tests/x_test.py"};
    fragment.items[1].gate.tests = {"tests/y_test.py"};
    const auto merged = Plan::amended(whole, "dev-engine", fragment);
    CHECK(merged.has_value());
    if (merged) CHECK_EQ(merged->find("dev-engine.x")->kit, "py/app@1");
}

void flow(const fs::path& base, const fs::path& exe)
{
    const KitFixture& fixture = *findFixture("calculator-py");
    const Plan plan = planThree("calculator-py", "py/app@1");
    const fs::path dir = workflow(base, "flow", plan);

    // a tester's tests against the stubs: pass, published with the kit
    writeAttempt(dir, "test-engine", 1, fixture, plan);
    const GateOutcome tester = gate(dir, "test-engine", 1);
    CHECK(tester.verdict.outcome == Outcome::pass);
    CHECK(has(text(dir / "items/test-engine/accepted.json"), "\"kit\":\"py/app@1\""));
    CHECK(fs::exists(dir / "items/test-engine/accepted/tests/eval_test.py"));
    CHECK(has(text(dir / "items/test-engine/attempt-1/gate.txt"), "GATE PASS: test-engine attempt 1"));
    CHECK(has(text(tester.verdictFile), "\"role\":\"tester\"") && has(text(tester.verdictFile), "\"schema\":\"verdict-1\""));
    CHECK(!fs::exists(dir / "items/test-engine/attempt-1/ws/.s0q"));

    // the planted defect fails; the verdict, the failures and the attempt's record say so
    writeAttempt(dir, "dev-engine", 1, fixture, plan, true);
    const GateOutcome bad = gate(dir, "dev-engine", 1);
    CHECK(bad.verdict.outcome == Outcome::fail);
    CHECK(bad.verdict.failed > 0);
    CHECK(has(text(dir / "items/dev-engine/attempt-1/gate.txt"), "tests failed"));
    CHECK(has(text(dir / "items/dev-engine/attempt-1/failures.txt"), "FAIL "));
    CHECK(fs::exists(dir / "items/dev-engine/attempt-1/failure.json"));
    CHECK(!fs::exists(dir / "items/dev-engine/accepted.json"));

    // identical bytes: the observation is read back; what was left by a killed gate is swept
    put(dir / "items/dev-engine/attempt-1/ws/.s0q/left", "x");
    put(dir / "items/dev-engine/attempt-1/ws-pre/left", "x");
    writeAttempt(dir, "dev-engine", 2, fixture, plan, true);
    const GateOutcome again = gate(dir, "dev-engine", 2);
    CHECK(again.reused);
    CHECK(!bad.reused);
    CHECK_EQ(again.verdict.failed, bad.verdict.failed);
    CHECK(!fs::exists(dir / "items/dev-engine/attempt-1/ws/.s0q"));
    CHECK(!fs::exists(dir / "items/dev-engine/attempt-1/ws-pre"));

    // other bytes: observed again; the good file passes
    writeAttempt(dir, "dev-engine", 3, fixture, plan);
    const GateOutcome good = gate(dir, "dev-engine", 3);
    CHECK(!good.reused);
    CHECK(good.verdict.outcome == Outcome::pass);
    CHECK(fs::exists(dir / "items/dev-engine/accepted/calc/engine.py"));
    CHECK(!fs::exists(dir / "items/dev-engine/attempt-3/failure.json"));

    // a test name once accepted must run again
    put(dir / "items/dev-engine/suite.txt", "a test that was removed\n");
    GateRequest ratchet{.workflowDir = dir, .itemId = "dev-engine", .attempt = 3, .ratchet = true};
    CHECK(has(runGate(ratchet).verdict.forWorker, "test removed without a decision: a test that was removed"));
    fs::remove(dir / "items/dev-engine/suite.txt");

    // scope: a file outside the item's own, and a missing one; nothing is run
    writeAttempt(dir, "dev-engine", 4, fixture, plan);
    put(dir / "items/dev-engine/attempt-4/out/calc/other.py", "x = 1\n");
    const GateOutcome outside = gate(dir, "dev-engine", 4);
    CHECK(outside.verdict.outcome == Outcome::fail && outside.verdict.cls == FailureClass::scopeViolation);
    CHECK(!fs::exists(dir / "items/dev-engine/attempt-4/ws"));
    put(dir / "items/dev-engine/attempt-5/out/calc/engine.py", "");
    CHECK(gate(dir, "dev-engine", 5).verdict.cls == FailureClass::formatError);

    // a self-check publishes nothing
    fs::remove_all(dir / "items/dev-engine/accepted");
    fs::remove(dir / "items/dev-engine/accepted.json");
    writeAttempt(dir, "dev-engine", 6, fixture, plan);
    CHECK(gate(dir, "dev-engine", 6, false).verdict.outcome == Outcome::pass);
    CHECK(!fs::exists(dir / "items/dev-engine/accepted.json"));

    // the commit check: candidate files, nothing written but the scratch workspace, which goes
    const fs::path candidate = base / "candidate";
    put(candidate / "calc/engine.py", "def evaluate(:\n");
    GateRequest check{.workflowDir = dir, .itemId = "dev-engine", .attempt = 7};
    check.candidateDir = candidate;
    const std::vector<Diagnostic> findings = runPrecheck(check);
    CHECK(!findings.empty() && findings.front().cls == FailureClass::compileError);
    CHECK(!fs::exists(dir / "items/dev-engine/attempt-7/ws-pre"));
    CHECK(!fs::exists(dir / "items/dev-engine/attempt-7/gate.txt"));
    put(candidate / "calc/engine.py", fixture.file("calc/engine.py", false));
    CHECK(runPrecheck(check).empty());
    put(dir / "items/dev-engine/attempt-7/out/calc/engine.py", "def evaluate(:\n");
    CHECK(gate(dir, "dev-engine", 7).verdict.cls == FailureClass::compileError);

    // the run keeps inside the gate's budget: code that never ends is a failure within it
    put(dir / "items/dev-engine/attempt-8/out/calc/engine.py", "def evaluate(expr, degrees=False):\n    while True:\n        pass\n");
    GateRequest slow{.workflowDir = dir, .itemId = "dev-engine", .attempt = 8};
    slow.budget = std::chrono::seconds(6);
    const auto began = std::chrono::steady_clock::now();
    const GateOutcome hung = runGate(slow);
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(12));
    CHECK(hung.verdict.outcome == Outcome::fail);
    // with no time at all the gate says it could not judge, and blames nobody
    slow.attempt = 9;
    slow.budget = std::chrono::milliseconds(0);
    writeAttempt(dir, "dev-engine", 9, fixture, plan);
    fs::remove_all(dir / "items/dev-engine/observations");
    CHECK(runGate(slow).verdict.outcome == Outcome::infra);

    // the job, as the daemon runs it: result.json carries the verdict; with no python3 the fault is the harness's
    writeAttempt(dir, "dev-engine", 10, fixture, plan);
    const fs::path run = base / "run";
    fs::create_directories(run);
    std::vector<std::string> argv = {exe.string(), "kit-gate", "--workflow-dir", dir.string(), "--item", "dev-engine", "--attempt", "10", "--budget-ms", "60000"};
    std::vector<std::pair<std::string, std::string>> env = {{"SUB0SQUAD_RUN_DIR", run.string()}};
    const ProcResult passed = runTree(argv, base, Deadline{std::chrono::seconds(90)}, env);
    CHECK_EQ(passed.exitCode, 0);
    CHECK(has(passed.output, "GATE PASS: dev-engine attempt 10"));
    CHECK(has(text(run / "result.json"), "\"verdict\":{\"outcome\":\"pass\""));
    env.emplace_back("PATH", "");
    fs::remove_all(dir / "items/dev-engine/observations");
    const ProcResult missing = runTree(argv, base, Deadline{std::chrono::seconds(90)}, env);
    CHECK_EQ(missing.exitCode, 1);
    CHECK(has(text(run / "result.json"), "\"class\":\"tool_missing\""));
    CHECK(has(missing.output, "GATE NOT RUN"));

    // the integrator: merged, tested, reported
    for (const char* item : {"test-app", "dev-app"}) {
        writeAttempt(dir, item, 1, fixture, plan);
        if (std::string{item} == "dev-app") {
            writeAttempt(dir, "dev-engine", 11, fixture, plan);
            CHECK(gate(dir, "dev-engine", 11).verdict.outcome == Outcome::pass);
        }
        CHECK(gate(dir, item, 1).verdict.outcome == Outcome::pass);
    }
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(120)), 0);
    CHECK(has(text(dir / "report.md"), "## Verification") && has(text(dir / "report.md"), "## How each item was built"));
    CHECK(has(text(dir / "deliverables.json"), "all 4 items accepted"));
    CHECK(fs::exists(dir / "project/calc/engine.py"));
    fs::remove_all(dir / "items/dev-app/accepted");
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(120)), 1);

    // no snapshot: the workspace cannot be what the workflow said
    fs::remove_all(dir / "kits");
    const GateOutcome corrupt = gate(dir, "dev-engine", 11);
    CHECK(corrupt.verdict.outcome == Outcome::infra && corrupt.verdict.cls == FailureClass::workspaceCorrupt);
}

/// A C++ delivery starts the program: what it printed is kept and listed.
void capture(const fs::path& base)
{
    const KitFixture& fixture = *findFixture("calculator-cpp");
    const Plan plan = planThree("calculator-cpp", "cpp/app@1");
    const fs::path dir = workflow(base, "cpp", plan);
    for (const auto& item : plan.items)
        for (const auto& file : item.files) put(dir / "items" / item.id / "accepted" / file, fixture.file(file, false));
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(280)), 0);
    CHECK(fs::exists(dir / "capture.txt"));
    CHECK(has(text(dir / "deliverables.json"), "screen-capture"));
    CHECK(has(text(dir / "report.md"), "## The app's screen (capture)"));
}

/// The engine under `kitCore`: the gate job it starts, and what it does with a gate that could not judge.
void engine()
{
    Sim s;
    WorkflowSpec spec;
    spec.task = "t";
    spec.sandboxDir = "/sb";
    spec.kitCore = true;
    spec.kits = {{"web/app@1", "abc"}};
    const auto back = WorkflowSpec::fromJson(spec.toJson());
    CHECK(back && back->kitCore && back->kits == spec.kits);
    CHECK(!has(WorkflowSpec{}.toJson(), "kitCore"));
    s.feed("workflowSubmitted", wfbody::submitted("w-000001", spec));
    s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));

    const auto only = [&](const std::vector<std::string>& started) {
        CHECK_EQ(started.size(), std::size_t{1});
        return started.empty() ? std::string{} : started.front();
    };
    s.finishJob(only(s.run(s.step())), JobState::succeeded);
    std::string id = only(s.run(s.step()));
    CHECK_EQ(s.job(id)->spec.tool, "kit-gate");
    CHECK(s.job(id)->spec.argv.size() > 2 && s.job(id)->spec.argv[1] == "kit-gate");
    CHECK_EQ(s.job(id)->spec.argv.back(), std::to_string((s.job(id)->spec.wallSeconds - 10) * 1000));
    const auto blockers = [&] {
        std::vector<RequestRecord> all;
        for (const auto& r : s.wfs.find("w-000001")->requests)
            if (r.kind == "blocker" && r.from == "harness") all.push_back(r);
        return all;
    };
    // killed: no result at all. The gate runs once more, the same attempt, and nothing is decided.
    s.finishJob(id, JobState::failed);
    id = only(s.run(s.step()));
    CHECK_EQ(s.job(id)->spec.tool, "kit-gate");
    CHECK_EQ(s.job(id)->spec.attempt, 1u);
    s.finishJob(id, JobState::failed);
    CHECK(s.run(s.step()).empty());
    CHECK_EQ(blockers().size(), std::size_t{1});
    CHECK(blockers().size() == 1 && blockers()[0].blocking && has(blockers()[0].detail, "gate_lost"));
    CHECK(s.wfs.find("w-000001")->decisions.empty());
    CHECK(s.run(s.step()).empty());   // held until answered
    s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", blockers()[0].id, "installed it", "retry", "owner"));
    id = only(s.run(s.step()));
    s.finishJob(id, JobState::failed, R"({"code":1,"result":{"testsRan":false,"verdict":{"outcome":"infra","class":"tool_missing","tests":0,"failed":0}}})");
    CHECK(s.run(s.step()).empty());
    CHECK_EQ(blockers().size(), std::size_t{2});
    s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", blockers().back().id, "", "stop", "owner"));
    (void)s.run(s.step());
    (void)s.run(s.step());
    CHECK(s.wfs.find("w-000001")->state == WorkflowState::failed);
}

// A kit that is only data: a user kits directory, no project harness, no fixture and no C++. It is planned, checked, gated and integrated like any other.
void dataOnly(const fs::path& base)
{
    const fs::path mine = base / "user-kits";
    const KitManifest& web = builtinKit("web/app@1");
    put(mine / "js" / "module@1" / "kit.json",
        R"J({"schema":"kit-1","id":"js/module@1","description":"An ES module library tested in Node.","runner":"node-test","targets":["node"],"needs":["node"],
"testSuffix":".test.mjs","sourceGlob":"src/**.js","brief":"Plain ES modules under src/, tested with node --test.","requestWords":["es module library"]})J");
    for (const char* file : {"package.json", "tests/helpers/net-guard.mjs"}) put(mine / "js" / "module@1" / "files" / file, web.file(file)->content);
    const auto kits = KitCatalogue::load(mine);
    CHECK(kits.has_value());
    if (!kits) { std::fprintf(stderr, "%s\n", kits.error().c_str()); return; }

    const std::string json = R"J({"schema":"plan-3","task":"an ES module library that doubles","kit":"js/module@1","project":"double",
"items":[{"id":"test-double","title":"tests","persona":"tester","goal":"test double","files":["tests/double.test.mjs"],"deps":[],"complexity":1,
  "card":{"context":"c","contract":"double(n) returns 2n","acceptance":["fails on the stub"],"include":[],"notes":[],"examples":["double(1) = 2","double(2) = 4","double(0) = 0"]},
  "gate":{"minTests":3,"tests":["tests/double.test.mjs"]}},
 {"id":"dev-double","title":"code","persona":"developer","goal":"write double","files":["src/double.js"],"deps":["test-double"],"complexity":1,
  "card":{"context":"c","contract":"double(n) returns 2n","acceptance":["tests pass"],"include":["tests/double.test.mjs"],"notes":[],"examples":["double(1) = 2","double(2) = 4","double(0) = 0"]},
  "gate":{"minTests":3,"tests":["tests/double.test.mjs"]}}],
"scaffold":[{"path":"src/double.js","content":"export function double(n) { return NaN; }\n"}]})J";
    auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    if (!plan) { std::fprintf(stderr, "%s\n", plan.error().c_str()); return; }
    CHECK(plan->harness.empty() && plan->items[0].gate.kind.empty() && plan->items[0].gate.mustFailOnStub);
    CHECK(plan->validateKits(*kits).has_value());
    const KitManifest* kit = kits->find("js/module@1");
    CHECK(mendPlan(*plan, kit).empty());
    CHECK(checkPlan(*plan, kit).empty());
    CHECK(checkPlanScaffold(*kit, *plan).empty());
    CHECK_EQ(triage("write an es module library", *kits).projectType, "js/module@1");

    const fs::path dir = base / "data-only";
    fs::create_directories(dir);
    CHECK(snapshotKits(*kits, dir).has_value());
    put(dir / "plan.json", plan->toJson());
    put(dir / "items/test-double/attempt-1/out/tests/double.test.mjs",
        "import test from 'node:test';\nimport assert from 'node:assert/strict';\nimport { double } from '../src/double.js';\n"
        "test('one', () => assert.equal(double(1), 2));\ntest('two', () => assert.equal(double(2), 4));\ntest('zero', () => assert.equal(double(0), 0));\n");
    const GateOutcome tester = gate(dir, "test-double", 1);
    CHECK_EQ(static_cast<int>(tester.verdict.outcome), static_cast<int>(Outcome::pass));
    put(dir / "items/dev-double/attempt-1/out/src/double.js", "export function double(n) { return n * 2; }\n");
    const GateOutcome developer = gate(dir, "dev-double", 1);
    CHECK_EQ(static_cast<int>(developer.verdict.outcome), static_cast<int>(Outcome::pass));
    if (developer.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n%s\n", tester.verdict.forWorker.c_str(), developer.verdict.forWorker.c_str());
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(100)), 0);
    CHECK(has(text(dir / "report.md"), "3 tests passed over the merged project."));
    CHECK(!has(text(dir / "deliverables.json"), "web-page") && !fs::exists(dir / "project" / "index.html"));
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    registerBuiltinHarnesses();
    const fs::path base = makeTempDir("kit-gate");
    plans();
    engine();
    flow(base, fs::absolute(argv[1]));
    capture(base);
    dataOnly(base);
    removeTree(base);
    return finish();
}
