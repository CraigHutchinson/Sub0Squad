#include "sub0squad/harness_web.hpp"
#include "sub0squad/harness_common.hpp"
#include "sub0squad/qa.hpp"

#include "json_util.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/plan.hpp"

#include <print>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;
using namespace harnessutil;

namespace {

// ---- the blueprint: a plan-2 written by hand, standing in for a frontier architect -----------------------------------------------
const char* kCalculatorWeb = R"JSON({
  "schema": "plan-2",
  "task": "calculator-web",
  "harness": "web-static",
  "project": "sci-calc",
  "scaffold": [
    { "path": "src/calc.js", "content": "// harness stub: the developer replaces this file\nexport function evaluate(expr, options = {}) { /* stub: returns undefined, never throws, so value tests and error tests both fail against it */ }\n" },
    { "path": "src/lexer.js", "content": "// harness stub: the developer replaces this file\nexport function tokenize(text) { /* stub: returns undefined */ }\n" },
    { "path": "src/functions.js", "content": "// harness stub: the developer replaces this file\nexport function constant(name) { /* stub */ }\nexport function callFunction(name, args, degrees = false) { /* stub */ }\nexport function factorial(n) { /* stub */ }\n" },
    { "path": "src/ui.js", "content": "// harness stub: the developer replaces this file\nexport function mount(document, evaluate) { /* stub: does nothing */ }\n" }
  ],
  "reasons": [
    "task is a web page with testable logic: the engine and the page are separate deliverables with a clear interface",
    "triage: complexity 3, known blueprint, no architect or project manager needed",
    "test-first: a tester item writes tests from the contract, the developer item is graded by tests it did not write",
    "decision: split into 4 items (2 testers, 2 developers)"
  ],
  "items": [
    {
      "id": "test-engine", "title": "Engine tests", "persona": "tester", "complexity": 2,
      "goal": "Write tests for the calculator expression engine before it exists",
      "files": ["tests/eval.test.mjs"], "deps": [],
      "card": {
        "context": "A developer will implement the engine against your tests, so they must be correct and specific.",
        "contract": "src/calc.js exports evaluate(expr, options) returning a number. expr is a string; options.degrees (boolean, default false) makes sin cos tan take degrees and asin acos atan return degrees. Operators: + - * / % ^ (right associative; binds tighter than unary minus, so -2^2 is -4), postfix ! (factorial), parentheses, unary + and -. Numbers: 12, 1.5, .5, 1.5e2. Constants: pi e tau. One-argument functions: sin cos tan asin acos atan sinh cosh tanh ln log (base 10) log2 sqrt cbrt abs exp floor ceil round fact. Two-argument functions: pow min max. Invalid input must throw an Error: division or modulo by zero, unknown names or functions, wrong argument count, sqrt of a negative, unbalanced parentheses, a trailing operator, unexpected characters.",
        "acceptance": [
          "uses node:test and node:assert/strict and imports { evaluate } from '../src/calc.js'",
          "at least 10 test cases: operators, precedence, ^ associativity, factorial, decimals, constants, radians and degrees, logs, two-argument functions, error cases",
          "floating point results are compared with a tolerance of 1e-9, never with strict equality",
          "tests do not depend on each other"
        ],
        "include": [], "notes": ["Output only tests/eval.test.mjs"]
      },
      "gate": { "kind": "node-test", "tests": ["tests/eval.test.mjs"], "minTests": 8, "mustFailOnStub": true }
    },
    {
      "id": "dev-engine", "title": "Expression engine", "persona": "developer", "complexity": 3,
      "goal": "Implement the expression engine so the provided tests pass",
      "files": ["src/calc.js"], "deps": ["test-engine"],
      "card": {
        "context": "Replace the stub src/calc.js with a real implementation; the tests below are the specification.",
        "contract": "export function evaluate(expr, options = {}) returning a number; options.degrees switches trig functions to degrees. Support + - * / % ^ (right associative, tighter than unary minus), postfix !, parentheses, constants pi e tau, functions sin cos tan asin acos atan sinh cosh tanh ln log log2 sqrt cbrt abs exp floor ceil round fact, and pow min max. Throw an Error with a clear message on any invalid input.",
        "acceptance": ["every test in tests/eval.test.mjs passes", "plain ES module, no dependencies, no eval() and no new Function()"],
        "include": ["tests/eval.test.mjs"],
        "notes": ["A small recursive descent parser works well: expression -> term -> unary -> power -> postfix -> primary", "Output only src/calc.js"]
      },
      "gate": { "kind": "node-test", "tests": ["tests/eval.test.mjs"], "minTests": 8, "mustFailOnStub": false }
    },
    {
      "id": "test-ui", "title": "Page tests", "persona": "tester", "complexity": 2,
      "goal": "Write tests for the calculator page's behaviour using the harness fake DOM",
      "files": ["tests/ui.test.mjs"], "deps": [],
      "card": {
        "context": "A developer will build the page against your tests. The fake DOM replaces a browser.",
        "contract": "src/ui.js exports mount(document). It uses #expr (input, .value), #result (output, .textContent), #degrees (checkbox, .checked) and every button[data-key] from document.querySelectorAll('button[data-key]'). Clicking a button appends its data-key to #expr.value, except: 'C' clears #expr and #result; 'DEL' removes the last character of #expr; '=' evaluates #expr.value with evaluate(value, { degrees: #degrees.checked }) from ./calc.js and sets #result.textContent to the number, or to 'Error: ' + message if it throws. A keydown event with key 'Enter' on #expr also evaluates. index.html contains elements with ids expr, result and degrees, a button with data-key=\"=\", and <script type=\"module\" src=\"src/ui.js\">. The harness file tests/helpers/dom-stub.mjs is a fake DOM: const { document, add } = createDom(); add(tag, { id, dataset }) puts an element in the page and returns it (it does not read index.html, so the test adds #expr, #result, #degrees and one button per key it presses with add('button', { dataset: { key } })); elements have value, textContent, checked, click() and dispatch(type, props).",
        "acceptance": [
          "imports createDom from './helpers/dom-stub.mjs', mount from '../src/ui.js', and uses node:test and node:assert/strict",
          "at least 6 tests: building an expression, equals, clear, delete, error display, the Enter key, degrees mode, and one that reads index.html with node:fs and checks the required ids",
          "each test creates its own page with createDom(), adds the elements, then calls mount(document)"
        ],
        "include": [], "notes": ["Output only tests/ui.test.mjs"]
      },
      "gate": { "kind": "node-test", "tests": ["tests/ui.test.mjs"], "minTests": 6, "mustFailOnStub": true }
    },
    {
      "id": "dev-ui", "title": "Calculator page", "persona": "developer", "complexity": 2,
      "goal": "Build the page, its script and its style so the provided tests pass and it works in a browser",
      "files": ["index.html", "src/ui.js", "style.css"], "deps": ["test-ui", "dev-engine"],
      "card": {
        "context": "Replace the stubs index.html and src/ui.js; add style.css. The tests below are the specification.",
        "contract": "src/ui.js: export function mount(document) as described in the tests; import { evaluate } from './calc.js'; at the end call mount(document) when typeof document !== 'undefined'. index.html: a page with <input id=\"expr\">, <output id=\"result\">, <input type=\"checkbox\" id=\"degrees\"> with a label, and a button for each key as <button data-key=\"KEY\">KEY</button>, then <script type=\"module\" src=\"src/ui.js\"></script>, and <link rel=\"stylesheet\" href=\"style.css\">. Keys: 0-9 . + - * / % ^ ( ) ! pi e sin( cos( tan( asin( acos( atan( ln( log( sqrt( C DEL =",
        "acceptance": ["every test in tests/ui.test.mjs passes", "the page works in a browser served by node serve.mjs", "style.css is simple and readable, no frameworks"],
        "include": ["tests/ui.test.mjs"],
        "notes": ["Format the result with Number(value.toPrecision(12)) so 0.1+0.2 shows 0.3", "Output index.html, src/ui.js and style.css"]
      },
      "gate": { "kind": "node-test", "tests": ["tests/ui.test.mjs"], "minTests": 6, "mustFailOnStub": false }
    }
  ]
}
)JSON";

}  // namespace

