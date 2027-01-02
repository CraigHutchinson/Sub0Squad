#include "sub0squad/runner.hpp"
#include "sub0squad/paths.hpp"

#include "project_checks.hpp"
#include "runner_check.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <sstream>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;

constexpr std::string_view kGuard = "tests/helpers/net-guard.mjs";

/// The `file:` URL of `path`: what `--import` takes on every system, with nothing NODE_OPTIONS would split at.
[[nodiscard]] std::string fileUrl(const fs::path& path)
{
    const std::string text = fs::absolute(path).generic_string();
    std::string url = text.starts_with('/') ? "file://" : "file:///";
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c)) || std::string_view{"-._~/:"}.contains(c)) url += c;
        else url += std::format("%{:02X}", static_cast<unsigned>(static_cast<unsigned char>(c)));
    }
    return url;
}

/// What the browser helper reads: where its profile goes, whether the page may reach other machines, and whether the code under test is stubs.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> browserEnv(const RunRequest& req, const fs::path& scratch)
{
    return {{"S0Q_SCRATCH", scratch.string()}, {"SUB0SQUAD_WEB_NETWORK", req.network ? "1" : "0"}, {"S0Q_STUB_RUN", req.stubRun ? "1" : "0"}};
}

/// The pages recorded in `record` (`S0Q_SERVED`: a page's id, the test file that opened it and one file it was given, on each line).
[[nodiscard]] std::vector<ServedPage> servedPages(const fs::path& record)
{
    std::vector<ServedPage> pages;
    std::vector<std::string> ids;   // of each page
    std::istringstream lines(sub0platform::readFileText(record));
    for (std::string line; std::getline(lines, line);) {
        const auto first = line.find('\t'), second = first == std::string::npos ? first : line.find('\t', first + 1);
        if (second == std::string::npos) continue;
        const std::string id = line.substr(0, first), file = line.substr(second + 1);
        auto at = static_cast<std::size_t>(std::ranges::find(ids, id) - ids.begin());
        if (at == ids.size()) {
            ids.push_back(id);
            pages.push_back({line.substr(first + 1, second - first - 1), {}});
        }
        if (!std::ranges::contains(pages[at].files, file)) pages[at].files.push_back(file);
    }
    return pages;
}

/// Put the network guard in front of every node process of a test run. The guard is the kit's instrument, put back if the workspace lost it.
[[nodiscard]] std::optional<Diagnostic> installGuard(const RunRequest& req, std::vector<std::pair<std::string, std::string>>& env)
{
    const fs::path guard = req.ws.root / kGuard;
    std::error_code ec;
    if (!fs::exists(guard, ec)) {
        const KitFile* file = req.kit ? req.kit->file(kGuard) : nullptr;
        if (!file || (fs::create_directories(guard.parent_path(), ec), !sub0platform::writeFile(guard, file->content))) {
            Diagnostic d;
            d.cls = FailureClass::harnessDefect;
            d.file = kGuard;
            d.message = "the network guard is not in the workspace and the kit cannot supply it";
            return d;
        }
    }
    std::string options = sub0platform::getEnvironment("NODE_OPTIONS").value_or("");
    options += (options.empty() ? "" : " ") + std::string{"--import="} + fileUrl(guard);
    env.emplace_back("NODE_OPTIONS", std::move(options));
    return std::nullopt;
}

/// The lines of what node wrote that say what is wrong, at most `most`, node's own frames left out.
[[nodiscard]] std::string shownLines(std::istream& in, int most)
{
    std::string line, shown;
    int n = 0;
    while (std::getline(in, line) && n < most) {
        if (line.find("node:internal") != std::string::npos || line.empty()) continue;
        shown += "  " + line.substr(0, 200) + "\n";
        ++n;
    }
    return shown;
}

/// The finding of a `node --check` that failed: the SyntaxError line, at `line` of `file`.
[[nodiscard]] Diagnostic syntaxFinding(const std::string& file, int line, const std::string& output)
{
    Diagnostic d;
    d.cls = FailureClass::compileError;
    d.file = file;
    d.line = line;
    std::istringstream in(output);
    for (std::string text; std::getline(in, text) && d.message.empty();)
        if (text.find("Error") != std::string::npos && text.find(": ") != std::string::npos) d.message = text.substr(0, 300);
    if (d.message.empty()) d.message = "the file does not parse";
    return d;
}

/// The line node names first: "<file>:<line>".
[[nodiscard]] int lineNamed(const std::string& output)
{
    const std::string first = output.substr(0, output.find('\n'));
    const std::size_t colon = first.rfind(':');
    return colon == std::string::npos ? 0 : std::atoi(first.c_str() + colon + 1);
}

/// Does each inline script of the page `rel` parse? A gate that only reads the page as text passed an index page no browser could run.
void checkPage(const RunRequest& req, const std::string& rel, std::vector<CheckFault>& faults)
{
    const std::string html = sub0platform::readFileText(req.ws.root / rel);
    if (html.empty()) return;
    std::string low = html;
    for (auto& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const ScratchDir scratch{req.ws};
    const fs::path dir = scratch.path() / "page-script";
    std::error_code ec;
    fs::create_directories(dir, ec);
    // Its own package.json: a script is checked as the page runs it, not as the workspace's `"type": "module"` would have it.
    (void)sub0platform::writeFile(dir / "package.json", "{}\n");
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
        const fs::path file = dir / ("script-" + std::to_string(number) + (module ? ".mjs" : ".js"));
        (void)sub0platform::writeFile(file, body);
        const ProcResult c = runTree(std::vector<std::string>{programFor("node", "node"), "--check", file.string()}, dir, within(req, req.perCheck));
        if (c.exitCode == 0) continue;
        CheckFault fault;
        fault.file = rel;
        fault.script = number;
        fault.output = c.output;
        const int scriptLine = lineNamed(c.output);
        std::istringstream in(c.output);
        std::string first;
        std::getline(in, first);
        fault.excerpt = shownLines(in, 4);
        const auto unsaid = unsaidFinding(c, "node", rel);
        fault.findings = {unsaid ? *unsaid : syntaxFinding(rel, scriptLine > 0 ? firstLine + scriptLine - 1 : 0, c.output)};
        faults.push_back(std::move(fault));
    }
}

// ---- delivery scripts ---------------------------------------------------------------------------------------------------------------

// What THIS page loads, not a fixed list: the page is not the kit's stub, every local file it (and each module it imports) names is served and is not
// a stub, and the tests are not served. Script and style bodies and comments are cut first, so markup written inside them is not taken for a reference.
constexpr const char* kServeCheck = R"JS(import { startServer } from './serve.mjs';
const s = await startServer(0);
const bad = [];
try {
const base = 'http://127.0.0.1:' + s.address().port + '/';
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
} finally { s.close(); }
if (bad.length) { console.log(bad.join('; ')); process.exit(1); }
console.log('served ok');
)JS";

// One file that opens from disk: a browser refuses a module loaded from file://, so the page and what it loads are assembled into standalone.html.
// Modules become data: URLs behind an import map (only their relative specifiers are rewritten, so their meaning is unchanged), classic scripts and
// style sheets are inlined. A local reference that cannot be carried along fails the delivery; exit 2: the page reads local files and must be served.
constexpr const char* kAssemble = R"JS(import { readFileSync, writeFileSync, existsSync, rmSync, statSync } from 'node:fs';
import { posix } from 'node:path';
rmSync('standalone.html', { force: true });   // one of an earlier version is never opened, or delivered, for this one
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

