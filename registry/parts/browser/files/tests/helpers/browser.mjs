// A real browser for tests: the installed Chrome, headless, driven over its DevTools protocol.
// No dependencies and no downloads. The page is served from this workspace on 127.0.0.1; nothing else is reachable unless SUB0SQUAD_WEB_NETWORK=1.
import { spawn } from 'node:child_process';
import { createServer } from 'node:http';
import { appendFileSync, existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { extname, join, relative, resolve, sep } from 'node:path';

const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.svg': 'image/svg+xml',
  '.png': 'image/png', '.jpg': 'image/jpeg', '.wav': 'audio/wav', '.mp3': 'audio/mpeg', '.wasm': 'application/wasm' };
const KEYS = { Enter: 13, Escape: 27, Backspace: 8, Tab: 9, Delete: 46, ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Home: 36, End: 35, Insert: 45,
  PageUp: 33, PageDown: 34, Shift: 16, Control: 17, Alt: 18, Meta: 91, ' ': 32 };
const MODIFIERS = { Alt: 1, Control: 2, Meta: 4, Shift: 8 };
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

export function findChrome() {
  return [process.env.SUB0SQUAD_CHROME, process.env.ProgramFiles && join(process.env.ProgramFiles, 'Google/Chrome/Application/chrome.exe'),
    '/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser', '/snap/bin/chromium',
    '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'].find((p) => p && existsSync(p));
}

// Records what reaches the speakers, so a test can ask whether the page makes a sound.
const TAP_AUDIO = `(() => {
  if (!window.AudioNode) return;
  const taps = new WeakMap(); window.__sub0Taps = [];
  const connect = AudioNode.prototype.connect;
  AudioNode.prototype.connect = function (to, ...rest) {
    if (to instanceof AudioDestinationNode) {
      let tap = taps.get(to.context);
      if (!tap) { tap = to.context.createAnalyser(); taps.set(to.context, tap); window.__sub0Taps.push(tap); }
      connect.call(this, tap);
    }
    return connect.call(this, to, ...rest);
  };
})()`;

// Tells the gate which files of the workspace a page was given (one line each: the page, the test file, the file): what a failed test met is read from
// this, never from how its failure is worded.
let opened = 0;
function servedRecord() {
  const to = process.env.S0Q_SERVED;
  if (!to) return () => {};
  const local = (path) => relative(process.cwd(), path).split(sep).join('/');
  const page = `${process.pid}.${++opened}\t${local(process.argv[1] ?? '')}\t`;
  return (file) => { try { appendFileSync(to, page + local(file) + '\n'); } catch {} };
}

function serve(root, pages, delivered) {
  const base = resolve(root);
  const served = servedRecord();
  const server = createServer(async (req, res) => {
    let path;
    try { path = decodeURIComponent(new URL(req.url, 'http://x').pathname); } catch { res.writeHead(400); return res.end('not a path'); }
    if (pages.has(path)) { res.writeHead(200, { 'content-type': 'text/html; charset=utf-8' }); return res.end(pages.get(path)); }
    const file = resolve(base, '.' + (path === '/' ? '/index.html' : path));
    try {
      if (file !== base && !file.startsWith(base + sep)) throw new Error('outside the workspace');
      const body = await readFile(file);
      served(file);
      delivered?.add(relative(process.cwd(), file).split(sep).join('/'));
      res.writeHead(200, { 'content-type': (TYPES[extname(file)] ?? 'application/octet-stream') + '; charset=utf-8', 'cache-control': 'no-store' });
      res.end(body);
    } catch { res.writeHead(404); res.end('not found'); }
  });
  return new Promise((r) => server.listen(0, '127.0.0.1', () => { server.unref(); r(server); }));
}

// A display device alone renders nothing (virtual machines have one): the GPU is used only where there is a render node.
function hasRenderNode() {
  try { return readdirSync('/dev/dri').some((name) => name.startsWith('renderD')); } catch { return false; }
}

