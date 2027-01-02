// The calculator on three platforms (PROVING_GROUND.md (archived: docs/archive.md)): web, native C++ and Python share ONE contract. This test pins that down (the plans
// have the same shape), then runs the real toolchains without a model: correct files pass every gate and integrate, each injected defect fails its
// own gate with feedback that names the failing test and the values, and a file that does not compile or parse is reported with its location.
#include "check.hpp"
#include "kit_run.hpp"
#include "recorded.hpp"
#include "page_syntax.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/triage.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static void put(const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()); std::ofstream(p) << t; }

struct Platform { const char* task; const char* kit; };

static int agent(const fs::path& d, const std::string& item, int attempt, std::vector<std::string> inject = {})
{
    std::vector<std::string> a = {"--workflow-dir", d.string(), "--item", item, "--tier", "local", "--attempt", std::to_string(attempt), "--delay-ms", "0"};
    for (auto& i : inject) { a.push_back("--inject"); a.push_back(i); }
    return runMockAgent(a);
}
static int gate(const fs::path& d, const std::string& item, int attempt)
{
    return kitGateCode({"--workflow-dir", d.string(), "--item", item, "--attempt", std::to_string(attempt)});
}
static int integrated(const fs::path& d, std::vector<std::string> more = {})
{
    more.insert(more.begin(), {"--workflow-dir", d.string()});
    return runKitIntegrate(more);
}
/// The instruments of the kit `id`, written into `d`: a workspace before any plan.
static void putKit(const fs::path& d, const char* id)
{
    for (const auto& f : builtinKit(id).files) put(d / f.path, f.content);
}

/// The real browser a web workspace ships (tests/helpers/browser.mjs): layout, WebGL, input, sound, storage, and no way out to the network. Where no Chrome
/// is installed the node test says so and skips.
void checkRealBrowser()
{
    const fs::path d = makeTempDir("web-browser");
    putKit(d, "web/app@1");
    put(d / "src/app.js",
        "export function mount(document) {\n"
        "  const gl = document.querySelector('canvas').getContext('webgl2');\n"
        "  let t = 0; const draw = () => { t++; gl.clearColor((t % 60) / 60, 0.3, 0.6, 1); gl.clear(gl.COLOR_BUFFER_BIT); requestAnimationFrame(draw); }; draw();\n"
        "  const button = document.querySelector('button');\n"
        "  button.onclick = () => { const audio = new AudioContext(); const tone = audio.createOscillator(); tone.connect(audio.destination); tone.start(); localStorage.k = 'v'; };\n"
        "  addEventListener('keydown', (e) => { document.body.dataset.key = e.key; });\n"
        "}\n");
    put(d / "index.html",
        "<style>canvas{width:200px;height:100px}</style><canvas></canvas><button>go</button><input>"
        "<script type=\"module\">import { mount } from './src/app.js'; mount(document);</script>");
    put(d / "tests/app.test.mjs",
        "import test from 'node:test';\n"
        "import assert from 'node:assert/strict';\n"
        "import { findChrome, openPage } from './helpers/browser.mjs';\n"
        "test('a real browser', { skip: !findChrome() && 'no Chrome installed' }, async () => {\n"
        "  const page = await openPage();\n"
        "  try {\n"
        "    assert.equal(await page.audible(100), false);\n"
        "    assert.ok((await page.motion('canvas')) > 0.9, 'WebGL animates');\n"
        "    assert.equal(await page.moves('canvas'), true);\n"
        "    assert.equal(await page.isBlank('canvas'), true);   // one flat colour\n"
        "    assert.equal(await page.isBlank(), false);\n"
        "    assert.deepEqual(await page.box('canvas').then((b) => [b.width, b.height]), [200, 100]);\n"
        "    await page.click('button');\n"
        "    assert.equal(await page.audible(), true);\n"
        "    await page.press('ArrowUp');\n"
        "    assert.equal(await page.eval(() => document.body.dataset.key), 'ArrowUp');\n"
        "    await page.click('input');\n"
        "    await page.type('hi there');\n"
        "    assert.equal(await page.eval(() => document.querySelector('input').value), 'hi there');\n"
        "    await page.reload();\n"
        "    assert.equal(await page.eval(() => localStorage.k), 'v');\n"
        "    for (const to of ['https://example.com/', 'http://1.1.1.1/'])\n"
        "      assert.equal(await page.eval((u) => fetch(u, { mode: 'no-cors' }).then(() => 'reached', () => 'blocked'), to), 'blocked', to);\n"
        "    assert.deepEqual(page.errors.filter((e) => !e.includes('Failed to load')), []);\n"
        "  } finally { await page.close(); }\n"
        "});\n"
        "test('a page of its own', { skip: !findChrome() && 'no Chrome installed' }, async () => {\n"
        "  const page = await openPage({ html: '<p></p><script type=\"module\">import { mount } from \"/src/app.js\"; document.querySelector(\"p\").textContent = typeof mount;</script>' });\n"
        "  try { await page.waitFor(() => document.querySelector('p').textContent === 'function'); } finally { await page.close(); }\n"
        "});\n");
    const auto r = runTree(std::vector<std::string>{"node", "--test", "tests/app.test.mjs"}, d, Deadline{std::chrono::seconds(120)});
    std::printf("%s\n", r.output.c_str());
    CHECK_EQ(r.exitCode, 0);
    fs::remove_all(d);
}