// Drives the built page in headless Chrome and says what was seen. Report only: it never fails the delivery.
// When `project-checks.json` (project-checks-1) exists in the product or parent workflow directory, executes its
// scriptable UI interaction journeys, assertions, and named screenshots; otherwise runs the generic interaction probe.
constexpr const char* kDrive = R"JS(import { existsSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { posix, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { findChrome, withPage } from './tests/helpers/browser.mjs';
const journeyLines = [];   // what each journey run so far did and showed
let doing = 'opening the page';
// The page was not checked to its end: why, and the journeys that were run before that.
let reported = false;   // the page's own report is written; only the measuring is left
const notChecked = (why) => {
  if (reported) console.log('measured: not checked: ' + String(why).split('\n')[0]);
  else console.log(['drive: not checked: ' + String(why).split('\n')[0], ...journeyLines].join('\n'));
  process.exit(0);
};
process.on('uncaughtException', (e) => notChecked('it stopped while ' + doing + ': ' + (e && e.message || e)));
// The runner ends this process after S0Q_LIMIT_MS, a time that grows with the journeys: the drive stops itself a tenth before that, and says where it was.
const ends = Date.now() + Number(process.env.S0Q_LIMIT_MS || 60000) * 0.9;
const timeLeft = () => Math.max(0, ends - Date.now());
// Static live-import reachability check from index.html: detects dead/orphaned src/*.js modules never wired into the app.
const findDeadModules = () => {
  if (!existsSync('index.html') || !existsSync('src')) return [];
  const allSrc = [];
  const walk = (d) => {
    for (const ent of readdirSync(d)) {
      const p = posix.join(d, ent);
      const st = statSync(p);
      if (st.isDirectory()) walk(p);
      else if (/\.(m?js)$/.test(ent)) allSrc.push(p);
    }
  };
  walk('src');
  const reached = new Set();
  const q = ['index.html'];
  while (q.length) {
    const cur = q.shift();
    if (reached.has(cur) || !existsSync(cur)) continue;
    reached.add(cur);
    const code = readFileSync(cur, 'utf8');
    // Reached means used: a module imported for names that are then never mentioned again is not part of the program.
    const unused = new Set();
    for (const m of code.matchAll(/\bimport\s+([\w$*{}\s,]+?)\s+from\s*(['"])(\.{0,2}\/[^'"\n]+)\2/g)) {
      const rest = code.slice(0, m.index) + code.slice(m.index + m[0].length);
      const names = m[1].replace(/[{}]/g, ',').split(',').map(n => n.trim().split(/\s+/).pop()).filter(n => n && n !== '*');
      if (names.length && !names.some(n => new RegExp('(^|[^\\w$.])' + n.replace(/\$/g, '\\$') + '($|[^\\w$])').test(rest))) unused.add(m[3]);
    }
    const refs = [...code.matchAll(/(?:\bfrom\s*|\bimport\s*\(?\s*)(['"])(\.{0,2}\/[^'"\n]+)\1/g)].map(m => m[2]).filter(ref => !unused.has(ref));
    if (cur.endsWith('.html')) for (const tag of code.matchAll(/<script\b[^>]*>/gi)) {
      const src = tag[0].match(/\ssrc\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>]+))/i);
      if (src) refs.push(src[1] ?? src[2] ?? src[3]);
    }
    for (const ref of refs) {
      if (/^([a-z][a-z0-9+.-]*:|\/\/|#)/i.test(ref)) continue;
      const raw = ref.split(/[?#]/)[0];
      const norm = posix.normalize(raw.startsWith('/') ? raw.slice(1) : posix.join(posix.dirname(cur), raw));
      if (norm === '..' || norm.startsWith('../')) continue;
      if (existsSync(norm) && !reached.has(norm)) q.push(norm);
    }
  }
  return allSrc.filter((f) => !reached.has(f)).sort();
};
const deadModules = findDeadModules();
if (!findChrome()) notChecked('no Chrome was found (SUB0SQUAD_CHROME names one)');
const watchdog = setTimeout((s) => notChecked('it did not finish in ' + s + ' s; it was ' + doing), timeLeft(), Math.round(timeLeft() / 1000));
watchdog.unref();
// The page as it is delivered: the one file, from disk; a page that has none is served.
const delivered = () => (existsSync('standalone.html') ? { url: pathToFileURL(resolve('standalone.html')).href } : { path: '/index.html' });
let canvasCount = 0;
let lines = [];
await withPage(delivered(), async (page) => {
const opened = await page.eval(() => location.pathname.split('/').pop() + ' (' + location.protocol + ')');
page.dialogAnswer = { accept: false };
await new Promise((r) => setTimeout(r, 900));
const uniqueColors = (buf) => {
  if (!buf || buf.length < 4) return 0;
  const px = buf.length >> 2;
  const step = Math.max(1, Math.floor(px / 2500));
  const seen = new Set();
  for (let i = 0; i < px; i += step) {
    const o = i << 2;
    seen.add(((buf[o] >> 4) << 8) | ((buf[o + 1] >> 4) << 4) | (buf[o + 2] >> 4));
    if (seen.size >= 64) break;
  }
  return seen.size;
};
const inspectCanvases = () => page.eval(() => [...document.querySelectorAll('canvas')].map((c, i) => {
  c.dataset.sub0 = i;
  const b = c.getBoundingClientRect();
  const shown = b.width > 0 && b.height > 0;
  let obscuredBy = '';
  if (shown) {
    const topEl = document.elementFromPoint(b.left + b.width / 2, b.top + b.height / 2);
    if (topEl && topEl !== c && topEl.tagName !== 'CANVAS') {
      const style = window.getComputedStyle(topEl);
      if (style.pointerEvents !== 'none') obscuredBy = topEl.tagName.toLowerCase() + (topEl.id ? '#' + topEl.id : '');
    }
  }
  return { shown, cw: c.width, ch: c.height, rw: Math.round(b.width), rh: Math.round(b.height), obscuredBy };
}));
const look = (i) => page.pixels('[data-sub0="' + i + '"]').then((p) => p.data, () => null);
const textBefore = await page.eval(() => (document.body?.innerText || '').trim());
const checkPath = existsSync('project-checks.json') ? 'project-checks.json' : (existsSync('../project-checks.json') ? '../project-checks.json' : '');
let projectChecks = null;
if (checkPath) {   // a check file the drive cannot read fails, named: it is never taken for a project with no checks
  try { projectChecks = JSON.parse(readFileSync(checkPath, 'utf8')); } catch (e) { journeyLines.push('check project-checks: FAIL (project-checks.json is not JSON: ' + String(e.message || e).slice(0, 160) + ')'); }
  if (projectChecks && !Array.isArray(projectChecks.journeys)) journeyLines.push('check project-checks: FAIL (project-checks.json has no "journeys" list)');
}
// What a journey's `expect` may hold, and the shape of each: filled in from journeyExpectFields() (runner.hpp), the one statement of them. A list given as one value is a list of one; any other field or shape fails its journey, named.
const EXPECT = /*EXPECT*/{};
// The actions a step may name and the fields each needs: filled in from journeyActions() (runner.hpp), the one statement of them.
const STEPS = /*STEPS*/{};
const SHAPES = { string: (v) => typeof v === 'string' && v !== '', number: (v) => typeof v === 'number', array: Array.isArray, value: (v) => v != null };
const understood = (step) => Object.hasOwn(STEPS, step?.action) &&
  Object.entries(STEPS[step.action]).every(([names, shape]) => names.split('|').some((name) => SHAPES[shape](step[name])));
const expectOf = (raw, fails) => {
  const exp = {};
  if (raw === undefined || raw === null) return exp;
  if (typeof raw !== 'object' || Array.isArray(raw)) { fails.push('check not understood: expect is an object of fields, not ' + JSON.stringify(raw)); return exp; }
  for (const [key, value] of Object.entries(raw)) {
    const kind = EXPECT[key];
    if (!kind) fails.push('check not understood: no expect field ' + JSON.stringify(key) + ' (the fields are ' + Object.keys(EXPECT).join(', ') + ')');
    else if (kind === 'list') exp[key] = Array.isArray(value) ? value : [value];
    else if (typeof value === kind) exp[key] = value;
    else fails.push('check not understood: ' + key + ' takes a ' + kind + ', not ' + JSON.stringify(value));
  }
  return exp;
};
let buttonsClicked = 0;
const toViewportPt = async (x, y) => {
  const vp = await page.eval(() => ({ w: window.innerWidth || 1280, h: window.innerHeight || 800 }));
  const px = (x >= 0 && x <= 1) ? Math.round(x * vp.w) : Math.round(x);
  const py = (y >= 0 && y <= 1) ? Math.round(y * vp.h) : Math.round(y);
  return { x: px, y: py };
};
// Where a person's click reaches the target (a selector, a label's text, or the index of a button), or null when it is disabled, hidden or covered.
const reachablePoint = (action, target) => page.eval((action, target) => {
  const candidates = action === 'click' ? document.querySelectorAll(target) :
    action === 'button' ? [...document.querySelectorAll('button')].slice(target, target + 1) :
    [...document.querySelectorAll('button, [role="button"], a')].filter(el =>
      (el.innerText || '').toLowerCase().includes(String(target).toLowerCase()));
  for (const el of candidates) {
    if (el.matches(':disabled') || el.closest('[inert], [aria-disabled="true"]')) continue;
    let visible = true;
    for (let parent = el; parent; parent = parent.parentElement) {
      const style = getComputedStyle(parent);
      if (style.display === 'none' || style.visibility !== 'visible' || Number(style.opacity) <= 0.01) {
        visible = false;
        break;
      }
    }
    if (!visible) continue;
    el.scrollIntoView({ block: 'center', inline: 'center' });
    const r = el.getBoundingClientRect();
    const left = Math.max(0, r.left), right = Math.min(innerWidth, r.right);
    const top = Math.max(0, r.top), bottom = Math.min(innerHeight, r.bottom);
    if (right <= left || bottom <= top) continue;
    const x = (left + right) / 2, y = (top + bottom) / 2;
    const hit = document.elementFromPoint(x, y);
    if (hit && el.contains(hit)) return { x, y };
  }
  return null;
}, action, target);
// Types `text` into a field as a person does and leaves the focus there; returns why it did not, or null. A field that does not take the text (a number input
// given "abc" holds "") leaves the journey proving nothing it says it typed, so the step fails. "1e999" stands in a number input as bad input and is typed.
// A field the browser then marks invalid is noted: a page can compute from it all the same, so it is advice and fails nothing.
const typeInto = async (selector, text, notes) => {
  const field = await page.eval((sel) => {
    const el = document.querySelector(sel);
    if (!el) return null;
    const tag = el.tagName;
    const picked = tag === 'SELECT' || (tag === 'INPUT' && ['range', 'color', 'date', 'time', 'datetime-local', 'month', 'week'].includes(el.type));
    const typed = tag === 'TEXTAREA' || el.isContentEditable || (tag === 'INPUT' && ['text', 'search', 'url', 'tel', 'email', 'password', 'number'].includes(el.type));
    el.focus();
    if (el.isContentEditable) getSelection().selectAllChildren(el);
    return { picked, typed, focused: document.activeElement === el };
  }, selector);
  if (!field) return 'type target missing: ' + selector;
  if (!field.picked && !field.typed) return 'type: ' + selector + ' is no field that takes text';
  if (!field.focused) return 'type: ' + selector + ' did not take the focus (it is hidden or disabled, or the page moved the focus on)';
  if (field.typed) await page.fill(selector, text).catch((e) => { if (!String(e.message).startsWith('S0Q-MISUSE')) throw e; });   // said below, as what the field holds
  else await page.eval((sel, value) => {   // no keys fill a list, a slider or a picker: it is set, and says so as it does when a person picks
    const el = document.querySelector(sel);
    el.value = value;
    for (const type of ['input', 'change']) el.dispatchEvent(new Event(type, { bubbles: true }));
  }, selector, text);
  const now = await page.eval((sel) => {
    const el = document.querySelector(sel);
    const invalid = [];
    if (el?.willValidate) for (const kind in el.validity) if (kind !== 'valid' && el.validity[kind]) invalid.push(kind);
    return { value: String((el?.isContentEditable ? el.innerText : el?.value) ?? ''), bad: !!el?.validity?.badInput, invalid, message: el?.validationMessage ?? '' };
  }, selector);
  if (now.invalid.length) notes.push('the browser marks ' + selector + ' invalid after ' + JSON.stringify(text) + ' was typed (' + now.invalid.join(', ') + (now.message ? ': ' + now.message.slice(0, 120) : '') + ')');
  if (now.value === text || (now.bad && /^[-+.\deE]+$/.test(text))) return null;
  return 'type: ' + selector + ' did not take ' + JSON.stringify(text) + ' (it holds ' + JSON.stringify(now.value) + ')';
};
// What has the focus, and what the step's target (else the focused element) holds: the trace a failing journey prints, one line a step.
const focusNow = (selector) => page.eval((sel) => {
  const el = document.activeElement ?? document.body;
  const target = sel ? document.querySelector(sel) : el;
  const holds = target && (target.isContentEditable ? target.innerText : /^(INPUT|TEXTAREA|SELECT)$/.test(target.tagName) ? target.value : null);
  return { name: el.tagName.toLowerCase() + (el.id ? '#' + el.id : el.getAttribute('name') ? '[name=' + el.getAttribute('name') + ']' : ''),
           field: el.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(el.tagName), holds: holds ?? null };
}, selector ?? null).catch(() => ({ name: 'unknown', field: true, holds: null }));
const stepText = (step) => {
  const { action, selector, text, key, x, y, from, to, ms, js, name, url, path, query, count, intervalMs } = step ?? {};
  const quoted = [text, key, js, url, path, query].filter((v) => v != null).map((v) => JSON.stringify(v));
  const places = [x != null || y != null ? [x, y] : null, from, to].filter(Boolean).map((v) => JSON.stringify(v));
  const extra = [ms != null ? ms + ' ms' : null, count != null ? count + 'x' + (intervalMs ?? 120) + 'ms' : null, name].filter((v) => v != null);
  return [action ?? 'step', selector, ...quoted, ...places, ...extra].filter((v) => v != null).join(' ').replace(/[\r\n]+/g, ' ').slice(0, 120);
};
const stepLine = (step, n, before, after) => {
  const { action, selector, key } = step ?? {};
  const untaken = ['press', 'hold'].includes(action) && [...String(key ?? '')].length === 1 && !before.field && !after.field;
  return '  step ' + n + ': ' + stepText(step) + (before.name === after.name ? '' : ' in ' + before.name) + ' -> ' + after.name +
    (untaken ? ' (no field took it)' : after.holds === null ? '' : ', ' + (selector ?? after.name) + ' holds ' + JSON.stringify(after.holds.slice(0, 80)));
};
const startUrl = await page.eval(() => location.href);
let navigated = false;
let tainted = false;   // an `eval` step mutated the page: reload clean before another journey or `drive.png`
const isScripted = (j) => (j?.steps || []).slice(0, 25).some((s) => s?.action === 'eval');
const resetPage = async () => {
  const here = await page.eval(() => location.href).catch(() => '');
  if (navigated || (here && here !== startUrl)) {
    await page.goto(startUrl);
    navigated = false;
    if (here && here.split('#')[0] === startUrl.split('#')[0]) await page.reload();
  } else {
    await page.reload();
  }
  tainted = false;
  await new Promise((r) => setTimeout(r, 700));
};
const captureBurst = async (name, count, intervalMs) => {
  const n = Math.max(2, Math.min(4, Math.round(Number(count) || 3)));
  const gap = Math.max(40, Math.min(1000, Math.round(Number(intervalMs) || 120)));
  const frames = [];
  for (let i = 0; i < n; i++) {
    frames.push((await page.screenshot()).toString('base64'));
    if (i + 1 < n) await new Promise((r) => setTimeout(r, gap));
  }
  const sheetB64 = await page.eval(async (list) => {
    const imgs = [];
    for (const b64 of list) imgs.push(await createImageBitmap(new Blob([Uint8Array.from(atob(b64), (c) => c.charCodeAt(0))], { type: 'image/png' })));
    const tileW = Math.min(480, imgs[0].width);
    const tileH = Math.max(1, Math.round(imgs[0].height * (tileW / imgs[0].width)));
    const pad = 4;
    const canvas = new OffscreenCanvas(tileW * imgs.length + pad * (imgs.length - 1), tileH);
    const ctx = canvas.getContext('2d');
    ctx.fillStyle = '#111';
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    for (let i = 0; i < imgs.length; i++) ctx.drawImage(imgs[i], i * (tileW + pad), 0, tileW, tileH);
    const blob = await canvas.convertToBlob({ type: 'image/png' });
    const bytes = new Uint8Array(await blob.arrayBuffer());
    let text = '';
    for (let i = 0; i < bytes.length; i += 32768) text += String.fromCharCode(...bytes.subarray(i, i + 32768));
    return btoa(text);
  }, frames);
  const sn = String(name).replace(/[^a-zA-Z0-9_-]/g, '-');
  const outName = sn.endsWith('-burst') ? 'drive-' + sn + '.png' : 'drive-' + sn + '-burst.png';
  writeFileSync(outName, Buffer.from(sheetB64, 'base64'));
};
const runStep = async (step, fails, notes, scripted = false) => {
  const unread = () => fails.push('step not understood, so not run: ' + JSON.stringify(step));
  if (!understood(step)) { unread(); return; }
  const act = step.action;
  if (act === 'wait') {
    await new Promise((r) => setTimeout(r, Math.min(3000, Number(step.ms) || 300)));
  } else if (act === 'goto') {
    const raw = String(step.url || step.path || step.query);
    if (/^https?:/i.test(raw) && !/^https?:\/\/(127\.0\.0\.1|localhost)(:|\/|$)/i.test(raw)) {
      fails.push('goto refuses non-local URL: ' + raw);
    } else {
      const target = (/^[?#]/.test(raw) && startUrl.startsWith('file:')) ? startUrl.split(/[?#]/)[0] + raw : raw;
      await page.goto(target);
      navigated = true;
      await new Promise((r) => setTimeout(r, 600));
    }
  } else if (act === 'click' || act === 'clickText') {
    const target = step.selector || step.text;
    const point = await reachablePoint(act, target).catch(() => null);
    if (!point) {
      fails.push(act + ' target missing or not reachable: ' + target);
    } else {
      await page.click(point);
      buttonsClicked++;
      await new Promise((r) => setTimeout(r, 150));
    }
  } else if (act === 'clickAt') {
    buttonsClicked++;
    await page.click(await toViewportPt(step.x, step.y));
    await new Promise((r) => setTimeout(r, 150));
  } else if (act === 'move') {
    await page.move(await toViewportPt(step.x, step.y));
    await new Promise((r) => setTimeout(r, 80));
  } else if (act === 'drag') {
    const a = await toViewportPt(Number(step.from[0]), Number(step.from[1]));
    const b = await toViewportPt(Number(step.to[0]), Number(step.to[1]));
    await page.drag(a, b, { steps: Math.min(20, Number(step.steps) || 8) });
    await new Promise((r) => setTimeout(r, 150));
  } else if (act === 'press') {
    await page.press(step.key);
    await new Promise((r) => setTimeout(r, 80));
  } else if (act === 'hold') {
    await page.keyDown(step.key);
    await new Promise((r) => setTimeout(r, Math.min(2000, Number(step.ms) || 250)));
    await page.keyUp(step.key);
  } else if (act === 'type' || act === 'fill') {
    const refused = await typeInto(step.selector, String(step.text), notes);
    if (refused) fails.push(refused);
  } else if (act === 'eval') {
    tainted = true;
    await page.eval((code) => { (new Function(code))(); }, step.js);
  } else if (act === 'screenshot') {
    const sn = String(step.name).replace(/[^a-zA-Z0-9_-]/g, '-');
    if (scripted) rmSync('drive-' + sn + '.png', { force: true });
    else await page.screenshot('drive-' + sn + '.png');
  } else if (act === 'burst') {
    const sn = String(step.name).replace(/[^a-zA-Z0-9_-]/g, '-');
    if (scripted) rmSync(sn.endsWith('-burst') ? 'drive-' + sn + '.png' : 'drive-' + sn + '-burst.png', { force: true });
    else await captureBurst(step.name, step.count, step.intervalMs);
  } else {
    unread();
  }
};
// The journeys whose end state the dark and narrow views show: the fullest page one that did something left with no error marked, and with one.
const views = {};
const marksOf = () => page.eval(() => {
  const seen = (e) => { const r = e.getBoundingClientRect(); return r.width > 0 && r.height > 0 && getComputedStyle(e).visibility !== 'hidden'; };
  const marked = [...document.querySelectorAll('[aria-invalid="true"], [role="alert"], [class*="error" i], [id*="error" i]')]
    .some((e) => seen(e) && (e.getAttribute('aria-invalid') === 'true' || e.innerText?.trim()));
  return { marked, said: (document.body?.innerText || '').trim().length };
});
let traceRoom = 200;   // lines, over all failing journeys: a runaway ceiling, so a check file that fails throughout does not bury the report
if (projectChecks && Array.isArray(projectChecks.journeys) && projectChecks.journeys.length > 0) {
  const jList = projectChecks.journeys;   // every one: a journey kept for what it covers is driven, never left on paper
  const coversOf = (j) => Array.isArray(j.covers) && j.covers.length ? ' [' + j.covers.map(String).join(',').replace(/[^a-zA-Z0-9_,-]/g, '') + ']' : '';
  const idOf = (j) => String(j.id || 'journey').replace(/[^a-zA-Z0-9_-]/g, '-');
  for (let jIdx = 0; jIdx < jList.length; jIdx++) {
    const j = jList[jIdx];
    const jid = idOf(j);
    const scripted = isScripted(j);
    doing = 'running journey ' + jid;
    const errsBefore = jIdx > 0 ? page.errors.length : 0;   // counted from before the page is opened for it: an error of the load is the journey's too
    const fresh = jIdx === 0 || j.freshPage !== false;
    if (jIdx > 0 && (fresh || tainted)) await resetPage();
    const fails = [], trace = [], notes = [];
    // What a passing journey shows is what it did and what then held: about the page (`held`), or something no element of the page was looked at for (`aside`).
    const did = [], held = [], aside = [];
    try {   // a journey the drive cannot run fails alone, saying why: it never ends the drive and the journeys after it
    if ((j.steps || []).length > 25) fails.push('only the first 25 of ' + j.steps.length + ' steps were run');
    const rawHide = j?.expect && typeof j.expect === 'object' && !Array.isArray(j.expect) ? j.expect.mustHide : null;
    const hideSels = (Array.isArray(rawHide) ? rawHide : (typeof rawHide === 'string' ? [rawHide] : [])).filter((s) => typeof s === 'string' && s !== '');
    const seenSelectors = new Set();
    const sampleHide = async () => {
      if (!hideSels.length) return;
      const matched = await page.eval((sels) => sels.filter((s) => { try { return !!document.querySelector(s); } catch { return false; } }), hideSels).catch(() => []);
      for (const s of matched) seenSelectors.add(s);
    };
    await sampleHide();
    let at = await focusNow();
    for (const step of (j.steps || []).slice(0, 25)) {
      if (!['wait', 'screenshot', 'burst'].includes(step?.action)) did.push(stepText(step));
      try { await runStep(step, fails, notes, scripted); } finally {   // a step that throws is on the trace too
        const now = await focusNow(step?.selector);
        trace.push(stepLine(step, trace.length + 1, at, now));
        at = now;
        await sampleHide();
      }
    }
    await new Promise((r) => setTimeout(r, 250));
    const exp = expectOf(j.expect, fails);
    const jCanvases = await inspectCanvases();
    for (const sel of (exp.mustHide || [])) {
      const vis = await page.eval((s) => {
        const el = document.querySelector(s);
        if (!el) return null;
        const st = window.getComputedStyle(el);
        const r = el.getBoundingClientRect();
        return st.display !== 'none' && st.visibility !== 'hidden' && Number(st.opacity) > 0.01 && r.width > 0 && r.height > 0;
      }, sel);
      if (vis) fails.push('mustHide still visible: ' + sel);
      else if (vis === null) {
        if (seenSelectors.has(sel)) held.push(sel + ' was removed');
        else fails.push('mustHide checked nothing: ' + sel + ' never matched in this journey');
      } else held.push(sel + ' is hidden');
    }
    for (const sel of (exp.mustShow || [])) {
      // An element with nothing in it takes no room and hides nothing: it is shown when no style hides it (calc-haiku-8: an empty result line on load).
      const vis = await page.eval((s) => {
        const el = document.querySelector(s);
        if (!el) return false;
        const st = window.getComputedStyle(el);
        const r = el.getBoundingClientRect();
        const empty = el.children.length === 0 && (el.textContent || '').trim() === '' && !('value' in el && el.value);
        return st.display !== 'none' && st.visibility !== 'hidden' && Number(st.opacity) > 0.01 && ((r.width > 0 && r.height > 0) || (empty && el.getClientRects().length > 0));
      }, sel);
      if (!vis) fails.push('mustShow missing/hidden: ' + sel);
      else held.push(sel + ' is shown');
    }
    if (exp.canvasUnobscured) {
      const obs = jCanvases.find((c) => c.shown && c.obscuredBy);
      if (obs) fails.push('canvas obscured by ' + obs.obscuredBy);
      else if (jCanvases.some((c) => c.shown)) held.push('no canvas is covered');
      else fails.push('canvasUnobscured checked nothing: no canvas is shown');
    }
    if (exp.canvasMinUniqueColors || exp.canvasMustAnimate) {
      const idx = jCanvases.findIndex((c) => c.shown);
      if (idx < 0) {
        fails.push('no visible canvas');
      } else {
        const fA = await look(idx);
        const colors = uniqueColors(fA);
        if (exp.canvasMinUniqueColors && colors < exp.canvasMinUniqueColors) fails.push('canvas has only ' + colors + ' unique colors (expected >= ' + exp.canvasMinUniqueColors + ')');
        else if (exp.canvasMinUniqueColors) held.push('the canvas has ' + colors + ' colours or more');
        if (exp.canvasMustAnimate) {
          await new Promise((r) => setTimeout(r, 600));
          const fB = await look(idx);
          if (!fA || !fB || fA.equals(fB)) fails.push('canvas did not animate between post-journey frames');
          else held.push('the canvas moves');
        }
      }
    }
    // An entry is text the page shows, or {selector, text} for the text one element shows.
    for (const entry of (exp.domTextContains || [])) {
      const needle = typeof entry === 'string' ? entry : entry?.text;
      const sel = typeof entry === 'string' ? null : entry?.selector;
      if (typeof needle !== 'string' || (sel !== null && typeof sel !== 'string')) {
        fails.push('check not understood: domTextContains takes strings or {selector, text}, not ' + JSON.stringify(entry));
        continue;
      }
      const where = sel ?? 'the page';
      if (needle.trim() === '') {
        fails.push('domTextContains checked nothing: ' + where + ' was asked for empty text');
        continue;
      }
      const txt = await page.eval((s) => (s ? document.querySelector(s) : document.body)?.innerText ?? null, sel);
      if (txt === null || !txt.includes(needle)) fails.push('DOM missing text: ' + needle + (sel ? ' in ' + sel : ''));
      else if (sel && txt.trim() !== needle.trim()) held.push(sel + ' holds ' + JSON.stringify(txt.trim().slice(0, 80)) + ' (contains ' + JSON.stringify(needle) + ')');
      else held.push(where + ' holds ' + JSON.stringify(needle));
    }
    // The whole of what one element shows, or a field holds: only this says that something is empty, or that nothing else is there.
    for (const entry of (exp.domTextIs || [])) {
      if (typeof entry?.selector !== 'string' || typeof entry?.text !== 'string') {
        fails.push('check not understood: domTextIs takes {selector, text}, not ' + JSON.stringify(entry));
        continue;
      }
      const { selector: sel, text: whole } = entry;
      const txt = await page.eval((s) => {
        const el = document.querySelector(s);
        if (!el) return null;
        if (el.validity?.badInput) return '(text the field cannot read)';   // such a field gives its value as empty
        return String(/^(INPUT|TEXTAREA|SELECT)$/.test(el.tagName) ? el.value : el.innerText ?? el.textContent).trim();
      }, sel);
      if (txt === null) fails.push('nothing matches ' + sel + ', whose text is to be ' + JSON.stringify(whole));
      else if (txt !== whole.trim()) fails.push(sel + ' holds ' + JSON.stringify(txt.slice(0, 80)) + ', not exactly ' + JSON.stringify(whole));
      else held.push(txt === '' ? sel + ' is empty' : sel + ' holds exactly ' + JSON.stringify(txt));
    }
    if (exp.focused) {
      if (await page.eval((s) => document.activeElement !== null && document.activeElement === document.querySelector(s), exp.focused)) held.push(exp.focused + ' has the focus');
      else fails.push('the focus is on ' + (await focusNow()).name + ', not on ' + exp.focused);
    }
    if (typeof exp.maxErrors === 'number' && (page.errors.length - errsBefore) > exp.maxErrors) {
      fails.push('new runtime errors: ' + (page.errors.length - errsBefore));
    } else if (typeof exp.maxErrors === 'number') aside.push('new errors: ' + (page.errors.length - errsBefore));
    } catch (e) { fails.push('the drive could not run this journey: ' + String(e && e.message || e).slice(0, 200)); }
    if (scripted) {
      rmSync('drive-' + jid + '.png', { force: true });
    } else {
      await page.screenshot('drive-' + jid + '.png');
      if (did.length) {
        const { marked, said } = await marksOf().catch(() => ({ said: -1 }));
        const kind = marked ? 'error' : 'result';
        const score = said + (fails.length ? 0 : 1e9);   // a journey that passed before one that did not
        if (said >= 0 && !(views[kind]?.score >= score)) views[kind] = { score, index: jIdx, id: jid };
      }
    }
    journeyLines.push('check ' + jid + coversOf(j) + ': ' + (fails.length ? 'FAIL (' + fails.join('; ') + ')' : 'PASS'));
    // What `eval` puts in is nothing a person can do, and the input handling it goes round is left unchecked (calc-haiku-full-26: a typed 1e-12 gave
    // 1e12, and the journey that set the field by script passed). Its value is never read, so a script step is there to change something.
    if (scripted)
      journeyLines.push('  scripted: a step ran `eval`, so this journey covers nothing: put every input in with `type`, `click` or `press`');
    const said = (list) => list.join(', ').replace(/[\r\n]+/g, ' ');
    if (!fails.length) {
      journeyLines.push('  did: ' + (did.length ? said(did) : fresh ? 'nothing, the page as it opened' : 'nothing after the journey before'));
      journeyLines.push('  held: ' + said([...(held.length ? held : ['nothing on the page was checked']), ...aside]));
    }
    for (const note of notes) journeyLines.push('  note: ' + note.replace(/\s+/g, ' '));
    if (fails.length && traceRoom > 0) {
      journeyLines.push(...trace.slice(0, traceRoom));
      traceRoom -= trace.length;
      if (traceRoom <= 0) journeyLines.push('  (the steps of further failing journeys are not shown)');
    }
  }
  if (tainted) await resetPage();
} else {
  doing = 'pressing the buttons';
  // Generic fallback probe: click visible start/mode/action buttons first so apps with a splash or start menu enter live state.
  const buttons = await page.eval(() => document.querySelectorAll('button').length);
  for (let i = 0; i < Math.min(buttons, 20); i++) {
    const point = await reachablePoint('button', i);   // a real click, so a button something covers is not clicked, as no person could
    if (!point) continue;
    await page.click(point);
    buttonsClicked++;
    await new Promise((r) => setTimeout(r, 150));
  }
  await new Promise((r) => setTimeout(r, 500));
}
doing = 'pressing keys';
const canvases = await inspectCanvases();
// Compare two post-start frames (frameA vs frameB after driving keys & waiting) to verify true continuous animation and visual color diversity.
const before = [];
const colorCounts = [];
for (let i = 0; i < canvases.length; i++) {
  const px = canvases[i].shown ? await look(i) : null;
  before.push(px);
  colorCounts.push(uniqueColors(px));
}
const changed = before.map(() => false);
const compare = async () => {
  for (let i = 0; i < before.length; i++) {
    if (before[i]) {
      const now = await look(i);
      if (now) {
        colorCounts[i] = Math.max(colorCounts[i], uniqueColors(now));
        if (!changed[i] && !now.equals(before[i])) changed[i] = true;
      }
    }
  }
};
// A focused text field would take these keys as typing, and the screenshot would show it: they are for what the page itself listens to.
await page.eval(() => { const field = document.activeElement; if (field?.matches('input, textarea, select, [contenteditable]')) field.blur(); });
for (const key of ['ArrowUp', 'ArrowRight', ' ', 'w', 'd']) { await page.keyDown(key); await new Promise((r) => setTimeout(r, 100)); await compare(); await page.keyUp(key); }
await new Promise((r) => setTimeout(r, 700));
await compare();
const textAfter = await page.eval(() => (document.body?.innerText || '').trim());
await page.screenshot('drive.png');
// A state as a reader in the dark colour scheme and one with a narrow window see it (calc-haiku-full-15: button labels split at 360 px went unseen): the one
// a representative journey ends in, run again, and one with an error where a journey shows one; without journeys, the state the drive left (calc-haiku-full-16:
// that was an empty field's message and no result). The controls' sizes are measured there, so that no reviewer estimates them from pixels.
doing = 'looking at the page in the dark scheme and narrow';
let viewsFault = '';
const viewLines = [];
const controlsAt = () => page.eval(() => {
  const rgba = (css) => { const m = /^rgba?\(([^)]+)\)/.exec(css); if (!m) return null; const [r, g, b, a = 1] = m[1].split(/[ ,\/]+/).filter(Boolean).map(Number); return { r, g, b, a }; };
  const over = (top, under) => ({ r: top.r * top.a + under.r * (1 - top.a), g: top.g * top.a + under.g * (1 - top.a), b: top.b * top.a + under.b * (1 - top.a), a: 1 });
  const probe = document.body.appendChild(document.createElement('div'));
  probe.style.backgroundColor = 'Canvas';
  const canvas = rgba(getComputedStyle(probe).backgroundColor);
  probe.remove();
  // What is painted behind an element's text: its own and its ancestors' colours, down to the page's. An image or a gradient among them is not measured.
  const behind = (element) => {
    const layers = [];
    for (let e = element; e; e = e.parentElement) {
      const style = getComputedStyle(e), colour = rgba(style.backgroundColor);
      if (style.backgroundImage !== 'none' || !colour) return null;
      if (colour.a > 0) layers.push(colour);
      if (colour.a >= 1) break;
    }
    return canvas && layers.reverse().reduce((under, top) => over(top, under), canvas);
  };
  const light = (c) => [c.r, c.g, c.b].map((v) => v / 255).map((v) => (v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4)).reduce((sum, v, i) => sum + v * [0.2126, 0.7152, 0.0722][i], 0);
  const contrast = (e) => {
    const back = behind(e), text = rgba(getComputedStyle(e).color);
    if (!back || !text) return '';
    const [hi, lo] = [light(over(text, back)), light(back)].sort((a, b) => b - a);
    return ' contrast ' + ((hi + 0.05) / (lo + 0.05)).toFixed(1) + ':1';
  };
  const shown = (e) => getComputedStyle(e).visibility !== 'hidden';
  const all = [...document.querySelectorAll('button, input, select, textarea, a[href], [role=button]')].map((e) => {
    const r = e.getBoundingClientRect();
    if (!r.width || !r.height || !shown(e)) return null;
    const label = (e.innerText || e.getAttribute('aria-label') || '').trim().replace(/\s+/g, ' ').slice(0, 20);
    const worded = (e.innerText || e.value || '').trim() && !['checkbox', 'radio', 'range', 'color'].includes(e.type);
    return e.tagName.toLowerCase() + (e.id ? '#' + e.id : label ? ' "' + label + '"' : '') + ' ' + Math.round(r.width) + 'x' + Math.round(r.height) + (worded ? contrast(e) : '');
  }).filter(Boolean);
  // The margins the page's content leaves: the bounds of its text, controls and pictures, so that nobody judges centring from a screenshot.
  // What no eye sees takes no part: text kept for screen readers (a clipped box of a pixel, or one moved off the page's left) read as margins of -794 px.
  const clippedAway = (element) => {
    for (let e = element; e && e !== document.body; e = e.parentElement) {
      const style = getComputedStyle(e), box = e.getBoundingClientRect();
      if (style.overflow !== 'visible' && style.display !== 'contents' && (box.width <= 1 || box.height <= 1)) return true;
      if (/^inset\((50|100)%/.test(style.clipPath) || /^rect\([01]px,? [01]px,? [01]px,? [01]px\)$/.test(style.clip)) return true;
    }
    return false;
  };
  let left = Infinity, right = -Infinity;
  const take = (r) => { if (r.width && r.height && r.right > 0) { left = Math.min(left, r.left); right = Math.max(right, r.right); } };
  for (const e of document.querySelectorAll('button, input, select, textarea, img, svg, canvas, video')) if (shown(e) && !clippedAway(e)) take(e.getBoundingClientRect());
  const texts = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
  for (let node = texts.nextNode(); node; node = texts.nextNode()) {
    if (!node.textContent.trim() || !shown(node.parentElement) || clippedAway(node.parentElement)) continue;
    const range = document.createRange();
    range.selectNodeContents(node);
    take(range.getBoundingClientRect());
  }
  const margins = right < left ? '' : 'content margins left ' + Math.round(left) + ', right ' + Math.round(document.documentElement.clientWidth - right) + '; ';
  return margins + all.slice(0, 60).join(', ') + (all.length > 60 ? ' and ' + (all.length - 60) + ' more' : '');   // a runaway ceiling
});
const clicked = buttonsClicked;
try {
  const shoot = async (file) => { await new Promise((r) => setTimeout(r, 300)); await page.screenshot(file); };
  const scheme = (value) => page.send('Emulation.setEmulatedMedia', { features: value ? [{ name: 'prefers-color-scheme', value }] : [] });
  const view = await page.eval(() => ({ w: window.innerWidth, h: window.innerHeight }));
  const sized = (width) => page.send('Emulation.setDeviceMetricsOverride', { width, height: view.h, deviceScaleFactor: 1, mobile: false });
  const look2 = async (stem, state) => {
    const wide = await controlsAt();
    await scheme('dark');
    await shoot(stem + '.dark.png');
    const dark = await controlsAt();
    await scheme('');
    await sized(360);
    await shoot(stem + '.narrow.png');
    const narrow = await controlsAt();
    await sized(view.w);
    viewLines.push('views: ' + stem + '.dark.png and ' + stem + '.narrow.png show ' + state);
    if (wide) viewLines.push('controls ' + view.w + ' px wide (CSS px, width x height): ' + wide);
    if (dark) viewLines.push('controls in the dark scheme: ' + dark);
    if (narrow) viewLines.push('controls 360 px wide: ' + narrow);
  };
  // The journey run again as it was, with those before it that it went on from.
  const again = async (index) => {
    const list = projectChecks.journeys;
    let from = index;
    const errorsSeen = page.errors.length;   // what running a journey again raises was reported when it first ran
    while (from > 0 && list[from].freshPage === false && !isScripted(list[from - 1])) from--;
    await resetPage();
    for (const j of list.slice(from, index + 1))
      for (const step of (j.steps || []).slice(0, 25))
        if (!['screenshot', 'burst'].includes(step?.action)) await runStep(step, [], []).catch(() => {});
    await new Promise((r) => setTimeout(r, 250));
    page.errors.length = errorsSeen;
  };
  if (!views.result && !views.error) await look2('drive-view', 'the state `drive.png` shows');
  if (views.result) { await again(views.result.index); await look2('drive-view', 'the state journey `' + views.result.id + '` ends in'); }
  if (views.error) {
    await again(views.error.index);
    await look2(views.result ? 'drive-view.error' : 'drive-view', 'the state journey `' + views.error.id + '` ends in, with an error marked');
  }
} catch (e) { viewsFault = String(e && e.message || e).split('\n')[0]; }
buttonsClicked = clicked;
lines = ['drive: opened ' + opened, 'drive: errors: ' + page.errors.length + ', canvases: ' + before.length + ', buttons clicked: ' + buttonsClicked + ', domChanged: ' + (textAfter !== textBefore)];
canvasCount = before.length;
before.forEach((b, i) => {
  const c = canvases[i];
  const lowRes = c && c.shown && c.rw >= 200 && c.rh >= 200 && (c.cw < c.rw * 0.5 || c.ch < c.rh * 0.5);
  const resNote = lowRes ? ' (WARNING: low-resolution ' + c.cw + 'x' + c.ch + ' stretched to CSS ' + c.rw + 'x' + c.rh + ')' : (c && c.shown ? ' (' + c.cw + 'x' + c.ch + ')' : '');
  const obsNote = c && c.obscuredBy ? ' (WARNING: canvas obscured by ' + c.obscuredBy + ')' : '';
  const monoNote = b !== null && colorCounts[i] <= 2 ? ' (WARNING: canvas blank/monochrome, ' + colorCounts[i] + ' unique colors)' : (b !== null ? ' (' + colorCounts[i] + ' colors)' : '');
  lines.push('canvas ' + (i + 1) + ': ' + (b === null ? 'not judged (not shown)' : changed[i] ? 'changed' : 'never changed') + resNote + obsNote + monoNote);
});
lines.push(...viewLines);
for (const jl of journeyLines) lines.push(jl);
if (viewsFault) lines.push('views: the dark and narrow screenshots were not taken: ' + viewsFault);
if (deadModules.length) lines.push('WARNING: unreachable/dead modules: ' + deadModules.join(', '));
for (const e of [...new Set(page.errors)].slice(0, 10)) lines.push('error: ' + e);
});
clearTimeout(watchdog);
reported = true;
doing = 'measuring the scene';
console.log(lines.join('\n'));   // what was seen is said before the measuring, which can take what time is left
// Measurements of the running scene (the kit's measure helper, where it ships one): what is in the scene and never drawn, what passes through what,
// whether the surface is filled. `measured major:` lines are defects; the visual review is asked to confirm each against the screenshots.
if (canvasCount && existsSync('tests/helpers/measure.mjs')) {
  const measuring = Math.min(90000, timeLeft());
  try {
    const { withMeasured, inspect } = await import('./tests/helpers/measure.mjs');
    const start = async (p) => {
      const at = await p.eval(() => {
        const b = [...document.querySelectorAll('button, [role=button]')].find((e) => /start|play|launch|begin/i.test(e.textContent || e.id) && e.getBoundingClientRect().width > 0);
        if (!b) return null;
        const r = b.getBoundingClientRect();
        return { x: r.x + r.width / 2, y: r.y + r.height / 2 };
      });
      if (at) await p.click(at);
      else { await p.keyDown('Enter'); await p.keyUp('Enter'); }
    };
    let late;
    let report;
    try {
      report = await Promise.race([
        withMeasured(delivered(), (measuredPage) => inspect(measuredPage, { start })),
        new Promise((_, no) => { late = setTimeout(() => no(new Error('it did not finish in ' + Math.round(measuring / 1000) + ' s')), measuring); }),
      ]);
    } finally { clearTimeout(late); }
    writeFileSync('measure.json', JSON.stringify(report, null, 1));
    for (const f of report.findings) console.log('measured ' + f.severity + ': ' + f.message);
  } catch (e) {
    console.log('measured: not checked: ' + String(e.message || e).split('\n')[0]);
  }
}
process.exit(0);
)JS";

[[nodiscard]] Diagnostic problem(const std::string& message)
{
    Diagnostic d;
    d.cls = FailureClass::testFailure;
    d.message = message;
    return d;
}

/// Whether this Node's `--test-timeout` limits each test. Node 22 applies it to a whole test file, which would cut a long suite short, so
/// there the run's deadline is the only limit.
[[nodiscard]] bool limitsEachTest(const RunRequest& req)
{
    static const bool each = [&] {
        const ProcResult v = runTree(std::vector<std::string>{programFor("node", "node"), "--version"}, req.ws.root, within(req, req.perCheck));
        return v.exitCode == 0 && v.output.starts_with('v') && std::atoi(v.output.c_str() + 1) >= 24;
    }();
    return each;
}

class NodeRunner final : public IRunner
{
public:
    [[nodiscard]] std::string_view id() const override { return "node-test"; }

    [[nodiscard]] std::span<const std::string_view> tools() const override
    {
        static constexpr std::string_view kTools[] = {"node"};
        return kTools;
    }

    [[nodiscard]] std::string faultText(std::span<const CheckFault> faults) const override
    {
        std::string text;
        for (const CheckFault& f : faults) {
            text += "syntax error in " + f.file;
            if (f.script > 0) {
                const int line = f.findings.front().line;
                text += ", script " + std::to_string(f.script) + (line > 0 ? ", line " + std::to_string(line) : std::string{});
            }
            text += ":\n" + f.excerpt;
        }
        return text;
    }
    [[nodiscard]] std::string_view faultSummary() const override { return "The code does not parse, so no test could run. Fix the syntax first."; }

    [[nodiscard]] std::vector<CheckFault> check(const RunRequest& req, std::span<const std::string> files, bool) const override
    {
        std::vector<CheckFault> faults;
        for (const std::string& rel : files) {
            const std::string ext = fs::path(rel).extension().string();
            if (ext == ".html" || ext == ".htm") { checkPage(req, rel, faults); continue; }
            if (ext != ".js" && ext != ".mjs") continue;
            const ProcResult c = runTree(std::vector<std::string>{programFor("node", "node"), "--check", (req.ws.root / rel).string()}, req.ws.root,
                                         within(req, req.perCheck));
            if (c.exitCode == 0) continue;
            CheckFault fault;
            fault.file = rel;
            fault.output = c.output;
            std::istringstream in(c.output);
            fault.excerpt = shownLines(in, 6);
            const auto unsaid = unsaidFinding(c, "node", rel);
            fault.findings = {unsaid ? *unsaid : syntaxFinding(rel, lineNamed(c.output), c.output)};
            faults.push_back(std::move(fault));
        }
        return faults;
    }

    [[nodiscard]] Execution execute(const RunRequest& req) const override
    {
        Execution done;
        const ScratchDir scratch{req.ws};
        auto env = browserEnv(req, scratch.path());
        if (!req.network)
            if (auto missing = installGuard(req, env)) {
                done.infra = std::move(missing);
                return done;
            }
        done.programs.push_back(testRun(req, env));
        if (done.programs.back().proc.exitCode == 127)
            if (const auto node = hostTool("node"); !node) done.infra = node.error();
        return done;
    }

    [[nodiscard]] Delivery deliver(const RunRequest& req) const override
    {
        Delivery d;
        {
            const ScratchDir scratch{req.ws};
            if (!checkProject(req, scratch.path(), d)) {
                if (req.drive && hasPage(req)) d.driven = "drive: not checked: the delivery stopped before it, at '" + d.failed + "'\n";
                return d;
            }
        }   // the scratch directory is gone before the project's files are counted
        if (!runAcceptance(req, {}, d)) return d;   // a page has no program to run: a fixture that declares runs for one is refused here
        d.ok = true;
        describe(req, d);
        return d;
    }

private:
    /// The test files by name: node 22 and later no longer take a directory.
    [[nodiscard]] static Program testRun(const RunRequest& req, std::vector<std::pair<std::string, std::string>> env)
    {
        // Check whether any test file in this run actually imports browser.mjs (pure Node tests need no Chrome and can run in parallel).
        bool anyBrowser = false;
        if (req.kit && std::ranges::find(req.kit->needs, "chrome") != req.kit->needs.end()) {
            for (const auto& t : req.tests) {
                const std::string body = sub0platform::readFileText(req.ws.root / t);
                if (body.find("browser.mjs") != std::string::npos || body.find("openPage") != std::string::npos) {
                    anyBrowser = true;
                    break;
                }
            }
        }
        std::vector<std::string> argv = {programFor("node", "node"), "--test", "--test-reporter=tap",
                                         anyBrowser ? "--test-concurrency=1" : "--test-concurrency=4"};
        // Browser kits use origin-relative ES module URLs. Resolve those same URLs against
        // the test workspace in Node, including dynamic imports with cache-busting queries.
        // Keep the hook in runner scratch so it cannot become part of the deliverable.
        if (req.kit && std::ranges::find(req.kit->targets, "browser") != req.kit->targets.end()) {
            const fs::path hook = req.ws.scratchDir() / "browser-imports.mjs";
            constexpr auto source = R"JS(import { register } from 'node:module';
import { pathToFileURL } from 'node:url';
import { sep } from 'node:path';
const root = pathToFileURL(process.cwd() + sep).href;
const loader = `export async function resolve(specifier, context, nextResolve) {
    if (specifier.startsWith('/src/') || specifier.startsWith('/vendor/')) {
        const url = new URL('.' + specifier, ${JSON.stringify(root)});
        if (url.href.startsWith(${JSON.stringify(root)})) return nextResolve(url.href, context);
    }
    return nextResolve(specifier, context);
}`;
register('data:text/javascript,' + encodeURIComponent(loader), import.meta.url);
)JS";
            if (!sub0platform::writeFile(hook, source)) {
                Program p;
                p.name = "tests";
                p.proc.exitCode = 1;
                p.proc.output = "could not write the browser module resolver in runner scratch";
                return p;
            }
            argv.push_back("--import=" + fileUrl(hook));
        }
        if (limitsEachTest(req)) argv.push_back(std::format("--test-timeout={}", req.perTest.count()));
        if (!req.only.empty()) {   // a regular expression to node, anchored at the end: a test inside a describe block is matched with the block's name before its own
            std::string pattern;
            for (const char c : req.only) {
                if (std::string_view{R"(\^$.|?*+()[]{}/)"}.contains(c)) pattern += '\\';
                pattern += c;
            }
            argv.push_back("--test-name-pattern=" + pattern + "$");
        }
        // A second reporter writes the file of each test point, in the TAP's order: node's TAP names a file only for a test that failed (calc-haiku-9).
        const fs::path reporter = req.ws.scratchDir() / "test-files.mjs", pointFiles = req.ws.scratchDir() / "test-files.txt";
        const bool filesReported = sub0platform::writeFile(reporter, R"JS(export default async function* (source) {
    for await (const e of source) if (e.type === 'test:pass' || e.type === 'test:fail') yield String(e.data.file ?? '').replace(/\n/g, ' ') + '\n';
}
)JS").has_value();
        if (filesReported) argv.insert(argv.end(), {"--test-reporter-destination=stdout", "--test-reporter=" + fileUrl(reporter), "--test-reporter-destination=" + pointFiles.string()});
        argv.insert(argv.end(), req.tests.begin(), req.tests.end());
        Program p;
        p.name = "tests";
        if (req.tests.size() == 1) p.file = req.tests.front();
        // A test may open the one-file copy, which only the harness builds: it is there before any test runs, made from the page as it is now. A page that
        // cannot be assembled leaves none, and the delivery check says why.
        if (req.kit && hasPage(req) && fs::is_regular_file(req.ws.root / "index.html")) {
            const std::vector<std::string> assemble = {programFor("node", "node"), "--input-type=module", "-e", kAssemble};
            (void)runTree(assemble, req.ws.root, within(req, req.perCheck), env);
        }
        std::error_code ec;
        fs::remove(pointFiles, ec);
        const fs::path served = req.ws.scratchDir() / "served.txt";
        fs::remove(served, ec);
        env.emplace_back("S0Q_SERVED", served.string());
        if (!req.browserCoverage.empty()) env.emplace_back("S0Q_BROWSER_COVERAGE", req.browserCoverage.string());
        p.proc = runTree(argv, req.ws.root, within(req, req.perStep), env);
        p.served = servedPages(served);
        fs::remove(served, ec);
        if (filesReported) {
            std::istringstream lines(sub0platform::readFileText(pointFiles));
            for (std::string line; std::getline(lines, line);) p.pointFiles.push_back(line);
            fs::remove(pointFiles, ec);
        }
        return p;
    }

    /// Run one delivery script in the project and record it.
    static ProcResult script(const RunRequest& req, const fs::path& scratch, Delivery& d, const std::string& name, const char* source,
                                    milliseconds limit, bool withTests)
    {
        std::vector<std::string> argv = {programFor("node", "node"), "--input-type=module", "-e", source};
        if (withTests) argv.insert(argv.end(), req.tests.begin(), req.tests.end());
        Program p;
        p.name = name;
        const Deadline until = within(req, limit);
        auto env = browserEnv(req, scratch);
        env.emplace_back("S0Q_LIMIT_MS", std::to_string(until.left().count()));   // a script that can say how far it came stops itself before it is ended
        p.proc = runTree(argv, req.ws.root, until, env);
        d.programs.push_back(std::move(p));
        return d.programs.back().proc;
    }

    /// Every test, then the served page, then the one-file page, then (asked) the drive. False at the first failure.
    [[nodiscard]] static bool checkProject(const RunRequest& req, const fs::path& scratch, Delivery& d)
    {
        const auto phase = [&](std::string_view name) { if (req.onPhase) req.onPhase(name); };
        const auto stop = [&](std::string step, const std::string& message) {
            d.failed = std::move(step);
            d.problems.push_back(problem(message));
            return false;
        };
        phase("test");
        auto env = browserEnv(req, scratch);
        if (!req.network)
            if (auto missing = installGuard(req, env)) return stop("tests", missing->message);
        d.programs.push_back(testRun(req, env));
        const ProcResult& t = d.programs.back().proc;
        const RunReport report = parseTap(t.output, fs::absolute(req.ws.root).generic_string(), d.programs.back().pointFiles);
        d.passed = passedInSummary(t.output);
        if (t.exitCode != 0 || report.leafFailed() != 0 || !report.complete || report.leafCount() + d.passed == 0)
            return stop("tests", "the whole suite does not pass");
        if (!hasPage(req)) return true;   // a library: its tests are the delivery check

        phase("serve");
        const ProcResult s = script(req, scratch, d, "serve", kServeCheck, req.perCheck, true);
        if (s.exitCode != 0) return stop("serve", "serve check: " + s.output.substr(0, 500));
        const ProcResult oneFile = script(req, scratch, d, "assemble", kAssemble, req.perCheck, false);
        const bool servedOnly = oneFile.exitCode == 2;
        if (servedOnly) d.warning = "no single file, the page must be served: " + oneFile.output.substr(0, 500);
        else if (oneFile.exitCode != 0) return stop("assemble", "the page cannot open from disk as one file: " + oneFile.output.substr(0, 500));
        if (req.drive) {
            // Opening the page is one check and each journey another, so the time grows with what the checks hold.
            static const std::string drive = [] {
                std::string fields = "{";
                for (const auto& [name, shape] : journeyExpectFields()) fields += (fields.size() > 1 ? ", " : "") + name + ": '" + shape + "'";
                std::string src = kDrive;
                const std::string mark = "/*EXPECT*/{}";
                src.replace(src.find(mark), mark.size(), fields + "}");
                std::string actions = "{";
                for (const JourneyAction& action : journeyActions(Surface::Kind::page)) {
                    actions += (actions.size() > 1 ? ", " : "") + action.name + ": {";
                    for (std::size_t i = 0; i < action.needs.size(); ++i)
                        actions += (i ? ", '" : "'") + action.needs[i].first + "': '" + action.needs[i].second + "'";
                    actions += "}";
                }
                const std::string steps = "/*STEPS*/{}";
                src.replace(src.find(steps), steps.size(), actions + "}");
                return src;
            }();
            const ProcResult driven = script(req, scratch, d, "drive", drive.c_str(), req.perCheck * 3 / 2 + req.perCheck * static_cast<long>(readProjectChecks(req.ws.root).journeys.size()), false);
            d.driven = driven.exitCode == 0 ? driven.output : "drive: not checked: the drive itself failed\n" + driven.output.substr(0, 500);
        }
        return true;
    }

    /// Whether the kit's deliverable is a page: it starts every workspace with one.
    [[nodiscard]] static bool hasPage(const RunRequest& req) { return req.kit->file("index.html") != nullptr; }

    /// The page, the report and the source tree (the web kit decides by rule what was delivered).
    static void describe(const RunRequest& req, Delivery& d)
    {
        const bool servedOnly = !d.warning.empty();
        std::size_t files = 0;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(req.ws.root, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec)) ++files;
        if (!hasPage(req)) {
            d.verification = std::to_string(d.passed) + " tests passed over the merged project.";
            d.runIt = "```sh\ncd " + std::string{WorkflowLayout::productDirName()} + "\nnode --test tests/*.test.mjs\n```";
            d.items = {{"report", "report", "Final report", "report.md", "file", {}},
                       {"source", "source-tree", "Project sources (" + std::to_string(files) + " files)", WorkflowLayout::productRel(), "tree", {}}};
            return;
        }
        d.verification = std::to_string(d.passed) + " tests passed over the merged project; the page and its modules were fetched from the static server.";
        d.runIt = servedOnly ? "This page reads local files from script, so it cannot open from disk as one file. Serve it:"
                             : "Open `" + WorkflowLayout::productRel("standalone.html") + "` in a browser (one file, no server), or serve the sources:";
        d.runIt += "\n\n```sh\ncd " + std::string{WorkflowLayout::productDirName()} + "\nnode --test tests/*.test.mjs\nnode serve.mjs 8080   # then open http://127.0.0.1:8080\n```";
        d.items = {
            {"page", "web-page", "The page", WorkflowLayout::productRel(servedOnly ? "index.html" : "standalone.html"), servedOnly ? "site" : "file",
             "cd " + std::string{WorkflowLayout::productDirName()} + " && node serve.mjs 8080"},
            {"report", "report", "Final report", "report.md", "file", {}},
            {"source", "source-tree", "Project sources (" + std::to_string(files) + " files)", WorkflowLayout::productRel(), "tree", {}},
        };
    }
};

}  // namespace

const std::vector<std::pair<std::string, std::string>>& journeyExpectFields()
{
    static const std::vector<std::pair<std::string, std::string>> fields = {
        {"mustHide", "list"}, {"mustShow", "list"}, {"canvasUnobscured", "boolean"}, {"canvasMinUniqueColors", "number"},
        {"canvasMustAnimate", "boolean"}, {"domTextContains", "list"}, {"domTextIs", "list"}, {"focused", "string"}, {"maxErrors", "number"}};
    return fields;
}

std::unique_ptr<IRunner> makeNodeRunner() { return std::make_unique<NodeRunner>(); }

}  // namespace sub0squad
