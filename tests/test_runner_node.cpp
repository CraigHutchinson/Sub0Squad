// The `node-test` runner on tiny workspaces of web/app@1: a pass, a failure with its values, a file that does not load, a test that never ends (by its
// own limit and by the run's), the network guard, the syntax check of scripts and pages, delivery, and the browser helper's one shared browser.
#include "runner_workspace.hpp"
#include "sub0squad/drive_report.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/surface.hpp"

#include <algorithm>
#include <format>
#include <utility>

using namespace sub0squad;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

constexpr const char* kImports = "import test from 'node:test';\nimport assert from 'node:assert/strict';\n";

void checkPassAndFail()
{
    const KitWorkspace ws("web/app@1", "node run");   // a space: the guard is named by a URL
    ws.put("src/add.js", "export const add = (a, b) => a + b;\n");
    ws.put("tests/add.test.mjs", std::string{kImports} + "import { add } from '../src/add.js';\ntest('adds', () => assert.equal(add(1, 2), 3));\n");
    const RunReport good = ws.runner->run(ws.request({"tests/add.test.mjs"}));
    CHECK(good.complete && !good.timedOut && !good.infra && good.loadErrors.empty());
    CHECK_EQ(good.leafCount(), 1);
    CHECK_EQ(good.leafFailed(), 0);
    CHECK(judged(ws, good).outcome == Outcome::pass);
    CHECK(!fs::exists(ws.root / ".s0q"));   // the runner's scratch directory went with the run

    ws.put("tests/add.test.mjs", std::string{kImports} + "import { add } from '../src/add.js';\ntest('adds wrong', () => assert.equal(add(1, 2), 4));\n");
    std::string rawId;
    RunReport bad;
    {
        const ScopedRunStore store{ws.root, "item", 1, false};
        bad = ws.runner->run(ws.request({"tests/add.test.mjs"}));
        rawId = bad.rawId;
    }
    CHECK_EQ(bad.leafFailed(), 1);
    CHECK(!rawId.empty());
    const TestResult* t = testNamed(bad, "adds wrong");
    CHECK(t != nullptr);
    if (t) {
        CHECK_EQ(t->expected, std::string{"4"});
        CHECK_EQ(t->actual, std::string{"3"});
        CHECK_EQ(t->file, std::string{"tests/add.test.mjs"});
        CHECK(t->line > 0);
    }
    CHECK(judged(ws, bad).cls == FailureClass::testFailure);
}

/// Browser test files may start separate Chrome processes, so their file scheduler must be serial; pure-Node suites run concurrently.
void checkFileConcurrency()
{
    {   // Pure-Node tests (no browser.mjs import) run concurrently even in a chrome-capable kit.
        for (const auto* kit : {"web/app@1", "web/library@1"}) {
            const KitWorkspace ws(kit, "node-file-concurrency-pure");
            const std::string test = std::string{kImports} +
                "test('test runner profile', () => assert.ok(process.execArgv.includes('--test-concurrency=4')));\n";
            ws.put("tests/one.test.mjs", test);
            ws.put("tests/two.test.mjs", test);
            const RunReport result = ws.runner->run(ws.request({"tests/one.test.mjs", "tests/two.test.mjs"}));
            CHECK(result.complete && !result.timedOut);
            CHECK_EQ(result.leafCount(), 2);
            CHECK_EQ(result.leafFailed(), 0);
            // a passing test is in its file, though node's TAP names a file only for a failure (calc-haiku-9: every module test read "no test ran")
            std::vector<std::string> files;
            for (const TestResult* t : result.leaves()) files.push_back(t->file);
            std::ranges::sort(files);
            CHECK((files == std::vector<std::string>{"tests/one.test.mjs", "tests/two.test.mjs"}));
            for (const char* file : {"tests/one.test.mjs", "tests/two.test.mjs"}) CHECK_EQ(testFileReading(result, file), file + std::string{": 1 pass"});
            CHECK(!fs::exists(ws.root / ".s0q"));
        }
    }
    {   // Browser tests importing browser.mjs stay serial (--test-concurrency=1).
        const KitWorkspace ws("web/app@1", "node-file-concurrency-browser");
        const std::string test = std::string{kImports} +
            "// references browser.mjs\n"
            "test('test runner profile', () => assert.ok(process.execArgv.includes('--test-concurrency=1')));\n";
        ws.put("tests/one.test.mjs", test);
        ws.put("tests/two.test.mjs", test);
        const RunReport result = ws.runner->run(ws.request({"tests/one.test.mjs", "tests/two.test.mjs"}));
        CHECK(result.complete && !result.timedOut);
        CHECK_EQ(result.leafCount(), 2);
        CHECK_EQ(result.leafFailed(), 0);
    }
}