/// The fake DOM's canvas, window and frames, as a visual request's tests use them.
void checkVisualDomStub()
{
    const auto dir = std::filesystem::temp_directory_path() / "sub0squad-dom-stub";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "dom-stub.mjs", std::ios::binary) << sub0squad::builtinKit("web/app@1").file("tests/helpers/dom-stub.mjs")->content;
    std::ofstream(dir / "visual.test.mjs", std::ios::binary) << R"J(import test from 'node:test';
import assert from 'node:assert/strict';
import { createDom } from './dom-stub.mjs';
test('a canvas records drawing across manual frames', () => {
  const { document, window, frame } = createDom();
  const canvas = document.createElement('canvas');
  const ctx = canvas.getContext('2d');
  let x = 0;
  const loop = () => { ctx.fillStyle = 'red'; ctx.fillRect(x++, 0, 1, 1); window.requestAnimationFrame(loop); };
  window.requestAnimationFrame(loop);
  assert.equal(frame(), 1);
  assert.equal(frame(), 1);
  assert.deepEqual(ctx.calls, [['fillRect', 0, 0, 1, 1], ['fillRect', 1, 0, 1, 1]]);
  assert.equal(ctx.fillStyle, 'red');
  assert.equal(canvas.getContext('webgl'), null);
  assert.equal(document.createElement('div').getContext('2d'), null);
  window.localStorage.setItem('k', 1);
  assert.equal(window.localStorage.getItem('k'), '1');
  let key = '';
  window.addEventListener('keydown', (e) => { key = e.key; });
  window.dispatch('keydown', { key: 'w' });
  assert.equal(key, 'w');
});
)J";
    const std::string command = "node --test \"" + (dir / "visual.test.mjs").string() + "\"";
    CHECK_EQ(std::system(command.c_str()), 0);
    std::filesystem::remove_all(dir);
}