std::string webFailureExcerpt(const std::string& tapOutput) { return parseTap(tapOutput).excerpt; }

std::string pageScriptSyntax(const fs::path& root, const std::string& rel)
{
    const std::string html = slurp(root / rel);
    if (html.empty()) return {};
    const auto lower = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    const std::string low = lower(html);
    std::error_code ec;
    const fs::path scratch = fs::temp_directory_path(ec) / ("s0q-page-script-" + std::to_string(sub0platform::currentProcess()));
    fs::create_directories(scratch, ec);
    std::string problems;
    int number = 0;
    for (std::size_t at = low.find("<script"); at != std::string::npos; at = low.find("<script", at + 1)) {
        const std::size_t tagEnd = low.find('>', at);
        if (tagEnd == std::string::npos) break;
        const std::string tag = low.substr(at, tagEnd - at);
        const std::size_t close = low.find("</script", tagEnd);
        if (close == std::string::npos) break;
        ++number;
        const bool module = tag.find("module") != std::string::npos;
        if (tag.find(" src") != std::string::npos) continue;                                   // loaded from a file: that file is checked on its own
        if (tag.find("type") != std::string::npos && !module && tag.find("javascript") == std::string::npos) continue;   // a template or data block
        const std::string body = html.substr(tagEnd + 1, close - tagEnd - 1);
        const int firstLine = 1 + static_cast<int>(std::count(html.begin(), html.begin() + static_cast<std::ptrdiff_t>(tagEnd + 1), '\n'));   // the page's line the script starts on
        const fs::path file = scratch / ("script-" + std::to_string(number) + (module ? ".mjs" : ".js"));
        { std::ofstream o(file, std::ios::binary | std::ios::trunc); o << body; }
        const Cmd c = run({"node", "--check", file.string()}, scratch, 15);
        if (c.exitCode == 0) continue;
        std::istringstream in(c.output);
        std::string first, line, shown;
        std::getline(in, first);                                                               // "<file>:<line>"
        const std::size_t colon = first.rfind(':');
        const int scriptLine = colon == std::string::npos ? 0 : std::atoi(first.c_str() + colon + 1);
        int n = 0;
        while (std::getline(in, line) && n < 4) { if (line.find("node:internal") != std::string::npos || line.empty()) continue; shown += "  " + line.substr(0, 200) + "\n"; ++n; }
        problems += "syntax error in " + rel + ", script " + std::to_string(number) + (scriptLine > 0 ? ", line " + std::to_string(firstLine + scriptLine - 1) : std::string{}) + ":\n" + shown;
    }
    fs::remove_all(scratch, ec);
    return problems;
}

