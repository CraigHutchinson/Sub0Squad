// The kit core's gate and integrator (include/sub0squad/kit_gate.hpp, docs/architecture/kit-core.md sections 5, 6, 8 and 9), and what the engine does with a
// verdict: plan-4 and its checks; every step of the flow on a real Python workspace; deadlines; leftovers; reuse; a gate that cannot judge. argv[1] is the
// program (the `kit-gate` job is run as the daemon runs it).
#include "sub0platform/file.hpp"
#include "recorded.hpp"
#include "sub0squad/record_check.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/gate_records.hpp"
#include "workflow_sim.hpp"

#include "sub0squad/fixtures.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/kit_replay.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/triage.hpp"
#include "sub0platform/proc.hpp"

#include <cstdlib>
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

/// The plan of the fixture `name`.
Plan fixturePlan(const char* name)
{
    const auto plan = Plan::fromJson(findFixture(name)->plan);
    CHECK(plan.has_value());
    return *plan;
}

/// A workflow directory with the kits' snapshot and the plan.
fs::path workflow(const fs::path& base, const char* name, const Plan& plan)
{
    const fs::path dir = base / name;
    fs::create_directories(dir);
    const auto taken = snapshotKits(builtinKits(), dir);
    CHECK(taken.has_value());
    recorded::put(dir / "plan.json", plan.toJson());
    return dir;
}

void writeAttempt(const fs::path& dir, const std::string& item, int attempt, const KitFixture& fixture, const Plan& plan, bool buggy = false)
{
    for (const auto& file : plan.find(item)->files) put(dir / "nodes" / item / std::format("pass-{}", attempt) / "out" / file, fixture.file(file, buggy));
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
    const Plan three = fixturePlan("calculator-py");
    CHECK_EQ(three.kit, "py/app@1");
    CHECK(has(three.toJson(), "\"schema\":\"plan-4\"") && has(three.toJson(), "\"kit\":\"py/app@1\""));
    CHECK(!has(three.toJson(), "\"harness\"") && !has(three.toJson(), "mustFailOnStub"));
    CHECK(three.validateKits(builtinKits()).has_value());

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
    {   // A plan may name any well formed kit; it must be installed to be worked.
        const auto tool = Plan::fromJson(swapped("\"kit\":\"py/app@1\"", "\"kit\":\"py/tool@1\""));
        CHECK(tool.has_value());
        if (tool) {
            const auto ok = tool->validateKits(builtinKits());
            CHECK(!ok.has_value() && has(ok.error().text, "'py/tool@1' is not installed"));
        }
    }
    refused(swapped("\"kit\":\"py/app@1\"", "\"kit\":\"py\""), "the plan's kit");
    refused(swapped("\"schema\":\"plan-4\"", "\"schema\":\"plan-9\""), "unsupported plan schema");
    refused(swapped("\"schema\":\"plan-4\"", "\"schema\":\"plan-2\""), "plan-2 is retired: write plan-4");

    const auto invalid = [&](Plan p, const std::string& why) {
        const auto ok = p.validateKits(builtinKits());
        CHECK(!ok.has_value());
        if (!ok) CHECK(has(ok.error().text, why) && !ok.error().rule.empty());
    };
    Plan p = three;
    p.items[0].kit = "web/missing@1";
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
    const Plan plan = fixturePlan("calculator-py");
    const fs::path dir = workflow(base, "flow", plan);

    // a tester's tests against the stubs: pass, published with the kit
    writeAttempt(dir, "test-engine", 1, fixture, plan);
    const GateOutcome tester = gate(dir, "test-engine", 1);
    CHECK(tester.verdict.outcome == Outcome::pass);
    CHECK(has(text(dir / "nodes/test-engine/accepted.json"), "\"kit\":\"py/app@1\""));
    CHECK(acceptedText(dir, "test-engine", "tests/eval_test.py").has_value());
    CHECK(has(text(dir / "nodes/test-engine/pass-1/gate.txt"), "GATE PASS: test-engine attempt 1"));
    CHECK(has(text(tester.verdictFile), "\"role\":\"tests\"") && has(text(tester.verdictFile), "\"schema\":\"verdict-1\""));
    CHECK(!fs::exists(dir / "nodes/test-engine/pass-1/ws/.s0q"));

    // the planted defect fails; the verdict, the failures and the attempt's record say so
    writeAttempt(dir, "dev-engine", 1, fixture, plan, true);
    const GateOutcome bad = gate(dir, "dev-engine", 1);
    CHECK(bad.verdict.outcome == Outcome::fail);
    CHECK(bad.verdict.failed > 0);
    CHECK(has(text(dir / "nodes/dev-engine/pass-1/gate.txt"), "tests failed"));
    CHECK(has(text(dir / "nodes/dev-engine/pass-1/failures.txt"), "FAIL "));
    CHECK(fs::exists(dir / "nodes/dev-engine/pass-1/failure.json"));
    CHECK(has(text(dir / "nodes/dev-engine/pass-1/failure.json"), "\"role\":\"gate\",\"kind\":\"" + std::string{toString(bad.verdict.cls)} + "\""));   // the gate's record names its verdict's class
    CHECK(!fs::exists(dir / "nodes/dev-engine/accepted.json"));

    // identical bytes: the observation is read back; what was left by a killed gate is swept
    put(dir / "nodes/dev-engine/pass-1/ws/.s0q/left", "x");
    put(dir / "nodes/dev-engine/pass-1/ws-pre/left", "x");
    writeAttempt(dir, "dev-engine", 2, fixture, plan, true);
    const GateOutcome again = gate(dir, "dev-engine", 2);
    CHECK(again.reused);
    CHECK(!bad.reused);
    CHECK_EQ(again.verdict.failed, bad.verdict.failed);
    CHECK(!fs::exists(dir / "nodes/dev-engine/pass-1/ws/.s0q"));
    CHECK(!fs::exists(dir / "nodes/dev-engine/pass-1/ws-pre"));

    // A different harness build can change how the same tests are executed.
    const auto previousBuild = sub0platform::getEnvironment("SUB0SQUAD_BUILD_ID");
    sub0platform::setEnvironment("SUB0SQUAD_BUILD_ID", "changed-runner-build");
    const GateOutcome rebuilt = gate(dir, "dev-engine", 2);
    if (previousBuild) sub0platform::setEnvironment("SUB0SQUAD_BUILD_ID", *previousBuild);
    else sub0platform::unsetEnvironment("SUB0SQUAD_BUILD_ID");
    CHECK(!rebuilt.reused);
    CHECK_EQ(rebuilt.verdict.failed, bad.verdict.failed);

    // other bytes: observed again; the good file passes
    writeAttempt(dir, "dev-engine", 3, fixture, plan);
    const GateOutcome good = gate(dir, "dev-engine", 3);
    CHECK(!good.reused);
    CHECK(good.verdict.outcome == Outcome::pass);
    CHECK(acceptedText(dir, "dev-engine", "calc/engine.py").has_value());
    CHECK(!fs::exists(dir / "nodes/dev-engine/pass-3/failure.json"));

    // a test name once accepted must run again
    put(dir / "nodes/dev-engine/suite.txt", "a test that was removed\n");
    GateRequest ratchet{.workflowDir = dir, .itemId = "dev-engine", .attempt = 3, .ratchet = true};
    CHECK(has(runGate(ratchet).verdict.forWorker, "test removed without a decision: a test that was removed"));
    fs::remove(dir / "nodes/dev-engine/suite.txt");

    // scope: a file outside the item's own is left out and the rest judged; a missing one is refused and nothing is run
    writeAttempt(dir, "dev-engine", 4, fixture, plan);
    put(dir / "nodes/dev-engine/pass-4/out/calc/other.py", "x = 1\n");
    const GateOutcome outside = gate(dir, "dev-engine", 4);
    CHECK(outside.verdict.outcome == Outcome::pass);
    CHECK(sub0platform::readFileText(dir / "nodes/dev-engine/pass-4/dropped.txt").contains("calc/other.py") && !fs::exists(dir / "nodes/dev-engine/pass-4/ws/calc/other.py"));
    put(dir / "nodes/dev-engine/pass-5/out/calc/engine.py", "");
    CHECK(gate(dir, "dev-engine", 5).verdict.cls == FailureClass::formatError);

    // a self-check publishes nothing
    std::filesystem::remove(acceptedList(dir, "dev-engine"));
    CHECK(withdrawArtefact(dir, artefact::acceptance, {"dev-engine"}, "test", "to be accepted again").has_value());
    writeAttempt(dir, "dev-engine", 6, fixture, plan);
    CHECK(gate(dir, "dev-engine", 6, false).verdict.outcome == Outcome::pass);
    CHECK(!fs::exists(dir / "nodes/dev-engine/accepted.json"));

    // the commit check: candidate files, nothing written but the scratch workspace, which goes
    const fs::path candidate = base / "candidate";
    put(candidate / "calc/engine.py", "def evaluate(:\n");
    GateRequest check{.workflowDir = dir, .itemId = "dev-engine", .attempt = 7};
    check.candidateDir = candidate;
    const std::vector<Diagnostic> findings = runPrecheck(check);
    CHECK(!findings.empty() && findings.front().cls == FailureClass::compileError);
    CHECK(!fs::exists(dir / "nodes/dev-engine/pass-7/ws-pre"));
    CHECK(!fs::exists(dir / "nodes/dev-engine/pass-7/gate.txt"));
    put(candidate / "calc/engine.py", fixture.file("calc/engine.py", false));
    CHECK(runPrecheck(check).empty());
    put(dir / "nodes/dev-engine/pass-7/out/calc/engine.py", "def evaluate(:\n");
    CHECK(gate(dir, "dev-engine", 7).verdict.cls == FailureClass::compileError);

    // the run keeps inside the gate's budget: code that never ends is a failure within it
    put(dir / "nodes/dev-engine/pass-8/out/calc/engine.py", "def evaluate(expr, degrees=False):\n    while True:\n        pass\n");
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
    fs::remove_all(dir / "nodes/dev-engine/observations");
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
    fs::remove_all(dir / "nodes/dev-engine/observations");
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
    {   // what the plan review found and nobody put right is in the report
        auto desk = FindingDesk::open(dir, "plan");
        CHECK(desk && desk->begin({}).has_value());
        FindingEntry minor;
        minor.by = {"plan-reviewer", {}};
        minor.text = "the card does not say how a long number is cut";
        minor.disposition = Disposition::registered;
        minor.marks = {{MarkKind::fingerprint, "cut"}};
        minor.grounds["card-line/brief"] = {"b", {}};
        minor.grounds["card-line/dev-engine"] = {"c", {}};
        CHECK(desk && desk->raise("r1/raise/cut", minor).has_value());
    }
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(120)), 0);
    CHECK(has(text(dir / "report.md"), "## Verification") && has(text(dir / "report.md"), "## How each item was built"));
    CHECK(has(text(dir / "report.md"), "## Open plan findings") && has(text(dir / "report.md"), "- `dev-engine` (F1, noted): the card does not say how a long number is cut"));
    CHECK(has(text(dir / "deliverables.json"), "all 4 items accepted"));
    CHECK(fs::exists(dir / "product/calc/engine.py"));
    // an enhancement whose whole does not integrate is taken back: what had passed is put back and integrated
    fs::create_directories(dir / "enhancement-base");
    fs::copy_file(acceptedList(dir, "dev-app"), dir / "enhancement-base/dev-app");
    const auto [broken, sound] = *acceptedTexts(dir, "dev-app").begin();
    CHECK(amendAccepted(dir, "dev-app", broken, "raise SystemExit('the improved version is broken')\n", "test").has_value());
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(120)), 0);
    CHECK(acceptedText(dir, "dev-app", broken) == sound && !fs::exists(dir / "enhancement-base"));
    CHECK(std::ranges::none_of(checkRecord(dir), [](const RecordFault& f) { return f.path.contains("nodes/dev-app"); }));   // and its log says so
    // a file that cannot be written into the product fails the integration: it is never delivered without it
    const ProjectTexts engineTests = acceptedTexts(dir, "test-engine");
    CHECK(amendAccepted(dir, "test-engine", "calc/engine.py/x", "a folder where the product has a file\n", "test").has_value());
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(120)), 1);
    CHECK(accept(dir, "test-engine", engineTests, "test").has_value());
    {   // accepted files that cannot be stored leave the version accepted before as it was (a link to nothing is no file, whatever the file system)
        const fs::path dangling = dir / "nodes/dev-app/pass-7/out/calc/half.py";
        fs::create_directories(dangling.parent_path());
        std::error_code linked;
        fs::create_symlink(dir / "no-such-file", dangling, linked);
        if (!linked) {   // Windows without the right to make links
            const ProjectTexts before = acceptedTexts(dir, "dev-app");
            CHECK(!publishAccepted(plan, *plan.find("dev-app"), 7, dir, 1, 0).has_value());
            CHECK(acceptedTexts(dir, "dev-app") == before);
        }
    }
    std::filesystem::remove(acceptedList(dir, "dev-app"));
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
    const Plan plan = fixturePlan("calculator-cpp");
    const fs::path dir = workflow(base, "cpp", plan);
    for (const auto& item : plan.items)
        for (const auto& file : item.files) CHECK(amendAccepted(dir, item.id, file, fixture.file(file, false), "test").has_value());
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(280)), 0);
    CHECK(fs::exists(dir / "capture.txt"));
    CHECK(has(text(dir / "deliverables.json"), "screen-capture"));
    CHECK(has(text(dir / "report.md"), "## The app's screen (capture)"));
}