int main()
{
    checkVisualDomStub();
    checkRealBrowser();
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    const Platform platforms[] = {{"calculator-cpp", "cpp/app@1"}, {"calculator-py", "py/app@1"}};

    // The abstraction: both fixtures' plans are valid and have the same items, work kinds, dependencies and thresholds, and the kits judge alike.
    std::vector<Plan> plans;
    for (const auto& p : platforms) {
        const KitFixture* fixture = findFixture(p.task);
        CHECK(fixture != nullptr);
        if (!fixture) continue;
        const auto plan = Plan::fromJson(fixture->plan);
        CHECK(plan.has_value());
        if (plan) plans.push_back(*plan);
    }
    CHECK_EQ(builtinKit("cpp/app@1").judge.id(), builtinKit("py/app@1").judge.id());
    CHECK_EQ(plans.size(), static_cast<std::size_t>(2));
    if (plans.size() == 2) {
        CHECK_EQ(plans[0].items.size(), plans[1].items.size());
        for (std::size_t i = 0; i < plans[0].items.size(); ++i) {
            CHECK_EQ(plans[0].items[i].id, plans[1].items[i].id);
            CHECK(workOf(plans[0].items[i]) == workOf(plans[1].items[i]));
            CHECK(plans[0].items[i].deps == plans[1].items[i].deps);
            CHECK_EQ(plans[0].items[i].gate.minTests, plans[1].items[i].gate.minTests);
        }
    }
    // Triage routes by wording.
    CHECK_EQ(triage("write a native c++ calculator").projectType, "cpp/app@1");
    CHECK_EQ(triage("write a python calculator").projectType, "py/app@1");
    CHECK(triage("write a scientific calculator web app").projectType != "cpp/app@1");
    CHECK_EQ(triage("Build a 3D space-and-canyon rail-shooter web game playable in the browser").projectType, "web/3d@1");
    CHECK_EQ(triage("Build a browser web app using HTML, CSS, and ES modules").projectType, "web/app@1");
    CHECK_EQ(triage("Build a static 3D prop mesh asset in Blender for a browser viewer").projectType, "3d/mesh@1");
    CHECK_EQ(triage("Design a kit for making browser web apps using ES modules").projectType, "kit/designer@1");
    CHECK_EQ(triage("Write a native C++ command line terminal tool with a sliding window").projectType, "cpp/app@1");
    CHECK_EQ(triage("Build a 2D canvas web game in the browser").projectType, "web/app@1");
    CHECK_EQ(triage("Build a 3D web game with gltf models in the browser").projectType, "web/3d@1");
    CHECK_EQ(triage("Write a native c++ desktop window app with Qt").projectType, "cpp/qt-app@1");
    CHECK_EQ(triage("Write a web page with a desktop, windows and a gui").projectType, "web/app@1");

    for (const auto& p : platforms) {
        const bool cpp = std::string_view{p.kit} == "cpp/app@1";
        const KitFixture& reference = defaultFixture(p.kit);
        const fs::path d = makeTempDir(cpp ? "platform-cpp" : "platform-py");
        CHECK_EQ(runMockPlanner({"--task", p.task, "--out", (d / "plan.json").string()}), 0);
        adoptKits(d);

        // Every defect still matches its template.
        for (const char* item : {"dev-engine", "dev-app"}) {
            const std::string target = reference.bugTarget(item);
            CHECK(!reference.file(target, true).empty());
            CHECK(reference.file(target, true) != reference.file(target, false));
        }

        // Testers pass against the stubs-fail rule; the engine with the defect fails its gate and the feedback names the test and the values.
        CHECK_EQ(agent(d, "test-engine", 1), 0);
        CHECK_EQ(gate(d, "test-engine", 1), 0);
        {   // The stub must not help a test pass: the reference tests all FAIL against it (a throwing stub let every "must throw" test pass for free: catalogue rows 2 and 33).
            const std::string g = slurp(d / "nodes" / "test-engine" / "pass-1" / "gate.txt");
            int tests = -1, failing = -2;
            CHECK(std::sscanf(g.c_str(), "GATE PASS: test-engine attempt 1 (%d tests, %d failing", &tests, &failing) == 2);
            CHECK(tests >= 10 && failing == tests);
        }
        if (!cpp) {   // a refusal for tests that pass on the stub names them, and the other answer a tester may give
            const fs::path vacuous = d / "nodes" / "test-engine" / "pass-9" / "out" / "tests" / "eval_test.py";
            std::string file = "import unittest\nfrom calc.engine import evaluate\n\n\nclass Eval(unittest.TestCase):\n";
            for (int i = 1; i <= 12; ++i)
                file += "    def test_case_" + std::to_string(i) + "(self):\n        " + (i <= 8 ? "self.assertTrue(True)" : "self.assertEqual(evaluate('1+1'), 2)") + "\n\n";
            put(vacuous, file);
            CHECK(gate(d, "test-engine", 9) != 0);
            const std::string g = slurp(d / "nodes" / "test-engine" / "pass-9" / "gate.txt");
            CHECK(g.find("4 of 12 tests fail against") == std::string::npos && g.find("8 of 12 tests do not do what their intent says") != std::string::npos);
            CHECK(g.find("test_case_1:") != std::string::npos && g.find("test_case_8:") != std::string::npos);
            CHECK(g.find("test_case_9:") == std::string::npos);                       // it failed, as it should
            // Tests that rightly pass on the stub may stay when each says why: `intent: guard: <reason>`.
            std::string mixed = "import unittest\nfrom calc.engine import evaluate\n\n\nclass Eval(unittest.TestCase):\n";
            for (int i = 1; i <= 12; ++i)
                mixed += (i <= 8 ? "    # intent: guard: a constant of the contract\n" : "") + std::string{"    def test_case_"} + std::to_string(i) + "(self):\n        " +
                         (i <= 8 ? "self.assertTrue(True)" : "self.assertEqual(evaluate('1+1'), 2)") + "\n\n";
            put(vacuous, mixed);
            CHECK_EQ(gate(d, "test-engine", 9), 0);
            put(vacuous, file);                          // eight pass and none says why
            CHECK(gate(d, "test-engine", 9) != 0);
            CHECK_EQ(gate(d, "test-engine", 1), 0);   // put the reference tests back as the accepted ones
        }
        CHECK_EQ(agent(d, "test-app", 1), 0);
        CHECK_EQ(gate(d, "test-app", 1), 0);
        CHECK_EQ(agent(d, "dev-engine", 1, {"dev-engine:1"}), 0);
        CHECK(gate(d, "dev-engine", 1) != 0);
        const std::string g1 = slurp(d / "nodes" / "dev-engine" / "pass-1" / "gate.txt");
        CHECK(g1.find("GATE FAIL") != std::string::npos);
        CHECK(g1.find("modulo") != std::string::npos);
        CHECK(g1.find(cpp ? " but " : "expected") != std::string::npos);
        // The same item passes on the next attempt (the correct file).
        CHECK_EQ(agent(d, "dev-engine", 2), 0);
        CHECK_EQ(gate(d, "dev-engine", 2), 0);
        CHECK(sub0squad::hasAccepted(d, "dev-engine"));

        // The app with the defect fails; a file that does not compile or parse is named with its location.
        CHECK_EQ(agent(d, "dev-app", 1, {"dev-app:1"}), 0);
        CHECK(gate(d, "dev-app", 1) != 0);
        const std::string appFile = reference.bugTarget("dev-app");
        put(d / "nodes" / "dev-app" / "pass-2" / "out" / appFile, cpp ? "int main() { return ; }\n" : "def broken(:\n");
        CHECK(gate(d, "dev-app", 2) != 0);
        const std::string g2 = slurp(d / "nodes" / "dev-app" / "pass-2" / "gate.txt");
        CHECK(g2.find(appFile) != std::string::npos);
        // The verdict names the file and quotes the compiler's own words.
        CHECK(g2.find(cpp ? "does not compile" : "SyntaxError") != std::string::npos);
        // An interface mismatch (the engine does not provide the name the tests import) exits 6 and lists the names the tests need.
        {
            const std::string engineFile = reference.bugTarget("dev-engine");
            put(d / "nodes" / "dev-engine" / "pass-5" / "out" / engineFile, cpp ? "int unrelated() { return 1; }\n" : "def other(expr, degrees=False):\n    return 0\n");
            CHECK_EQ(gate(d, "dev-engine", 5), 6);
            const std::string g5 = slurp(d / "nodes" / "dev-engine" / "pass-5" / "gate.txt");
            CHECK(g5.find("INTERFACE MISMATCH") != std::string::npos);
            if (!cpp) CHECK(g5.find("evaluate") != std::string::npos);
        }
        // A syntax error followed by undeclared-name noise is NOT an interface gap (the first error decides): an ordinary failure, exit 1.
        if (cpp) {
            put(d / "nodes" / "dev-engine" / "pass-6" / "out" / reference.bugTarget("dev-engine"), "double broken() { throw std::runtime_error(\"unterminated); }\nint x = nothing_declared;\n");
            CHECK_EQ(gate(d, "dev-engine", 6), 1);
            // Every failed attempt says why in its own directory (catalogue row 72): the gate job's record, with the first error.
            const std::string why = slurp(d / "nodes" / "dev-engine" / "pass-6" / "failure.json");
            CHECK(why.find("\"schema\":\"attempt-failure-1\",\"role\":\"gate\",\"kind\":\"compile_error\"") != std::string::npos && why.find("does not compile") != std::string::npos);
            // Why run-v11's tester failed five attempts (row 72): it called `app::run("10", "*", "10")`, one string per argument, and the helper took one
            // string only, so every reply was refused by the compile check. The helper now takes both forms: that tester's REAL reply compiles, and each
            // argument reaches the program exactly as given (`*` is not expanded by the shell).
            std::string reply = slurp(std::filesystem::path{SUB0SQUAD_SOURCE_DIR} / "tests" / "data" / "replies" / "run-v11-test-app-reply.txt");
            CHECK(reply.rfind("=== FILE: tests/cli.test.cpp ===\n", 0) == 0 && reply.find("app::run(\"10\", \"*\", \"10\")") != std::string::npos);
            reply = reply.substr(reply.find('\n') + 1);
            reply = reply.substr(0, reply.find("=== END FILE ==="));
            put(d / "nodes" / "test-app" / "pass-7" / "out" / "tests/cli.test.cpp", reply);
            const int tester = kitGateCode({"--workflow-dir", d.string(), "--item", "test-app", "--attempt", "7", "--no-publish", "1"});
            const std::string said = slurp(d / "nodes" / "test-app" / "pass-7" / "gate.txt");
            if (tester != 0) std::fprintf(stderr, "the run-v11 tester reply: gate %d: %.600s\n", tester, said.c_str());
            CHECK(said.find("does not compile") == std::string::npos && said.find("too many arguments") == std::string::npos);
            CHECK_EQ(tester, 0);
        }
        // A file outside the item's own is left out and said, and what is left is judged: here nothing, so the pass is refused for its missing file.
        put(d / "nodes" / "dev-app" / "pass-3" / "out" / "stray.txt", "x");
        CHECK(gate(d, "dev-app", 3) != 0);
        CHECK(slurp(d / "nodes" / "dev-app" / "pass-3" / "dropped.txt").find("stray.txt") != std::string::npos);

        // The correct app passes, and the accepted items integrate into a working program with a capture.
        CHECK_EQ(agent(d, "dev-app", 4), 0);
        CHECK_EQ(gate(d, "dev-app", 4), 0);
        const int integ = integrated(d);
        CHECK_EQ(integ, 0);
        CHECK(slurp(d / "capture.txt").find("= 512") != std::string::npos);
        CHECK(fs::exists(d / "report.md"));
        CHECK(slurp(d / "deliverables.json").find("screen-capture") != std::string::npos);
    }

    // The same rule on the web platform: the real failure of run w-000002 (a test imports a name the module does not export).
    {
        const fs::path d = makeTempDir("platform-web");
        CHECK_EQ(runMockPlanner({"--task", "calculator-web", "--out", (d / "plan.json").string()}), 0);
        adoptKits(d);
        CHECK_EQ(agent(d, "test-engine", 1), 0);
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", "test-engine", "--attempt", "1"}), 0);
        put(d / "nodes" / "dev-engine" / "pass-1" / "out" / "src" / "calc.js", "export function calculate(expr) { return 0; }\n");
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", "dev-engine", "--attempt", "1"}), 6);
        const std::string g = slurp(d / "nodes" / "dev-engine" / "pass-1" / "gate.txt");
        CHECK(g.find("INTERFACE MISMATCH") != std::string::npos);
        CHECK(g.find("evaluate") != std::string::npos);
    }
    // A web project that is not the calculator: one self-contained page. The integrator checks what THIS page loads, not the calculator's modules.
    {
        const auto item = [](const std::string& id, const std::string& file, const std::string& deps) {
            return R"J({"id":")J" + id + R"J(","title":"t","goal":"g","complexity":1,"files":[")J" + file + R"J("],"deps":[)J" + deps +
                   R"J(],"card":{"context":"c","contract":"c","acceptance":["a"],"include":[],"notes":[]},"gate":{"tests":["tests/page.test.mjs"],"minTests":1}})J";
        };
        const std::string planJson = R"J({"schema":"plan-4","task":"a page","kit":"web/app@1","project":"page","reasons":[],"items":[)J"
            + item("test-page", "tests/page.test.mjs", "") + "," + item("dev-page", "index.html", "\"test-page\"") + "]}";
        const auto integrate = [&](const std::string& page) {
            const fs::path d = makeTempDir("platform-web-page");
            recorded::put(d / "plan.json", planJson);
            adoptKits(d);
            CHECK(sub0squad::amendAccepted(d, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "index.html", page, "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "style.css", "body {}\n", "test").has_value());
            return integrated(d);
        };
        CHECK(Plan::fromJson(planJson).has_value());
        const auto checkWeb = [](const std::string& json) {
            const auto plan = Plan::fromJson(json);
            CHECK(plan.has_value());
            return plan ? toText(checkPlanScaffold(builtinKit("web/app@1"), *plan)) : plan.error();
        };
        {   // A module a developer writes needs the plan's stub (the kit has none of another project's names), and the stub must parse.
            CHECK_EQ(checkWeb(planJson), std::string{});   // a page alone needs no stub
            auto headless = Plan::fromJson(planJson);   // modules and no page: every item can pass and there is still nothing to open (the first OS plan)
            headless->items[1].files = {"src/app.js"};
            headless->scaffold = {{"src/app.js", "export function start() {}\n"}};
            CHECK(checkWeb(headless->toJson()).find("no developer item writes index.html") != std::string::npos);
            CHECK(checkWeb(headless->toJson()).find("loads no module") == std::string::npos);   // the one-file page is the harness's, never a plan's (calc-haiku-5)
            auto modules = Plan::fromJson(planJson);
            modules->items[1].files = {"index.html", "src/app.js"};
            CHECK(checkWeb(modules->toJson()).find("no stub for 'src/app.js'") != std::string::npos);
            modules->scaffold = {{"src/app.js", "export function start( {\n"}};
            CHECK(checkWeb(modules->toJson()).find("does not parse") != std::string::npos);
            modules->scaffold = {{"src/app.js", "export function start() {}\n"}};
            CHECK_EQ(checkWeb(modules->toJson()), std::string{});
            CHECK(canRun(*modules, builtinKits()).has_value());   // the one rule for a plan from any source holds the scaffold too
            Plan broken = *modules;
            broken.scaffold = {{"src/app.js", "export function start( {\n"}};
            CHECK(!canRun(broken, builtinKits()) && canRun(broken, builtinKits()).error()[0].rule == "stub-parse" && toText(canRun(broken, builtinKits()).error()).contains("does not parse"));
            CHECK(canRun(broken, builtinKits()).error() == canRun(broken, builtinKits()).error());   // an author is told of the file, not of the scratch folder it was checked in
            broken.kit = "web/none@1";
            CHECK(!canRun(broken, builtinKits()) && toText(canRun(broken, builtinKits()).error()).contains("is not installed"));
            auto blind = *modules;   // the page and its module in two items, the page not depending on the module's
            blind.items[1].files = {"index.html"};
            blind.items.push_back(blind.items[1]);
            blind.items[2].id = "dev-app";
            blind.items[2].files = {"src/app.js"};
            CHECK(checkWeb(blind.toJson()).find("does not depend on item 'dev-app'") != std::string::npos);
            blind.items[1].deps.push_back("dev-app");
            CHECK_EQ(checkWeb(blind.toJson()), std::string{});
        }
        {   // local2: the page passed its gate with forward declarations in its script, which no browser parses; the gate reads the script, not only the text.
            const fs::path pages = fs::temp_directory_path() / "s0q-page-syntax";
            std::error_code ec;
            fs::remove_all(pages, ec);
            fs::create_directories(pages);
            const auto page = [&](const std::string& body) { std::ofstream(pages / "index.html", std::ios::binary | std::ios::trunc) << body; };
            page("<!doctype html>\n<title>os</title>\n<script>\nconst a = 1;\nfunction open(appId);\n</script>\n");
            const std::string bad = pageScriptSyntax(pages, "index.html");
            CHECK(bad.find("index.html") != std::string::npos && bad.find("line 5") != std::string::npos);   // the page's own line, not the script's
            page("<!doctype html>\n<script src=\"x.js\"></script>\n<script>const a = '<img src=\"x.png\">'; function open(appId) { return a; }</script>\n<script type=\"text/template\">not ( script</script>\n");
            CHECK_EQ(pageScriptSyntax(pages, "index.html"), std::string{});
            CHECK_EQ(pageScriptSyntax(pages, "missing.html"), std::string{});
            fs::remove_all(pages, ec);
        }
        // One self-contained file; markup written inside a script is not something the page loads.
        CHECK_EQ(integrate("<!doctype html><title>os</title><style>body{}</style><script>const a = '<img src=\"x.png\">';</script>\n"), 0);
        {   // A page and its modules open from disk as ONE file: the integrator inlines them (a browser refuses a module loaded from file://).
            const fs::path d = makeTempDir("platform-web-one-file");
            recorded::put(d / "plan.json", planJson);
            adoptKits(d);
            CHECK(sub0squad::amendAccepted(d, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "index.html", "<!doctype html><title>os</title><link rel=\"stylesheet\" href=\"style.css\"><script type=\"module\">import { a } from './src/a.js'; a();</script>\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "style.css", "body { color: red }\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "src/a.js", "import { b } from './b.js';\nexport function a() { b(); }\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "src/b.js", "export function b() {}\n", "test").has_value());
            CHECK_EQ(integrated(d), 0);
            const std::string one = slurp(d / "product" / "standalone.html");
            CHECK(one.find("importmap") != std::string::npos && one.find("s0q/src/b.js") != std::string::npos && one.find("color: red") != std::string::npos);
            CHECK(one.find("./src/a.js") == std::string::npos && one.find("href=\"style.css\"") == std::string::npos);
        }
        // A script that reads a local file cannot work from disk: the page is delivered as a served site instead.
        CHECK_EQ(integrate("<!doctype html><title>os</title><script>fetch('style.css');</script>\n"), 0);
        {   // defer keeps its meaning only on a script with a src.
            const fs::path d = makeTempDir("platform-web-defer");
            recorded::put(d / "plan.json", planJson);
            adoptKits(d);
            CHECK(sub0squad::amendAccepted(d, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "index.html", "<!doctype html><title>os</title><script defer src=\"late.js\"></script>\n", "test").has_value());
            CHECK(sub0squad::amendAccepted(d, "dev-page", "late.js", "document.title = 'late';\n", "test").has_value());
            CHECK_EQ(integrated(d), 0);
            CHECK(slurp(d / "product" / "standalone.html").find("<script defer src=\"data:text/javascript;base64,") != std::string::npos);
        }
        {   // web.drive, report only (BACKLOG, fidelity): with `--drive 1` the built page is driven in headless Chrome. A canvas that never changes
            // under input is said to be static; one that answers a key is not. It never changes the exit code. Without Chrome it says "not checked".
            const auto driven = [&](const std::string& script, bool drive = false) {
                const fs::path d = makeTempDir("platform-web-drive");
                recorded::put(d / "plan.json", planJson);
                adoptKits(d);
                CHECK(sub0squad::amendAccepted(d, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
                CHECK(sub0squad::amendAccepted(d, "dev-page", "index.html", "<!doctype html><title>os</title><canvas width=50 height=50></canvas><script>const c = document.querySelector('canvas').getContext('2d'); c.fillRect(0, 0, 10, 10); " + script + "</script>\n", "test").has_value());
                CHECK_EQ(integrated(d, drive ? std::vector<std::string>{"--drive", "1"} : std::vector<std::string>{}), 0);
                return slurp(d / "drive.txt");
            };
            CHECK_EQ(driven(""), std::string{});   // off by default
            const std::string still = driven("", true), answers = driven("addEventListener('keydown', () => c.fillRect(20, 20, 10, 10)); ", true),
                              broken = driven("addEventListener('keydown', () => nothing()); ", true);
            std::printf("%s%s%s", still.c_str(), answers.c_str(), broken.c_str());
            if (still.find("not checked") == std::string::npos) {
                CHECK(still.find("canvas 1: never changed") != std::string::npos && still.find("errors: 0") != std::string::npos);
                CHECK(answers.find("canvas 1: changed") != std::string::npos);
                // Its last state is also shot in the dark scheme and 360 px wide, for whoever judges the screenshots (a PNG's width is its bytes 16 to 19).
                const fs::path shown = makeTempDir("platform-web-views");
                recorded::put(shown / "plan.json", planJson);
                adoptKits(shown);
                CHECK(sub0squad::amendAccepted(shown, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
                CHECK(sub0squad::amendAccepted(shown, "dev-page", "index.html",
                                               "<!doctype html><meta name=viewport content='width=device-width'><style>@media (prefers-color-scheme: dark) { body { background: #000 } }</style><p>os</p>\n", "test").has_value());
                CHECK_EQ(integrated(shown, {"--drive", "1"}), 0);
                const auto wide = [&](const char* file) {
                    const std::string png = slurp(shown / "product" / file);
                    return png.size() < 24 ? 0 : (static_cast<unsigned char>(png[18]) << 8) | static_cast<unsigned char>(png[19]);
                };
                CHECK_EQ(wide("drive.png"), 1280);
                CHECK_EQ(wide("drive-view.dark.png"), 1280);
                CHECK_EQ(wide("drive-view.narrow.png"), 360);
                CHECK(slurp(shown / "product" / "drive.png") != slurp(shown / "product" / "drive-view.dark.png"));
                CHECK(broken.find("nothing is not defined") != std::string::npos);
                {   // the views show a computed result and an error, not whatever the last journey left, with the controls measured (calc-haiku-full-16)
                    const fs::path d = makeTempDir("platform-web-states");
                    recorded::put(d / "plan.json", planJson);
                    adoptKits(d);
                    CHECK(sub0squad::amendAccepted(d, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
                    CHECK(sub0squad::amendAccepted(d, "dev-page", "index.html",
                                                   "<!doctype html><title>os</title><input id=a><button id=go style='width:80px;height:44px'>go</button><p id=out></p><p id=err role=alert></p>"
                                                   "<span style='position:absolute;width:1px;height:1px;overflow:hidden;clip-path:inset(50%);white-space:nowrap'>a very long sentence that only a screen reader is given, far wider than the window it is in, and wider still, and more, and more, and more, and more, and more, and more, and more, and more, and more, and more</span>"
                                                   "<script>go.onclick = () => { const n = Number(a.value || 'x'); out.textContent = Number.isNaN(n) ? '' : 'the answer is ' + n * 2; "
                                                   "err.textContent = Number.isNaN(n) ? 'no' : ''; };</script>\n", "test").has_value());
                    recorded::put(d / "project-checks.json",
                                  R"({"schema":"project-checks-1","journeys":[{"id":"sum","steps":[{"action":"type","selector":"#a","text":"4"},{"action":"click","selector":"#go"}],"expect":{}},)"
                                  R"({"id":"bad","steps":[{"action":"type","selector":"#a","text":"q"},{"action":"click","selector":"#go"}],"expect":{}},)"
                                  R"({"id":"idle","steps":[{"action":"click","selector":"#a"}],"expect":{}}]})");
                    CHECK_EQ(integrated(d, {"--drive", "1"}), 0);
                    const std::string said = slurp(d / "drive.txt");
                    CHECK(said.contains("views: drive-view.dark.png and drive-view.narrow.png show the state journey `sum` ends in"));
                    CHECK(said.contains("views: drive-view.error.dark.png and drive-view.error.narrow.png show the state journey `bad` ends in"));
                    CHECK(said.contains("button#go 80x44 contrast ") && said.contains("controls 360 px wide: content margins left 8, right "));
                    CHECK(said.contains("controls in the dark scheme: "));
                    CHECK(!said.contains(", right -"));   // text no eye sees takes no part in the margins
                    CHECK(fs::exists(d / "product" / "drive-view.error.narrow.png"));
                }
                // A page that never finishes was not checked: asked for strictly, that is no pass; asked for as a report, it is said and costs nothing.
                const auto hangs = [&](const std::string& strict) {
                    const fs::path d = makeTempDir("platform-web-drive");
                    recorded::put(d / "plan.json", planJson);
                    adoptKits(d);
                    CHECK(sub0squad::amendAccepted(d, "test-page", "tests/page.test.mjs", "import test from 'node:test';\ntest('t', () => {});\n", "test").has_value());
                    CHECK(sub0squad::amendAccepted(d, "dev-page", "index.html", "<!doctype html><title>os</title><script>for (;;) ;</script>\n", "test").has_value());
                    const int code = integrated(d, {"--drive", "1", "--drive-strict", strict, "--budget-ms", "24000"});
                    CHECK(slurp(d / "drive.txt").starts_with("drive: not checked: "));
                    return code;
                };
                CHECK(hangs("1") != 0);
                CHECK_EQ(hangs("0"), 0);
            } else CHECK(answers.find("not checked") != std::string::npos);
        }
        CHECK(integrate("<!doctype html><title>os</title><script type=\"module\">\nimport { x } from './gone.js';\n</script>\n") != 0);   // nothing provides it
        // Local files that exist are fine; other sites, anchors and data: URLs are not this server's to answer.
        CHECK_EQ(integrate("<!doctype html><title>os</title><link rel=\"stylesheet\" href=\"style.css\"><a href=\"https://example.com/\">x</a><a href=\"#top\">t</a><img src=\"data:,\">\n"), 0);
        CHECK(integrate("<!doctype html><title>os</title><script type=\"module\" src=\"src/missing.js\"></script>\n") != 0);   // loads a file nobody wrote
        CHECK(integrate("<!doctype html><title>stub</title>\n") != 0);                                                          // the kit's stub is not a page
    }
    {   // An app-only project (hello world: src/main.cpp alone) configures and builds on the kit's files (docs/core/backlog.md, the proving ladder).
        const std::filesystem::path ws = makeTempDir("app-only");
        putKit(ws, "cpp/app@1");
        put(ws / "src" / "main.cpp", "#include <cstdio>\nint main() { std::puts(\"hello\"); return 0; }\n");
        const auto configured = runTree(std::vector<std::string>{"cmake", "-S", ws.string(), "-B", (ws / "build").string(), "-G", "Ninja"}, ws, Deadline{std::chrono::seconds(180)});
        if (configured.exitCode != 0) std::fprintf(stderr, "%s\n", configured.output.c_str());
        CHECK_EQ(configured.exitCode, 0);
        const auto built = runTree(std::vector<std::string>{"cmake", "--build", (ws / "build").string(), "-j", "2"}, ws, Deadline{std::chrono::seconds(180)});
        if (built.exitCode != 0) std::fprintf(stderr, "%s\n", built.output.c_str());
        CHECK_EQ(built.exitCode, 0);
    }
    return finish();
}