std::string blueprintJson(const std::string& name) { return name == "calculator-web" ? std::string{kCalculatorWeb} : std::string{}; }

// ---- gate: the shared flow with web hooks ----------------------------------------------------------------------------------------
namespace {

std::string webPrecheck(const fs::path& out, const fs::path& ws)
{
    // The cheapest check first: does every file the attempt wrote even parse? `node --check` names the file, the line and the token, where a test run only says
    // "1 test ran" (the first real failures were truncated and mixed-format files that no test could load).
    std::string syntax;
    for (auto& e : fs::recursive_directory_iterator(out)) {
        const std::string ext = e.path().extension().string();
        if (e.is_regular_file() && (ext == ".html" || ext == ".htm")) syntax += pageScriptSyntax(out, fs::relative(e.path(), out).generic_string());   // a page's inline scripts
        if (!e.is_regular_file() || (ext != ".js" && ext != ".mjs")) continue;
        const std::string rel = fs::relative(e.path(), out).generic_string();
        const Cmd c = run({"node", "--check", (ws / rel).string()}, ws, 15);
        if (c.exitCode == 0) continue;
        std::istringstream in(c.output);
        std::string line, shown;
        int n = 0;
        while (std::getline(in, line) && n < 6) { if (line.find("node:internal") != std::string::npos || line.empty()) continue; shown += "  " + line.substr(0, 200) + "\n"; ++n; }
        syntax += "syntax error in " + rel + ":\n" + shown;
    }
    return syntax.empty() ? syntax : syntax + "The code does not parse, so no test could run. Fix the syntax first.";
}

std::string webBuildAndRun(const fs::path& ws, const std::vector<std::string>& tests, Tap& tap, bool& timedOut)
{
    std::vector<std::string> cmd = {"node", "--test", "--test-reporter=tap"};
    for (const auto& t : tests) cmd.push_back(t);
    const Cmd r = run(cmd, ws, 90);
    timedOut = r.timedOut;
    tap = parseTap(r.output);
    if (r.timedOut) return {};
    if (tap.tests < 0) return "the test runner produced no result:\n" + r.output.substr(0, 700);
    // A test file that crashes while loading (a read at the top of the file, an import that does not exist) counts as one failed test with the message
    // "test failed": say what the runner actually reported, or the model cannot know what to fix.
    int shown = 0;
    std::istringstream in(r.output);
    for (std::string line; std::getline(in, line) && shown < 4;)
        if (line.find("Error") != std::string::npos || line.find("ENOENT") != std::string::npos || line.find("Cannot find") != std::string::npos) { tap.note += "  " + line.substr(0, 200) + "\n"; ++shown; }
    // A passing near-miss is judged by the shared flow; a run that exited non-zero with no failing test is still a failure.
    if (r.exitCode != 0 && tap.fail == 0) tap.fail = 1;
    return {};
}

}  // namespace