/// A C++ item is configured once: its attempts share one build of a mirror of their sources, and what the compiler says is still about the attempt.
void keptBuild(const fs::path& base)
{
    const KitFixture& fixture = *findFixture("calculator-cpp");
    const Plan plan = fixturePlan("calculator-cpp");
    const fs::path dir = workflow(base, "kept", plan);
    writeAttempt(dir, "test-engine", 1, fixture, plan);
    CHECK(gate(dir, "test-engine", 1).verdict.outcome == Outcome::pass);
    const std::string file = plan.find("dev-engine")->files.back();
    writeAttempt(dir, "dev-engine", 1, fixture, plan);
    for (const auto& f : plan.find("dev-engine")->files)
        if (f.ends_with(".cpp")) put(dir / "nodes/dev-engine/pass-1/out" / f, "int broken( {\n");
    const GateOutcome broken = gate(dir, "dev-engine", 1);
    CHECK(broken.verdict.cls == FailureClass::compileError);
    writeAttempt(dir, "dev-engine", 2, fixture, plan, true);
    const GateOutcome defect = gate(dir, "dev-engine", 2);
    CHECK(defect.verdict.outcome == Outcome::fail && defect.verdict.failed > 0);
    writeAttempt(dir, "dev-engine", 3, fixture, plan);
    const GateOutcome good = gate(dir, "dev-engine", 3);
    CHECK(good.verdict.outcome == Outcome::pass);
    if (good.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n", good.verdict.forWorker.c_str());
    CHECK(fs::exists(dir / "nodes/dev-engine/ws/build/build.ninja"));
    CHECK(!fs::exists(dir / "nodes/dev-engine/pass-3/ws/build"));
    for (const auto* v : {&broken.verdict, &defect.verdict}) {
        CHECK(!has(v->forWorker, "dev-engine/ws/tree"));
        for (const auto& f : v->findings) CHECK(!has(f.file, "tree/") && !has(f.message, "dev-engine/ws/tree"));
    }
    int configures = 0;
    for (int attempt = 1; attempt <= 3; ++attempt)
        configures += has(text(dir / std::format("store/segments/gate-dev-engine-a{}.ndjson", attempt)), "\"-S\"") ? 1 : 0;
    CHECK_EQ(configures, 1);

    // The recorded run is judged again from what the store kept, as the gate judged it, and again by running the kept workspaces.
    ReplayOptions options;
    options.dirs = {dir};
    for (const bool observe : {false, true}) {
        options.observe = observe;
        const ReplayReport replayed = replayRuns(options);
        CHECK_EQ(replayed.rows.size(), std::size_t{4});
        CHECK_EQ(replayed.rules.size(), std::size_t{1});
        for (const ReplayRow& row : replayed.rows) {
            CHECK(row.judged);
            if (!row.judged) { std::fprintf(stderr, "%s %d: %s\n", row.item.c_str(), row.attempt, row.note.c_str()); continue; }
            for (const Verdict& v : row.verdicts) CHECK_EQ(v.outcome == Outcome::pass, row.recordedPass);
            if (row.role == Role::tests) CHECK(row.developerAccepted && !row.revised && !row.passesOnStub);
            CHECK(!observe || row.ms > 0);
        }
        CHECK(has(replayText(replayed), "| intent | 1 | 1 | 0 | 0 |"));
        CHECK(has(replayJson(replayed), "\"schema\":\"replay-1\""));
    }
    CHECK_EQ(runKitReplay({dir.string(), "--rules", "no-such-rule"}), 2);
}

/// A tester's run is against stubs: a wait gives up after a second however long it asked, so a suite against stubs is judged quickly. A developer's
/// waits are its own.
void stubRun(const fs::path& base)
{
    const std::string json = R"J({"schema":"plan-4","task":"a page that says ready","kit":"web/app@1","project":"ready",
"items":[{"id":"test-ready","title":"tests","goal":"test ready","files":["tests/ready.test.mjs"],"deps":[],"complexity":1,
  "gate":{"minTests":1,"tests":["tests/ready.test.mjs"]}},
 {"id":"dev-ready","title":"code","goal":"write ready","files":["src/ready.js"],"deps":["test-ready"],"complexity":1,
  "gate":{"minTests":1,"tests":["tests/ready.test.mjs"]}}],
"scaffold":[{"path":"src/ready.js","content":"export function ready() {}\n"}]})J";
    const auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    if (!plan || !findRunner("node-test")->probe(builtinKit("web/app@1")).empty()) return;   // no node or Chrome: the missing-tool cases cover it
    const fs::path dir = workflow(base, "stub-run", *plan);
    put(dir / "nodes/test-ready/pass-1/out/tests/ready.test.mjs",
        "import test from 'node:test';\nimport assert from 'node:assert/strict';\nimport { openPage } from './helpers/browser.mjs';\n"
        "test('says ready', async () => {\n"
        "  const page = await openPage({ html: '<script type=\"module\">import { ready } from \"/src/ready.js\"; ready();</script>' });\n"
        "  const asked = Date.now();\n"
        "  try { await page.waitFor(() => document.title === 'ready', { timeout: 20000 }); }\n"
        "  catch (e) { e.message += ' [waited ' + (Date.now() - asked) + ' ms]'; throw e; }\n"
        "  finally { await page.close(); }\n});\n");
    const GateOutcome tester = gate(dir, "test-ready", 1);
    CHECK(tester.verdict.outcome == Outcome::pass);
    const std::string seen = text(dir / "nodes/test-ready/pass-1/observation.json");
    CHECK(has(seen, "not true within 1000 ms"));
    // What is measured is the wait itself, from the test's own clock: a browser that is slow to start (a cold runner) does not count toward it. The
    // wait must have ended near the second the gate allows, long before the 20 s the test asked for.
    const std::size_t at = seen.find("[waited ");
    CHECK(at != std::string::npos);
    if (at != std::string::npos) {
        const long waited = std::atol(seen.c_str() + at + 8);
        CHECK(waited >= 900);
        CHECK(waited < 10000);
    }
    // The developer's run keeps what the test asked for: what arrives after a second is still waited for.
    put(dir / "nodes/dev-ready/pass-1/out/src/ready.js", "export function ready() { setTimeout(() => { document.title = 'ready'; }, 1500); }\n");
    const GateOutcome developer = gate(dir, "dev-ready", 1);
    CHECK(developer.verdict.outcome == Outcome::pass);
    if (developer.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n", developer.verdict.forWorker.c_str());
}