function flags(profile, width, height) {
  const gpu = process.env.SUB0SQUAD_BROWSER_GPU !== '0' && process.platform === 'linux' && hasRenderNode();
  const list = ['--headless=new', '--remote-debugging-pipe', '--user-data-dir=' + profile, `--window-size=${width},${height}`, '--no-first-run',
    '--no-default-browser-check', '--disable-background-networking', '--mute-audio', '--autoplay-policy=no-user-gesture-required',
    '--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--enable-unsafe-webgpu',
    // Every page of a process shares the browser: none may be slowed because another is in front.
    '--disable-background-timer-throttling', '--disable-backgrounding-occluded-windows', '--disable-renderer-backgrounding',
    ...(gpu ? ['--enable-gpu', '--use-angle=vulkan', '--enable-features=Vulkan'] : ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'])];
  // Everything but this machine goes to a proxy that is not there.
  if (process.env.SUB0SQUAD_WEB_NETWORK !== '1')
    list.push('--proxy-server=http://127.0.0.1:9', '--proxy-bypass-list=127.0.0.1;localhost', '--force-webrtc-ip-handling-policy=disable_non_proxied_udp');
  return [...list, 'about:blank'];
}

// A fault of this machine, not of the code under test: the gate reads the prefix and spends no attempt on it.
const infra = (what) => new Error('S0Q-INFRA: ' + what);

// The browser's profile goes in the gate's scratch directory when there is one, so that nothing is left elsewhere if this process is killed.
function newProfile() {
  const root = process.env.S0Q_SCRATCH || tmpdir();
  mkdirSync(root, { recursive: true });
  return mkdtempSync(join(root, 's0q-browser-'));
}

// Against stubs a wait is for something that never comes (a stub does nothing later than it loads): the gate says so, and each wait gives up after a
// second, whatever it asked for.
const waitLimit = (asked = 3000) => (process.env.S0Q_STUB_RUN === '1' ? Math.min(asked, 1000) : asked);

// ONE browser serves every page of a test process, because starting one costs more than most tests. Each page has a browser context of its own, so no
// storage, permission or script passes between pages.
let shared = null;

async function startBrowser(found, width, height) {
  const profile = newProfile();
  const clean = () => { try { rmSync(profile, { recursive: true, force: true, maxRetries: 5 }); } catch {} };
  const unstarted = (why) => { clean(); return infra('Chrome did not start: ' + why); };
  // Talks over a pipe, not a port: Chrome ends by itself if this process is killed.
  let chrome;
  try { chrome = spawn(found, flags(profile, width, height), { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] }); }
  catch (e) { throw unstarted(e.message); }
  const pending = new Map();
  const browser = { pages: new Map(), open: 0, gone: null };   // pages: DevTools session -> its listeners
  let id = 0, buffer = '';
  const lost = (why) => { browser.gone ??= why; for (const p of pending.values()) p.reject(new Error(browser.gone)); pending.clear(); };
  chrome.on('error', (e) => lost(e.message));
  chrome.on('exit', () => lost('Chrome exited'));
  // A spawn that fails says so later, and may leave no pipes at all.
  const failed = await new Promise((r) => { chrome.once('spawn', () => r(null)); chrome.once('error', (e) => r(e.message)); });
  if (failed) throw unstarted(failed);
  chrome.stdio[3].on('error', () => {});
  chrome.stdio[4].setEncoding('utf8');
  chrome.stdio[4].on('data', (chunk) => {
    buffer += chunk;
    for (let end; (end = buffer.indexOf('\0')) >= 0;) {
      let message;
      try { message = JSON.parse(buffer.slice(0, end)); }
      catch { lost('malformed DevTools message'); return; }
      buffer = buffer.slice(end + 1);
      const p = pending.get(message.id);
      if (p) { pending.delete(message.id); message.error ? p.reject(new Error(p.method + ': ' + message.error.message)) : p.resolve(message.result); continue; }
      const own = browser.pages.get(message.sessionId);
      // A worker or frame a page attached to speaks under a session of its own: it is that page's. What belongs to no page is told to every page.
      if (own && message.method === 'Target.attachedToTarget') browser.pages.set(message.params.sessionId, own);
      for (const listeners of own ? [own] : new Set(browser.pages.values())) for (const fn of listeners.get(message.method) ?? []) fn(message.params);
    }
  });
  browser.send = (method, params, sessionId) => new Promise((resolveIt, reject) => {
    if (browser.gone) return reject(new Error(browser.gone));
    pending.set(++id, { resolve: resolveIt, reject, method });
    chrome.stdio[3].write(JSON.stringify({ id, method, params, sessionId }) + '\0');
  });
  // While no page is open the browser does not keep this process alive; when nothing else does either, it is closed.
  browser.hold = (on) => { for (const h of [chrome, chrome.stdio[3], chrome.stdio[4]]) on ? h.ref() : h.unref(); };
  const atExit = () => { chrome.kill(); clean(); };
  browser.end = async () => {
    if (shared?.browser === browser) shared = null;
    browser.hold(true);
    const exited = new Promise((r) => (chrome.exitCode !== null || chrome.signalCode !== null ? r() : chrome.once('exit', r)));
    browser.send('Browser.close', {}).catch(() => {});
    const hung = setTimeout(() => chrome.kill('SIGKILL'), 3000);
    await exited;
    clearTimeout(hung);
    process.off('exit', atExit);
    process.off('beforeExit', atIdle);
    clean();
  };
  const atIdle = () => { if (browser.open === 0) browser.end(); };
  process.on('exit', atExit);
  process.on('beforeExit', atIdle);

  // The first word from the browser: none means it never came up.
  try { await browser.send('Target.getTargets', {}); }
  catch (e) { chrome.kill('SIGKILL'); process.off('exit', atExit); process.off('beforeExit', atIdle); throw unstarted(e.message); }
  return browser;
}

/** The process's browser, started when there is none (or the one there was has gone). */
async function sharedBrowser(found, width, height) {
  if (shared?.browser?.gone) await shared.browser.end();
  if (!shared) {
    const starting = shared = {};
    starting.ready = startBrowser(found, width, height).then((b) => (starting.browser = b), (e) => { if (shared === starting) shared = null; throw e; });
  }
  return shared.ready;
}

/** Opens a page. `path` is a file of the workspace ('index.html'); or give `html`, a page of your own at the root (it may import '/src/x.js'); or a whole `url`. */
export async function openPage({ root = process.cwd(), path = '/', html, url, width = 1280, height = 800 } = {}) {
  const found = findChrome();
  if (!found) throw infra('no Chrome or Chromium found (SUB0SQUAD_CHROME names one)');
  const browser = await sharedBrowser(found, width, height);
  if (browser.open++ === 0) browser.hold(true);
  const release = () => { if (--browser.open === 0) browser.hold(false); };

  const pages = new Map();
  const coverage = process.env.S0Q_BROWSER_COVERAGE;
  const delivered = coverage ? new Set() : null;
  let server, origin, browserContextId, session, targetId;
  const listeners = new Map();
  try {
    server = await serve(root, pages, delivered);
    origin = 'http://127.0.0.1:' + server.address().port;
    ({ browserContextId } = await browser.send('Target.createBrowserContext', {}));
    ({ targetId } = await browser.send('Target.createTarget', { url: 'about:blank', browserContextId, newWindow: true, width, height }));
    ({ sessionId: session } = await browser.send('Target.attachToTarget', { targetId, flatten: true }));
  } catch (e) {
    if (browserContextId) await browser.send('Target.disposeBrowserContext', { browserContextId }).catch(() => {});
    server?.close();
    release();
    throw infra('Chrome did not open a page: ' + e.message);
  }
  browser.pages.set(session, listeners);
  /** Any DevTools protocol method, so nothing the browser can do is out of reach: page.send('Network.enable'). */
  const send = (method, params = {}, sessionId = session) => browser.send(method, params, sessionId);
  /** Calls fn(params) for each DevTools protocol event of that name, its parameters as the protocol gives them: page.on('Network.requestWillBeSent', (e) => e.request.url). Page errors, console text and the scripts, modules and style sheets that did not load are already in `errors` and `logs`. */
  const on = (method, fn) => listeners.set(method, [...(listeners.get(method) ?? []), fn]);

  const errors = [], logs = [], dialogs = [];
  let modules = [];   // the scripts the page in view has loaded, by path
  const page = { errors, logs, dialogs, origin, send, on, dialogAnswer: { accept: true, promptText: '' } };
  const stackLoc = (st) => {
    const frames = st?.callFrames ?? [];
    const app = frames.find((f) => f.url && !f.url.includes('/vendor/')) ?? frames[0];
    if (!app?.url) return '';
    return ` (@ ${app.url.replace(/^https?:\/\/[^/]+/, '')}:${(app.lineNumber ?? 0) + 1}${app.functionName ? ' in ' + app.functionName : ''})`;
  };
  on('Runtime.exceptionThrown', (p) => {
    const msg = (p.exceptionDetails.exception?.description ?? p.exceptionDetails.text).split('\n')[0];
    const loc = stackLoc(p.exceptionDetails.stackTrace) || (p.exceptionDetails.url ? ` (@ ${p.exceptionDetails.url.replace(/^https?:\/\/[^/]+/, '')}:${(p.exceptionDetails.lineNumber ?? 0) + 1})` : '');
    errors.push(msg + loc);
  });
  on('Runtime.consoleAPICalled', (p) => {
    const text = p.args.map((a) => a.value ?? a.description ?? '').join(' ');
    logs.push(text);
    if (p.type === 'error') errors.push(text + stackLoc(p.stackTrace));
  });
  // A script or style sheet that does not load throws nothing and writes no console call, so a page whose modules never ran held no error.
  const asked = new Map();   // request -> what it asked for
  const unloaded = (p, why) => {
    const one = asked.get(p.requestId);
    if (!one || !asked.delete(p.requestId)) return;
    const from = one.url.startsWith('file:') && p.corsErrorStatus ? 'a page opened from disk (file:) cannot load a module; the one-file page can be opened so' : why;
    errors.push(`${one.type} did not load: ${one.url.replace(/^https?:\/\/127\.0\.0\.1:\d+/, '').slice(0, 200)} (${from})`);
  };
  on('Network.requestWillBeSent', (p) => { if (p.type === 'Document' && p.frameId === targetId) modules = []; });
  on('Network.responseReceived', (p) => { if (p.type === 'Script' && p.response.status < 400) modules.push(p.response.url.replace(/^https?:\/\/127\.0\.0\.1:\d+/, '')); });
  on('Network.requestWillBeSent', (p) => { if (p.type === 'Script' || p.type === 'Stylesheet') asked.set(p.requestId, { type: p.type === 'Script' ? 'script' : 'style sheet', url: p.request.url }); });
  on('Network.responseReceived', (p) => { if (p.response.status >= 400) unloaded(p, 'status ' + p.response.status); });
  on('Network.loadingFailed', (p) => { if (!p.canceled) unloaded(p, p.errorText); });
  on('Page.javascriptDialogOpening', (p) => { dialogs.push(p.message); send('Page.handleJavaScriptDialog', page.dialogAnswer).catch(() => {}); });
  let loads = [];
  on('Page.loadEventFired', () => { for (const done of loads.splice(0)) done(); });

  const run = async (code, ...args) => {
    const expression = typeof code === 'function' ? `(${code})(...${JSON.stringify(args)})` : code;
    const r = await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true, userGesture: true });
    if (r.exceptionDetails) throw new Error('in the page: ' + (r.exceptionDetails.exception?.description ?? r.exceptionDetails.text));
    return r.result.value;
  };
  // What a reader of a failure cannot see: which page it was, whether it was in order, and what the elements `code` or `args` name hold now. One capped line,
  // which the harness keeps beside the failure (kPageLine in test_report.hpp).
  const pageLine = async (code, args = []) => {
    const short = (text, max) => { const one = String(text).replace(/\s+/g, ' ').trim(); return one.length > max ? one.slice(0, max - 3) + '...' : one; };
    const source = String(code), named = new Set();
    for (const m of source.matchAll(/getElementById\(\s*(['"`])([^'"`]+)\1/g)) named.add('#' + m[2]);
    for (const m of source.matchAll(/querySelector(?:All)?\(\s*(['"`])(.+?)\1\s*\)/g)) named.add(m[2]);
    const attributes = [...source.matchAll(/getAttribute\(\s*(['"`])([\w-]+)\1/g)].map((m) => m[2]);
    const words = args.filter((a) => typeof a === 'string' && a.length < 200);
    let late;
    const seen = await Promise.race([
      run((selectors, words, asked) => {
        const find = (s) => { try { return document.querySelector(s); } catch { return null; } };
        const state = (name, e) => ({ name, text: e.matches('input, textarea, select') ? e.value : e.textContent, held: asked.filter((a) => e.hasAttribute(a)).map((a) => a + '=' + JSON.stringify(e.getAttribute(a))) });
        const elements = selectors.map((s) => { const e = find(s); return e ? state(s, e) : { name: s }; });
        // An argument names an element only when there is one: the others are the values a condition compares with.
        for (const w of words) { const byId = document.getElementById(w), e = byId ?? find(w); if (e) elements.push(state(byId ? '#' + w : w, e)); }
        return { at: location.protocol.startsWith('http') ? location.pathname + location.search + location.hash : location.href, elements };
      }, [...named], words, attributes).catch(() => null),
      new Promise((r) => { late = setTimeout(r, 1000, null); }),
    ]);
    clearTimeout(late);
    const at = !seen ? 'it does not answer' : seen.at.replace(/^\/(?=$|[?#])/, '/index.html');
    const scripts = modules.slice(0, 8).map((m) => short(m, 50)).join(', ') + (modules.length > 8 ? ` and ${modules.length - 8} more` : '');
    const elements = (seen?.elements ?? []).slice(0, 4).map((e) => short(e.name, 60) + (e.text === undefined ? ' is not on the page' : ' holds ' + JSON.stringify(short(e.text, 80)) + short(' ' + e.held.join(' '), 60).replace(/^(?=.)/, ' ')));
    return '\n' + [`the page: ${short(at, 120)}`, `page errors: ${errors.slice(0, 3).map((e) => short(e, 120)).join(' | ') || 'none'}${errors.length > 3 ? ` and ${errors.length - 3} more` : ''}`,
      `console: ${logs.slice(-3).map((l) => short(l, 60)).join(' | ') || 'nothing'}`, `scripts loaded: ${scripts || 'none'}`, ...elements].join('; ');
  };
  const withPage = (code, args) => async (e) => { e.message += await pageLine(code, args); throw e; };
  /** Runs a function (or an expression) inside the page and returns its value; promises are awaited. Arguments and the value travel as JSON: return text or numbers, not elements. */
  page.eval = (code, ...args) => run(code, ...args).catch(withPage(code, args));
  /** Waits until a function (or an expression) run inside the page gives a true value, and returns it: page.waitFor((id) => document.getElementById(id).textContent !== '', { args: ['a'], timeout: 5000 }). */
  page.waitFor = async (code, { timeout, args = [] } = {}) => {
    if (typeof code === 'string' && /^\s*(async\s+)?(\([^)]*\)|[\w$]+)\s*=>/.test(code)) throw new Error(`S0Q-MISUSE: page.waitFor received a stringified arrow function ${JSON.stringify(code)}; pass a real function () => ... instead`);
    if (typeof code === 'string' && /^\s*[#.\[]/.test(code)) throw new Error(`S0Q-MISUSE: page.waitFor takes a JS predicate function, not a CSS selector ${JSON.stringify(code)}; pass () => !!document.querySelector(${JSON.stringify(code.trim())})`);
    const { value, late } = await until(code, timeout, args);
    if (late) throw new Error(late + await pageLine(code, args));
    return value;
  };
  const until = async (code, asked, args) => {   // `late`: why it gave up
    if (typeof code !== 'function' && typeof code !== 'string') throw new Error(`page.waitFor takes a condition (a function or an expression), not ${JSON.stringify(code)}: wait for a fact, never for a time`);
    const timeout = waitLimit(asked);
    for (const end = Date.now() + timeout; ; await wait(25)) {
      const value = await run(code, ...args).catch((e) => (Date.now() < end ? false : withPage(code, args)(e)));
      if (value) return { value };
      if (Date.now() >= end) return { late: `not true within ${timeout} ms: ${code}` + (value === undefined ? '\n(it returned nothing: waitFor takes a condition that returns true, not a delay)' : '') };
    }
  };
  const loaded = async (go) => {
    if (collect) await collect();
    const fired = new Promise((done) => loads.push(done));
    const r = await go();
    if (r?.errorText) throw new Error('could not open the page: ' + r.errorText);
    if (r?.frameId && !r.loaderId) return;   // only the fragment changed: the same document stays, and no load follows
    let late;
    await Promise.race([fired, new Promise((r) => { late = setTimeout(r, waitLimit(5000)); })]);
    clearTimeout(late);
  };
  /** Goes where a link to `to` on the page would: '/other.html', 'other.html', '?x=1', '#a=1' or a whole URL. As in any browser, a change of the '#...' alone keeps the page as it is and fires hashchange: call reload() after it to start the page anew with it. */
  page.goto = async (to) => {
    const { currentIndex, entries } = await send('Page.getNavigationHistory');
    const here = entries[currentIndex]?.url ?? '';
    const base = /^https?:/.test(here) ? here : origin + '/';
    if (!URL.canParse(to, base)) throw new Error(`page.goto: ${JSON.stringify(to)} is no address; give a path ('/index.html'), a fragment ('#a=1') or a whole URL`);
    return loaded(() => send('Page.navigate', { url: new URL(to, base).href }));
  };
  page.setContent = (content) => { pages.set('/__page.html', content); return page.goto('/__page.html'); };
  page.reload = () => loaded(() => send('Page.reload', { ignoreCache: true }));

  // The element a selector names, the one way every method looks one up. `text=<label>` is the control or box with that text, else whatever else shows it (a
  // paragraph, a heading, a notice), the innermost, else a control whose text holds it.
  const FIND = `(s) => {
    if (!s.startsWith('text=')) return document.querySelector(s);
    const needle = s.slice(5).trim().toLowerCase();
    const text = (e) => (e.innerText || '').trim().toLowerCase();
    const shown = (e) => { const r = e.getBoundingClientRect(); return r.width > 0 && r.height > 0; };
    const same = (e) => shown(e) && text(e) === needle;
    const first = (list, fits) => [...document.querySelectorAll(list)].find(fits);
    let e = first('button, [role="button"], a, [onclick], div, span, li', same);
    if (e) return e;
    for (let inner = first('body *', same); inner; inner = [...inner.children].find(same)) e = inner;
    return e ?? first('button, [role="button"], a', (c) => shown(c) && text(c).includes(needle)) ?? null;
  }`;
  const onFound = (selector, then) => `(${then})((${FIND})(${JSON.stringify(selector)}))`;
  /** Where an element is on screen, after real layout; { x, y, width, height }, or null when it is missing or takes no space. Supports CSS selectors and `text=<label>`. */
  page.box = (selector) => run(onFound(selector, (e) => {
    if (!e) return null;
    e.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    const r = e.getBoundingClientRect();
    return r.width && r.height ? { x: r.x, y: r.y, width: r.width, height: r.height } : null;
  }));
  const point = async (at) => {
    if (typeof at !== 'string') return at;
    // A position is read only after the browser has drawn: just after a change of viewport or layout the old hit areas are still in force, and a click
    // sent then lands elsewhere. A correct page failed that way whenever the machine was quick.
    await run(() => new Promise((drawn) => requestAnimationFrame(() => requestAnimationFrame(drawn))));
    const { late } = await until(onFound(at, (e) => {
      const r = e?.getBoundingClientRect();
      return !!r && r.width > 0 && r.height > 0;
    }), undefined, []);
    if (late) throw new Error(`nothing visible matches ${at}` + await pageLine('', [at]));   // the selector, not this helper's own code, is what the reader can act on
    const b = await page.box(at);
    return { x: b.x + b.width / 2, y: b.y + b.height / 2 };
  };
  const mouse = (type, p, button = 'none', clickCount = 0) => {
    if (!p || !Number.isFinite(p.x) || !Number.isFinite(p.y)) throw new Error(`mouse ${type}: ${JSON.stringify(p)} is no place: give a selector or { x, y }`);
    return send('Input.dispatchMouseEvent', { type, x: p.x, y: p.y, button, buttons: button === 'left' ? 1 : button === 'right' ? 2 : 0, clickCount });
  };
  /** Real pointer input at an element's centre (or {x,y}): whatever is on top receives it. */
  page.move = async (at) => mouse('mouseMoved', await point(at));
  page.click = async (at, { button = 'left', count = 1 } = {}) => {
    const p = await point(at);
    await mouse('mouseMoved', p);
    for (let i = 1; i <= count; i++) { await mouse('mousePressed', p, button, i); await mouse('mouseReleased', p, button, i); }
  };
  /** Clicks an element required by the test; fails with S0Q-MISUSE if no element matches the selector so a step is never silently skipped. */
  page.clickRequired = async (selector, opts = {}) => {
    if (typeof selector !== 'string' || !selector.trim()) throw new Error(`S0Q-MISUSE: page.clickRequired takes a non-empty CSS or text= selector, got ${JSON.stringify(selector)}`);
    const exists = await run(onFound(selector, (e) => !!e));
    if (!exists) throw new Error(`S0Q-MISUSE: page.clickRequired: nothing matches ${selector}` + await pageLine('', [selector]));
    return page.click(selector, opts);
  };
  page.drag = async (from, to, { steps = 8 } = {}) => {
    const a = await point(from), b = await point(to);
    await mouse('mouseMoved', a);
    await mouse('mousePressed', a, 'left', 1);
    for (let i = 1; i <= steps; i++) await mouse('mouseMoved', { x: a.x + (b.x - a.x) * i / steps, y: a.y + (b.y - a.y) * i / steps }, 'left');
    await mouse('mouseReleased', b, 'left', 1);
  };
  // Touch input, for a page that listens for touch: a mouse drag never reaches a touch handler.
  const touch = (type, p) => send('Input.dispatchTouchEvent', { type, touchPoints: p ? [{ x: p.x, y: p.y }] : [] });
  page.tap = async (at) => { await touch('touchStart', await point(at)); await touch('touchEnd'); };
  page.touchDrag = async (from, to, { steps = 8, holdMs = 300 } = {}) => {
    const a = await point(from), b = await point(to);
    await touch('touchStart', a);
    for (let i = 1; i <= steps; i++) { await touch('touchMove', { x: a.x + (b.x - a.x) * i / steps, y: a.y + (b.y - a.y) * i / steps }); await wait(16); }
    await wait(holdMs);
    await touch('touchEnd');
  };
  page.wheel = async (at, deltaY, deltaX = 0) => { const p = await point(at); await send('Input.dispatchMouseEvent', { type: 'mouseWheel', x: p.x, y: p.y, deltaX, deltaY }); };
  // What a key is often called, and what it is. A name that is no key is refused: sent as it is, the browser would ignore it and the test would blame the page.
  const ALIASES = { Ctrl: 'Control', Cmd: 'Meta', Command: 'Meta', Option: 'Alt', Esc: 'Escape', Space: ' ', Up: 'ArrowUp', Down: 'ArrowDown', Left: 'ArrowLeft', Right: 'ArrowRight', Del: 'Delete' };
  const keyNamed = (name) => {
    const key = ALIASES[name] ?? name;
    if ([...key].length !== 1 && !(key in KEYS) && !/^F([1-9]|1[0-2])$/.test(key))
      throw new Error(`'${name}' is no key this helper knows: one character, F1 to F12, or ${Object.keys(KEYS).map((k) => (k === ' ' ? 'Space' : k)).join(', ')}`);
    return key;
  };
  const keyEvent = (type, key, modifiers) => {
    const code = key === ' ' ? 'Space' : /^[a-z]$/i.test(key) ? 'Key' + key.toUpperCase() : /^\d$/.test(key) ? 'Digit' + key : key;
    // Only letters and digits have a virtual key code equal to their character code: '.' is Delete's and '-' is Insert's, so punctuation sends its text alone.
    const vk = KEYS[key] ?? (/^F\d+$/.test(key) ? 111 + Number(key.slice(1)) : /^[a-z0-9]$/i.test(key) ? key.toUpperCase().charCodeAt(0) : 0);
    const text = type === 'keyDown' && !(modifiers & 6) ? (key === 'Enter' ? '\r' : [...key].length === 1 ? key : undefined) : undefined;
    return send('Input.dispatchKeyEvent', { type, key, code, modifiers, windowsVirtualKeyCode: vk, text });
  };
  page.keyDown = async (key) => keyEvent('keyDown', keyNamed(key), MODIFIERS[keyNamed(key)] ?? 0);
  page.keyUp = async (key) => keyEvent('keyUp', keyNamed(key), 0);
  /** Presses and releases one key or chord: 'a', 'Enter', 'ArrowUp', ' ', 'Control+s'. */
  page.press = async (chord) => {
    const parts = chord.length > 1 ? chord.split(/\+(?!$)/) : [chord];
    const key = keyNamed(parts.pop());
    const modifiers = parts.reduce((m, p) => {
      const held = MODIFIERS[keyNamed(p)];
      if (!held) throw new Error(`page.press: '${p}' is not held with another key; the ones that are: ${Object.keys(MODIFIERS).join(', ')}`);
      return m | held;
    }, 0);
    await keyEvent('keyDown', key, modifiers);
    await keyEvent('keyUp', key, modifiers);
  };
  page.hold = async (key, ms) => { await page.keyDown(key); await wait(ms); await page.keyUp(key); };
  page.type = async (text) => { for (const c of text) await page.press(c === '\n' ? 'Enter' : c); };
  // Put `text` in one field, whatever holds the focus now: focus it, select what is there, and type over it.
  page.fill = async (selector, text) => {
    const missed = await run((s) => {
      const el = document.querySelector(s);
      if (el) { el.focus(); el.select?.(); return null; }
      return [...document.querySelectorAll('input, textarea, select')].map((e) => e.tagName.toLowerCase() + (e.id ? '#' + e.id : '')).join(', ') || 'no field';
    }, selector);
    // Said in words: a selector that matches nothing is most often the test's, and the reader has to see which fields there are.
    if (missed !== null) throw new Error(`page.fill: nothing matches ${selector}; the page has ${missed}` + await pageLine('', [selector]));
    if (text === '') await page.press('Delete'); else await page.type(text);
    // A number field drops some keys without a sign ("2,5" becomes "25"): a test that goes on would check a sum nobody typed.
    const kept = await run((s) => { const el = document.querySelector(s); return el?.type === 'number' ? el.value : ''; }, selector);
    if (kept !== '' && kept !== String(text))
      throw new Error(`S0Q-MISUSE: page.fill: the number field ${selector} keeps ${JSON.stringify(kept)} of ${JSON.stringify(String(text))}: no one can type that text into it`);
  };

  page.screenshot = async (file) => {
    const png = Buffer.from((await send('Page.captureScreenshot', { format: 'png' })).data, 'base64');
    if (file) writeFileSync(file, png);
    return png;
  };
  /** What is really on screen (CSS, 2D, WebGL, WebGPU alike): { width, height, data } in RGBA, of one element or the whole view. */
  page.pixels = async (selector) => {
    const area = selector ? await page.box(selector) : { x: 0, y: 0, width, height };
    if (!area) throw new Error('nothing visible matches ' + selector + await pageLine('', [selector]));
    const { data } = await send('Page.captureScreenshot', { format: 'png', clip: { ...area, scale: 1 } });
    const decoded = await page.eval(async (b64) => {
      const image = await createImageBitmap(new Blob([Uint8Array.from(atob(b64), (c) => c.charCodeAt(0))], { type: 'image/png' }));
      const context = new OffscreenCanvas(image.width, image.height).getContext('2d');
      context.drawImage(image, 0, 0);
      const rgba = context.getImageData(0, 0, image.width, image.height).data;
      let text = '';
      for (let i = 0; i < rgba.length; i += 32768) text += String.fromCharCode(...rgba.subarray(i, i + 32768));
      return { width: image.width, height: image.height, data: btoa(text) };
    }, data);
    return { width: decoded.width, height: decoded.height, data: Buffer.from(decoded.data, 'base64') };
  };
  /** How many different colours are shown, coarsely: 1 means a blank rectangle. */
  page.colours = async (selector) => {
    const { data } = await page.pixels(selector);
    const seen = new Set();
    for (let i = 0; i < data.length; i += 4) seen.add((data[i] >> 4) << 8 | (data[i + 1] >> 4) << 4 | (data[i + 2] >> 4));
    return seen.size;
  };
  /** The share (0 to 1) of pixels that change over `ms`: above 0 means it moves. */
  page.motion = async (selector, ms = 400) => {
    const a = (await page.pixels(selector)).data;
    await wait(ms);
    const b = (await page.pixels(selector)).data;
    let changed = 0;
    for (let i = 0; i < a.length; i += 4) if (a[i] !== b[i] || a[i + 1] !== b[i + 1] || a[i + 2] !== b[i + 2]) changed++;
    return changed / (a.length / 4);
  };
  /** Plain answers for an element (usually a canvas): is it all one colour, and does it change over time. */
  page.isBlank = async (selector) => (await page.colours(selector)) <= 1;
  page.moves = async (selector, ms) => (await page.motion(selector, ms)) > 0;
  /** Frames a second the page really achieves. */
  page.fps = (ms = 500) => page.eval((span) => new Promise((r) => {
    let frames = 0; const start = performance.now();
    const tick = (t) => { frames++; if (t - start < span) requestAnimationFrame(tick); else r(frames * 1000 / (t - start)); };
    requestAnimationFrame(tick);
  }), ms);
  /** Whether a signal reaches the speakers within `ms`. */
  page.audible = (ms = 1000) => page.eval(async (span) => {
    for (const until = performance.now() + span; performance.now() < until; await new Promise((r) => setTimeout(r, 20)))
      for (const tap of window.__sub0Taps ?? []) {
        const wave = new Float32Array(tap.fftSize);
        tap.getFloatTimeDomainData(wave);
        if (wave.some((v) => Math.abs(v) > 0.001)) return true;
      }
    return false;
  }, ms);

  page.evaluate = page.eval;
  page.waitForFunction = page.waitFor;

  // Associate each script with the document that loaded it. A journey can leave the
  // delivered page, or open its own HTML importing the same module in the same tab.
  let collect;
  if (coverage) {
    const scripts = new Set();
    let entry = false;
    on('Page.frameNavigated', ({ frame }) => {
      if (frame.id !== targetId) return;
      const url = new URL(frame.url);
      entry = url.origin === origin && ['/', '/index.html'].includes(url.pathname);
    });
    on('Debugger.scriptParsed', ({ scriptId, url, executionContextAuxData }) => {
      if (entry && executionContextAuxData?.frameId === targetId && url.startsWith(origin + '/src/')) scripts.add(scriptId);
    });
    const sample = async () => {
      if (!delivered.has('index.html')) return;
      try {
        const { result } = await send('Profiler.takePreciseCoverage');
        const test = relative(process.cwd(), process.argv[1]).split(sep).join('/');
        for (const script of result) {
          // Module evaluation alone also happens for an unused import.
          if (!scripts.has(script.scriptId)) continue;
          if (!script.functions.slice(1).some(fn => fn.ranges[0]?.count > 0)) continue;
          const module = decodeURIComponent(new URL(script.url).pathname.slice(1));
          if (delivered.has(module)) appendFileSync(coverage, test + '\t' + module + '\n');
        }
      } catch {} // Closing the browser still takes priority. Missing evidence fails the delivery.
    };
    let pending = Promise.resolve();
    collect = () => (pending = pending.then(sample));
    on('Page.frameRequestedNavigation', ({ frameId }) => {
      if (entry && frameId === targetId) void collect();
    });
  }

  let closed = null;
  page.close = () => (closed ??= (async () => {
    if (collect) await collect();
    // A page that will not go takes the browser with it; the next page starts another.
    let hung;
    const gone = await Promise.race([
      browser.send('Target.disposeBrowserContext', { browserContextId }).then(() => true, () => false),
      new Promise((r) => { hung = setTimeout(r, 3000, false); }),
    ]);
    clearTimeout(hung);
    for (const [key, value] of browser.pages) if (value === listeners) browser.pages.delete(key);
    server.closeAllConnections();
    server.close();
    release();
    if (!gone) await browser.end();
  })());
  try {
    await send('Runtime.enable');
    if (coverage) {
      await send('Debugger.enable');
      await send('Debugger.setSkipAllPauses', { skip: true });
      await send('Profiler.enable');
      await send('Profiler.startPreciseCoverage', { callCount: true, detailed: true });
    }
    await send('Page.enable');
    await send('Network.enable');
    await send('Emulation.setFocusEmulationEnabled', { enabled: true });
    await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 1, mobile: false });
    await send('Page.addScriptToEvaluateOnNewDocument', { source: TAP_AUDIO });
    if (url) await page.goto(url);
    else if (html !== undefined) await page.setContent(html);
    else await page.goto(path);
  } catch (e) { await page.close().catch(() => {}); throw e; }
  return page;
}

/** Opens a page for `fn(page)` and closes it afterwards. */
export async function withPage(options, fn) {
  if (typeof options === 'function') [options, fn] = [{}, options];
  if (typeof fn !== 'function') throw new Error('S0Q-MISUSE: withPage(options, fn) requires a callback function; use openPage(options) in before/after hooks');
  const page = await openPage(options);
  try { return await fn(page); }
  finally { await page.close().catch(() => {}); }
}