namespace {
const GateHooks& webHooks() { static const GateHooks hooks = {&webScaffold, &webPrecheck, &webBuildAndRun}; return hooks; }
}  // namespace

std::string checkWebPlanScaffold(const std::string& planJson)
{
    const auto plan = Plan::fromJson(planJson);
    if (!plan) return {};   // the plan's own checks say what is wrong with it
    std::string missing;
    for (const auto& item : plan->items) {
        if (item.persona != "developer") continue;
        for (const auto& file : item.files) {
            if (!file.ends_with(".js") && !file.ends_with(".mjs")) continue;
            if (std::none_of(plan->scaffold.begin(), plan->scaffold.end(), [&](const PlanFile& f) { return f.path == file; }))
                missing += "the plan has no stub for '" + file + "' (item '" + item.id + "'): add a scaffold file block for it that exports every name the tests import, with bodies that do nothing and never throw\n";
        }
    }
    const bool page = std::any_of(plan->items.begin(), plan->items.end(), [](const WorkItem& i) {
        return i.persona == "developer" && std::find(i.files.begin(), i.files.end(), "index.html") != i.files.end(); });
    if (!page)
        missing += "no developer item writes index.html: it is the page a person opens, and nothing assembles it after the items. Add it to a developer item (with its "
                   "tester item; the tests read index.html as text) that depends on the modules it loads; when the request asks for a single file, one item writes "
                   "all of index.html with its CSS and script embedded, and it loads no module\n";
    // A developer item is written with sight of what it depends on only: one that wires modules without depending on their items writes them blind.
    // The page depends on every module's item; any other item on those its card says it imports from.
    const auto reaches = [&](const WorkItem& from, const std::string& id) {
        std::vector<std::string> todo = from.deps;
        for (std::size_t n = 0; n < todo.size(); ++n) {
            if (todo[n] == id) return true;
            for (const auto& i : plan->items) {
                if (i.id != todo[n]) continue;
                for (const auto& d : i.deps)
                    if (std::find(todo.begin(), todo.end(), d) == todo.end()) todo.push_back(d);
            }
        }
        return false;
    };
    for (const auto& item : plan->items) {
        if (item.persona != "developer") continue;
        const bool wiresAll = std::find(item.files.begin(), item.files.end(), "index.html") != item.files.end();
        const std::string card = item.card.context + "\n" + item.card.contract;
        for (const auto& other : plan->items) {
            if (other.id == item.id || other.persona != "developer") continue;
            for (const auto& file : other.files) {
                if (!file.ends_with(".js") && !file.ends_with(".mjs")) continue;
                const bool named = card.find("from " + file) != std::string::npos || card.find("from '" + file) != std::string::npos || card.find("from './" + file) != std::string::npos;
                if ((wiresAll || named) && !reaches(item, other.id))
                    missing += "item '" + item.id + "' loads '" + file + "' but does not depend on item '" + other.id + "': add it to deps\n";
            }
        }
    }
    if (!missing.empty() || plan->scaffold.empty()) return missing;
    std::error_code ec;
    const fs::path ws = fs::temp_directory_path(ec) / ("s0q-web-scaffold-" + std::to_string(sub0platform::currentProcess()) + "-" + std::to_string(reinterpret_cast<std::uintptr_t>(&planJson)));
    fs::remove_all(ws, ec);
    writeScaffold(*plan, webScaffold(), ws);
    std::string broken;
    for (const auto& f : plan->scaffold) {
        if (!f.path.ends_with(".js") && !f.path.ends_with(".mjs")) continue;
        const Cmd c = run({"node", "--check", (ws / f.path).string()}, ws, 15);
        if (c.exitCode != 0) broken += "the stub '" + f.path + "' does not parse:\n" + c.output.substr(0, 400) + "\n";
    }
    fs::remove_all(ws, ec);
    return broken;
}

int runHarnessGate(const std::vector<std::string>& args) { return runGateFlow(webHooks(), args); }
std::string runWebPrecheck(const std::vector<std::string>& args) { return runPrecheckFlow(webHooks(), args); }