/// An item judged on a page that another item writes, and that its build does not include, is told that the page was the scaffold's stub, whatever has been
/// accepted since (calc-haiku-full-6).
void servedStub(const fs::path& base)
{
    const std::string json = R"J({"schema":"plan-4","task":"a page","kit":"web/app@1","project":"page",
"given":[{"path":"tests/view.test.mjs","content":"import test from 'node:test';\nimport { openPage } from './helpers/browser.mjs';\ntest('shows', async () => {\n  const page = await openPage();\n  try { await page.waitFor(() => document.querySelector('#out').textContent === '1', { timeout: 300 }); } finally { await page.close(); }\n});\n"}],
"items":[{"id":"dev-view","title":"code","goal":"write view","files":["src/view.js"],"deps":[],"complexity":1,"gate":{"minTests":1,"tests":["tests/view.test.mjs"]}},
 {"id":"dev-page","title":"page","goal":"write the page","files":["index.html"],"deps":["dev-view"],"complexity":1,"gate":{"minTests":1,"tests":["tests/view.test.mjs"]}}],
"scaffold":[{"path":"src/view.js","content":"export function view() {}\n"},{"path":"index.html","content":"<!doctype html><title>stub</title><p>nothing yet</p>"}]})J";
    const auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    if (!plan || !findRunner("node-test")->probe(builtinKit("web/app@1")).empty()) return;
    const fs::path dir = workflow(base, "served-stub", *plan);
    CHECK(accept(dir, "dev-page", {{"index.html", "<!doctype html><title>x</title><p id=\"out\">1</p>"}}, "dev-page").has_value());
    put(dir / "nodes/dev-view/pass-1/out/src/view.js", "export function view() { return 1; }\n");
    const std::string told = gate(dir, "dev-view", 1).verdict.forWorker;
    CHECK(has(told, "the page: /index.html; page errors: none") && has(told, "#out is not on the page"));
    CHECK(has(told, "The index.html these tests were served is still the scaffold's stub") && has(told, "'dev-page' writes it"));
    if (!has(told, "still the scaffold's stub")) std::fprintf(stderr, "%s\n", told.c_str());
    CHECK(has(told, "the test 'shows' opens index.html (written by 'dev-page')") && has(told, "no attempt is charged"));
    CHECK(has(text(dir / "nodes/dev-view/pass-1/verdict.json"), "\"class\":\"outside_reach\""));
}

/// The one-file copy is there before the item's tests run (calc-haiku-full-18: a test of it failed sixteen passes, only integration built it).
void oneFileCopy(const fs::path& base)
{
    const std::string json = R"J({"schema":"plan-4","task":"a page","kit":"web/app@1","project":"page",
"given":[{"path":"tests/view.test.mjs","content":"import test from 'node:test';\nimport { openPage } from './helpers/browser.mjs';\ntest('the copy shows 1', async () => {\n  const page = await openPage({ path: '/standalone.html' });\n  try { await page.waitFor(() => document.querySelector('#out')?.textContent === '1', { timeout: 3000 }); } finally { await page.close(); }\n});\n"}],
"items":[{"id":"dev-page","title":"page","goal":"write the page","files":["index.html"],"deps":[],"complexity":1,"gate":{"minTests":1,"tests":["tests/view.test.mjs"]}}],
"scaffold":[{"path":"index.html","content":"<!doctype html><title>stub</title><p>nothing yet</p>"}]})J";
    const auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    if (!plan || !findRunner("node-test")->probe(builtinKit("web/app@1")).empty()) return;
    const fs::path dir = workflow(base, "one-file", *plan);
    put(dir / "nodes/dev-page/pass-1/out/index.html", "<!doctype html><title>x</title><input id=a type=number><p id=out>1</p>");
    const GateOutcome met = gate(dir, "dev-page", 1);
    CHECK(met.verdict.outcome == Outcome::pass);
    if (met.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n", met.verdict.forWorker.c_str());
}

/// A scaffold that cannot be built is no item's fault, whoever meets it (calc-haiku-qt-2: a scaffold source included a header no one supplies). What an item's
/// own work breaks in another's file is that item's.
void brokenScaffold(const fs::path& base)
{
    const KitFixture& fixture = *findFixture("calculator-cpp");
    const std::string panel = "src/panel.cpp", header = "include/calc/calc.hpp";
    Plan plan = fixturePlan("calculator-cpp");
    for (const auto& [path, content] : fixture.stubs) plan.scaffold.push_back({path, content});
    for (WorkItem& item : plan.items) {
        if (item.id == "dev-app") item.files.push_back(panel);
        if (item.id == "dev-engine") item.files.push_back(header);
    }
    plan.scaffold.push_back({panel, "#include \"nobody.hpp\"\n"});
    const fs::path dir = workflow(base, "broken-scaffold", plan);
    writeAttempt(dir, "test-engine", 1, fixture, plan);
    const GateOutcome met = gate(dir, "test-engine", 1);
    const auto& outside = met.verdict.outside;
    CHECK(met.verdict.cls == FailureClass::outsideReach && outside && outside->shared && outside->files == std::vector<std::string>{panel});
    CHECK(outside && outside->writers == std::vector<std::string>{"dev-app"} && outside->uses.empty());
    CHECK(has(met.verdict.forWorker, "nobody.hpp"));
    if (!outside) std::fprintf(stderr, "%s\n", met.verdict.forWorker.c_str());
    CHECK(!fs::exists(dir / "nodes/test-engine/pass-1" / kWithoutWorkspace));

    // A scaffold source that includes the item's header: a name missing there is the item's to supply, and another item is told who may mend it.
    plan.scaffold.back().content = "#include \"calc/calc.hpp\"\nint needed() { return calc::suppliedByTheEngine(); }\n";
    const fs::path other = workflow(base, "missing-name", plan);
    writeAttempt(other, "test-engine", 1, fixture, plan);
    const auto waits = gate(other, "test-engine", 1).verdict.outside;
    CHECK(waits && waits->uses == std::vector<std::string>{"dev-engine"});
    CHECK(accept(other, "test-engine", {{"tests/eval.test.cpp", fixture.file("tests/eval.test.cpp", false)}}, "test-engine").has_value());
    put(other / "nodes/dev-engine/pass-1/out/src/calc.cpp", fixture.file("src/calc.cpp", false));
    put(other / "nodes/dev-engine/pass-1/out" / header, fixture.stubs.at(header));
    const Verdict owned = gate(other, "dev-engine", 1).verdict;
    CHECK(owned.outcome == Outcome::fail && !owned.outside && has(owned.forWorker, "suppliedByTheEngine"));
}

