// Renders and validates the Sub0Canvas extension (`web/squad-extension.json`), `web/squad-boot.js`, and the `POST /rpc` HTTP provider
// (`canvas-event-provider-1`) using Sub0Canvas's real JS modules in Node without a browser.
// Invoked by ctest as `test_portal_page`: node portal_page_test.js <Sub0Canvas_SOURCE_DIR> <squad-extension.json> <squad-boot.js>
'use strict';

const fs = require('fs');
const path = require('path');
const vm = require('vm');

const [, , canvasDir, extPath, bootPath] = process.argv;
if (!canvasDir || !extPath || !bootPath) {
  console.error('usage: node portal_page_test.js <Sub0Canvas_SOURCE_DIR> <squad-extension.json> <squad-boot.js>');
  process.exit(64);
}

let failed = 0;
function check(ok, what) {
  if (!ok) {
    ++failed;
    console.error('CHECK failed: ' + what);
  }
}

const extensionsLib = require(path.join(canvasDir, 'src', 'extensions.js'));
const providerLib = require(path.join(canvasDir, 'src', 'provider.js'));
const extJsonText = fs.readFileSync(extPath, 'utf8');
const ext = JSON.parse(extJsonText);

// 1. Sub0Squad extension manifest validates cleanly against Sub0Canvas extension compiler.
let compiled;
try {
  compiled = extensionsLib.compile([ext]);
} catch (err) {
  check(false, 'extension compile threw: ' + (err?.stack ?? err));
}
  if (compiled) {
  check(compiled.pages.has('sub0squad/runs'), 'extension defines sub0squad/runs page');
  check(compiled.pages.has('sub0squad/workers'), 'extension defines sub0squad/workers page');
  check(compiled.pages.get('sub0squad/runs').views.some((v) => v.id === 'stages'), 'runs page includes stages view');
  check(compiled.pages.get('sub0squad/workers').views.some((v) => v.id === 'jobs'), 'workers page includes jobs view');
  check(compiled.pages.get('sub0squad/work').views.some((v) => v.id === 'work-items'), 'work page provides a compact table');
  check(compiled.pages.get('sub0squad/graph').views.some((v) => v.id === 'orchestration'), 'dependency graph has its own workspace');
  check([...compiled.pages.values()].flatMap(p => p.views).filter(v => v.id === 'orchestration').length === 1 && compiled.panels.length === 0,
    'graph and run tables are not rendered again in permanent navigation/inspector panels');
}

// 2. squad-boot.js loads in Sub0Canvas shell context, fetches squad-extension.json, and mounts S0CanvasViewer with /rpc provider.
let mountedOpts = null;
const rpcCalls = [];
const frontier = JSON.stringify({ format: 'frontier-1', writers: [{ namespace: 'squad', writer: 'daemon', lamport: 3 }] });

async function mockFetch(url, init = {}) {
  const s = String(url);
  if (s === 'squad-extension.json' || s.endsWith('/squad-extension.json')) {
    return { ok: true, status: 200, json: async () => ext, text: async () => extJsonText };
  }
  if (s === '/rpc' || s.endsWith('/rpc')) {
    const req = JSON.parse(String(init.body || '{}'));
    rpcCalls.push(req);
    const base = { schema: 'canvas-event-provider-1', ok: true, op: req.op, id: req.id, at: { frontier } };
    if (req.op === 'manifest') {
      return {
        ok: true, status: 200,
        json: async () => ({ ...base, frontier, documents: [{ id: 'w-000001', sequence: 's-1' }], feeds: [{ kind: 'text@1', key: 'turn-0', label: 'turn 0' }], extensions: [ext] }),
      };
    }
    if (req.op === 'changes') {
      return {
        ok: true, status: 200,
        json: async () => ({ ...base, frontier, entries: [], next: null, documents: [{ id: 'w-000001', sequence: 's-1' }], feeds: [] }),
      };
    }
    if (req.op === 'document') {
      return {
        ok: true, status: 200,
        json: async () => ({ ...base, document: req.document, sequence: req.sequence, entries: [{ path: 'index.html', text: '<h1>ok</h1>' }] }),
      };
    }
    if (req.op === 'state') {
      return {
        ok: true, status: 200,
        json: async () => ({ ...base, name: req.name, runs: req.name === 'runs' ? [{ id: 'w-000001', state: 'running' }] : undefined }),
      };
    }
    if (req.op === 'live') {
      return {
        ok: true, status: 200,
        json: async () => ({ ...base, key: req.key, phase: 'answering', answer: { offset: 0, text: 'hello stream' }, more: false }),
      };
    }
    if (req.op === 'transcript') {
      return {
        ok: true, status: 200,
        json: async () => ({ ...base, key: req.key, title: 'call t0', version: 'v1', answer: { offset: 0, text: 'saved answer' }, more: false }),
      };
    }
  }
  return { ok: false, status: 404, json: async () => ({ ok: false }), text: async () => '' };
}

