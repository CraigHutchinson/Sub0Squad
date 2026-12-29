// Usage test of the tiny calculator (docs/proving/element-runs/request-calculator-tiny.txt). Its criteria come from the request alone and were fixed before
// the run they judge. Run from the delivered product directory: node <this file>. It drives the page as a person would and assumes no ids or classes.
// A criterion beyond the request is printed as NOTE and does not fail the run.
// It shares no code with the harness's browser helper (tests/helpers/browser.mjs): a fault of that helper must not hide a fault of the product, or make one.
import { readdirSync, readFileSync, existsSync, mkdtempSync, writeFileSync, rmSync } from 'node:fs';
import { spawn, spawnSync } from 'node:child_process';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join, resolve, extname } from 'node:path';

let failed = 0;
const say = (id, ok, note = '') => { if (!ok) failed++; console.log(id, ok ? 'PASS' : 'FAIL', note); };
const note = (id, ok, text = '') => console.log(id, 'NOTE', ok ? 'yes' : 'no', text);
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

async function openPage() {
  const types = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.json': 'application/json' };
  const server = createServer((req, res) => {
    const path = decodeURIComponent(new URL(req.url, 'http://x').pathname);
    const file = resolve('.', '.' + (path === '/' ? '/index.html' : path));
    if (!file.startsWith(resolve('.')) || !existsSync(file)) { res.writeHead(404); return res.end(); }
    res.writeHead(200, { 'content-type': types[extname(file)] ?? 'application/octet-stream' });
    res.end(readFileSync(file));
  });
  const chrome = [process.env.SUB0SQUAD_CHROME, '/usr/bin/google-chrome', '/usr/bin/chromium', '/usr/bin/chromium-browser', '/snap/bin/chromium'].find((p) => p && existsSync(p));
  const profile = mkdtempSync(join(tmpdir(), 'usage-'));
  let browser, socket;
  const close = async () => { socket?.close(); browser?.kill(); server.close(); await wait(500); rmSync(profile, { recursive: true, force: true, maxRetries: 5 }); };
  try {
    await new Promise((r) => server.listen(0, '127.0.0.1', r));
    browser = spawn(chrome, ['--headless=new', '--no-first-run', '--remote-debugging-port=0', '--user-data-dir=' + profile, 'about:blank'], { stdio: 'ignore' });
    let port;
    for (let i = 0; i < 200 && !port; i++) { await wait(100); try { port = readFileSync(join(profile, 'DevToolsActivePort'), 'utf8').split('\n')[0]; } catch {} }
    const target = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find((t) => t.type === 'page');
    socket = new WebSocket(target.webSocketDebuggerUrl);
    await new Promise((r, x) => { socket.onopen = r; socket.onerror = x; });
    let next = 0;
    const waiting = new Map(), errors = [];
    socket.onmessage = (m) => {
      const d = JSON.parse(m.data);
      if (d.id) { waiting.get(d.id)?.(d); waiting.delete(d.id); }
      else if (d.method === 'Runtime.exceptionThrown') errors.push(d.params.exceptionDetails.exception?.description ?? d.params.exceptionDetails.text);
      else if (d.method === 'Runtime.consoleAPICalled' && d.params.type === 'error') errors.push(d.params.args.map((a) => a.value ?? a.description).join(' '));
    };
    const send = (method, params = {}) => new Promise((r, x) => { const id = ++next; waiting.set(id, (d) => (d.error ? x(new Error(method + ': ' + d.error.message)) : r(d.result))); socket.send(JSON.stringify({ id, method, params })); });
    await send('Runtime.enable');
    await send('Page.enable');
    await send('Emulation.setDeviceMetricsOverride', { width: 1280, height: 800, deviceScaleFactor: 1, mobile: false });
    await send('Page.navigate', { url: `http://127.0.0.1:${server.address().port}/` });
    const page = {
      errors, send,
      eval: async (fn) => (await send('Runtime.evaluate', { expression: `(${fn})()`, returnByValue: true, awaitPromise: true })).result.value,
      // A key at a time, as a keyboard gives them; punctuation carries its text and no key code.
      type: async (text) => {
        for (const c of text) {
          const code = /^[0-9]$/.test(c) ? c.charCodeAt(0) : 0;
          await send('Input.dispatchKeyEvent', { type: 'keyDown', key: c, text: c, windowsVirtualKeyCode: code });
          await send('Input.dispatchKeyEvent', { type: 'keyUp', key: c, windowsVirtualKeyCode: code });
        }
      },
      click: async (selector) => {
        const at = await page.eval(`() => { const e = document.querySelector(${JSON.stringify(selector)}); e.scrollIntoView({ block: 'center' }); const r = e.getBoundingClientRect(); return { x: r.x + r.width / 2, y: r.y + r.height / 2 }; }`);
        for (const type of ['mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, ...at, button: 'left', clickCount: 1 });
      },
      screenshot: async (file) => writeFileSync(file, Buffer.from((await send('Page.captureScreenshot')).data, 'base64')),
      close,
    };
    return page;
  } catch (e) { await close(); throw e; }   // a browser that did not start leaves nothing running
}

// Tags the two number fields, the four operation buttons and the result line, by what a person sees.
const tag = (p) => p.eval(() => {
  const shown = (e) => e.checkVisibility() && e.getBoundingClientRect().width > 0;
  const inputs = [...document.querySelectorAll('input')].filter((e) => !['hidden', 'checkbox', 'radio', 'button', 'submit'].includes(e.type) && shown(e));
  inputs.slice(0, 2).forEach((e, i) => { e.dataset.t = 'n' + i; });
  // A sign, a word, or the sign then its word ("+ add").
  const names = { add: /^(\+|(\+\s*)?(plus|add))$/i, sub: /^([-−–]|([-−–]\s*)?(minus|subtract))$/i, mul: /^([×*x]|([×*]\s*)?(times|multiply))$/i, div: /^([÷\/]|([÷\/]\s*)?divide)$/i };
  const buttons = [...document.querySelectorAll('button, input[type=button], input[type=submit], [role=button]')].filter(shown);
  const spoken = (e) => { const copy = e.cloneNode(true); copy.querySelectorAll('[aria-hidden=true]').forEach((x) => x.remove()); return copy.textContent; };   // "+ Add" with a decorative sign is named "Add"
  const found = {};
  for (const [op, re] of Object.entries(names)) {
    const b = buttons.find((e) => [e.textContent, spoken(e), e.value, e.getAttribute('aria-label'), e.title].some((s) => s && re.test(s.trim())));
    if (b) { b.dataset.t = op; found[op] = true; }
  }
  const result = document.querySelector('output, #result, [id*=result i], [class*=result i], [aria-live]');
  if (result) result.dataset.t = 'result';
  return { inputs: inputs.length, ops: Object.keys(found), result: !!result };
});

const p = await openPage();
try {
  await wait(1000);
  const seen = await tag(p);
  // The harness's own server names the charset for the page; most servers and a file opened from disk do not, so the page must.
  say('C0 the page declares its own character set', await p.eval(() => !!document.querySelector('meta[charset], meta[http-equiv="Content-Type" i]')), await p.eval(() => document.characterSet));
  say('C1 two number fields, four operations, a result line', seen.inputs >= 2 && seen.ops.length === 4 && seen.result, JSON.stringify(seen));

  const fill = async (i, value) => {
    await p.eval(`() => { const e = document.querySelector('[data-t=n${i}]'); e.value = ''; e.dispatchEvent(new Event('input', { bubbles: true })); e.focus(); }`);
    await p.type(value);
  };
  const run = async (a, op, b) => {
    await fill(0, a);
    await fill(1, b);
    await p.click(`[data-t=${op}]`);
    await wait(250);
    await tag(p);   // a page may draw the result line only now
    return p.eval(() => (document.querySelector('[data-t=result]')?.innerText ?? '').trim());
  };
  const is = (text, value) => (text.replace(/−/g, '-').match(/-?\d+(\.\d+)?/g) ?? []).some((n) => Math.abs(Number(n) - value) < 1e-9);

  if (seen.inputs >= 2 && seen.ops.length === 4) {
    for (const [op, value] of [['add', 9], ['sub', 5], ['mul', 14], ['div', 3.5]]) {
      const out = await run('7', op, '2');
      say(`C2 7 ${op} 2 = ${value}`, is(out, value), JSON.stringify(out));
    }
    const zero = await run('7', 'div', '0');
    say('C3 dividing by zero says "cannot divide by zero"', zero.toLowerCase().includes('cannot divide by zero'), JSON.stringify(zero));
    const after = await run('8', 'div', '2');
    say('C4 the next calculation works after that', is(after, 4) && !/cannot/i.test(after), JSON.stringify(after));
    const signed = await run('-1.5', 'add', '4');
    say('C5 negative and decimal numbers', is(signed, 2.5), JSON.stringify(signed));
    const float = await run('0.1', 'add', '0.2');
    note('N1 0.1 + 0.2 shows 0.3', /(^|[^\d.])0\.3([^\d]|$)/.test(float), JSON.stringify(float));
    const empty = await run('', 'add', '2');
    note('N2 an empty field gets a message, not a number', !/^-?\d/.test(empty) && !/nan/i.test(empty), JSON.stringify(empty));
  }
  say('C6 no page errors', p.errors.length === 0, p.errors.join('; ').slice(0, 300));
  note('N3 every number field has a label', await p.eval(() => [...document.querySelectorAll('input[data-t]')].every((e) => e.labels?.length || e.getAttribute('aria-label'))));
  await p.screenshot('usage-desktop.png');
  await p.send('Emulation.setDeviceMetricsOverride', { width: 390, height: 780, deviceScaleFactor: 1, mobile: true });
  await wait(300);
  const narrow = await p.eval(() => ({ over: document.documentElement.scrollWidth - innerWidth,
    out: [...document.querySelectorAll('[data-t]')].filter((e) => { const r = e.getBoundingClientRect(); return r.width > 0 && (r.left < 0 || r.right > innerWidth + 1); }).length }));
  say('C7 usable 390 px wide: nothing off the side', narrow.over <= 1 && narrow.out === 0, JSON.stringify(narrow));
  await p.screenshot('usage-phone.png');
} finally { await p.close(); }   // a step that throws ends the run with its error, and the browser with it

// The arithmetic lives in its own module, without the DOM, and its node tests pass.
const sources = existsSync('src') ? readdirSync('src', { recursive: true }).filter((f) => String(f).endsWith('.js')) : [];
const pure = sources.filter((f) => { const code = readFileSync('src/' + f, 'utf8'); return !/\bdocument\b|\bwindow\b/.test(code) && /divide|\//.test(code); });
say('C8 arithmetic in its own module without the DOM', pure.length > 0, sources.join(', '));
const tests = existsSync('tests') ? readdirSync('tests').filter((f) => f.endsWith('.test.mjs')).map((f) => 'tests/' + f) : [];
const ran = tests.length ? spawnSync(process.execPath, ['--test', ...tests], { encoding: 'utf8', timeout: 180000 }) : null;
say('C9 its node tests pass', ran?.status === 0, tests.join(', ') + (ran && ran.status !== 0 ? ' exit ' + ran.status : ''));
console.log(failed ? `USAGE: ${failed} criteria failed` : 'USAGE: all criteria met');
process.exit(failed ? 1 : 0);