/// A test that fails only because of what an earlier one left behind is said to pass on its own, so that neither the developer nor the tester takes it for
/// wrong code (calc-12: every test after the first typed into whatever still had the focus). One that fails on its own too is not marked.
void leftovers(const fs::path& base)
{
    const std::string json = R"J({"schema":"plan-4","task":"double a number","kit":"web/app@1","project":"double",
"items":[{"id":"test-double","title":"tests","goal":"test double","files":["tests/double.test.mjs"],"deps":[],"complexity":1,
  "gate":{"minTests":1,"tests":["tests/double.test.mjs"]}},
 {"id":"dev-double","title":"code","goal":"write double","files":["src/double.js"],"deps":["test-double"],"complexity":1,
  "gate":{"minTests":1,"tests":["tests/double.test.mjs"]}}],
"scaffold":[{"path":"src/double.js","content":"export function double() {}\n"}]})J";
    const auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    if (!plan || !findRunner("node-test")->probe(builtinKit("web/app@1")).empty()) return;   // no node or Chrome: the missing-tool cases cover it
    const fs::path dir = workflow(base, "leftovers", *plan);
    (void)amendAccepted(dir, "test-double", "tests/double.test.mjs",
        "import test from 'node:test';\nimport assert from 'node:assert/strict';\nimport { double } from '../src/double.js';\nlet used = 0;\n"
        "test('doubles one', () => { used++; assert.equal(double(1), 2); });\n"
        "test('starts unused (with [brackets])', () => assert.equal(used, 0));\n"
        "test('doubles two wrongly', () => assert.equal(double(2), 5));\n", "test");
    put(dir / "nodes/dev-double/pass-1/out/src/double.js", "export function double(n) { return n * 2; }\n");
    const std::string said = gate(dir, "dev-double", 1).verdict.forWorker;
    const auto lineOf = [&](std::string_view test) {
        const std::size_t at = said.find(test);
        return at == std::string::npos ? std::string{} : said.substr(at, said.find("\nFAIL", at) - at);
    };
    CHECK(has(lineOf("starts unused"), "run on its own this test PASSES"));
    CHECK(!has(lineOf("doubles two wrongly"), "run on its own"));
    // Round 8: the replay of the recorded gate judges the run that was judged, not the isolated runs merged into it.
    const ReplayReport replayed = replayRuns({.dirs = {dir}, .rules = {}});
    const auto row = std::ranges::find(replayed.rows, "dev-double", &ReplayRow::item);
    CHECK(row != replayed.rows.end() && row->judged && row->verdicts.size() == 1 && row->verdicts.front().tests == 3 && row->verdicts.front().failed == 2);
}

/// The engine: the gate job it starts, and what it does with a gate that could not judge.
void engine()
{
    Sim s;
    s.rawGates = true;
    WorkflowSpec spec;
    spec.task = "t";
    spec.sandboxDir = "/sb";
    spec.kits = {{"web/app@1", "abc"}};
    const auto back = WorkflowSpec::fromJson(spec.toJson());
    CHECK(back && back->kits == spec.kits);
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

// A kit that is only data: a user kits directory, no fixture and no C++. It is planned, checked, gated and integrated like any other.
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

    const std::string json = R"J({"schema":"plan-4","task":"an ES module library that doubles","kit":"js/module@1","project":"double",
"items":[{"id":"test-double","title":"tests","goal":"test double","files":["tests/double.test.mjs"],"deps":[],"complexity":1,
  "card":{"context":"c","contract":"double(n) returns 2n","acceptance":["fails on the stub"],"include":[],"notes":[],"examples":["double(1) = 2","double(2) = 4","double(0) = 0"]},
  "gate":{"minTests":3,"tests":["tests/double.test.mjs"]}},
 {"id":"dev-double","title":"code","goal":"write double","files":["src/double.js"],"deps":["test-double"],"complexity":1,
  "card":{"context":"c","contract":"double(n) returns 2n","acceptance":["tests pass"],"include":["tests/double.test.mjs"],"notes":[],"examples":["double(1) = 2","double(2) = 4","double(0) = 0"]},
  "gate":{"minTests":3,"tests":["tests/double.test.mjs"]}}],
"scaffold":[{"path":"src/double.js","content":"export function double(n) { return NaN; }\n"}]})J";
    auto plan = Plan::fromJson(json);
    CHECK(plan.has_value());
    if (!plan) { std::fprintf(stderr, "%s\n", plan.error().c_str()); return; }
    CHECK_EQ(plan->kit, "js/module@1");
    CHECK(plan->validateKits(*kits).has_value());
    const KitManifest* kit = kits->find("js/module@1");
    CHECK(mendPlan(*plan, kit).empty());
    CHECK(checkPlan(*plan, kit).empty());
    CHECK(checkPlanScaffold(*kit, *plan).empty());
    CHECK_EQ(triage("write an es module library", *kits).projectType, "js/module@1");

    const fs::path dir = base / "data-only";
    fs::create_directories(dir);
    CHECK(snapshotKits(*kits, dir).has_value());
    recorded::put(dir / "plan.json", plan->toJson());
    put(dir / "nodes/test-double/pass-1/out/tests/double.test.mjs",
        "import test from 'node:test';\nimport assert from 'node:assert/strict';\nimport { double } from '../src/double.js';\n"
        "test('one', () => assert.equal(double(1), 2));\ntest('two', () => assert.equal(double(2), 4));\ntest('zero', () => assert.equal(double(0), 0));\n");
    const GateOutcome tester = gate(dir, "test-double", 1);
    CHECK_EQ(static_cast<int>(tester.verdict.outcome), static_cast<int>(Outcome::pass));
    put(dir / "nodes/dev-double/pass-1/out/src/double.js", "export function double(n) { return n * 2; }\n");
    const GateOutcome developer = gate(dir, "dev-double", 1);
    CHECK_EQ(static_cast<int>(developer.verdict.outcome), static_cast<int>(Outcome::pass));
    if (developer.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n%s\n", tester.verdict.forWorker.c_str(), developer.verdict.forWorker.c_str());
    CHECK_EQ(runIntegrate(dir, std::chrono::seconds(100)), 0);
    CHECK(has(text(dir / "report.md"), "3 tests passed over the merged project."));
    CHECK(!has(text(dir / "deliverables.json"), "web-page") && !fs::exists(dir / "product" / "index.html"));
}