const problemsEl = { textContent: '', hidden: true };
const sandbox = {
  console,
  URL,
  URLSearchParams,
  Headers: class Headers {
    constructor(init = {}) { this.map = new Map(Object.entries(init || {})); }
    set(k, v) { this.map.set(String(k).toLowerCase(), String(v)); }
  },
  document: {
    body: { tag: 'BODY' },
    getElementById: (id) => (id === 'problems' ? problemsEl : null),
  },
  window: null,
  location: { href: 'http://127.0.0.1:8780/', origin: 'http://127.0.0.1:8780', search: '', pathname: '/', hash: '' },
  history: { state: null, replaceState() {} },
  fetch: mockFetch,
  localStorage: { getItem: () => '', setItem() {}, removeItem() {} },
  S0CanvasProviders: providerLib,
  S0CanvasExtensions: extensionsLib,
  S0CanvasViewer: {
    browserRoute: () => ({}),
    mount: (_el, opts) => { mountedOpts = opts; return { state: {} }; },
  },
  SUB0CANVAS_DEMO: { path: 'demo.js', text: '' },
};
sandbox.window = sandbox;
sandbox.globalThis = sandbox;
vm.createContext(sandbox);

vm.runInContext(fs.readFileSync(path.join(canvasDir, 'src', 'local-session.js'), 'utf8'), sandbox, { filename: 'local-session.js' });
vm.runInContext(fs.readFileSync(bootPath, 'utf8'), sandbox, { filename: 'squad-boot.js' });