void checkLoadError()
{
    const KitWorkspace ws("web/app@1", "node-load");
    ws.put("src/add.js", "export const add = (a, b) => a + b;\n");
    ws.put("tests/add.test.mjs", std::string{kImports} + "import { subtract } from '../src/add.js';\ntest('x', () => subtract());\n");
    const RunReport r = ws.runner->run(ws.request({"tests/add.test.mjs"}));
    CHECK_EQ(r.loadErrors.size(), static_cast<std::size_t>(1));
    CHECK_EQ(r.leafCount(), 0);
    CHECK(judged(ws, r).cls == FailureClass::interfaceGap);
}

/// Browser-origin imports must refer to the same files when tests run directly in Node.
void checkBrowserImports()
{
    const KitWorkspace ws("web/app@1", "node browser imports");
    ws.put("vendor/value.js", "export const value = 2;\n");
    ws.put("src/calc.js", "import { value } from '/vendor/value.js';\nexport const calc = () => value + 1;\n");
    ws.put("tests/calc.test.mjs", std::string{kImports} +
        "import { calc } from '/src/calc.js';\n"
        "test('static import', () => assert.equal(calc(), 3));\n"
        "test('dynamic import', async () => assert.equal((await import('/src/calc.js?fresh=1')).calc(), 3));\n");
    const RunReport r = ws.runner->run(ws.request({"tests/calc.test.mjs"}));
    CHECK(r.complete && !r.timedOut && !r.infra && r.loadErrors.empty());
    CHECK_EQ(r.leafCount(), 2);
    CHECK_EQ(r.leafFailed(), 0);
    CHECK(!fs::exists(ws.root / ".s0q"));
}

void checkHangs()
{
    const KitWorkspace ws("web/app@1", "node-hang");
    // A wait that never ends is the test's own limit: the others still run. Node 22 and older limit whole files, so no limit is asked of them.
    const bool eachTest = std::atoi(sub0squad::runTree(std::vector<std::string>{"node", "--version"}, ws.root, sub0squad::Deadline{10s}).output.c_str() + 1) >= 24;
    ws.put("tests/wait.test.mjs", std::string{kImports} +
           "test('waits for ever', () => new Promise((r) => setTimeout(r, 3000)));\ntest('still runs', () => {});\n");
    RunRequest req = ws.request({"tests/wait.test.mjs"});
    req.perTest = 1s;
    const RunReport waited = ws.runner->run(req);
    CHECK(!waited.timedOut);
    CHECK_EQ(waited.leafFailed(), eachTest ? 1 : 0);
    CHECK_EQ(waited.leafCount(), 2);
    const TestResult* t = testNamed(waited, "waits for ever");
    CHECK(t != nullptr && (!eachTest || t->message.find("timed out") != std::string::npos));

    // A loop cannot be interrupted from inside: the run's deadline ends the tree and the verdict says time ran out.
    ws.put("tests/loop.test.mjs", std::string{kImports} + "test('loops', () => { for (;;) {} });\n");
    RunRequest looping = ws.request({"tests/loop.test.mjs"});
    looping.deadline = Deadline{5s};
    looping.perTest = 1s;
    const RunReport looped = ws.runner->run(looping);
    CHECK(looped.timedOut);
    CHECK(judged(ws, looped).forWorker.find("timed out") != std::string::npos);
}

void checkNetworkGuard()
{
    const KitWorkspace ws("web/app@1", "node net");
    // Addresses that reach nothing even if the guard failed: a documentation address and a name that never resolves. The last test is a child of the
    // test process: it is guarded too.
    ws.put("tests/net.test.mjs", std::string{kImports} + R"J(import net from 'node:net';
import { execFileSync } from 'node:child_process';
import { startServer } from '../serve.mjs';
test('an address outside is refused', async () => {
  const error = await new Promise((r) => { const s = net.connect(80, '192.0.2.1'); s.on('error', r); s.on('connect', () => r(null)); });
  assert.match(String(error), /S0Q-NET: 192\.0\.2\.1 is outside this machine/);
});
test('a name outside is refused', async () => {
  await assert.rejects(fetch('http://outside.invalid/'), (e) => /S0Q-NET: outside\.invalid/.test(String(e.cause)));
});
test('this machine is reachable', async () => {
  const s = await startServer(0);
  const r = await fetch('http://127.0.0.1:' + s.address().port + '/');
  assert.equal(r.status, 200);
  await r.text();
  s.close();
});
test('a process the test starts is guarded', () => {
  const out = execFileSync(process.execPath, ['-e', "require('net').connect(80, '192.0.2.1').on('error', (e) => console.log(e.message))"], { encoding: 'utf8' });
  assert.match(out, /S0Q-NET/);
});
)J");
    const RunReport guarded = ws.runner->run(ws.request({"tests/net.test.mjs"}));
    CHECK_EQ(guarded.leafCount(), 4);
    CHECK_EQ(guarded.leafFailed(), 0);
    if (guarded.leafFailed() != 0) std::fprintf(stderr, "%s\n", toJson(guarded).c_str());

    // The guard is the kit's instrument: a workspace that lost it gets it back.
    fs::remove(ws.root / "tests/helpers/net-guard.mjs");
    CHECK_EQ(ws.runner->run(ws.request({"tests/net.test.mjs"})).leafFailed(), 0);
    CHECK(fs::exists(ws.root / "tests/helpers/net-guard.mjs"));

    // With the network asked for, nothing is installed.
    ws.put("tests/open.test.mjs", std::string{kImports} + "test('open', () => assert.doesNotMatch(process.env.NODE_OPTIONS ?? '', /net-guard/));\n");
    RunRequest open = ws.request({"tests/open.test.mjs"});
    open.network = true;
    CHECK_EQ(ws.runner->run(open).leafFailed(), 0);
}