/// The tester suites of every scripted fixture under the test-intent rule (docs/architecture/loop-core.md section 5.7): each is gated once, and the recorded run is
/// judged again. A fixture test that rightly passes on the stub says so (`intent: guard: <reason>`), so the rule accepts every suite; a tests node's own run against the
/// stubs is its baseline, so no second run is made.
void fixtureSuites(const fs::path& base)
{
    ReplayOptions options;
    std::size_t suites = 0;
    for (const KitFixture& fixture : builtinFixtures()) {
        const Plan plan = fixturePlan(fixture.name.c_str());
        const KitManifest& kit = builtinKit(fixture.kit.str());
        const IRunner* runner = findRunner(kit.runner);
        if (!runner || !runner->probe(kit).empty()) continue;   // no tool for this kit on this host: the missing-tool cases cover it
        const std::string name = "suites-" + fixture.name;
        const fs::path dir = workflow(base, name.c_str(), plan);
        options.dirs.push_back(dir);
        for (const WorkItem& item : plan.items) {
            if (workOf(item) != Work::tests) continue;
            ++suites;
            writeAttempt(dir, item.id, 1, fixture, plan);
            GateRequest req{.workflowDir = dir, .itemId = item.id, .attempt = 1};
            const GateOutcome out = runGate(req);
            CHECK(out.verdict.outcome == Outcome::pass);
            if (out.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s attempt 1 under intent:\n%s", item.id.c_str(), out.verdict.forWorker.c_str());
            CHECK(has(text(out.verdictFile), "\"rules\":\"intent;"));
            CHECK(!has(text(dir / "nodes" / item.id / "pass-1/observation.json"), "\"baseline\""));
        }
    }
    const ReplayReport replayed = replayRuns(options);
    CHECK_EQ(replayed.rows.size(), suites);
    for (const ReplayRow& row : replayed.rows) {
        CHECK(row.judged && row.verdicts.size() == 1);
        if (row.judged && row.verdicts.size() == 1) CHECK(row.verdicts[0].outcome == Outcome::pass);
    }
}

/// A flexible division preserves the coordinator's gate, reuses one real accepted test and lets another child own and run its tests.
void flexibleDivisionGate(const fs::path& base)
{
    const auto kit = builtinKit("py/app@1");
    if (!findRunner("unittest")->probe(kit).empty()) return;
    const auto g = [](const char* file) { GateSpec gate; gate.tests = {file}; gate.minTests = 1; return gate; };
    const std::string doubleTest = "import unittest\nfrom calc.double import double\nclass DoubleTests(unittest.TestCase):\n    def test_double(self):\n        self.assertEqual(double(2), 4)\n";
    const std::string tripleTest = "import unittest\nfrom calc.triple import triple\nclass TripleTests(unittest.TestCase):\n    def test_triple(self):\n        self.assertEqual(triple(2), 6)\n";
    const std::string wholeTest = "import unittest\nfrom calc.double import double\nfrom calc.triple import triple\nclass WholeTests(unittest.TestCase):\n    # covers: a1\n    def test_whole(self):\n        self.assertEqual(double(2) + triple(2), 10)\n";
    Plan plan; plan.task = "double and triple"; plan.kit = "py/app@1";
    WorkItem spec; spec.id = "spec"; spec.files = {"tests/double_test.py"}; spec.gate = g("tests/double_test.py");
    WorkItem parent; parent.id = "engine"; parent.files = {"calc/double.py", "calc/triple.py"}; parent.deps = {"spec"}; parent.gate = g("tests/whole_test.py");
    parent.card.contract = "double and triple an integer"; parent.card.acceptance = {"double(2) + triple(2) = 10"}; parent.rev = 2;
    parent.constraints = {"Python standard library only"}; parent.budget.passes = 4;
    plan.items = {spec, parent};
    plan.scaffold = {{"calc/double.py", "def double(n):\n    return None\n"}, {"calc/triple.py", "def triple(n):\n    return None\n"}};
    plan.given = {{"tests/whole_test.py", wholeTest}};
    const fs::path dir = workflow(base, "flexible-division", plan);
    put(dir / "nodes/spec/pass-1/out/tests/double_test.py", doubleTest);
    const auto specGate = gate(dir, "spec", 1);
    CHECK(specGate.verdict.outcome == Outcome::pass);
    if (specGate.verdict.outcome != Outcome::pass) { std::fprintf(stderr, "%s\n", specGate.verdict.forWorker.c_str()); return; }
    const auto evidence = divisionTestEvidence(plan, "engine", dir);
    CHECK(evidence && evidence->contains("tests/double_test.py") && evidence->contains("spec contract 1 pass 1"));
    if (!evidence) return;
    Plan fragment; fragment.task = plan.task; fragment.kit = plan.kit;
    WorkItem a; a.id = "double"; a.files = {"calc/double.py"}; a.gate = g("tests/double_test.py"); a.card.include = a.gate.tests;
    WorkItem b; b.id = "triple"; b.files = {"calc/triple.py", "tests/triple_test.py"}; b.gate = g("tests/triple_test.py");
    fragment.items = {a, b};
    const std::set<std::string> acceptedOwners{"spec"};
    const auto merge = [&](const Plan& proposed, const std::set<std::string>& owners = std::set<std::string>{"spec"}) {
        return amendFlexibleDivision(plan, "engine", proposed, dir, *evidence, &owners);
    };
    const auto merged = merge(fragment);
    CHECK(merged.has_value());
    if (!merged) { std::fprintf(stderr, "%s\n", merged.error().c_str()); return; }
    const auto* co = merged->find("engine");
    CHECK(co && workOf(*co) == Work::compose && co->gate.tests == parent.gate.tests && co->rev == 2 && co->constraints == parent.constraints && co->card.acceptance == parent.card.acceptance && co->budget.passes == 4);
    CHECK(merged->find("engine.double") && merged->dependencyClosure("engine.double").contains("spec"));
    const auto inherited = constraintsOf(*merged, "engine.triple");
    CHECK(std::ranges::find(inherited, "Python standard library only") != inherited.end());
    CHECK(merged->find("engine.triple") && workOf(*merged->find("engine.triple")) == Work::mixed);
    CHECK(!merge(fragment, {}).has_value());
    Plan invalid = fragment; invalid.items.front().gate = g("tests/missing_test.py"); invalid.items.front().card.include = invalid.items.front().gate.tests;
    CHECK(!merge(invalid).has_value());
    invalid = fragment; invalid.items.front().gate = parent.gate; invalid.items.front().card.include = parent.gate.tests;
    CHECK(!merge(invalid).has_value());
    invalid = fragment; invalid.items.front().kit = "web/app@1";
    CHECK(!merge(invalid).has_value());
    invalid = fragment; invalid.items.front().files.push_back("tests/double_test.py");
    CHECK(!merge(invalid).has_value());
    CHECK(amendAccepted(dir, "spec", "tests/double_test.py", doubleTest + "# changed after review\n", "test").has_value());
    CHECK(!merge(fragment).has_value());
    CHECK(amendAccepted(dir, "spec", "tests/double_test.py", doubleTest, "test").has_value());
    Plan revised = plan; revised.items.front().rev = 2;
    CHECK(!amendFlexibleDivision(revised, "engine", fragment, dir, *evidence, &acceptedOwners).has_value());
    CHECK(!amendFlexibleDivision(plan, "engine", fragment, dir, "{}", &acceptedOwners).has_value());
    // A separately delegated sibling test is also a valid choice, only when the code part waits for it.
    Plan delegated = fragment;
    delegated.items.back().files = {"calc/triple.py"}; delegated.items.back().card.include = {"tests/triple_test.py"};
    WorkItem tester; tester.id = "triple-tests"; tester.files = {"tests/triple_test.py"}; tester.gate = g("tests/triple_test.py");
    delegated.items.push_back(tester);
    CHECK(!merge(delegated).has_value());
    delegated.items[1].deps = {"triple-tests"};
    CHECK(merge(delegated).has_value());
    recorded::put(dir / "plan.json", merged->toJson());
    put(dir / "nodes/engine.double/pass-1/out/calc/double.py", "def double(n):\n    return n * 2\n");
    put(dir / "nodes/engine.triple/pass-1/out/calc/triple.py", "def triple(n):\n    return n * 3\n");
    put(dir / "nodes/engine.triple/pass-1/out/tests/triple_test.py", tripleTest);
    const auto first = gate(dir, "engine.double", 1), second = gate(dir, "engine.triple", 1);
    CHECK(first.verdict.outcome == Outcome::pass && second.verdict.outcome == Outcome::pass);
    if (first.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n", first.verdict.forWorker.c_str());
    if (second.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n", second.verdict.forWorker.c_str());
    const auto integrated = gate(dir, "engine", 1);
    CHECK(integrated.verdict.outcome == Outcome::pass);
    if (integrated.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s\n", integrated.verdict.forWorker.c_str());
    CHECK_EQ(acceptedText(dir, "spec", "tests/double_test.py").value_or(""), doubleTest);
}

/// A test that relies on something a supplied file does not provide is refused when it is written (calc-haiku-1 required `serve.serveStatic`): no
/// program can make it pass, since the supplied files are read only. What the files do provide is no business of the rule.
void unsuppliedGate(const fs::path& base)
{
    const auto plan = Plan::fromJson(R"J({"schema":"plan-4","task":"a doubling app","kit":"py/app@1","project":"double",
"items":[{"id":"spec","title":"tests","goal":"test the app","files":["tests/app_test.py"],"deps":[],"complexity":1,
  "card":{"context":"c","contract":"python -m calc 2 prints 4","acceptance":["it doubles"],"include":[],"notes":[],"examples":["2 -> 4"]},
  "gate":{"minTests":1,"tests":["tests/app_test.py"]},"rev":1}],
"scaffold":[{"path":"calc/__init__.py","content":"\n"},{"path":"calc/__main__.py","content":"import sys\nprint('not implemented')\nsys.exit(2)\n"}]})J");
    CHECK(plan.has_value());
    if (!plan) { std::fprintf(stderr, "%s\n", plan.error().c_str()); return; }
    if (!findRunner("unittest")->probe(builtinKit("py/app@1")).empty()) return;
    const fs::path dir = workflow(base, "unsupplied-gate", *plan);
    const std::string test = "import unittest\n\nfrom helpers.cli import run, run_app\n\n\nclass AppTests(unittest.TestCase):\n"
                             "    def test_doubles(self):\n        self.assertEqual(run_app('2'), ('4\\n', 0))\n";
    put(dir / "nodes/spec/pass-1/out/tests/app_test.py", test);
    const GateOutcome refused = runGate(GateRequest{.workflowDir = dir, .itemId = "spec", .attempt = 1, .publish = true});
    CHECK(refused.verdict.outcome == Outcome::fail && refused.verdict.cls == FailureClass::intentMismatch);
    CHECK(has(refused.verdict.forWorker, "`run_app` of tests/helpers/cli.py, which provides only: package, run"));
    CHECK(has(refused.verdict.forWorker, "raise a CONCERN"));
    if (!has(refused.verdict.forWorker, "run_app")) std::fprintf(stderr, "%s\n", refused.verdict.forWorker.c_str());
    // The refusal names its line and rule, and is kept for the next attempt to compare with.
    CHECK(has(refused.verdict.forWorker, "line 3: from helpers.cli import run, run_app") && has(refused.verdict.forWorker, "(rule supplied-uses)"));
    CHECK(has(refused.verdict.forWorker, "CONCERN of kind wrong that names the rule"));
    CHECK(refusedPassFromJson(text(dir / "nodes/spec/pass-1/refusals.json")).has_value());

    // The worker sends the same file again: its own repeat, charged to it as before.
    put(dir / "nodes/spec/pass-2/out/tests/app_test.py", test);
    const GateOutcome resent = runGate(GateRequest{.workflowDir = dir, .itemId = "spec", .attempt = 2, .publish = true});
    CHECK(resent.verdict.cls == FailureClass::intentMismatch && !resent.verdict.onTrial);
    // Changed work refused for the same thing, the rule undisputed: the worker's, as a weak model repeating one mistake is. It was told how to dispute.
    const std::string more = test + "\n    def test_doubles_zero(self):\n        self.assertEqual(run_app('0'), ('0\\n', 0))\n";
    put(dir / "nodes/spec/pass-3/out/tests/app_test.py", more);
    const GateOutcome undisputed = runGate(GateRequest{.workflowDir = dir, .itemId = "spec", .attempt = 3, .publish = true});
    CHECK(undisputed.verdict.cls == FailureClass::intentMismatch && !undisputed.verdict.onTrial && has(undisputed.verdict.forWorker, "CONCERN of kind wrong"));
    // The worker disputes the rule by name, and changed work is refused for the same thing again (calc-haiku-4: `page.js`, nine times): the rule is on trial.
    // The refusal stands, and the verdict names the rule and the earlier attempts of the run, to be voided only if the owner finds the rule wrong.
    const std::string dispute = "## CONCERN: wrong  (spec, turn 1)\n\nWhere: the gate's rule supplied-uses.\nWhy: it misreads my import.\n";
    put(dir / "nodes/spec/pass-4/out/tests/app_test.py", more + "\n    def test_doubles_one(self):\n        self.assertEqual(run_app('1'), ('2\\n', 0))\n");
    recorded::put(dir / "nodes/spec/pass-4/concerns.md", dispute);
    const GateOutcome suspect = runGate(GateRequest{.workflowDir = dir, .itemId = "spec", .attempt = 4, .publish = true});
    CHECK(suspect.verdict.outcome == Outcome::fail && suspect.verdict.cls == FailureClass::intentMismatch);
    CHECK(suspect.verdict.onTrial == (RuleOnTrial{"supplied-uses", {2, 3}}));   // attempt 2 resent attempt 1's file: the run of changed work starts there
    CHECK(has(suspect.verdict.forWorker, "the owner judges the rule") && has(suspect.verdict.forWorker, "line 3: from helpers.cli import run, run_app"));
    CHECK(has(text(suspect.verdictFile), R"("onTrial":{"rule":"supplied-uses","attempts":[2,3]})"));
    const auto back = verdictFromJson(text(suspect.verdictFile));
    CHECK(back && back->onTrial == suspect.verdict.onTrial);
    if (!suspect.verdict.onTrial) std::fprintf(stderr, "%s\n", suspect.verdict.forWorker.c_str());
    // A dispute alone puts nothing on trial: a refusal for something else is a new refusal, however the worker argues.
    put(dir / "nodes/spec/pass-5/out/tests/app_test.py", "import unittest\n\nfrom helpers.cli import run, runner\n");
    recorded::put(dir / "nodes/spec/pass-5/concerns.md", dispute);
    const GateOutcome other = runGate(GateRequest{.workflowDir = dir, .itemId = "spec", .attempt = 5, .publish = true});
    CHECK(other.verdict.cls == FailureClass::intentMismatch && !other.verdict.onTrial);
}

/// The record a suspect refusal is found in (refusal.hpp), on calc-haiku-4's test-app-page as the supplied-file rule refused it before row 213: `page.js` in
/// passes 1, 3, 5, 6, 8 and 9 of a test that changed every time (passes 2, 4 and 7 were the planner's answers and a new card: no gate ran).
void suspectRefusals()
{
    const auto pass = [](int attempt, std::string files, std::vector<std::string> matches, std::vector<std::string> disputed = {}) {
        RefusedPass p;
        p.attempt = attempt;
        p.filesId = std::move(files);
        for (auto& m : matches) p.refusals.push_back({"supplied-uses", "tests/app-page.test.mjs", 111, std::move(m), "// does not depend on app-page.js", "reads"});
        p.disputed = std::move(disputed);
        return p;
    };
    const std::vector<RefusedPass> before{pass(1, "33a6", {"page.js"})};
    const std::vector<std::string> ruled{"supplied-uses"};
    const auto third = suspectRefusal(pass(3, "4ede", {"page.async", "page.js"}, ruled), before);
    CHECK(third && third->refusal.match == "page.js" && third->attempts == (std::vector<int>{1, 3}));   // on trial at pass 3, not 9
    CHECK(!suspectRefusal(pass(3, "4ede", {"page.js"}), before));                  // undisputed: the worker's repeat, as a weak model's is
    CHECK(!suspectRefusal(pass(3, "33a6", {"page.js"}, ruled), before));           // the same file sent again: the worker's repeat
    CHECK(!suspectRefusal(pass(3, "4ede", {"page.async"}, ruled), before));        // a different reading is a different refusal, disputed or not
    CHECK(!suspectRefusal(pass(3, "4ede", {"page.js"}, {"page-copy"}), before));   // a dispute of another rule
    const auto fromTwo = suspectRefusal(pass(3, "4ede", {"page.js"}, ruled), {pass(1, "33a6", {}), pass(2, "aaaa", {"page.js"})});
    CHECK(fromTwo && fromTwo->attempts == (std::vector<int>{2, 3}));
    CHECK(!suspectRefusal(pass(3, "4ede", {"page.js"}, ruled), {pass(1, "33a6", {"page.js"}), pass(2, "aaaa", {})}));   // a pass it accepted ends the run
    const RuleOnTrial trial{"supplied-uses", {1, 2}};
    CHECK(ruleOnTrialFromJson(toJson(trial)) == trial && !ruleOnTrialFromJson(R"({"rule":"x","attempts":[],"extra":1})"));
    // The record survives the file it is kept in, and refuses a field nobody reads.
    const RefusedPass kept = pass(5, "4a81", {"page.js"}, {"supplied-uses"});
    const auto back = refusedPassFromJson(toJson(kept));
    CHECK(back && back->attempt == 5 && back->filesId == "4a81" && back->refusals == kept.refusals && back->disputed == kept.disputed);
    CHECK(!refusedPassFromJson(R"({"schema":"refusals-1","attempt":1,"filesId":"x","refusals":[],"disputed":[],"extra":1})"));
    // Only a concern that says the rule is wrong, and names it as a word, disputes it.
    CHECK(disputes("## CONCERN: wrong  (t, turn 1)\n\nThe rule `supplied-uses` misreads a comment.\n", "supplied-uses"));
    CHECK(!disputes("## CONCERN: underspecified  (t, turn 1)\n\nrule supplied-uses\n", "supplied-uses"));
    CHECK(!disputes("## CONCERN: wrong  (t, turn 1)\n\nrule supplied-uses-x\n", "supplied-uses"));
}

/// The engine on a rule put on trial: it asks the owner at once (the rule says the same on every run) and quotes the refusal. Until the owner finds the rule
/// wrong every attempt stays charged; `uphold` lets the ladder go on and puts the rule on trial for the node no more; `retry` judges the attempt again and
/// voids the attempts the rule refused.
void suspectEngine(const fs::path& base)
{
    const auto onTrial = [](const char* attempts) {
        return std::format(R"({{"code":1,"result":{{"testsRan":false,"verdict":{{"outcome":"fail","class":"intent_mismatch","tests":0,"failed":0,"onTrial":{{"rule":"supplied-uses","attempts":[{}]}}}}}}}})", attempts);
    };
    const auto only = [&](const std::vector<std::string>& started) {
        CHECK_EQ(started.size(), std::size_t{1});
        return started.empty() ? std::string{} : started.front();
    };
    const auto trials = [](Sim& s) {
        std::vector<RequestRecord> asked;
        for (const auto& r : s.wfs.find("w-000001")->requests)
            if (r.kind == "blocker" && r.from == "harness") asked.push_back(r);
        return asked;
    };
    // Attempt 1 refused, attempt 2 refused for the same thing after the worker disputed the rule: on trial.
    const auto toTrial = [&](Sim& s, const fs::path& sandbox) {
        s.rawGates = true;
        WorkflowSpec spec;
        spec.task = "t";
        spec.sandboxDir = sandbox.string();
        s.feed("workflowSubmitted", wfbody::submitted("w-000001", spec));
        s.feed("workflowPlanned", wfbody::planned("w-000001", onePlan()));
        s.finishJob(only(s.run(s.step())), JobState::succeeded);
        s.finishJob(only(s.run(s.step())), JobState::failed, R"({"code":1,"result":{"testsRan":false,"verdict":{"outcome":"fail","class":"intent_mismatch","tests":0,"failed":0}}})");
        const std::string second = only(s.run(s.step()));
        CHECK(s.job(second) && s.job(second)->spec.role == "agent" && s.job(second)->spec.attempt == 2u);
        s.finishJob(second, JobState::succeeded);
        const std::string gate = only(s.run(s.step()));
        recorded::put(sandbox / "nodes/a/pass-2/gate.txt", "GATE FAIL: tests/app_test.py relies on `run_app`\n  line 3: x\n  (rule supplied-uses)\n");
        s.finishJob(gate, JobState::failed, onTrial("1"));
        CHECK(s.run(s.step()).empty());   // no second gate run, no decision: asked at once
        CHECK(s.run(s.step()).empty());   // and held until answered
        const auto asked = trials(s);
        CHECK(asked.size() == 1 && asked[0].blocking && has(asked[0].title, "Rule supplied-uses") && has(asked[0].detail, "line 3: x"));
        CHECK(asked.size() == 1 && std::ranges::find(asked[0].options, "uphold") != asked[0].options.end());
        CHECK(s.wfs.find("w-000001")->decisions.size() == 1);   // attempt 1's retry; nothing decided on attempt 2
        const auto items = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK(items.size() == 1 && items[0].taskAttempts == 2 && items[0].voidedAttempts == 0);   // nothing voided before the owner judges
        return asked.empty() ? std::string{} : asked[0].id;
    };
    {   // The rule is right: the refusal stands, both attempts stay charged, and the ladder goes on.
        Sim s;
        const std::string rid = toTrial(s, base / "trial-upheld");
        s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", rid, "the plan asks for what helpers.cli lacks", "uphold", "owner"));
        const std::string third = only(s.run(s.step()));
        CHECK(s.job(third) && s.job(third)->spec.role != "gate" && s.job(third)->spec.attempt == 3u);   // the ladder's next rung (here a rearchitect)
        CHECK(s.wfs.find("w-000001")->decisions.size() == 2);
        const auto items = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK(items.size() == 1 && items[0].voidedAttempts == 0);
        // Upheld once, the rule is not put on trial for the node again: the next repeat is decided by the ladder.
        s.finishJob(third, JobState::succeeded);
        std::string next = only(s.run(s.step()));
        for (int guard = 0; guard < 4 && s.job(next) && s.job(next)->spec.role != "gate"; ++guard) {
            s.finishJob(next, JobState::succeeded);
            next = only(s.run(s.step()));
        }
        CHECK(s.job(next) && s.job(next)->spec.role == "gate");
        const std::size_t decided = s.wfs.find("w-000001")->decisions.size();
        s.finishJob(next, JobState::failed, onTrial("1, 2"));
        (void)s.run(s.step());
        CHECK(trials(s).size() == 1 && s.wfs.find("w-000001")->decisions.size() == decided + 1);
    }
    {   // The rule was wrong and is repaired: attempt 2 is judged again, and attempt 1 is charged to no one.
        Sim s;
        const std::string rid = toTrial(s, base / "trial-wrong");
        s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", rid, "fixed the rule", "retry", "owner"));
        const std::string regate = only(s.run(s.step()));
        CHECK(s.job(regate) && s.job(regate)->spec.role == "gate" && s.job(regate)->spec.attempt == 2u);
        const auto items = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK(items.size() == 1 && items[0].taskAttempts == 1 && items[0].voidedAttempts == 1);
        // Not repaired after all: the same rule on trial again is asked again.
        s.finishJob(regate, JobState::failed, onTrial("1"));
        CHECK(s.run(s.step()).empty());
        CHECK(trials(s).size() == 2);
        // The owner, asked again, finds the repaired rule right: the latest judgement decides, so attempt 1 is charged again (it was voided by the first
        // trial's retry while any trial at the pass found the rule wrong).
        if (trials(s).size() == 2) {
            s.feed("workflowRequestAnswered", wfbody::requestAnswered("w-000001", trials(s)[1].id, "the rule is right", "uphold", "owner"));
            (void)tellWork(*s.wfs.find("w-000001"), s.journal);
        }
        const auto upheld = itemStatuses(*s.wfs.find("w-000001"), s.jobs);
        CHECK(upheld.size() == 1 && upheld[0].taskAttempts == 2 && upheld[0].voidedAttempts == 0);
        const auto workDesk = FindingDesk::read(base / "trial-wrong", kWorkDesk);
        CHECK(workDesk && std::ranges::any_of(workDesk->all(), [](const FindingRecord& r) { return r.type == "refusal"; }));
    }
}

/// A node that writes tests and code (plan-4) under the test-intent rule: its own tests run against a baseline first, in the same job; a pass is refused for a test that
/// does not do what it says; the observation of identical bytes is read back only when the baseline is the same too.
void intentGate(const fs::path& base, const fs::path& exe)
{
    const auto plan = Plan::fromJson(R"J({"schema":"plan-4","task":"a function that doubles","kit":"py/app@1","project":"double",
"items":[{"id":"double","title":"doubling","goal":"write double and its tests","files":["calc/double.py","tests/double_test.py"],"deps":[],"complexity":1,
  "card":{"context":"c","contract":"double(n) returns 2n","acceptance":["double(2) is 4"],"include":[],"notes":[],"examples":["double(2) = 4"]},
  "gate":{"minTests":1,"tests":["tests/double_test.py"]},"rev":1}],
"scaffold":[{"path":"calc/double.py","content":"def double(n):\n    return None\n"}]})J");
    CHECK(plan.has_value());
    if (!plan) { std::fprintf(stderr, "%s\n", plan.error().c_str()); return; }
    if (!findRunner("unittest")->probe(builtinKit("py/app@1")).empty()) return;
    const fs::path dir = workflow(base, "intent-gate", *plan);
    const auto write = [&](int n, const std::string& code, const std::string& tests) {
        const fs::path out = dir / "nodes/double" / std::format("pass-{}", n) / "out";
        put(out / "calc/double.py", code);
        put(out / "tests/double_test.py", tests);
    };
    const auto gateAs = [&](int n, bool publish) {
        return runGate(GateRequest{.workflowDir = dir, .itemId = "double", .attempt = n, .publish = publish});
    };
    const std::string doubled = "def double(n):\n    return n * 2\n", added = "def double(n):\n    return n + n\n";
    const std::string head = "import unittest\n\nfrom calc.double import double\n\n\nclass DoubleTests(unittest.TestCase):\n"
                             "    # covers: a1\n    def test_doubles_two(self):\n        self.assertEqual(double(2), 4)\n\n"
                             "    def test_doubles_zero(self):\n        self.assertEqual(double(0), 0)\n\n";
    const std::string plain = head + "    def test_is_callable(self):\n        self.assertTrue(callable(double))\n";
    const std::string guarded = head + "    # intent: guard: the function exists before the change\n    def test_is_callable(self):\n        self.assertTrue(callable(double))\n";

    // A statement covered only by a test that passes before the change is not shown: refused, in the one job that ran both.
    std::string hollow = plain;
    hollow.erase(hollow.find("    # covers: a1\n"), std::string_view{"    # covers: a1\n"}.size());
    hollow.insert(hollow.find("    def test_is_callable"), "    # covers: a1\n");
    put(dir / "nodes/double/pass-1/ws-base/left", "x");
    write(1, doubled, hollow);
    const GateOutcome refused = gateAs(1, true);
    CHECK(refused.verdict.outcome == Outcome::fail && refused.verdict.cls == FailureClass::intentMismatch);
    CHECK(has(refused.verdict.forWorker, "GATE FAIL: 1 of 3 tests do not do what their intent says\n- DoubleTests.test_is_callable: no comment says its intent, so it counts as `new`, but it passes on the baseline"));
    CHECK(has(text(refused.verdictFile), "\"class\":\"intent_mismatch\"") && has(text(refused.verdictFile), "\"burnsAttempt\":true"));
    CHECK(has(text(dir / "nodes/double/pass-1/observation.json"), "\"baseline\""));
    CHECK(!fs::exists(dir / "nodes/double/pass-1/ws-base") && !fs::exists(dir / "nodes/double/accepted.json"));

    // With its reason it is accepted, the acceptance statement it covers is evidenced, and the verdict says which rule judged.
    write(2, doubled, guarded);
    const GateOutcome accepted = gateAs(2, true);
    CHECK(accepted.verdict.outcome == Outcome::pass);
    if (accepted.verdict.outcome != Outcome::pass) std::fprintf(stderr, "%s", accepted.verdict.forWorker.c_str());
    CHECK(has(text(accepted.verdictFile), "\"rules\":\"intent;min=1;"));
    CHECK(has(text(accepted.verdictFile), "\"statements\":[{\"id\":\"a1\",\"tests\":[\"DoubleTests.test_doubles_two\"]}]"));
    CHECK(!accepted.reused && fs::exists(dir / "nodes/double/accepted.json"));

    // The next pass starts from what was accepted: its baseline holds the accepted code, so the tests that passed are `preserve` (nothing said, and they passed in the last
    // accepted verdict). New code: observed. The same bytes once more, now that the accepted code is the other one: observed again, since the baseline is not the one they
    // were run against; and a third time, with the same baseline: read back.
    write(3, added, guarded);
    const GateOutcome next = gateAs(3, true);
    CHECK(next.verdict.outcome == Outcome::pass && !next.reused);
    write(4, added, guarded);
    const GateOutcome again = gateAs(4, false);
    CHECK(again.verdict.outcome == Outcome::pass && !again.reused);   // the same workspace, another baseline: not read back
    write(5, added, guarded);
    const GateOutcome third = gateAs(5, false);
    CHECK(third.verdict.outcome == Outcome::pass && third.reused);    // the same workspace and baseline

    // A new test that fails before the change does what it says; that it fails after the change too is the code's failure, and the developer's rows say so.
    write(6, added, head + "    def test_is_callable(self):\n        self.assertTrue(callable(double))\n\n    def test_triples(self):\n        self.assertEqual(double.__name__, 'triple')\n");
    const GateOutcome triples = gateAs(6, false);
    CHECK(triples.verdict.outcome == Outcome::fail);
    CHECK(triples.verdict.cls == FailureClass::nearPass && has(triples.verdict.forWorker, "test_triples"));   // one failure of a small suite

    // The job, as the daemon runs it.
    write(7, added, guarded);
    const fs::path run = base / "intent-run";
    fs::create_directories(run);
    const std::vector<std::string> argv = {exe.string(), "kit-gate", "--workflow-dir", dir.string(), "--item", "double", "--attempt", "7", "--budget-ms", "60000"};
    const std::vector<std::pair<std::string, std::string>> env = {{"SUB0SQUAD_RUN_DIR", run.string()}};
    const ProcResult job = runTree(argv, base, Deadline{std::chrono::seconds(90)}, env);
    CHECK_EQ(job.exitCode, 0);
    CHECK(has(job.output, "GATE PASS: double attempt 7"));
    CHECK(has(text(dir / "nodes/double/pass-7/verdict.json"), "\"rules\":\"intent;"));
}

/// D2: structural gate budget scaling from measured time/test and declared tests, off by default, never scaling a genuine hang.
void scaledBudgetTest(const fs::path& base)
{
    {   // pure formula checks
        RunReport r;
        r.timedOut = true;
        r.took = std::chrono::milliseconds(10000);
        for (int i = 1; i <= 2; ++i) {
            TestResult t;
            t.name = "t" + std::to_string(i);
            t.number = i;
            t.leaf = true;
            t.outcome = TestOutcome::passed;
            t.took = std::chrono::milliseconds(5000);
            r.tests.push_back(std::move(t));
        }
        CHECK_EQ(scaledGateBudget(r, 4, std::chrono::seconds(10), std::chrono::seconds(60)).count(), 30000);
        CHECK_EQ(scaledGateBudget(r, 20, std::chrono::seconds(10), std::chrono::seconds(60)).count(), 60000);   // clamped to maxBudget
        CHECK_EQ(scaledGateBudget(r, 2, std::chrono::seconds(10), std::chrono::seconds(60)).count(), 0);        // all declared ran
        RunReport hung;
        hung.timedOut = true;
        hung.took = std::chrono::milliseconds(10000);
        CHECK_EQ(scaledGateBudget(hung, 4, std::chrono::seconds(10), std::chrono::seconds(60)).count(), 0);     // ran == 0: real hang
    }
    // End-to-end slow test suite through runGate(): fixed budget times out mid-suite; scaleBudget=true measures per-test time and passes all 4.
    Plan plan;
    plan.task = "slow suite";
    plan.kit = "py/app@1";
    WorkItem item;
    item.id = "dev-slow";
    item.files = {"slow.py"};
    item.gate.tests = {"tests/test_slow.py"};
    item.gate.minTests = 4;
    plan.items = {item};
    plan.given = {{"tests/test_slow.py",
                   "import time, unittest\n"
                   "class SlowTests(unittest.TestCase):\n"
                   "    def test_1(self):\n        time.sleep(0.35)\n        self.assertEqual(1, 1)\n"
                   "    def test_2(self):\n        time.sleep(0.35)\n        self.assertEqual(2, 2)\n"
                   "    def test_3(self):\n        time.sleep(0.35)\n        self.assertEqual(3, 3)\n"
                   "    def test_4(self):\n        time.sleep(0.35)\n        self.assertEqual(4, 4)\n"}};
    const fs::path dir = workflow(base, "scaled-budget", plan);
    put(dir / "nodes/dev-slow/pass-1/out/slow.py", "X = 1\n");
    GateRequest fixed{.workflowDir = dir, .itemId = "dev-slow", .attempt = 1, .publish = false, .budget = std::chrono::milliseconds(1000)};
    const GateOutcome timedOut = runGate(fixed);
    CHECK(timedOut.verdict.outcome == Outcome::fail && timedOut.verdict.forWorker.contains("timed out"));

    put(dir / "nodes/dev-slow/pass-2/out/slow.py", "X = 2\n");
    GateRequest scaled = fixed;
    scaled.attempt = 2;
    scaled.scaleBudget = true;
    scaled.maxBudget = std::chrono::seconds(15);
    const GateOutcome passed = runGate(scaled);
    CHECK(passed.verdict.outcome == Outcome::pass && passed.verdict.tests == 4);
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    registerBuiltinRunners();
    const fs::path base = makeTempDir("kit-gate");
    plans();
    engine();
    flow(base, fs::absolute(argv[1]));
    capture(base);
    keptBuild(base);
    stubRun(base);
    servedStub(base);
    oneFileCopy(base);
    brokenScaffold(base);
    leftovers(base);
    dataOnly(base);
    fixtureSuites(base);
    intentGate(base, fs::absolute(argv[1]));
    scaledBudgetTest(base);
    unsuppliedGate(base);
    suspectRefusals();
    suspectEngine(base);
    flexibleDivisionGate(base);
    removeTree(base);
    return finish();
}