(async () => {
  for (let i = 0; i < 20 && !mountedOpts; ++i) await new Promise((r) => setImmediate(r));
  check(mountedOpts !== null, 'squad-boot.js mounted S0CanvasViewer');
  if (mountedOpts) {
    check(mountedOpts.activity === true, 'mounted with activity enabled');
    check(Array.isArray(mountedOpts.extensions) && mountedOpts.extensions.length === 1 && mountedOpts.extensions[0].id === 'sub0squad', 'mounted with squad extension');
    const p = mountedOpts.provider;
    const m = await p.manifest();
    check(m.frontier === frontier && m.documents[0].id === 'w-000001' && m.feeds[0].key === 'turn-0', 'provider.manifest returns documents and feeds');
    const c = await p.changes({ frontier });
    check(c.next === null && Array.isArray(c.entries), 'provider.changes returns null next on terminal page');
    const doc = await p.document({ id: 'w-000001', sequence: 's-1' });
    check(doc.length === 1 && doc[0].path === 'index.html', 'provider.document returns entries');
    const st = await p.state({ name: 'runs' });
    check(Array.isArray(st.runs) && st.runs[0].id === 'w-000001', 'provider.state runs works');
    const lv = await p.live({ key: 'turn-0', offsets: { thinking: 0, answer: 0 } });
    check(lv.phase === 'answering' && lv.answer.text === 'hello stream', 'provider.live works');
    const tr = await p.transcript({ key: 'turn-0', offsets: { thinking: 0, answer: 0 } });
    check(tr.title === 'call t0' && tr.answer.text === 'saved answer', 'provider.transcript works');
    check(rpcCalls.every((r) => r.schema === 'canvas-event-provider-1' && r.source === 'live'), 'all /rpc requests carry canvas-event-provider-1 and source=live');
  }

  // 3. Controls (F3 / SQ5): the runs a status holds, the command source over /rpc, and perform(): confirmed once, declined never.
  const controls = require(path.resolve(bootPath));
  let status = { workflows: { workflows: [
    {
      id: 'w-000001', state: 'running', taskText: 'calc',
      requests: [{ id: 'r-1', status: 'open', kind: 'question', title: 'Which base?' }, { id: 'r-0', status: 'answered' }],
      engineHealth: {
        'local-a': { status: 'healthy', consecutiveFaults: 0, untilSec: 0, eligible: true, lastFault: null },
        'local-b': { status: 'cooldown', consecutiveFaults: 3, untilSec: 1800000000, eligible: false, lastFault: 'engine_unavailable' },
      },
      items: [
        { id: 'work-a', activeLadderRung: { level: 0, name: 'local primary', engineId: 'local-a' } },
        { id: 'work-b', activeLadderRung: null },
      ],
      offMachineBudget: { policy: 'owner_approved_run', maxCalls: 4, reservedCalls: 2 },
    },
    { id: 'w-000002', state: 'done', requests: [] },
    { id: 'w-000003', state: 'succeeded', requests: [] },
  ] } };
  const runs = controls.controlRuns(status);
  check(runs.length === 3 && runs[0].active && !runs[1].active && !runs[2].active, 'controlRuns marks finished runs inactive');
  check(runs[0].requests.length === 1 && runs[0].requests[0].id === 'r-1', 'controlRuns keeps only open requests');
  check(controls.controlRuns({}).length === 0 && controls.controlRuns(null).length === 0, 'controlRuns reads an empty status');

  {   // A compact work row opens its own run/node even when two runs reuse a node ID.
    const row = {
      closest: () => ({ getAttribute: () => 'Work items' }),
      querySelectorAll: () => ['work-a: implement', 'w-000002', 'running', 'code', '2'].map(textContent => ({ textContent })),
    };
    const target = { closest: selector => selector === 'table.view-table tbody tr' ? row : null };
    const workflows = ['w-000001', 'w-000002'].map(id => ({ id, items: [{ id: 'work-a' }] }));
    const selected = controls.extractInspectorTarget(target, workflows);
    check(selected?.workflow === 'w-000002' && selected.node === 'work-a', 'work item row routes to the selected workflow and node');
  }

  {   // A graph card names its run, so two runs that share a node ID open their own.
    const card = (id) => ({ closest: selector => selector.startsWith('.graph-node') ? { getAttribute: name => name === 'data-graph-node' ? id : '-1' } : null });
    const workflows = ['w-000001', 'w-000002'].map(id => ({ id, items: [{ id: 'work-a' }] }));
    const open = (id) => { const target = controls.extractInspectorTarget(card(id), workflows); return target?.workflow + ' ' + target?.node; };
    check(open('w-000001/work-a') === 'w-000001 work-a' && open('w-000002/work-a') === 'w-000002 work-a', 'a graph card opens the node of its own run');
    check(open('w-000002') === 'w-000002 root', 'a run\'s own card opens that run');
  }

  const controlsDoc = { createElement: (tag) => ({
    tag, textContent: '', children: [], attrs: {}, events: {},
    append(...children) { this.children.push(...children); },
    replaceChildren(...children) { this.children = children; },
    setAttribute(key, value) { this.attrs[key] = value; },
    addEventListener(key, listener) { this.events[key] = listener; },
  }) };
  const actions = [];
  {   // the inbox dock: a frame on the one address the portal allows, a count only from that address
    let heard;
    const fake = (tag) => ({ tag, attrs: {}, children: [], textContent: '', open: false, setAttribute(k, v) { this.attrs[k] = v; }, append(c) { this.children.push(c); }, addEventListener() {} });
    const panel = controls.mountInbox({ createElement: fake }, { addEventListener: (_type, fn) => { heard = fn; } });
    const [label, , frame] = panel.children;
    check(frame.attrs.src === 'http://127.0.0.1:8790/', 'inbox dock frames the inbox');
    heard({ origin: 'http://evil.example', data: { waiting: 9 } });
    check(label.textContent === 'Inbox (not connected)', 'inbox dock ignores another origin');
    heard({ origin: 'http://127.0.0.1:8790', data: { waiting: 2 } });
    check(label.textContent === 'Inbox (2 waiting)', 'inbox dock shows the waiting count');
  }
  const dock = controls.mountControls(controlsDoc, {}, (_source, command, request) => {
    actions.push({ command, request });
    return {};
  }, () => true, async () => status);
  const nodes = (node) => [node, ...node.children.flatMap(nodes)];
  await dock.refresh();
  const rendered = nodes(dock.panel);
  const panelText = rendered.map((node) => node.textContent).join('\n');
  check(panelText.includes('Engine health') && panelText.includes('local-a · healthy · eligible · 0 consecutive faults'), 'Controls show healthy and eligible engines');
  check(panelText.includes('local-b · cooldown · ineligible · 3 consecutive faults · last fault engine_unavailable · cooldown until '), 'Controls show the breaker fault and cooldown');
  check(panelText.includes('Active ladder rungs') && panelText.includes('work-a · level 0 local primary · local-a') && !panelText.includes('work-b'), 'Controls show only items with an active rung');
  check(panelText.includes('Off-machine budget · owner_approved_run · 2 calls reserved · limit 4'), 'Controls show off-machine policy and call accounting');
  check(!panelText.includes('w-000003'), 'a succeeded workflow has no active controls');
  check(rendered.filter((node) => node.tag === 'button').map((node) => node.textContent).join() === 'Preview scope,Start,Cancel,Answer' && actions.length === 0, 'routing status by itself adds no actions');

  const mockRun = status.workflows.workflows[0];
  mockRun.ownerControls = true;
  await dock.refresh();
  const mockNodes = nodes(dock.panel);
  const engine = mockNodes.find((node) => node.attrs['aria-label'] === 'Mock engine for w-000001');
  const budget = mockNodes.find((node) => node.attrs['aria-label'] === 'Maximum synthetic calls for w-000001');
  const arm = mockNodes.find((node) => node.tag === 'button' && node.textContent === 'Propose arming for synthetic data');
  check(mockNodes.some((node) => node.tag === 'legend' && node.textContent === 'Mock owner proposals') && engine && budget && arm, 'a mock-owner workflow offers clearly labeled proposals');
  if (engine && budget && arm) {
    engine.value = 'local-b';
    budget.valueAsNumber = 3;
    budget.reportValidity = () => false;
    await arm.events.click();
    check(actions.length === 0, 'an invalid budget does not propose mock authorization');
    budget.reportValidity = () => true;
    await arm.events.click();
    for (const label of ['Propose disabling engine', 'Propose resetting health', 'Propose disarming']) {
      const button = mockNodes.find((node) => node.tag === 'button' && node.textContent === label);
      check(button, 'mock-owner workflow offers ' + label);
      if (button) await button.events.click();
    }
    check(JSON.stringify(actions) === JSON.stringify([
      { command: 'engine.arm', request: { workflow: 'w-000001', engine: 'local-b', maxCalls: 3 } },
      { command: 'engine.disable', request: { workflow: 'w-000001', engine: 'local-b' } },
      { command: 'engine.reset', request: { workflow: 'w-000001', engine: 'local-b' } },
      { command: 'engine.disarm', request: { workflow: 'w-000001' } },
    ]), 'mock owner proposals use the existing confirmed command path and send only scoped fields');
  }

  status = { workflows: { workflows: [{ id: 'w-000004', state: 'running' }] } };
  await dock.refresh();
  const refreshed = nodes(dock.panel).map((node) => node.textContent).join('\n');
  check(refreshed.includes('w-000004') && !refreshed.includes('Engine health') && !refreshed.includes('Active ladder rungs') && !refreshed.includes('Off-machine budget') && !refreshed.includes('Mock owner proposals'), 'refresh clears routing details and proposals absent from the new status');

  const sent = [];
  let confirmation = 0;
  const fakeRpc = async (_url, init) => {
    const body = JSON.parse(init.body);
    sent.push(body);
    if (body.op === 'prepare') return { json: async () => ({ ok: true, op: 'prepare', id: body.id, confirmation: 'tok' + (++confirmation), summary: { title: 'Cancel this run?', show: { run: body.request.workflow } } }) };
    if (body.op === 'run') return { json: async () => (body.confirmation === 'tok1' ? { ok: true, op: 'run', id: body.id, result: { ok: true } } : { ok: false, error: { code: 'bad-confirmation', field: 'confirmation', message: 'no' } }) };
    return { json: async () => ({ ok: false, error: { code: 'unknown-op', message: 'x' } }) };
  };
  const source = controls.rpcCommandSource(fakeRpc);
  const commandsLib = require(path.join(canvasDir, 'src', 'commands.js'));
  const asked = [];
  const answer = await commandsLib.perform(source, 'run.cancel', { workflow: 'w-000001' }, async (summary) => { asked.push(controls.summaryText(summary)); return true; }, 'req-a');
  check(answer && answer.result.ok === true, 'perform runs a confirmed control');
  check(asked.length === 1 && asked[0] === 'Cancel this run?\nrun: w-000001', 'the reader is shown what the command will do');
  check(sent.map((b) => b.op).join() === 'prepare,run' && sent[1].requestId === 'req-a' && sent[1].confirmation === 'tok1', 'run carries the request name and the confirmation');
  check(sent.every((b) => b.schema === 'canvas-event-provider-1'), 'controls speak canvas-event-provider-1');
  const before = sent.length;
  check(await commandsLib.perform(source, 'run.cancel', { workflow: 'w-000001' }, async () => false, 'req-b') === null && sent.length === before + 1, 'a declined control only prepares');
  let refusal = null;
  try { await commandsLib.perform(source, 'run.cancel', { workflow: 'w-000001' }, async () => true, 'req-c'); } catch (error) { refusal = error; }
  check(refusal && refusal.code === 'bad-confirmation', 'a refusal reaches the caller with its code');

  // 4. Scoping preview, presence/claims formatting, and cross-layer deep-link helpers (F3-F5).
  const scText = controls.scopeSummaryText({ projectType: 'cpp', complexity: 3, split: true, architect: 'modular', reasons: ['multi-module'] });
  check(scText.includes('cpp') && scText.includes('split into items') && scText.includes('multi-module'), 'scopeSummaryText formats triage');
  const peerLines = controls.formatPeers([
    { actor: 'worker-1', source: 'claim', target: 'page#calc', mode: 'write' },
    { actor: 'person/local', source: 'presence', path: 'src/calc.cpp', from: 10, to: 20 },
  ]);
  check(peerLines.length === 2 && peerLines[0].includes('worker-1 editing page#calc') && peerLines[1].includes('src/calc.cpp:10-20'), 'formatPeers renders claims and presence');
  const dl = controls.parseDeepLink('?doc=w-000001&page=sub0squad/attention&layer=concerns&key=concern:a:0&archive=1');
  check(new URLSearchParams(controls.portalInitialHash('').slice(1)).get('page') === 'sub0squad/runs', 'empty portal route opens Overview');
  check(new URLSearchParams(controls.portalInitialHash('#turn=1').slice(1)).get('page') === 'sub0squad/runs', 'turn-only portal route opens Overview');
  check(controls.portalInitialHash('#turn=1&centre=issues') === '#turn=1&centre=issues', 'existing Canvas evidence routes remain intact');
  check(controls.portalInitialHash('#turn=1&page=sub0squad%2Fattention') === '#turn=1&page=sub0squad%2Fattention', 'existing workspace route remains intact');
  check(controls.workspaceTableLabels([ext]).includes('aria-label="Work items"] td:nth-child(2)::before { content: "Workflow"; }'), 'mobile table labels follow the manifest columns');
  check(dl.doc === 'w-000001' && dl.page === 'sub0squad/attention' && dl.layer === 'concerns' && dl.key === 'w-000001/concern:a:0' && dl.archive === true, 'parseDeepLink reads all params');
  check(controls.buildDeepLink(dl) === '?doc=w-000001&page=sub0squad%2Fattention&layer=concerns&key=w-000001%2Fconcern%3Aa%3A0&archive=1', 'buildDeepLink names the item with its run');
  check(controls.parseDeepLink(controls.buildDeepLink(dl)).key === dl.key && controls.parseDeepLink('?doc=w-000001&key=w-000001').key === 'w-000001', 'a key that names its run stays as it is');

  // 5. Live refresh without reload: in-place control updates preserve input state, SSE triggers provider/control refresh, idle/duplicate revisions are skipped.
  {
    let liveStatus = {
      workflows: { workflows: [{
        id: 'w-000010', state: 'running', taskText: 'live task',
        stages: [{ name: 'plan', state: 'done' }, { name: 'execute', state: 'active', waitingOn: '' }],
        nodes: [{ id: 'n1', stage: 'delegate', state: 'running', pass: 1, passBudget: 3, stale: false }],
        requests: [{ id: 'r-10', status: 'open', kind: 'question', title: 'Confirm?' }],
      }] },
      jobs: { jobs: [
        { id: 'j-000001', state: 'running', workflow: 'w-000010', item: 'n1', role: 'author', attempt: 1, elapsedSec: 2, progress: { done: 1, total: 3, phase: 'edit' } },
        { id: 'j-000000', state: 'succeeded', workflow: 'w-000010', item: 'root', role: 'planner', attempt: 1, elapsedSec: 1 },
      ] },
    };
    const projected = controls.controlRuns(liveStatus);
    check(projected.length === 1 && projected[0].stages.length === 1 && projected[0].stages[0].name === 'execute', 'controlRuns projects active stages');
    check(projected[0].nodes.length === 1 && projected[0].nodes[0].pass === 1 && projected[0].jobs.length === 1 && projected[0].jobs[0].id === 'j-000001', 'controlRuns projects active nodes and excludes terminal jobs');

    let mutatedCount = 0;
    const liveDock = controls.mountControls(controlsDoc, {}, () => ({ ok: true }), () => true, async () => liveStatus, () => { ++mutatedCount; });
    await liveDock.refresh();
    const firstInput = nodes(liveDock.panel).find((n) => n.tag === 'input' && n.attrs['aria-label'] === 'Answer to r-10');
    check(Boolean(firstInput), 'open inbox request renders input');
    firstInput.value = 'draft answer';

    // Advance stage, node pass, and job progress: row + input must stay the same DOM node and keep typed draft.
    liveStatus = {
      workflows: { workflows: [{
        id: 'w-000010', state: 'running', taskText: 'live task',
        stages: [{ name: 'execute', state: 'active', waitingOn: 'author' }],
        nodes: [{ id: 'n1', stage: 'decide', state: 'running', pass: 2, passBudget: 3, stale: false }],
        requests: [{ id: 'r-10', status: 'open', kind: 'question', title: 'Confirm?' }],
      }] },
      jobs: { jobs: [
        { id: 'j-000001', state: 'running', workflow: 'w-000010', item: 'n1', role: 'author', attempt: 1, elapsedSec: 5, progress: { done: 3, total: 3, phase: 'verify' } },
      ] },
    };
    await liveDock.refresh();
    const secondInput = nodes(liveDock.panel).find((n) => n.tag === 'input' && n.attrs['aria-label'] === 'Answer to r-10');
    const liveText = nodes(liveDock.panel).map((n) => n.textContent).join('\n');
    check(secondInput === firstInput && secondInput.value === 'draft answer', 'in-place refresh preserves request input node and draft text');
    check(liveText.includes('execute (active: author)') && liveText.includes('decide · running · p2/3') && liveText.includes('3/3 verify'), 'in-place refresh updates stage, node, and job progress');

    // Action triggers onMutated callback so viewer refreshes immediately.
    const cancelBtn = nodes(liveDock.panel).find((n) => n.tag === 'button' && n.textContent === 'Cancel');
    await cancelBtn.events.click();
    check(mutatedCount === 1, 'control action notifies viewer to refresh immediately');

    // createLiveSync + createProviderReader: SSE revision push propagates updated overview cut without reloading manifest.
    let sseInstance = null;
    class FakeEventSource {
      constructor(url) {
        this.url = url;
        this.listeners = new Map();
        this.closed = false;
        sseInstance = this;
      }
      addEventListener(type, fn) {
        if (!this.listeners.has(type)) this.listeners.set(type, []);
        this.listeners.get(type).push(fn);
      }
      emit(type, data) {
        for (const fn of this.listeners.get(type) ?? []) fn({ data: JSON.stringify(data) });
      }
      close() { this.closed = true; }
    }
    const docListeners = new Map();
    const fakeDoc = {
      hidden: false,
      addEventListener: (type, fn) => {
        if (!docListeners.has(type)) docListeners.set(type, []);
        docListeners.get(type).push(fn);
      },
      removeEventListener: () => {},
      emit: (type) => { for (const fn of docListeners.get(type) ?? []) fn(); },
    };
    const intervals = [];
    const fakeHost = {
      setInterval: (fn, ms) => { intervals.push({ fn, ms }); return intervals.length; },
      clearInterval: () => {},
      addEventListener: () => {},
    };

    let manifestCount = 0;
    let currentSeq = 's-1';
    let currentStage = 'plan';
    const commits = [];
    const reader = providerLib.createProviderReader({
      manifest: async () => {
        ++manifestCount;
        return { frontier, documents: [{ id: 'squad-overview', sequence: currentSeq }], feeds: [], extensions: [ext] };
      },
      changes: async () => ({
        frontier, entries: [], next: null, documents: [{ id: 'squad-overview', sequence: currentSeq }], feeds: [],
      }),
      document: async ({ sequence }) => [{
        path: 'layers/turn-1.json',
        text: JSON.stringify({ schema: 'layered-doc-1', turn: 1, eventsFrom: 0, files: {}, blocks: [], layers: { stages: [{ id: 'w-000010/stage/' + currentStage, kind: 'active', title: 'w-000010: ' + currentStage, detail: currentStage, state: 'open', anchors: [], links: [] }] } }),
      }],
    }, { commit: (cut) => commits.push(cut) });

    await reader.refresh();
    check(manifestCount === 1 && commits.length === 1, 'initial provider load reads manifest once');

    const reasons = [];
    let releaseOverlap = null;
    const sync = controls.createLiveSync({
      EventSourceCtor: FakeEventSource,
      doc: fakeDoc,
      host: fakeHost,
      fallbackMs: 5000,
      onRefresh: async (reason) => {
        reasons.push(reason);
        if (reason === 'sse' && currentSeq === 's-2' && !releaseOverlap) {
          await new Promise((resolve) => { releaseOverlap = resolve; });
        }
        await reader.refresh();
      },
    });
    check(sseInstance && sseInstance.url === '/events' && sync.hasEventSource(), 'createLiveSync subscribes to /events SSE');

    // Initial revision does not trigger redundant refresh; duplicate revision is ignored.
    sseInstance.emit('revision', { revision: 1 });
    sseInstance.emit('revision', { revision: 1 });
    await new Promise((r) => setImmediate(r));
    check(reasons.length === 0, 'initial and duplicate SSE revisions do not spam refreshes');

    // Server progresses to stage 'execute' and pushes revision 2, then revision 3 while rev 2 is in flight.
    currentSeq = 's-2';
    currentStage = 'execute';
    sseInstance.emit('revision', { revision: 2 });
    await new Promise((r) => setImmediate(r));
    currentSeq = 's-3';
    currentStage = 'decide';
    sseInstance.emit('revision', { revision: 3 });
    releaseOverlap?.();
    for (let i = 0; i < 10; ++i) await new Promise((r) => setImmediate(r));

    check(reasons.includes('sse') && reasons.includes('queued'), 'overlapping SSE revisions coalesce and drain trailing update');
    check(manifestCount === 1 && commits.length >= 2, 'live updates propagate via changes/document without reloading manifest');
    const latestTurnText = commits.at(-1).entries?.[0]?.text ?? '';
    check(latestTurnText.includes('w-000010: decide'), 'latest committed overview turn reflects progressed stage');

    // Fallback poll skips when hidden and wakes on visibilitychange.
    const beforeHidden = reasons.length;
    fakeDoc.hidden = true;
    intervals[0].fn();
    sseInstance.emit('revision', { revision: 4 });
    await new Promise((r) => setImmediate(r));
    check(reasons.length === beforeHidden, 'neither fallback nor SSE refresh fires while tab is hidden');
    fakeDoc.hidden = false;
    fakeDoc.emit('visibilitychange');
    await new Promise((r) => setImmediate(r));
    check(reasons.at(-1) === 'visible', 'returning to tab triggers immediate visibility refresh');
    sync.close();
    check(sseInstance.closed === true, 'close() closes EventSource cleanly');
  }

  if (failed > 0) process.exit(1);
})();