// One browser serves a whole test process. Each page is still alone with its own storage, none is slowed by another in front, and the process ends
// when its tests have, with the pages closed or not asked for again.
void checkSharedBrowser()
{
    const KitWorkspace ws("web/app@1", "node-browser");
    if (!ws.runner->probe(ws.kit).empty()) return;   // no Chrome: checkProbe says what is missing
    ws.put("tests/pages.test.mjs", std::string{kImports} + R"J(import { readdirSync } from 'node:fs';
import { openPage } from './helpers/browser.mjs';
const profiles = () => readdirSync(process.env.S0Q_SCRATCH).filter((name) => name.startsWith('s0q-browser-')).length;
test('two pages share one browser and nothing else', async () => {
  const one = await openPage(), two = await openPage();
  try {
    assert.equal(profiles(), 1);
    await one.eval(() => localStorage.setItem('k', 'one'));
    await one.goto('/'), await two.goto('/');
    assert.equal(await two.eval(() => localStorage.getItem('k')), null);
    await one.eval(() => console.error('only here'));
    await one.waitFor(() => true);
    assert.ok(await one.fps(300) > 5, 'the page behind still animates');
    assert.ok(await two.fps(300) > 5);
    assert.deepEqual(two.errors.filter((e) => e.includes('only here')), []);
  } finally { await one.close(); await two.close(); await two.close(); }
});
test('the browser is still there for the next test', async () => {
  const page = await openPage({ html: '<p>again</p>' });
  try { assert.equal(await page.eval(() => document.querySelector('p').textContent), 'again'); assert.equal(profiles(), 1); } finally { await page.close(); }
});
)J");
    const RunReport r = ws.runner->run(ws.request({"tests/pages.test.mjs"}));
    CHECK(r.complete && !r.timedOut);
    CHECK_EQ(r.leafCount(), 2);
    CHECK_EQ(r.leafFailed(), 0);
    if (r.leafFailed() != 0 || r.timedOut) std::fprintf(stderr, "%s\n", toJson(r).c_str());
    // What the pages were given is on record, page by page; a page of the test's own is no file.
    CHECK_EQ(r.served.size(), std::size_t{2});
    for (const ServedPage& page : r.served) CHECK(page.test == "tests/pages.test.mjs" && !page.files.empty() && page.files.front() == "index.html");
    const auto back = runReportFromJson(toJson(r));
    CHECK(back && back->served == r.served);
}

void checkPrecheck()
{
    const KitWorkspace ws("web/app@1", "node-check");
    ws.put("src/bad.js", "export const a = 1;\nexport function b( {\n");
    ws.put("src/good.js", "export const g = 1;\n");
    ws.put("page.html", "<!doctype html>\n<title>x</title>\n<script>\nlet fine = 1;\n</script>\n<script type=\"module\">\nimport x from './y.js';\nconst = 2;\n</script>\n");
    const std::vector<std::string> files = {"src/bad.js", "src/good.js", "page.html", "package.json"};
    const RunRequest req = ws.request();
    const auto found = ws.runner->precheck(req, files, false);
    CHECK_EQ(found.size(), static_cast<std::size_t>(2));
    if (found.size() == 2) {
        CHECK_EQ(found[0].file, std::string{"src/bad.js"});
        CHECK(found[0].line > 0);
        CHECK(found[0].message.find("SyntaxError") != std::string::npos);
        CHECK_EQ(found[1].file, std::string{"page.html"});
        CHECK_EQ(found[1].line, 8);
    }
    CHECK(!fs::exists(ws.root / ".s0q"));
    GateObservation seen;
    seen.precheck = found;
    CHECK(judge(seen, ws.kit.judge).cls == FailureClass::compileError);
}