// ---- integrator -----------------------------------------------------------------------------------------------------------------
int runHarnessIntegrate(const std::vector<std::string>& args)
{
    const auto a = parseArgs(args);
    const fs::path dir = one(a, "workflow-dir");
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) { std::printf("INTEGRATION FAIL: %s\n", plan.error().c_str()); return 1; }
    const fs::path project = dir / "project";
    std::error_code ec;
    fs::remove_all(project, ec);
    events::progress(0, 3, "merge");
    writeScaffold(*plan, webScaffold(), project);
    for (const auto& it : plan->items) {
        const fs::path acc = dir / "items" / it.id / "accepted";
        if (!fs::exists(acc)) { std::printf("INTEGRATION FAIL: item '%s' has no accepted output\n", it.id.c_str()); return 1; }
        copyTree(acc, project);
    }
    events::progress(1, 3, "test");
    // The test files by name: node 22 and later no longer take a directory (`node --test tests/` looks for a module named `tests`).
    std::vector<std::string> suite = {"node", "--test", "--test-reporter=tap"};
    std::vector<std::string> testFiles;
    for (const auto& e : fs::directory_iterator(project / "tests", ec))
        if (e.is_regular_file() && e.path().filename().string().ends_with(".test.mjs")) testFiles.push_back("tests/" + e.path().filename().string());
    std::sort(testFiles.begin(), testFiles.end());
    suite.insert(suite.end(), testFiles.begin(), testFiles.end());
    const Cmd t = run(suite, project, 120);
    const Tap tap = parseTap(t.output);
    if (t.exitCode != 0 || tap.fail != 0 || tap.tests < 1) { std::printf("INTEGRATION FAIL: the whole suite: %d of %d failed\n%s\n", tap.fail, tap.tests, tap.excerpt.c_str()); return 1; }
    events::progress(2, 3, "serve");
    // What THIS page loads, not a fixed list: the page is not the harness's stub, every local file it (and each module it imports) names is served and is not
    // a stub, and the tests are not served. Script and style bodies and comments are cut first, so markup written inside them is not taken for a reference.
    const char* script = R"JS(import { startServer } from './serve.mjs';
const s = await startServer(0);
const base = 'http://127.0.0.1:' + s.address().port + '/';
const bad = [];
const page = await fetch(base);
const html = page.status === 200 ? await page.text() : '';
if (page.status !== 200) bad.push('/ -> ' + page.status);
else if (html.trim() === '<!doctype html><title>stub</title>') bad.push('index.html is still the harness stub: no item wrote the page');
const queue = [];
const add = (ref, from) => {
  if (!ref || /^([a-z][a-z0-9+.-]*:|\/\/|#)/i.test(ref)) return;
  queue.push([new URL(ref, from).href, ref]);
};
const imports = (code, from) => {
  for (const m of code.matchAll(/^\s*(?:import|export)\s+(?:[^'";]*?\sfrom\s+)?['"](\.{0,2}\/[^'"]+)['"]/gm)) add(m[1], from);
};
const markup = html.replace(/<!--[\s\S]*?-->/g, '').replace(/(<(script|style)\b[^>]*>)([\s\S]*?)(<\/\2\s*>)/gi, (all, open, tag, body, close) => {
  if (tag.toLowerCase() === 'script') imports(body, base);
  return open + close;
});
for (const m of markup.matchAll(/<(script|img|source|audio|video|iframe|link)\b[^>]*?\s(src|href)\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+))/gi)) {
  if ((m[1].toLowerCase() === 'link') === (m[2].toLowerCase() === 'href')) add(m[3] ?? m[4] ?? m[5], base);
}
const seen = new Set();
while (queue.length) {
  const [url, ref] = queue.shift();
  if (seen.has(url)) continue;
  seen.add(url);
  const r = await fetch(url);
  if (r.status !== 200) { bad.push('the page loads ' + ref + ' -> ' + r.status); continue; }
  const body = await r.text();
  if (body.startsWith('// harness stub:')) bad.push('the page loads ' + ref + ', which is still the harness stub');
  else if (/\.m?js$/.test(new URL(url).pathname)) imports(body, url);
}
for (const test of process.argv.slice(1)) {
  if ((await fetch(base + test)).status !== 404) bad.push('tests are served: ' + test);
}
s.close();
if (bad.length) { console.log(bad.join('; ')); process.exit(1); }
console.log('served ok');
)JS";
    std::vector<std::string> serve = {"node", "--input-type=module", "-e", script};
    serve.insert(serve.end(), testFiles.begin(), testFiles.end());
    const Cmd s = run(serve, project, 30);
    if (s.exitCode != 0) { std::printf("INTEGRATION FAIL: serve check: %s\n", s.output.substr(0, 500).c_str()); return 1; }
    // One file that opens from disk: a browser refuses a module loaded from file://, so the page and what it loads are assembled into standalone.html.
    // Modules become data: URLs behind an import map (only their relative specifiers are rewritten, so their meaning is unchanged), classic scripts and
    // style sheets are inlined. A local reference that cannot be carried along fails the integration.
    const char* assemble = R"JS(import { readFileSync, writeFileSync, existsSync, statSync } from 'node:fs';
import { posix } from 'node:path';
const isLocal = (r) => !!r && !/^([a-z][a-z0-9+.-]*:|\/\/|#)/i.test(r);
const resolve = (ref, from) => { const p = ref.split(/[?#]/)[0]; return posix.normalize(p.startsWith('/') ? p.slice(1) : posix.join(posix.dirname(from), p)); };
const exists = (f) => !f.startsWith('..') && existsSync(f) && statSync(f).isFile();
const map = {};
const bad = [];
// What no assembly can carry: a page opened from disk may not read a local file from script. Such a page is still a good served page.
const served = [];
const reads = (code, from) => { for (const m of code.matchAll(/\b(fetch|new\s+(?:Shared)?Worker)\s*\(\s*(['"])([^'"\n]+)\2/g)) if (isLocal(m[3])) served.push(from + ' reads the local file ' + m[3] + ' from script'); };
const missing = (code, from) => { for (const m of code.matchAll(/^\s*(?:import|export)\s+(?:[^'";]*?\sfrom\s+)?['"](\.{0,2}\/[^'"]+)['"]/gm)) if (!exists(resolve(m[1], from))) bad.push(from + ' imports ' + m[1] + ', which no file provides'); };
const rewrite = (code, from) => (reads(code, from), missing(code, from), code).replace(/(\bfrom\s*|\bimport\s*\(?\s*)(['"])(\.{0,2}\/[^'"\n]+)\2/g, (all, lead, q, ref) => {
  const f = resolve(ref, from);
  if (!exists(f)) return all;
  load(f);
  return lead + q + 's0q/' + f + q;
});
function load(f) {
  const name = 's0q/' + f;
  if (name in map) return;
  map[name] = '';
  map[name] = 'data:text/javascript;base64,' + Buffer.from(rewrite(readFileSync(f, 'utf8'), f)).toString('base64');
}
const attr = (tag, name) => { const m = tag.match(new RegExp('\\s' + name + '\\s*=\\s*(?:"([^"]*)"|\'([^\']*)\'|([^\\s"\'>]+))', 'i')); return m ? (m[1] ?? m[2] ?? m[3]) : null; };
let html = readFileSync('index.html', 'utf8');
html = html.replace(/<link\b[^>]*>/gi, (tag) => {
  const href = attr(tag, 'href');
  if (!/stylesheet/i.test(attr(tag, 'rel') ?? '') || !isLocal(href)) return tag;
  const f = resolve(href, 'index.html');
  if (!exists(f)) return tag;
  return '<style>\n' + readFileSync(f, 'utf8').replace(/<\/style/gi, '<\\/style') + '\n</style>';
});
html = html.replace(/(<script\b[^>]*>)([\s\S]*?)(<\/script\s*>)/gi, (all, open, body, close) => {
  const module = /^module$/i.test(attr(open, 'type') ?? '');
  const src = attr(open, 'src');
  if (src !== null) {
    if (!isLocal(src)) return all;
    const f = resolve(src, 'index.html');
    if (!exists(f)) return all;
    if (module) { load(f); return '<script type="module">import "s0q/' + f + '";' + close; }
    reads(readFileSync(f, 'utf8'), f);
    // An inline script ignores defer and async, so one that has either keeps its src, as a data: URL.
    if (/\s(defer|async)(\s|=|>|\/)/i.test(open)) return open.replace(/(\ssrc\s*=\s*)("[^"]*"|'[^']*'|[^\s"'>]+)/i, (a, lead) => lead + '"data:text/javascript;base64,' + readFileSync(f).toString('base64') + '"') + close;
    return '<script>\n' + readFileSync(f, 'utf8').replace(/<\/script/gi, '<\\/script') + '\n' + close;
  }
  if (module) return open + rewrite(body, 'index.html') + close;
  reads(body, 'index.html');
  return all;
});
if (Object.keys(map).length) {
  const tag = '<script type="importmap">' + JSON.stringify({ imports: map }) + '</script>\n';
  const at = html.search(/<script\b/i);
  html = html.slice(0, at) + tag + html.slice(at);
}
if (bad.length) { console.log(bad.join('; ')); process.exit(1); }
if (served.length) { console.log(served.join('; ')); process.exit(2); }
writeFileSync('standalone.html', html);
console.log('assembled ' + Object.keys(map).length + ' module(s)');
)JS";
    const Cmd oneFile = run({"node", "--input-type=module", "-e", assemble}, project, 30);
    const bool servedOnly = oneFile.exitCode == 2;   // it reads local files from script: delivered as a served site, with a warning
    if (servedOnly) std::printf("WARNING: no single file, the page must be served: %s\n", oneFile.output.substr(0, 500).c_str());
    else if (oneFile.exitCode != 0) { std::printf("INTEGRATION FAIL: the page cannot open from disk as one file: %s\n", oneFile.output.substr(0, 500).c_str()); return 1; }
    // web.drive (SUB0SQUAD_WEB_DRIVE=1, off by default): drive the built page in headless Chrome over its debugging protocol and write what was seen to
    // drive.txt. Report only: it never fails the integration. It judges generically (errors, buttons, whether a 2d canvas ever changes), not what the request asked.
    if (const char* on = std::getenv("SUB0SQUAD_WEB_DRIVE"); on && std::string_view{on} == "1") {
        const char* drive = R"JS(import { spawn } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
const notChecked = (why) => { console.log('drive: not checked: ' + why); process.exit(0); };
if (!existsSync('standalone.html')) notChecked('there is no one-file page');
if (typeof WebSocket !== 'function') notChecked('this node has no WebSocket');
const found = [process.env.SUB0SQUAD_CHROME, process.env.ProgramFiles && join(process.env.ProgramFiles, 'Google/Chrome/Application/chrome.exe'),
  '/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser', '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'].find((p) => p && existsSync(p));
if (!found) notChecked('no Chrome was found (SUB0SQUAD_CHROME names one)');
const profile = mkdtempSync(join(tmpdir(), 's0q-drive-'));
const chrome = spawn(found, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--remote-debugging-port=0', '--user-data-dir=' + profile, '--window-size=1280,800', 'about:blank'], { stdio: 'ignore' });
const wait = (ms) => new Promise((r) => setTimeout(r, ms));
const done = async (lines) => {
  console.log(lines.join('\n'));
  chrome.kill();
  await wait(500);
  try { rmSync(profile, { recursive: true, force: true }); } catch {}
  process.exit(0);
};
chrome.on('error', () => notChecked('Chrome did not start'));
setTimeout(() => done(['drive: not checked: it did not finish in 30 s']), 30000).unref();
let target;
for (let i = 0; i < 100 && !target; i++) {
  await wait(100);
  try {
    const port = readFileSync(join(profile, 'DevToolsActivePort'), 'utf8').split('\n')[0];
    target = (await (await fetch('http://127.0.0.1:' + port + '/json')).json()).find((t) => t.type === 'page');
  } catch {}
}
if (!target) await done(['drive: not checked: Chrome gave no page to drive']);
const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
let id = 0;
const pending = new Map();
const errors = [];
ws.onmessage = (m) => {
  const d = JSON.parse(m.data);
  if (d.method === 'Runtime.exceptionThrown') errors.push((d.params.exceptionDetails.exception?.description ?? d.params.exceptionDetails.text).split('\n')[0]);
  if (d.method === 'Page.javascriptDialogOpening') send('Page.handleJavaScriptDialog', { accept: false });
  pending.get(d.id)?.(d.result);
};
const send = (method, params) => new Promise((r) => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
const read = async (expression) => (await send('Runtime.evaluate', { expression, returnByValue: true }))?.result?.value;
await send('Runtime.enable', {});
await send('Page.enable', {});
await send('Page.navigate', { url: pathToFileURL(resolve('standalone.html')).href });
await wait(1500);
const canvases = () => read("[...document.querySelectorAll('canvas')].map((c) => c.getContext('2d') ? c.toDataURL() : null)");
const before = (await canvases()) ?? [];
const changed = before.map(() => false);
const look = async () => { const now = (await canvases()) ?? []; before.forEach((b, i) => { if (b !== null && now[i] !== undefined && now[i] !== b) changed[i] = true; }); };
for (const [key, code, vk] of [['ArrowUp', 'ArrowUp', 38], ['ArrowRight', 'ArrowRight', 39], [' ', 'Space', 32], ['w', 'KeyW', 87], ['d', 'KeyD', 68]]) {
  await send('Input.dispatchKeyEvent', { type: 'keyDown', key, code, windowsVirtualKeyCode: vk });
  await wait(150);
  await look();
  await send('Input.dispatchKeyEvent', { type: 'keyUp', key, code, windowsVirtualKeyCode: vk });
}
const buttons = (await read("document.querySelectorAll('button').length")) ?? 0;
for (let i = 0; i < Math.min(buttons, 20); i++) { await read("document.querySelectorAll('button')[" + i + "]?.click()"); await wait(50); }
const lines = ['drive: errors: ' + errors.length + ', canvases: ' + before.length + ', buttons clicked: ' + Math.min(buttons, 20)];
before.forEach((b, i) => lines.push('canvas ' + (i + 1) + ': ' + (b === null ? 'not judged (not a 2d canvas)' : changed[i] ? 'changed' : 'never changed')));
for (const e of [...new Set(errors)].slice(0, 10)) lines.push('error: ' + e);
await done(lines);
)JS";
        const Cmd driven = run({"node", "--input-type=module", "-e", drive}, project, 45);
        const std::string seen = driven.exitCode == 0 ? driven.output : "drive: not checked: the check itself failed\n" + driven.output.substr(0, 500);
        std::ofstream(dir / "drive.txt", std::ios::binary) << seen;
        std::printf("%s", seen.c_str());
    }
    events::progress(3, 3, "integrated");
    // The deliverables manifest and the final report: what the run produced and how to open it. The web harness decides by rule (the page,
    // the source tree, the report); other harnesses will have a reporter step decide (WORK_GRAPH.md section 12 (archived: docs/ARCHIVE.md)).
    {
        std::vector<std::string> files;
        for (auto& e : fs::recursive_directory_iterator(project)) if (e.is_regular_file()) files.push_back(fs::relative(e.path(), project).generic_string());
        std::sort(files.begin(), files.end());
        std::string md = "# " + (plan->project.empty() ? std::string{"Project"} : plan->project) + "\n\nRequest: " + plan->task + "\n\n## What was built\n\n| item | persona | files |\n|---|---|---|\n";
        for (const auto& it : plan->items) {
            md += "| " + it.id + " | " + it.persona + " | ";
            for (std::size_t i = 0; i < it.files.size(); ++i) md += (i ? ", " : "") + it.files[i];
            md += " |\n";
        }
        md += "\n## Verification\n\n" + std::to_string(tap.pass) + " tests passed over the merged project; the page and its modules were fetched from the static server.\n\n## Run it\n\n";
        md += servedOnly ? "This page reads local files from script, so it cannot open from disk as one file. Serve it:" : "Open `project/standalone.html` in a browser (one file, no server), or serve the sources:";
        md += "\n\n```sh\ncd project\nnode --test tests/*.test.mjs\nnode serve.mjs 8080   # then open http://127.0.0.1:8080\n```\n";
        {   // Quality (advisory): duplicated blocks, helpers declared twice, long functions. Never a gate; findings go into the report and qa.txt for the next iteration.
            const std::string q = qaText(qaScan(project / "src"));
            writeFile(dir / "qa.txt", q);
            md += "\n## Quality findings (advisory)\n\n" + (q.empty() ? std::string{"none\n"} : "```\n" + q + "```\n");
        }
        md += provenanceMarkdown(*plan, dir);
        if (!plan->reasons.empty()) { md += "\n## Why this split\n\n"; for (const auto& r : plan->reasons) md += "- " + r + "\n"; }
        writeFile(dir / "report.md", md);
        json::Writer w;
        w.beginObject().kv("schema", "deliverables-1").kv("summary", "all " + std::to_string(plan->items.size()) + " items accepted; " + std::to_string(tap.pass) + " tests pass").key("items").beginArray();
        w.beginObject().kv("id", "page").kv("kind", "web-page").kv("title", "The page").kv("path", servedOnly ? "project/index.html" : "project/standalone.html").kv("open", servedOnly ? "site" : "file").kv("run", "cd project && node serve.mjs 8080").endObject();
        w.beginObject().kv("id", "report").kv("kind", "report").kv("title", "Final report").kv("path", "report.md").kv("open", "file").endObject();
        w.beginObject().kv("id", "source").kv("kind", "source-tree").kv("title", "Project sources (" + std::to_string(files.size()) + " files)").kv("path", "project/").kv("open", "tree").endObject();
        w.endArray().endObject();
        writeFile(dir / "deliverables.json", w.take());
    }
    std::println("INTEGRATION PASS: {} items merged, {} tests passed, page served (try: cd {} && node serve.mjs 8080)", plan->items.size(), tap.pass, project.string());
    return 0;
}

}  // namespace sub0squad