void checkDeliver()
{
    const KitWorkspace ws("web/app@1", "node-deliver");
    ws.put("index.html", "<!doctype html><title>x</title><script type=\"module\">import { a } from './src/a.js'; a();</script>\n");
    ws.put("src/a.js", "export function a() {}\n");
    ws.put("tests/a.test.mjs", std::string{kImports} + "import { a } from '../src/a.js';\ntest('a', () => a());\n");
    std::vector<std::string> phases;
    RunRequest req = ws.request(testFilesIn(ws.root, ws.kit.testSuffix));
    CHECK_EQ(req.tests.size(), static_cast<std::size_t>(1));
    req.onPhase = [&](std::string_view phase) { phases.emplace_back(phase); };
    const Delivery done = ws.runner->deliver(req);
    CHECK(done.ok);
    CHECK_EQ(done.passed, 1);
    CHECK_EQ(done.items.size(), static_cast<std::size_t>(3));
    CHECK(fs::exists(ws.root / "standalone.html"));
    CHECK(!fs::exists(ws.root / ".s0q"));
    CHECK(done.verification.find("1 tests passed") == 0);
    CHECK((phases == std::vector<std::string>{"test", "serve"}));

    if (ws.runner->probe(ws.kit).empty()) {
        ws.put("index.html", "<!doctype html><title>x</title><script type=\"module\" src=\"src/a.js?version=1\"></script>\n");
        ws.put("src/orphan.js", "export const orphan = true;\n");
        RunRequest drive = ws.request({"tests/a.test.mjs"});
        drive.drive = true;
        const Delivery driven = ws.runner->deliver(drive);
        CHECK(driven.ok);
        CHECK(driven.driven.find("unreachable/dead modules: src/orphan.js") != std::string::npos);
        CHECK(driven.driven.find("src/a.js") == std::string::npos);
        // Imported is not used: a module whose names are never mentioned again is as dead as one nobody imports.
        ws.put("src/used.js", "export const v = () => 1;\n");
        ws.put("src/unused.js", "export const u = () => 2;\n");
        ws.put("src/main.js", "import { u } from './unused.js';\nimport { v } from './used.js';\nv();\n");
        ws.put("index.html", "<!doctype html><title>x</title><script type=\"module\" src=\"src/a.js\"></script><script type=\"module\" src=\"src/main.js\"></script>\n");
        const Delivery wired = ws.runner->deliver(drive);
        CHECK(wired.driven.find("unreachable/dead modules: src/orphan.js, src/unused.js") != std::string::npos);
        CHECK(wired.driven.find("src/used.js") == std::string::npos);
        ws.put("index.html", R"html(<!doctype html><title>x</title>
<button hidden>Hidden</button><button id="covered" style="position:absolute;top:80px;left:0">Covered</button>
<div style="position:absolute;top:70px;left:0;width:200px;height:60px;z-index:2"></div>
<button id="live" onclick="this.textContent='Activated'">Activate</button>)html");
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"hidden","steps":[{"action":"clickText","text":"Hidden"}]},
          {"id":"missing","steps":[{"action":"click","selector":"#absent"}]},
          {"id":"covered","steps":[{"action":"click","selector":"#covered"}]},
          {"id":"live","steps":[{"action":"clickText","text":"Activate"}],"expect":{"domTextContains":["Activated"]}},
          {"id":"misspelt","steps":[{"action":"eval","code":"1"}]},
          {"id":"scripted","steps":[{"action":"eval","js":"document.querySelector('#live').textContent = 'Set'"}],"expect":{"domTextContains":["Set"]}},
          {"id":"unknown","steps":[{"action":"resize"}]},
          {"id":"element","steps":[],"expect":{"domTextContains":[{"selector":"#covered","text":"Covered"}]}},
          {"id":"elsewhere","steps":[],"expect":{"domTextContains":[{"selector":"#covered","text":"Activate"}]}},
          {"id":"shapeless","steps":[],"expect":{"domTextContains":[7]}},
          {"id":"ninth","steps":[],"expect":{"domTextContains":["Covered"]}}
        ]})json");
        const Delivery journeys = ws.runner->deliver(drive);
        CHECK(journeys.driven.find("check hidden: FAIL") != std::string::npos);
        CHECK(journeys.driven.find("check missing: FAIL") != std::string::npos);
        CHECK(journeys.driven.find("check covered: FAIL") != std::string::npos);
        CHECK(journeys.driven.find("check live: PASS") != std::string::npos);
        CHECK(journeys.driven.find("check misspelt: FAIL (step not understood") != std::string::npos);
        CHECK(journeys.driven.find("check scripted: PASS\n  scripted: ") != std::string::npos);   // said, whatever held: it covers nothing
        CHECK(!fs::exists(ws.root / "drive-scripted.png"));   // a scripted `eval` journey emits no screenshot for visual review
        CHECK(journeys.driven.find("check live: PASS\n  did: ") != std::string::npos);
        CHECK(journeys.driven.find("check unknown: FAIL (step not understood") != std::string::npos);
        CHECK(journeys.driven.find("buttons clicked: 1,") != std::string::npos);
        CHECK(journeys.driven.find("check element: PASS") != std::string::npos);
        CHECK(journeys.driven.find("check elsewhere: FAIL (DOM missing text: Activate in #covered") != std::string::npos);
        CHECK(journeys.driven.find("check shapeless: FAIL (check not understood") != std::string::npos);
        CHECK(journeys.driven.find("check ninth: PASS") != std::string::npos);   // every journey is driven: one kept past the eighth is not left on paper
        CHECK(journeys.driven.find("NOT RUN") == std::string::npos);
        // The check file's shape is the drive's to state: a list given as one value is a list of one, any other field or shape fails its journey by
        // name, a journey the drive cannot run fails alone, and a typed value the field did not take fails (calc-haiku-7: a bare object ended the
        // whole drive; "abc" typed into a number box left it empty and the journey "proved" o6 without reaching the page).
        ws.put("index.html", R"html(<!doctype html><title>x</title><input id="n" type="number"><input id="t"><p id="out">10</p><div id="blank"></div><div style="display:none"><div id="tucked"></div></div><div id="unseen" style="visibility:hidden"></div>)html");
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"bare","steps":[],"expect":{"domTextContains":{"selector":"#out","text":"10"}}},
          {"id":"unknown","steps":[],"expect":{"mustContain":["10"]}},
          {"id":"wrongshape","steps":[],"expect":{"maxErrors":"0"}},
          {"id":"untaken","steps":[{"action":"type","selector":"#n","text":"abc"}]},
          {"id":"badinput","steps":[{"action":"type","selector":"#n","text":"1e999"}]},
          {"id":"partly","steps":[{"action":"type","selector":"#n","text":"12abc"}]},
          {"id":"taken","steps":[{"action":"type","selector":"#t","text":"abc"}]},
          {"id":"absent","steps":[{"action":"type","selector":"#gone","text":"1"}]},
          {"id":"after","steps":[],"expect":{"mustShow":"#out"}},
          {"id":"blank","steps":[],"expect":{"mustShow":["#blank"]}},
          {"id":"tucked","steps":[],"expect":{"mustShow":["#tucked"]}},
          {"id":"unseen","steps":[],"expect":{"mustShow":["#unseen"]}}
        ]})json");
        const Delivery shaped = ws.runner->deliver(drive);
        CHECK(shaped.driven.find("check bare: PASS") != std::string::npos);
        CHECK(shaped.driven.find("check unknown: FAIL (check not understood: no expect field \"mustContain\"") != std::string::npos);
        CHECK(shaped.driven.find("check wrongshape: FAIL (check not understood: maxErrors takes a number") != std::string::npos);
        CHECK(shaped.driven.find("check untaken: FAIL (type: #n did not take \"abc\"") != std::string::npos);
        // What a person can type and no script can set stands in the field as bad input (calc-haiku-11: a journey no product could pass).
        CHECK(shaped.driven.find("check badinput: PASS") != std::string::npos);
        CHECK(shaped.driven.find("check partly: FAIL (type: #n did not take \"12abc\"") != std::string::npos);
        CHECK(shaped.driven.find("check taken: PASS") != std::string::npos);
        CHECK(shaped.driven.find("check absent: FAIL (type target missing: #gone") != std::string::npos);
        CHECK(shaped.driven.find("check after: PASS") != std::string::npos);
        // An empty element takes no room and is shown unless a style hides it (calc-haiku-8: "the result line is empty on load" failed mustShow).
        CHECK(shaped.driven.find("check blank: PASS") != std::string::npos);
        CHECK(shaped.driven.find("check tucked: FAIL (mustShow missing/hidden: #tucked") != std::string::npos);
        CHECK(shaped.driven.find("check unseen: FAIL (mustShow missing/hidden: #unseen") != std::string::npos);
        // `type` presses the field's keys and leaves the focus there, so what is pressed next reaches the page as a person's keys would: Enter in the first
        // field moves on and the digit lands in the second. A list or slider, which keys cannot fill, is set and says so. A failing journey shows its steps.
        ws.put("index.html", R"html(<!doctype html><title>x</title><input id="a" value="old"><input id="b"><select id="op"><option>plus</option><option>minus</option></select>
<input id="r" type="range" max="9"><input id="off" disabled><input id="ro" readonly><div id="note" contenteditable>old</div><button id="go">Go</button><p id="out"></p><p id="keys"></p>
<script>const $ = (id) => document.getElementById(id); let n = 0;
$('a').addEventListener('keydown', (e) => { $('keys').textContent = 'keys ' + ++n; if (e.key === 'Enter') $('b').focus(); });
for (const id of ['op', 'r']) $(id).addEventListener('change', (e) => { $('out').textContent += id + '=' + e.target.value + ' in ' + document.activeElement.id + ';'; });
$('b').addEventListener('input', (e) => { $('out').textContent = 'b holds ' + e.target.value; });</script>)html");
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"moves","steps":[{"action":"type","selector":"#a","text":"6"},{"action":"press","key":"Enter"},{"action":"press","key":"2"}],"expect":{"domTextContains":["b holds 2","keys 2"]}},
          {"id":"picked","steps":[{"action":"type","selector":"#op","text":"minus"},{"action":"type","selector":"#r","text":"7"}],"expect":{"domTextContains":["op=minus in op;r=7 in r;"]}},
          {"id":"editable","steps":[{"action":"type","selector":"#note","text":"new"}],"expect":{"domTextContains":[{"selector":"#note","text":"new"}]}},
          {"id":"disabled","steps":[{"action":"type","selector":"#off","text":"1"}]},
          {"id":"readonly","steps":[{"action":"type","selector":"#ro","text":"1"}]},
          {"id":"nofield","steps":[{"action":"type","selector":"#go","text":"1"}]},
          {"id":"lost","steps":[{"action":"press","key":"2"},{"action":"type","selector":"#a","text":"6"},{"action":"press","key":"Enter"},{"action":"press","key":"Entr"}],"expect":{}}
        ]})json");
        const Delivery typed = ws.runner->deliver(drive);
        if (!typed.driven.contains("check moves: PASS")) std::fprintf(stderr, "%s\n", typed.driven.c_str());
        // a journey that passes says what it did and what then held; one that fails shows its steps
        CHECK(typed.driven.starts_with("drive: opened standalone.html (file:)\n"));
        CHECK(typed.driven.contains("check moves: PASS\n  did: type #a \"6\", press \"Enter\", press \"2\"\n  held: the page holds \"b holds 2\", the page holds \"keys 2\"\n"
                                    "check picked: PASS\n"));
        CHECK(typed.driven.contains("check editable: PASS\n"));
        CHECK(typed.driven.contains("check disabled: FAIL (type: #off did not take the focus"));
        CHECK(typed.driven.contains("check readonly: FAIL (type: #ro did not take \"1\""));
        CHECK(typed.driven.contains("check nofield: FAIL (type: #go is no field that takes text"));
        CHECK(typed.driven.contains("check lost: FAIL (the drive could not run this journey"));
        CHECK(typed.driven.contains("\n  step 1: press \"2\" -> body (no field took it)\n"
                                    "  step 2: type #a \"6\" in body -> input#a, #a holds \"6\"\n"
                                    "  step 3: press \"Enter\" in input#a -> input#b, input#b holds \"\"\n"
                                    "  step 4: press \"Entr\" -> input#b"));
        // What a journey shows is what was looked at on the page: with nothing asked of it, it is a claim only; a check that matched nothing or asked for
        // empty text fails. An error of the load is the journey's own, and a script that did not load is an error. A field the browser marks invalid is noted and fails nothing.
        ws.put("index.html", R"html(<!doctype html><title>x</title><input id="n" type="number"><p id="out">10</p><div id="banner"><button id="dismiss" onclick="this.parentElement.remove()">Dismiss</button></div>)html");
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"nothing","covers":["o1"],"steps":[],"expect":{"maxErrors":0}},
          {"id":"unmatched","steps":[],"expect":{"mustHide":["#gone"],"domTextContains":[{"selector":"#out","text":""},"   "]}},
          {"id":"removed","covers":["o2","o3"],"steps":[{"action":"click","selector":"#dismiss"}],"expect":{"mustHide":["#banner"]}},
          {"id":"nocanvas","steps":[],"expect":{"canvasUnobscured":true}},
          {"id":"substr","steps":[],"expect":{"domTextContains":[{"selector":"#out","text":"1"}]}},
          {"id":"onload","steps":[],"expect":{"mustShow":["#out"]}},
          {"id":"marked","steps":[{"action":"type","selector":"#n","text":"0.5"}],"expect":{"mustShow":["#n"]}},
          {"id":"exact","steps":[{"action":"press","key":"Tab"}],"expect":{"domTextIs":[{"selector":"#n","text":""},{"selector":"#out","text":"10"}],"focused":"#n"}},
          {"id":"inexact","steps":[{"action":"type","selector":"#n","text":"1e999"}],"expect":{"domTextIs":[{"selector":"#n","text":""},{"selector":"#out","text":"1"},{"selector":"#gone","text":""},"10"],"focused":"#out"}},
          {"id":"nowhere","steps":[],"expect":{"focused":["#n"]}}
        ]})json");
        const Delivery shown = ws.runner->deliver(drive);
        if (!shown.driven.contains("check marked: PASS")) std::fprintf(stderr, "%s\n", shown.driven.c_str());
        CHECK(shown.driven.contains("check nothing [o1]: PASS\n  did: nothing, the page as it opened\n  held: nothing on the page was checked, new errors: 0\n"));
        CHECK(shown.driven.contains("check unmatched: FAIL (mustHide checked nothing: #gone never matched in this journey; "
                                    "domTextContains checked nothing: #out was asked for empty text; "
                                    "domTextContains checked nothing: the page was asked for empty text)"));
        CHECK(shown.driven.contains("check removed [o2,o3]: PASS\n  did: click #dismiss\n  held: #banner was removed\n"));
        CHECK(shown.driven.contains("check nocanvas: FAIL (canvasUnobscured checked nothing: no canvas is shown)"));
        CHECK(shown.driven.contains("check substr: PASS\n  did: nothing, the page as it opened\n  held: #out holds \"10\" (contains \"1\")\n"));
        const std::string obs = observableTable({"the page calculates", "the banner is dismissed", "the score updates"}, readDrive(shown.driven));
        CHECK(obs.contains("| o1 | the page calculates | claimed by `nothing`") && !obs.contains("shown by `nothing`"));
        CHECK(obs.contains("| o2 | the banner is dismissed | shown by `removed`"));
        CHECK(obs.contains("| o3 | the score updates | claimed by `removed` (only visibility was checked;"));
        CHECK(shown.driven.contains("check onload: PASS\n  did: nothing, the page as it opened\n  held: #out is shown\n"));
        CHECK(shown.driven.contains("  note: the browser marks #n invalid after \"0.5\" was typed (stepMismatch"));
        // The whole text, the empty field and the focus are facts of their own; a field whose text the browser cannot read is not empty (calc-haiku-qt-3).
        CHECK(shown.driven.contains("  held: #n is empty, #out holds exactly \"10\", #n has the focus\n"));
        CHECK(shown.driven.contains("check inexact: FAIL (#n holds \"(text the field cannot read)\", not exactly \"\"; #out holds \"10\", not exactly \"1\"; nothing matches #gone, whose text is to be \"\"; "
                                    "check not understood: domTextIs takes {selector, text}, not \"10\"; the focus is on input#n, not on #out)"));
        CHECK(shown.driven.contains("check nowhere: FAIL (check not understood: focused takes a string"));
        // A scripted `eval` journey that mutates page layout (e.g. `document.documentElement.style.width = '320px'`) emits no
        // screenshot of its own and reloads a clean page before any subsequent journey or `drive.png` (calc-qwen-2-localised).
        ws.put("index.html", R"html(<!doctype html><title>x</title><body style="margin:0"><main style="width:400px;margin:0 auto"><button id="go" style="margin:0">Go</button><p id="w" style="margin:0"></p></main>
<script>document.getElementById('w').textContent = String(document.documentElement.clientWidth);</script></body>)html");
        ws.put("drive-narrow-viewport.png", "stale");
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"narrow-viewport","steps":[{"action":"eval","js":"document.documentElement.style.width='320px'"},{"action":"screenshot","name":"narrow-step"}],"expect":{"mustShow":["#go"]}}
        ]})json");
        const Delivery evalLast = ws.runner->deliver(drive);
        CHECK(evalLast.driven.contains("check narrow-viewport: PASS\n  scripted: "));
        CHECK(!fs::exists(ws.root / "drive-narrow-viewport.png"));
        CHECK(!fs::exists(ws.root / "drive-narrow-step.png"));
        CHECK(fs::exists(ws.root / "drive.png"));
        CHECK(evalLast.driven.contains("controls 1280 px wide (CSS px, width x height): content margins left 440,"));
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"narrow-viewport","steps":[{"action":"eval","js":"document.documentElement.style.width='320px'; document.getElementById('w').textContent='320';"}],"expect":{"mustShow":["#go"]}},
          {"id":"after-eval","freshPage":false,"steps":[],"expect":{"domTextIs":[{"selector":"#w","text":"1280"}]}}
        ]})json");
        const Delivery evalThenNext = ws.runner->deliver(drive);
        CHECK(evalThenNext.driven.contains("check after-eval: PASS"));
        CHECK(!fs::exists(ws.root / "drive-narrow-viewport.png"));
        CHECK(fs::exists(ws.root / "drive-after-eval.png"));
        // A page that cannot be one file is driven as it is delivered, served; the one file of an earlier version is not opened for it.
        ws.put("index.html", "<!doctype html><title>x</title><p id=\"out\">10</p><script>fetch('src/a.js');</script>\n");
        const Delivery servedOnly = ws.runner->deliver(drive);
        CHECK(servedOnly.driven.starts_with("drive: opened index.html (http:)\n") && !fs::exists(ws.root / "standalone.html"));
        // A page that hangs is not checked, and says where: the time is the runner's, and grows with the journeys. The journeys before it stand.
        ws.put("index.html", R"html(<!doctype html><title>x</title><p id="out">10</p>)html");
        ws.put("project-checks.json", R"json({"journeys":[
          {"id":"first","steps":[],"expect":{"mustShow":["#out"]}},
          {"id":"stuck","steps":[{"action":"eval","js":"for (;;) ;"}]}
        ]})json");
        RunRequest hurried = drive;
        hurried.perCheck = std::chrono::seconds(3);
        const Delivery hung = ws.runner->deliver(hurried);
        if (!hung.driven.contains("running journey stuck")) std::fprintf(stderr, "%s\n", hung.driven.c_str());
        CHECK(hung.driven.starts_with("drive: not checked: it did not finish in ") && hung.driven.contains("s; it was running journey stuck\ncheck first: PASS\n"));
        // With no journeys the drive clicks what a person could: not a hidden button, and not one something covers.
        fs::remove(ws.root / "project-checks.json");
        ws.put("index.html", R"html(<!doctype html><title>x</title><button hidden>Hidden</button><button style="position:absolute;top:80px;left:0" onclick="throw new Error('covered was clicked')">Covered</button>
<div style="position:absolute;top:70px;left:0;width:200px;height:60px;z-index:2"></div><button onclick="this.textContent='Activated'">Activate</button>)html");
        const Delivery probed = ws.runner->deliver(drive);
        CHECK(probed.driven.contains("errors: 0, canvases: 0, buttons clicked: 1, domChanged: true"));
        ws.put("project-checks.json", "{\"journeys\": [");
        CHECK(ws.runner->deliver(drive).driven.find("check project-checks: FAIL (project-checks.json is not JSON") != std::string::npos);
        // ...and the prompt that asks for the file names exactly the fields the drive reads
        const std::string steps = renderPrompt("validator/journey-steps", surfaceValues(ws.kit));
        const auto from = steps.find("`expect` fields");
        const std::string fieldsLine = from == std::string::npos ? std::string{} : steps.substr(from, steps.find('\n', from) - from);
        std::size_t named = 0;
        for (const auto& [name, shape] : journeyExpectFields()) { CHECK(fieldsLine.contains("`" + name + "`")); ++named; }
        CHECK(named == static_cast<std::size_t>(std::ranges::count(fieldsLine, '`')) / 2 - 2);   // the field names, beside `expect` and `{"selector","text"}`
        // ...and every action of each surface's drive (`fill` is read, not asked for)
        for (const auto& [surface, window] : {std::pair{Surface::Kind::page, false}, std::pair{Surface::Kind::window, true}}) {
            const std::string prose = renderPrompt("validator/journey-steps", {{"window", window}});
            for (const JourneyAction& action : journeyActions(surface))
                if (action.name != "fill") CHECK(prose.contains("`" + action.name + "`"));
        }

    }

    ws.put("index.html", "<!doctype html><title>x</title><script type=\"module\" src=\"src/gone.js\"></script>\n");
    const Delivery missing = ws.runner->deliver(ws.request({"tests/a.test.mjs"}));
    CHECK(!missing.ok && missing.failed == "serve" && !missing.problems.empty());

    ws.put("tests/a.test.mjs", std::string{kImports} + "test('a', () => assert.fail('no'));\n");
    RunRequest undriven = ws.request({"tests/a.test.mjs"});
    undriven.drive = true;
    const Delivery failing = ws.runner->deliver(undriven);
    CHECK(failing.driven == "drive: not checked: the delivery stopped before it, at 'tests'\n");   // asked for and not done is said, never left to an earlier drive's text
    CHECK(!failing.ok && failing.failed == "tests" && failing.program("tests") != nullptr);
}

}  // namespace

int main()
{
    checkPassAndFail();
    checkFileConcurrency();
    checkLoadError();
    checkBrowserImports();
    checkHangs();
    checkNetworkGuard();
    checkSharedBrowser();
    checkPrecheck();
    checkDeliver();
    checkProbe(KitWorkspace("web/app@1", "node-probe"));
    return finish();
}
