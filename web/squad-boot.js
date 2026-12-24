// Bootstrap the Sub0Canvas viewer shell for Sub0Squad (Front Door F1, SQ0-SQ3) and its controls (F3, SQ5): start a run, cancel one, answer the inbox.
// The first-party extension may run script in the shell (owner, 2026-12-02); the extension manifest stays data only. A control is a provider-seam command
// (Sub0Canvas docs/clean/provider-seam, S29/S30): prepared, shown to the reader, and run only when they confirm.
'use strict';
(function (root) {
  const SCHEMA = 'canvas-event-provider-1';

  /** Projects a `state runs` reply into run controls, live progress (stages/nodes/jobs), and read-only routing status. */
  function controlRuns(status) {
    const runs = status?.workflows?.workflows;
    if (!Array.isArray(runs)) return [];
    const allJobs = Array.isArray(status?.jobs?.jobs) ? status.jobs.jobs : [];
    const isTerminal = (s) => ['succeeded', 'done', 'failed', 'cancelled', 'canceled', 'completed', 'lost'].includes(String(s ?? ''));
    return runs.map((run) => {
      const id = String(run.id ?? '');
      const stages = (Array.isArray(run.stages) ? run.stages : [])
        .filter((s) => s && (s.state === 'active' || s.state === 'waiting'))
        .map((s) => ({ name: String(s.name ?? ''), state: String(s.state ?? ''), waitingOn: String(s.waitingOn ?? '') }));
      const nodes = (Array.isArray(run.nodes) ? run.nodes : [])
        .filter((n) => n && (n.state === 'running' || n.state === 'waiting' || n.state === 'failed' || n.stale))
        .map((n) => ({
          id: String(n.id || 'root'),
          stage: String(n.stage ?? ''),
          state: String(n.state ?? ''),
          pass: Number(n.pass ?? 0),
          passBudget: Number(n.passBudget ?? 0),
          voidedAttempts: Number(n.voidedAttempts ?? 0),
          waitingOn: String(n.waitingOn ?? ''),
          stale: n.stale === true,
        }));
      const jobs = allJobs
        .filter((j) => j && String(j.workflow ?? '') === id && !isTerminal(j.state))
        .map((j) => ({
          id: String(j.id ?? ''),
          state: String(j.state ?? ''),
          role: String(j.role || j.tool || ''),
          item: String(j.item ?? ''),
          attempt: Number(j.attempt ?? 0),
          elapsedSec: Math.round(Number(j.elapsedSec ?? 0)),
          progress: j.progress ? `${j.progress.done ?? 0}/${j.progress.total ?? 0}${j.progress.phase ? ' ' + j.progress.phase : ''}` : '',
          lastNote: String(j.lastNote ?? ''),
        }));
      return {
        id,
        state: String(run.state ?? ''),
        title: String(run.taskText || run.task || ''),
        active: !isTerminal(run.state),
        requests: (Array.isArray(run.requests) ? run.requests : []).filter((r) => r.status === 'open' || r.status === 'raised' || r.status === 'pending'),
        engineHealth: Object.entries(run.engineHealth ?? {}),
        ladderItems: (Array.isArray(run.items) ? run.items : []).filter((item) => item.activeLadderRung),
        offMachineBudget: run.offMachineBudget,
        ownerControls: run.ownerControls === true,
        stages,
        nodes,
        jobs,
      };
    }).filter((run) => run.id);
  }

  /** A command source over `POST /rpc` for `S0Commands.perform`: `prepare(command, name, request)` and `run(name, confirmation)`. */
  function rpcCommandSource(fetchRpc, members = {}) {
    let seq = 0;
    const call = async (body) => {
      const response = await fetchRpc('/rpc', {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({ ...members, schema: SCHEMA, id: ++seq, ...body }),
      });
      const reply = await response.json();
      if (!reply.ok) throw Object.assign(new Error(reply.error?.message ?? 'refused'), { code: reply.error?.code ?? 'refused', field: reply.error?.field });
      return reply;
    };
    return {
      commands: async () => (await call({ op: 'commands' })).commands,
      prepare: (command, requestId, request) => call({ op: 'prepare', command, requestId, request }),
      run: (requestId, confirmation) => call({ op: 'run', requestId, confirmation }),
      scope: (text) => call({ op: 'scope', text }),
      presence: (where) => call({ op: 'presence', ...where }),
      peers: (filter = {}) => call({ op: 'peers', ...filter }),
      resolve: (key, layer = '') => call(layer ? { op: 'resolve', key, layer } : { op: 'resolve', key }),
      runStatus: () => call({ op: 'squad.runStatus' }),
      nodeDetail: (workflow, node) => call({ op: 'squad.nodeDetail', workflow, node }),
      artifacts: (workflow) => call({ op: 'squad.artifacts', workflow }),
    };
  }

  /** Parses cross-layer deep-link query params (`?doc=...&page=...&layer=...&key=...&archive=1`). */
  function parseDeepLink(search) {
    const p = new URLSearchParams(search || '');
    return {
      doc: p.get('doc') || '',
      page: p.get('page') || '',
      layer: p.get('layer') || '',
      key: p.get('key') || '',
      archive: p.get('archive') === '1',
    };
  }

  /** Builds a canonical cross-layer deep-link query string. */
  function buildDeepLink({ doc = '', page = '', layer = '', key = '', archive = false } = {}) {
    const p = new URLSearchParams();
    if (doc) p.set('doc', doc);
    if (page) p.set('page', page);
    if (layer) p.set('layer', layer);
    if (key) p.set('key', key);
    if (archive) p.set('archive', '1');
    const qs = p.toString();
    return qs ? '?' + qs : '';
  }

  /** Start empty portal routes on the Squad workspace, preserving explicit Canvas and evidence links. */
  function portalInitialHash(hash, defaultPage = 'sub0squad/runs') {
    const route = new URLSearchParams((hash || '').replace(/^#/, ''));
    if (['page', 'centre', 'item', 'block', 'file', 'document', 'frontier', 'pin', 'transcript', 'replay', 'raw'].some(key => route.has(key))) return hash;
    route.set('page', defaultPage);
    return '#' + route.toString();
  }

  const WORKSPACE_CSS = `
body.squad-portal .bar { gap: 8px; padding: 8px 12px; }
body.squad-portal .bar .load, body.squad-portal .bar .turns { display: none; }
body.squad-portal.squad-canvas-tools .bar .load, body.squad-portal.squad-canvas-tools .bar .turns { display: flex; }
body.squad-portal .nav { display: flex; flex-direction: column; gap: 8px; padding: 10px; }
body.squad-portal .nav > :not(.extension-pages) { display: none; }
body.squad-portal.squad-canvas-tools .nav > :not(.extension-pages) { display: revert; }
body.squad-portal.squad-canvas-tools .nav > .layers, body.squad-portal.squad-canvas-tools .nav > .blocklist { display: flex; flex-direction: column; }
body.squad-portal.squad-canvas-tools .nav > .nav-heading { display: flex; }
body.squad-portal:not(.squad-activity):not(.squad-canvas-tools) .streams,
body.squad-portal:not(.squad-activity):not(.squad-canvas-tools) .bar .activity { display: none; }
body.squad-portal .nav > .extension-pages { order: -1; flex-direction: column; margin: 0; }
body.squad-portal .extension-page-link { min-height: 38px; justify-content: flex-start; }
body.squad-portal .extension-page-link[aria-current=page] { background: var(--hover); border-color: var(--accent); font-weight: 600; }
body.squad-portal .layout { grid-template-columns: 180px minmax(0, 1fr); }
body.squad-portal .layout.empty { grid-template-columns: 1fr; }
body.squad-portal .inspector { display: none; }
body.squad-portal.squad-canvas-selection .layout { grid-template-columns: 180px minmax(0, 1fr) minmax(220px, 30%); }
body.squad-portal.squad-canvas-selection .inspector { display: block; }
body.squad-portal .squad-controls { background: var(--panel); border-top: 1px solid var(--line); padding: 4px 12px; max-height: 38dvh; overflow: auto; }
body.squad-portal .squad-controls > summary { min-height: 36px; align-content: center; cursor: pointer; font-weight: 600; }
body.squad-portal .centre { min-height: 0; }
@media (max-width: 760px) {
  body.squad-portal .layout, body.squad-portal.squad-canvas-selection .layout { grid-template-columns: minmax(0, 1fr); grid-template-rows: auto minmax(0, 1fr); }
  body.squad-portal.squad-canvas-selection .layout { grid-template-rows: auto minmax(0, 1fr) minmax(0, 28dvh); }
  body.squad-portal .nav { padding: 6px 8px; max-height: 34dvh; border-bottom: 1px solid var(--line); }
  body.squad-portal .nav > .extension-pages { flex-direction: row; flex-wrap: wrap; gap: 4px; }
  body.squad-portal .extension-page-link { min-height: 44px; justify-content: center; flex: 1 0 auto; padding-inline: 7px; }
  body.squad-portal .bar .btn, body.squad-portal .squad-controls > summary { min-height: 44px; }
  body.squad-portal .bar .brand .muted { display: none; }
  body.squad-portal .view-table-scroll { max-width: 100%; }
  body.squad-portal .view-table, body.squad-portal .view-table tbody { display: block; }
  body.squad-portal .view-table thead { position: absolute; width: 1px; height: 1px; overflow: hidden; clip-path: inset(50%); }
  body.squad-portal .view-table tr { display: grid; grid-template-columns: repeat(2,minmax(0,1fr)); border: 1px solid var(--line); border-radius: 8px; margin-bottom: 8px; padding: 6px; }
  body.squad-portal .view-table td { display: block; border: 0; overflow-wrap: anywhere; }
  body.squad-portal .view-table td:first-child { grid-column: 1/-1; font-weight: 700; font-size: 15px; }
  body.squad-portal .view-table td:not(:first-child)::before { display: block; color: var(--muted); font-size: 11px; }
  body.squad-portal .view-table[aria-label=Runs] td:nth-child(-n+3) { grid-column: 1/-1; }
  body.squad-portal .view-table[aria-label=Stages] td:last-child,
  body.squad-portal .view-table[aria-label=Jobs] td:last-child,
  body.squad-portal .view-table[aria-label="Deficiencies & concerns"] td:last-child,
  body.squad-portal .view-table[aria-label=Metrics] td:last-child { grid-column: 1/-1; }
}`;

  /** Keep mobile card labels aligned with the extension's authoritative table column definitions. */
  function workspaceTableLabels(extensions) {
    const rules = extensions.flatMap(extension => extension.views.flatMap(view =>
      (view.columns || []).slice(1).map((column, index) =>
        `body.squad-portal .view-table[aria-label=${JSON.stringify(view.label)}] td:nth-child(${index + 2})::before { content: ${JSON.stringify(column.label)}; }`)));
    return `@media (max-width: 760px) {\n${rules.join('\n')}\n}`;
  }

  /** Squad-specific chrome around the shared Canvas viewer and its existing extension pages. */
  function mountWorkspaceChrome(doc, route, extensions) {
    if (!doc.body?.classList || !doc.head) return route;
    doc.head.append(el(doc, 'style', { text: WORKSPACE_CSS + workspaceTableLabels(extensions) }));
    doc.body.classList.add('squad-portal');
    const brand = doc.querySelector('.bar .brand');
    if (brand) brand.textContent = 'Sub0Squad';
    const button = el(doc, 'button', { type: 'button', class: 'btn', text: 'Canvas tools', 'aria-expanded': 'false', on: {
      click: () => {
        const open = doc.body.classList.toggle('squad-canvas-tools');
        button.setAttribute('aria-expanded', String(open));
      },
    } });
    doc.querySelector('.bar')?.append(button);
    const sync = hash => {
      const p = new URLSearchParams((hash || '').replace(/^#/, ''));
      doc.body.classList.toggle('squad-canvas-selection', !p.get('page') && Boolean(p.get('item') || p.get('block')));
      doc.body.classList.toggle('squad-activity', p.get('page') === 'sub0squad/workers' || p.has('transcript'));
    };
    sync(route.read());
    return { ...route,
      replace: hash => { route.replace(hash); sync(hash); },
      subscribe: callback => route.subscribe(() => { sync(route.read()); callback(); }),
    };
  }

  /** Formats triage output from `op: "scope"` as readable lines for the new-project scoping panel. */
  function scopeSummaryText(triage) {
    if (!triage) return '';
    const head = `${triage.projectType || 'project'} · complexity ${triage.complexity ?? 0} · ${triage.split ? 'split into items' : 'one item'} · architect: ${triage.architect || 'default'}`;
    const reasons = Array.isArray(triage.reasons) ? triage.reasons.map((r) => '• ' + r) : [];
    return [head, ...reasons].join('\n');
  }

  /** Formats `op: "peers"` entries (both `presence@1` and active write claims) into concise lines. */
  function formatPeers(peers) {
    if (!Array.isArray(peers) || peers.length === 0) return [];
    return peers.map((p) => {
      if (p.source === 'claim') return `${p.actor} editing ${p.target || p.path || ''} (${p.mode || 'write'})`;
      const range = p.from ? `:${p.from}${p.to && p.to !== p.from ? '-' + p.to : ''}` : '';
      return `${p.actor} viewing ${p.path || p.document || ''}${range}`;
    });
  }

  /** What a prepared command says it will do, as plain text for the confirm step. */
  function summaryText(summary) {
    const lines = [summary?.title ?? 'Do this?'];
    for (const [k, v] of Object.entries(summary?.show ?? {})) lines.push(k + ': ' + v);
    return lines.join('\n');
  }

  function el(doc, tag, props = {}, children = []) {
    const node = doc.createElement(tag);
    for (const [k, v] of Object.entries(props)) {
      if (k === 'text') node.textContent = v;
      else if (k === 'on') for (const [ev, fn] of Object.entries(v)) node.addEventListener(ev, fn);
      else node.setAttribute(k, v);
    }
    for (const child of children) node.append(child);
    return node;
  }

  function appendRoutingStatus(doc, row, run) {
    const appendList = (label, lines) => {
      if (!lines.length) return;
      row.append(el(doc, 'div', {}, [
        el(doc, 'strong', { text: label }),
        el(doc, 'ul', {}, lines.map((text) => el(doc, 'li', { text }))),
      ]));
    };
    appendList('Engine health', run.engineHealth.map(([id, health]) => {
      const faults = health.consecutiveFaults;
      const details = [health.status, health.eligible ? 'eligible' : 'ineligible', `${faults} consecutive ${faults === 1 ? 'fault' : 'faults'}`];
      if (Number(health.retryCount ?? 0) > 0) details.push(`${health.retryCount} failed recovery trials`);
      if (health.lastFault) details.push(`last fault ${health.lastFault}`);
      if (health.untilSec > 0) details.push(`cooldown until ${new Date(health.untilSec * 1000).toLocaleString()}`);
      return `${id} · ${details.join(' · ')}`;
    }));
    appendList('Active ladder rungs', run.ladderItems.map((item) => {
      const { level, name, engineId } = item.activeLadderRung;
      return `${item.id} · level ${level} ${name} · ${engineId}`;
    }));
    if (run.offMachineBudget) {
      const { policy, maxCalls, reservedCalls } = run.offMachineBudget;
      const limit = maxCalls > 0 ? `limit ${maxCalls}` : 'no calls authorized';
      row.append(el(doc, 'p', { text: `Off-machine budget · ${policy} · ${reservedCalls} calls reserved · ${limit}` }));
    }
  }

  function mockOwnerControls(doc, run, act) {
    const controls = el(doc, 'fieldset', {}, [el(doc, 'legend', { text: 'Mock owner proposals' })]);
    const engine = el(doc, 'select', { 'aria-label': 'Mock engine for ' + run.id },
      run.engineHealth.map(([id]) => el(doc, 'option', { value: id, text: id })));
    const budget = el(doc, 'input', {
      type: 'number', min: '1', max: '2147483647', step: '1', value: '1', required: '', 'aria-label': 'Maximum synthetic calls for ' + run.id,
    });
    const proposal = (label, command, request = () => ({})) => el(doc, 'button', {
      type: 'button', text: label, on: { click: () => {
        const fields = request();
        if (fields) return act(command, { workflow: run.id, ...fields });
      } },
    });
    if (run.engineHealth.length) {
      controls.append(
        el(doc, 'label', { text: 'Mock engine ' }, [engine]),
        el(doc, 'label', { text: 'Maximum synthetic calls ' }, [budget]),
        proposal('Propose arming for synthetic data', 'engine.arm', () => {
          if (budget.reportValidity()) return { engine: engine.value, maxCalls: budget.valueAsNumber };
        }),
        proposal('Propose disabling engine', 'engine.disable', () => ({ engine: engine.value })),
        proposal('Propose resetting health', 'engine.reset', () => ({ engine: engine.value })),
      );
    }
    controls.append(proposal('Propose disarming', 'engine.disarm'));
    return controls;
  }

  function appendLiveProgress(doc, container, run) {
    const lines = [];
    if (run.stages?.length) {
      lines.push('Stages: ' + run.stages.map((s) => `${s.name} (${s.state}${s.waitingOn ? ': ' + s.waitingOn : ''})`).join(', '));
    }
    if (run.nodes?.length) {
      lines.push('Nodes: ' + run.nodes.slice(0, 8).map((n) => {
        const parts = [n.stage || n.state, n.stage && n.state ? n.state : '', n.passBudget > 0 ? `p${n.pass}/${n.passBudget}` : '', n.voidedAttempts ? `${n.voidedAttempts} infra voided` : '', n.stale ? 'stale' : '', n.waitingOn ? 'wait:' + n.waitingOn : ''].filter(Boolean);
        return `${n.id} [${parts.join(' · ')}]`;
      }).join(' | '));
    }
    if (run.jobs?.length) {
      lines.push('Active jobs: ' + run.jobs.slice(0, 8).map((j) => {
        const parts = [j.role, j.item, j.attempt > 0 ? `a${j.attempt}` : '', j.state, j.progress, j.elapsedSec > 0 ? `${j.elapsedSec}s` : '', j.lastNote].filter(Boolean);
        return `${j.id} (${parts.join(' · ')})`;
      }).join(' | '));
    }
    container.replaceChildren(...lines.map((line) => el(doc, 'div', { class: 'squad-progress-line', text: line })));
  }

  /**
   * One inbox request: what it asks and its detail, the answer box, and a button per option it offers (`choices` from `state runs`). An option that
   * carries a resolution sends it, with the typed text or else the option as the answer; one that is an answer in words ("decline", "platform=python") is
   * put into the box, to be sent with Answer. A request that judges a rule (`needsResolution`) has no Answer, which would send no resolution and be refused,
   * and shows its detail open: the owner judges from it.
   */
  function requestControl(doc, workflow, request, answer, act) {
    const send = (resolution, fallback) => {
      const said = answer.value.trim() || fallback;
      if (said) act('inbox.answer', { workflow, rid: request.id, answer: said, ...(resolution ? { resolution } : {}) });
    };
    const choices = (Array.isArray(request.choices) ? request.choices : []).map((c) => el(doc, 'button', {
      type: 'button', class: 'squad-request-choice', text: String(c.option ?? ''), 'data-resolution': String(c.resolution ?? ''),
      on: { click: () => {
        if (c.resolution) send(String(c.resolution), String(c.option ?? ''));
        else answer.value = answer.value.trim() ? answer.value.trim() + ', ' + c.option : String(c.option ?? '');
      } },
    }));
    const parts = [el(doc, 'span', { text: (request.kind ? request.kind + ': ' : '') + (request.title || request.id) + ' ' })];
    if (request.detail) {
      parts.push(el(doc, 'details', { class: 'squad-request-detail', ...(request.needsResolution ? { open: '' } : {}) }, [
        el(doc, 'summary', { text: 'Detail' }),
        el(doc, 'pre', { style: 'white-space: pre-wrap', text: String(request.detail) }),
      ]));
    }
    parts.push(answer, ...choices);
    if (!request.needsResolution) parts.push(el(doc, 'button', { type: 'button', text: 'Answer', on: { click: () => send('', '') } }));
    return el(doc, 'div', { class: 'squad-request' }, parts);
  }

  /** The controls dock: start form, routing status and controls for active runs, refreshed from `status` in-place. */
  function mountControls(doc, source, perform, confirm, readStatus, onMutated) {
    const panel = el(doc, 'details', { id: 'squad-controls', class: 'squad-controls' });
    panel.append(el(doc, 'summary', { text: 'Project controls' }));
    const note = el(doc, 'p', { class: 'squad-controls-note', role: 'status' });
    const body = el(doc, 'div');
    panel.append(note, body);

    const act = async (command, request) => {
      try {
        const answer = await perform(source, command, request, confirm);
        note.textContent = answer === null ? 'Not sent.' : command.startsWith('engine.') ? 'Mock proposal accepted.' : 'Done.';
        await refresh();
        if (answer !== null && onMutated) onMutated();
      } catch (error) {
        note.textContent = 'Refused: ' + (error?.message ?? String(error));
      }
    };

    const text = el(doc, 'textarea', { 'aria-label': 'New run request', rows: '3', maxlength: '4000', placeholder: 'What should the squad build?' });
    const agent = el(doc, 'select', { 'aria-label': 'Agent' }, [
      el(doc, 'option', { value: 'mock', text: 'mock (no model)' }),
      el(doc, 'option', { value: 'llm', text: 'llm (local model)' }),
    ]);
    const scopeOut = el(doc, 'pre', { class: 'squad-scope-preview', 'aria-live': 'polite' });
    const preview = el(doc, 'button', {
      type: 'button',
      text: 'Preview scope',
      on: {
        click: async () => {
          if (!text.value.trim() || !source.scope) return;
          try {
            const res = await source.scope(text.value.trim());
            scopeOut.textContent = scopeSummaryText(res.triage);
          } catch (error) {
            scopeOut.textContent = 'Scope error: ' + (error?.message ?? String(error));
          }
        },
      },
    });
    const start = el(doc, 'button', { type: 'button', text: 'Start', on: { click: () => { if (text.value.trim()) act('run.start', { text: text.value.trim(), agent: agent.value }); } } });
    const form = el(doc, 'div', { class: 'squad-start' }, [text, agent, preview, start, scopeOut]);
    const list = el(doc, 'div', { class: 'squad-runs' });
    const peersBox = el(doc, 'div', { class: 'squad-peers', 'aria-live': 'polite' });
    body.append(form, peersBox, list);
    let displayedRuns;
    let displayedPeers = '';
    let displayedOrder = '';
    const rowCache = new Map();

    async function refresh() {
      const runs = controlRuns(await readStatus()).filter((run) => run.active);
      if (source.peers) {
        try {
          const peerRes = await source.peers({});
          const lines = formatPeers(peerRes.peers);
          const peerText = lines.length ? 'Live presence & claims: ' + lines.join(' | ') : '';
          if (peerText !== displayedPeers) {
            displayedPeers = peerText;
            peersBox.textContent = peerText;
          }
        } catch (_) {}
      }
      const runsJson = JSON.stringify(runs);
      if (runsJson === displayedRuns) return;
      displayedRuns = runsJson;

      const activeIds = new Set(runs.map((r) => r.id));
      for (const id of rowCache.keys()) if (!activeIds.has(id)) rowCache.delete(id);

      const nextRows = [];
      for (const run of runs) {
        let entry = rowCache.get(run.id);
        if (!entry) {
          const summarySpan = el(doc, 'span', {});
          const cancelBtn = el(doc, 'button', { type: 'button', text: 'Cancel', on: { click: () => act('run.cancel', { workflow: run.id }) } });
          const header = el(doc, 'div', { class: 'squad-run-head' }, [el(doc, 'strong', { text: run.id }), summarySpan, cancelBtn]);
          const progressBox = el(doc, 'div', { class: 'squad-run-progress' });
          const routingBox = el(doc, 'div', { class: 'squad-run-routing' });
          const proposalsBox = el(doc, 'div', { class: 'squad-run-proposals' });
          const requestsBox = el(doc, 'div', { class: 'squad-run-requests' });
          const row = el(doc, 'div', { class: 'squad-run' }, [header, progressBox, routingBox, proposalsBox, requestsBox]);
          entry = {
            row, summarySpan, progressBox, routingBox, proposalsBox, requestsBox,
            summarySig: '', progressSig: '', routingSig: '', proposalsSig: '', requestsSig: '',
            requestInputs: new Map(),
          };
          rowCache.set(run.id, entry);
        }

        const summaryTextValue = ' ' + run.state + (run.title ? ': ' + run.title.slice(0, 80) : '') + ' ';
        if (summaryTextValue !== entry.summarySig) {
          entry.summarySig = summaryTextValue;
          entry.summarySpan.textContent = summaryTextValue;
        }

        const progressSig = JSON.stringify({ stages: run.stages, nodes: run.nodes, jobs: run.jobs });
        if (progressSig !== entry.progressSig) {
          entry.progressSig = progressSig;
          appendLiveProgress(doc, entry.progressBox, run);
        }

        const routingSig = JSON.stringify({ engineHealth: run.engineHealth, ladderItems: run.ladderItems, offMachineBudget: run.offMachineBudget });
        if (routingSig !== entry.routingSig) {
          entry.routingSig = routingSig;
          const nextRouting = el(doc, 'div');
          appendRoutingStatus(doc, nextRouting, run);
          entry.routingBox.replaceChildren(...nextRouting.children);
        }

        const proposalsSig = JSON.stringify({ ownerControls: run.ownerControls, engines: run.engineHealth.map(([id]) => id) });
        if (proposalsSig !== entry.proposalsSig) {
          entry.proposalsSig = proposalsSig;
          if (run.ownerControls) entry.proposalsBox.replaceChildren(mockOwnerControls(doc, run, act));
          else entry.proposalsBox.replaceChildren();
        }

        const requestsSig = JSON.stringify(run.requests);
        if (requestsSig !== entry.requestsSig) {
          entry.requestsSig = requestsSig;
          const openRids = new Set(run.requests.map((r) => r.id));
          for (const rid of entry.requestInputs.keys()) if (!openRids.has(rid)) entry.requestInputs.delete(rid);
          const reqNodes = [];
          for (const request of run.requests) {
            let answer = entry.requestInputs.get(request.id);
            if (!answer) {
              answer = el(doc, 'input', { type: 'text', 'aria-label': 'Answer to ' + request.id, maxlength: '4000' });
              entry.requestInputs.set(request.id, answer);
            }
            reqNodes.push(requestControl(doc, run.id, request, answer, act));
          }
          entry.requestsBox.replaceChildren(...reqNodes);
        }

        nextRows.push(entry.row);
      }
      const orderSig = runs.map((r) => r.id).join('\n');
      if (orderSig !== displayedOrder) {
        displayedOrder = orderSig;
        list.replaceChildren(...nextRows);
      }
    }
    return { panel, refresh };
  }

  /** Drives event-driven portal live refresh: SSE `/events` revision notifications + tab visibility wakeup + idle-safe fallback poll. */
  function createLiveSync({ EventSourceCtor, doc, host, onRefresh, fallbackMs = 5000 } = {}) {
    let lastRevision = null;
    let inFlight = null;
    let queued = false;
    let closed = false;
    let es = null;
    let timer = null;

    const runRefresh = async (reason) => {
      if (closed || doc?.hidden) return;
      if (inFlight) {
        queued = true;
        return inFlight;
      }
      inFlight = Promise.resolve().then(() => onRefresh(reason)).catch(() => {}).finally(() => {
        inFlight = null;
        if (queued && !closed) {
          queued = false;
          runRefresh('queued');
        }
      });
      return inFlight;
    };

    const onRevisionEvent = (event) => {
      if (closed) return;
      let rev = null;
      try {
        const parsed = JSON.parse(String(event?.data ?? '{}'));
        if (parsed && parsed.revision !== undefined) rev = parsed.revision;
      } catch (_) {}
      if (rev !== null && rev === lastRevision) return;
      const initial = lastRevision === null;
      if (rev !== null) lastRevision = rev;
      if (!initial && !doc?.hidden) runRefresh('sse');
    };

    if (typeof EventSourceCtor === 'function') {
      try {
        es = new EventSourceCtor('/events');
        es.addEventListener?.('revision', onRevisionEvent);
        es.addEventListener?.('message', onRevisionEvent);
      } catch (_) {
        es = null;
      }
    }

    const onVisibility = () => {
      if (!closed && !doc?.hidden) runRefresh('visible');
    };
    doc?.addEventListener?.('visibilitychange', onVisibility);

    if (fallbackMs > 0 && host?.setInterval) {
      timer = host.setInterval(() => {
        if (!closed && !doc?.hidden) runRefresh('poll');
      }, fallbackMs);
    }

    const close = () => {
      if (closed) return;
      closed = true;
      es?.close?.();
      es = null;
      if (timer !== null && host?.clearInterval) host.clearInterval(timer);
      timer = null;
      doc?.removeEventListener?.('visibilitychange', onVisibility);
    };
    host?.addEventListener?.('beforeunload', close);

    return { trigger: runRefresh, close, hasEventSource: () => es !== null };
  }

  /** Where `scripts/human_engine.py` serves its inbox; the portal's content policy allows this one frame (`src/portal.cpp`). */
  const INBOX = 'http://127.0.0.1:8790';

  /** The dock that holds the hand-answered inbox. The frame loads at once, closed or not, so that it can report how many requests wait. */
  function mountInbox(doc, host) {
    const label = el(doc, 'summary', { text: 'Inbox (not connected)', style: 'cursor:pointer;padding:6px 12px;font-weight:600' });
    const frame = el(doc, 'iframe', { src: INBOX + '/', title: 'Requests waiting for your reply', style: 'display:block;width:100%;height:calc(min(720px, 100vh - 16px) - 64px);border:0' });
    const own = el(doc, 'a', { href: INBOX + '/', target: '_blank', rel: 'noopener', text: 'Open in its own tab', style: 'display:block;padding:2px 12px' });
    const panel = el(doc, 'details', { id: 'squad-inbox', class: 'squad-inbox' }, [label, own, frame]);
    const place = 'position:fixed;right:8px;bottom:8px;z-index:30;background:Canvas;color:CanvasText;border:1px solid #8886;border-radius:8px;box-shadow:0 4px 16px #0006';
    const fit = () => panel.setAttribute('style', panel.open ? place + ';width:min(960px,calc(100vw - 16px));height:min(720px,calc(100vh - 16px))' : place);
    fit();
    panel.addEventListener('toggle', fit);
    host.addEventListener('message', (event) => {
      if (event.origin !== INBOX || !Number.isInteger(event.data?.waiting)) return;
      label.textContent = 'Inbox (' + event.data.waiting + ' waiting)';
    });
    return panel;
  }

  const INSPECTOR_CSS = `
.graph-node[data-graph-node] { cursor: pointer; transition: border-color 120ms ease, box-shadow 120ms ease; }
.graph-node[data-graph-node]:hover { border-color: var(--accent, #7c95ff); box-shadow: 0 0 0 1px var(--accent, #7c95ff); }
table.view-table[aria-label="Runs"] tbody tr,
table.view-table[aria-label="Stages"] tbody tr,
table.view-table[aria-label="Jobs"] tbody tr { cursor: pointer; }
table.view-table[aria-label="Runs"] tbody tr:hover,
table.view-table[aria-label="Stages"] tbody tr:hover,
table.view-table[aria-label="Jobs"] tbody tr:hover { background: var(--hover, #252930); }
.squad-inspector-backdrop { position: fixed; inset: 0; z-index: 40; background: rgba(0, 0, 0, 0.48); }
.squad-inspector-drawer { position: fixed; top: 0; right: 0; bottom: 0; width: min(640px, 94vw); z-index: 41; background: var(--panel, #1c1f23); color: var(--ink, #e6e7e9); border-left: 1px solid var(--line, #2c3036); box-shadow: -8px 0 32px rgba(0, 0, 0, 0.35); display: flex; flex-direction: column; overflow: hidden; font: 13.5px/1.5 system-ui, -apple-system, "Segoe UI", sans-serif; }
.squad-inspector-head { display: flex; align-items: flex-start; justify-content: space-between; gap: 12px; padding: 14px 16px; background: var(--bg, #15171a); border-bottom: 1px solid var(--line, #2c3036); }
.squad-inspector-title { margin: 0; font-size: 16px; font-weight: 700; color: var(--ink, #f1f3f5); }
.squad-inspector-sub { margin: 2px 0 0; font-size: 12px; color: var(--muted, #9096a0); font-family: var(--mono, monospace); }
.squad-inspector-close { background: var(--hover, #252930); color: var(--ink, #e6e7e9); border: 1px solid var(--line, #2c3036); border-radius: 6px; padding: 6px 12px; min-height: 36px; min-width: 36px; cursor: pointer; font-size: 15px; line-height: 1.2; }
.squad-inspector-close:hover { background: var(--panel, #2f343d); border-color: var(--accent, #7c95ff); }
.squad-inspector-tabs { display: flex; gap: 6px; padding: 8px 16px; background: var(--bg, #15171a); border-bottom: 1px solid var(--line, #2c3036); overflow-x: auto; }
.squad-inspector-tab { background: transparent; color: var(--muted, #9096a0); border: 1px solid transparent; border-radius: 6px; padding: 6px 12px; min-height: 36px; cursor: pointer; font-size: 13px; font-weight: 600; white-space: nowrap; }
.squad-inspector-tab:hover { color: var(--ink, #e6e7e9); background: var(--hover, #252930); }
.squad-inspector-tab[aria-selected="true"] { background: var(--hover, #252930); color: var(--ink, #f1f3f5); border-color: var(--accent, #7c95ff); }
.squad-inspector-body { flex: 1 1 auto; overflow-y: auto; -webkit-overflow-scrolling: touch; padding: 14px 16px 28px; }
.squad-inspector-badges { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 14px; }
.squad-inspector-badge { display: inline-flex; align-items: center; gap: 4px; padding: 2px 9px; border-radius: 999px; font-size: 12px; font-weight: 600; border: 1px solid var(--line, #2c3036); background: var(--hover, #252930); color: var(--ink, #e6e7e9); font-family: var(--mono, monospace); }
.squad-inspector-badge.tone-ok { color: var(--ok, #51cf66); border-color: color-mix(in srgb, var(--ok, #51cf66) 45%, transparent); background: color-mix(in srgb, var(--ok, #51cf66) 12%, transparent); }
.squad-inspector-badge.tone-bad { color: var(--bad, #ff6b6b); border-color: color-mix(in srgb, var(--bad, #ff6b6b) 45%, transparent); background: color-mix(in srgb, var(--bad, #ff6b6b) 12%, transparent); }
.squad-inspector-badge.tone-warn { color: var(--warn, #ff922b); border-color: color-mix(in srgb, var(--warn, #ff922b) 45%, transparent); background: color-mix(in srgb, var(--warn, #ff922b) 12%, transparent); }
.squad-inspector-badge.tone-kit { color: var(--accent, #7c95ff); border-color: color-mix(in srgb, var(--accent, #7c95ff) 45%, transparent); background: color-mix(in srgb, var(--accent, #7c95ff) 12%, transparent); }
.squad-inspector-section { margin: 0 0 16px; }
.squad-inspector-section h4 { margin: 0 0 6px; font-size: 11px; text-transform: uppercase; letter-spacing: 0.06em; color: var(--muted, #9096a0); }
.squad-inspector-chips { display: flex; flex-wrap: wrap; gap: 6px; }
.squad-inspector-chip { padding: 2px 8px; border-radius: 5px; background: var(--bg, #15171a); border: 1px solid var(--line, #2c3036); font-family: var(--mono, monospace); font-size: 12px; color: var(--ink, #d0d4dc); }
.squad-inspector-pre { margin: 0; padding: 10px 12px; border-radius: 6px; background: var(--code-bg, #15171a); border: 1px solid var(--line, #2c3036); color: var(--ink, #e6e7e9); font-family: var(--mono, monospace); font-size: 12px; line-height: 1.45; white-space: pre-wrap; word-break: break-word; max-height: 300px; overflow: auto; }
.squad-inspector-list { margin: 0; padding-left: 18px; }
.squad-inspector-list li { margin: 3px 0; }
.squad-inspector-pass { margin-bottom: 8px; border: 1px solid var(--line, #2c3036); border-radius: 6px; background: var(--code-bg, #181a1e); }
.squad-inspector-pass > summary { padding: 8px 12px; cursor: pointer; font-weight: 600; font-size: 13px; color: var(--ink, #e6e7e9); }
.squad-inspector-pass-body { padding: 0 12px 12px; display: flex; flex-direction: column; gap: 8px; }
.squad-inspector-cta { display: inline-flex; align-items: center; justify-content: center; gap: 8px; width: 100%; padding: 10px 14px; margin-bottom: 14px; min-height: 44px; border-radius: 8px; background: var(--accent, #3b5bdb); color: #ffffff; text-decoration: none; font-weight: 600; font-size: 14px; border: 1px solid var(--accent, #7c95ff); }
.squad-inspector-cta:hover { filter: brightness(1.08); }
.squad-inspector-gallery { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 10px; }
.squad-inspector-shot { margin: 0; padding: 8px; border-radius: 6px; background: var(--bg, #15171a); border: 1px solid var(--line, #2c3036); }
.squad-inspector-shot img { display: block; width: 100%; height: auto; border-radius: 4px; border: 1px solid var(--line, #2c3036); background: var(--code-bg, #0f1114); }
.squad-inspector-shot figcaption { margin-top: 6px; font-size: 12px; color: var(--muted, #9096a0); font-family: var(--mono, monospace); overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
.squad-inspector-empty { color: var(--muted, #9096a0); font-style: italic; margin: 0; }
.squad-inspector-error { color: var(--bad, #ff6b6b); background: color-mix(in srgb, var(--bad, #ff6b6b) 10%, transparent); border: 1px solid color-mix(in srgb, var(--bad, #ff6b6b) 35%, transparent); border-radius: 6px; padding: 10px 12px; }
@media (max-width: 640px) {
  .squad-inspector-drawer { width: 100vw; border-left: 0; }
  .squad-inspector-gallery { grid-template-columns: 1fr; }
  .squad-inspector-close, .squad-inspector-tab { min-height: 44px; }
  table.view-table { display: block; overflow-x: auto; -webkit-overflow-scrolling: touch; }
}
`;

  function statusTone(status) {
    const s = String(status || '').toLowerCase();
    if (s.includes('gap')) return 'tone-warn';
    if (s.includes('accept') || s.includes('succeed') || s === 'done' || s === 'pass' || s === 'completed') return 'tone-ok';
    if (s.includes('fail') || s.includes('error') || s.includes('cancel') || s.includes('lost')) return 'tone-bad';
    if (s.includes('run') || s.includes('wait') || s.includes('active')) return 'tone-warn';
    return '';
  }

  /** Extracts `{ workflow, node, defaultTab }` from a clicked Work Graph node card or Runs/Stages/Jobs table row. */
  function extractInspectorTarget(targetEl, knownWorkflows = []) {
    if (!targetEl || typeof targetEl.closest !== 'function') return null;
    if (targetEl.closest('#squad-inspector-drawer, #squad-inspector-backdrop')) return null;

    const graphNode = targetEl.closest('.graph-node[data-graph-node]');
    if (graphNode) {
      const rawId = String(graphNode.getAttribute('data-graph-node') || '').trim();
      if (!rawId) return null;
      let workflow = '';
      let node = rawId;
      if (rawId.includes('/')) {
        const idx = rawId.indexOf('/');
        workflow = rawId.slice(0, idx);
        node = rawId.slice(idx + 1) || 'root';
      } else {
        const parent = String(graphNode.getAttribute('data-parent') || '').trim();
        if (parent && parent !== '-1' && /^w-[0-9a-zA-Z_-]+$/.test(parent)) {
          workflow = parent;
        }
        if (!workflow && Array.isArray(knownWorkflows) && knownWorkflows.length) {
          const match = knownWorkflows.find((wf) =>
            (Array.isArray(wf.nodes) && wf.nodes.some((n) => (n.id || 'root') === node)) ||
            (Array.isArray(wf.items) && wf.items.some((it) => it.id === node)));
          workflow = match?.id || knownWorkflows[0]?.id || '';
        }
      }
      return { workflow, node, defaultTab: 'node' };
    }

    const row = targetEl.closest('table.view-table tbody tr');
    if (row) {
      if (targetEl.closest('a, button, input, select, textarea')) return null;
      const table = row.closest('table.view-table');
      const label = String(table?.getAttribute('aria-label') || '').trim().toLowerCase();
      const cells = Array.from(row.querySelectorAll('td')).map((td) => String(td.textContent || '').trim());
      if (label === 'runs') {
        const wf = (cells[0] || '').split(':')[0].trim();
        if (wf && wf !== '—') return { workflow: wf, node: 'root', defaultTab: 'visual' };
      } else if (label === 'stages') {
        const wf = (cells[0] || '').split(':')[0].trim();
        if (wf && wf !== '—') return { workflow: wf, node: 'root', defaultTab: 'node' };
      } else if (label === 'jobs') {
        const wf = cells[2] && cells[2] !== '—' ? cells[2] : '';
        const item = cells[3] && cells[3] !== '—' ? cells[3] : 'root';
        if (wf) return { workflow: wf, node: item, defaultTab: 'node' };
      } else if (label === 'work items' || label === 'deficiencies & concerns') {
        const node = (cells[0] || '').split(':')[0].trim();
        const workflow = label === 'work items' && cells[1] && cells[1] !== '—' ? cells[1] : '';
        if (node && workflow && knownWorkflows.some(wf => wf.id === workflow)) return { workflow, node, defaultTab: 'node' };
        const matches = knownWorkflows.filter(wf =>
          wf.items?.some(it => it.id === node) || wf.nodes?.some(n => n.id === node));
        if (matches.length === 1) return { workflow: matches[0].id, node, defaultTab: 'node' };
      }
    }
    return null;
  }

  /** Mounts the slide-out Node & Artifact Inspector Drawer and delegated click handler on Work Graph / Runs / Stages / Jobs. */
  function mountInspector(doc, host, source, getKnownWorkflows = () => []) {
    if (doc.head && !doc.getElementById?.('squad-inspector-styles')) {
      doc.head.append(el(doc, 'style', { id: 'squad-inspector-styles', text: INSPECTOR_CSS }));
    }

    const backdrop = el(doc, 'div', { id: 'squad-inspector-backdrop', class: 'squad-inspector-backdrop', hidden: '' });
    const titleEl = el(doc, 'h3', { class: 'squad-inspector-title', text: 'Inspector' });
    const subEl = el(doc, 'p', { class: 'squad-inspector-sub', text: '' });
    const closeBtn = el(doc, 'button', { type: 'button', class: 'squad-inspector-close', 'aria-label': 'Close inspector', text: '×' });
    const head = el(doc, 'div', { class: 'squad-inspector-head' }, [el(doc, 'div', {}, [titleEl, subEl]), closeBtn]);

    const nodeTabBtn = el(doc, 'button', { type: 'button', role: 'tab', class: 'squad-inspector-tab', 'aria-selected': 'true', text: 'Node' });
    const visualTabBtn = el(doc, 'button', { type: 'button', role: 'tab', class: 'squad-inspector-tab', 'aria-selected': 'false', text: 'Visual & Validation' });
    const tabs = el(doc, 'div', { class: 'squad-inspector-tabs', role: 'tablist' }, [nodeTabBtn, visualTabBtn]);
    const body = el(doc, 'div', { class: 'squad-inspector-body' });
    const drawer = el(doc, 'aside', { id: 'squad-inspector-drawer', class: 'squad-inspector-drawer', role: 'dialog', 'aria-label': 'Node and Artifact Inspector', hidden: '' }, [head, tabs, body]);

    let activeTab = 'node';
    let loadSeq = 0;
    let currentState = { workflow: '', node: '', detail: null, detailError: '', artifacts: null, artifactsError: '', loading: false };

    const close = () => {
      backdrop.setAttribute('hidden', '');
      drawer.setAttribute('hidden', '');
    };

    const setTab = (tab) => {
      activeTab = tab;
      nodeTabBtn.setAttribute('aria-selected', tab === 'node' ? 'true' : 'false');
      visualTabBtn.setAttribute('aria-selected', tab === 'visual' ? 'true' : 'false');
      render();
    };

    const section = (heading, ...content) => el(doc, 'div', { class: 'squad-inspector-section' }, [el(doc, 'h4', { text: heading }), ...content]);

    function renderNodeTab() {
      if (currentState.loading && !currentState.detail) {
        return [el(doc, 'p', { class: 'squad-inspector-empty', text: 'Loading node details…' })];
      }
      if (currentState.detailError && !currentState.detail) {
        return [el(doc, 'div', { class: 'squad-inspector-error', text: currentState.detailError })];
      }
      const d = currentState.detail || {};
      const out = [];

      const badges = el(doc, 'div', { class: 'squad-inspector-badges' }, [
        el(doc, 'span', { class: 'squad-inspector-badge tone-kit', text: 'kit: ' + (d.kit || 'none') }),
        el(doc, 'span', { class: ('squad-inspector-badge ' + statusTone(d.status)).trim(), text: d.status || 'unknown' }),
      ]);
      out.push(badges);

      const deps = Array.isArray(d.deps) ? d.deps : [];
      out.push(section('Dependencies', deps.length
        ? el(doc, 'div', { class: 'squad-inspector-chips' }, deps.map((dep) => el(doc, 'span', { class: 'squad-inspector-chip', text: dep })))
        : el(doc, 'p', { class: 'squad-inspector-empty', text: 'No dependencies.' })));

      const files = Array.isArray(d.files) ? d.files : [];
      out.push(section('Owned Files', files.length
        ? el(doc, 'div', { class: 'squad-inspector-chips' }, files.map((f) => el(doc, 'span', { class: 'squad-inspector-chip', text: f })))
        : el(doc, 'p', { class: 'squad-inspector-empty', text: 'No owned files listed.' })));

      const card = d.card || {};
      if (card.goal) out.push(section('Goal', el(doc, 'p', { text: card.goal })));
      if (card.context) out.push(section('Context', el(doc, 'p', { text: card.context })));
      if (card.contract) out.push(section('Contract', el(doc, 'pre', { class: 'squad-inspector-pre', text: card.contract })));
      const acc = Array.isArray(card.acceptance) ? card.acceptance : [];
      if (acc.length) {
        out.push(section('Acceptance', el(doc, 'ul', { class: 'squad-inspector-list' }, acc.map((item) => el(doc, 'li', { text: item })))));
      }

      const passes = Array.isArray(d.passes) ? d.passes : [];
      const passNodes = passes.map((p, idx) => {
        const isLast = idx === passes.length - 1;
        const attrs = { class: 'squad-inspector-pass' };
        if (isLast) attrs.open = '';
        const verdictStatus = p.verdict?.status || p.verdict?.verdict || (p.failure ? 'failed' : '');
        const summaryLabel = `Pass ${p.attempt ?? (idx + 1)}${verdictStatus ? ' · ' + verdictStatus : ''}`;
        const passBody = [];
        if (p.failure) {
          passBody.push(el(doc, 'div', {}, [
            el(doc, 'h4', { text: 'Failure' }),
            el(doc, 'pre', { class: 'squad-inspector-pre', text: typeof p.failure === 'string' ? p.failure : JSON.stringify(p.failure, null, 2) }),
          ]));
        }
        if (p.verdict) {
          passBody.push(el(doc, 'div', {}, [
            el(doc, 'h4', { text: 'Verdict' }),
            el(doc, 'pre', { class: 'squad-inspector-pre', text: typeof p.verdict === 'string' ? p.verdict : JSON.stringify(p.verdict, null, 2) }),
          ]));
        }
        if (Array.isArray(p.gaps?.setAside) && p.gaps.setAside.length) {
          passBody.push(section('Tests set aside', el(doc, 'ul', { class: 'squad-inspector-list tone-warn' },
            p.gaps.setAside.map(gap => el(doc, 'li', { text: `${gap.file}: ${gap.name}` })))));
        }
        if (p.gate) {
          passBody.push(el(doc, 'div', {}, [
            el(doc, 'h4', { text: 'Gate Output' }),
            el(doc, 'pre', { class: 'squad-inspector-pre', text: p.gate }),
          ]));
        }
        if (!passBody.length) {
          passBody.push(el(doc, 'p', { class: 'squad-inspector-empty', text: 'No gate logs or verdicts recorded for this pass.' }));
        }
        return el(doc, 'details', attrs, [
          el(doc, 'summary', { text: summaryLabel }),
          el(doc, 'div', { class: 'squad-inspector-pass-body' }, passBody),
        ]);
      });
      out.push(section('Passes & Gate Logs', passNodes.length
        ? el(doc, 'div', {}, passNodes)
        : el(doc, 'p', { class: 'squad-inspector-empty', text: 'No passes recorded yet.' })));
      return out;
    }

    function renderVisualTab() {
      if (currentState.loading && !currentState.artifacts) {
        return [el(doc, 'p', { class: 'squad-inspector-empty', text: 'Loading visual & validation artifacts…' })];
      }
      if (currentState.artifactsError && !currentState.artifacts) {
        return [el(doc, 'div', { class: 'squad-inspector-error', text: currentState.artifactsError })];
      }
      const a = currentState.artifacts || {};
      const wf = encodeURIComponent(a.workflow || currentState.workflow || '');
      const out = [];

      if (a.hasStandalone && wf) {
        out.push(el(doc, 'a', {
          class: 'squad-inspector-cta',
          href: `/artifacts/${wf}/standalone.html`,
          target: '_blank',
          rel: 'noopener noreferrer',
          text: 'Open Playable App (standalone.html)',
        }));
      } else {
        out.push(section('Playable App', el(doc, 'p', { class: 'squad-inspector-empty', text: 'standalone.html is not available yet for this workflow.' })));
      }

      const shots = Array.isArray(a.screenshots) ? a.screenshots : [];
      if (shots.length && wf) {
        const cards = shots.map((fn) => {
          const url = `/artifacts/${wf}/${encodeURIComponent(fn)}`;
          return el(doc, 'figure', { class: 'squad-inspector-shot' }, [
            el(doc, 'a', { href: url, target: '_blank', rel: 'noopener noreferrer' }, [
              el(doc, 'img', { src: url, alt: fn, loading: 'lazy' }),
            ]),
            el(doc, 'figcaption', { text: fn }),
          ]);
        });
        out.push(section('Screenshots', el(doc, 'div', { class: 'squad-inspector-gallery' }, cards)));
      } else {
        out.push(section('Screenshots', el(doc, 'p', { class: 'squad-inspector-empty', text: 'No drive.png screenshots found.' })));
      }

      out.push(section('Browser Drive Status (drive.txt)', a.driveText
        ? el(doc, 'pre', { class: 'squad-inspector-pre', text: a.driveText })
        : el(doc, 'p', { class: 'squad-inspector-empty', text: 'No drive.txt recorded.' })));

      out.push(section('Validation Report (validation-report.md)', a.validationReport
        ? el(doc, 'pre', { class: 'squad-inspector-pre', text: a.validationReport })
        : el(doc, 'p', { class: 'squad-inspector-empty', text: 'No validation-report.md recorded.' })));

      if (a.projectChecks) {
        out.push(section('Project Checks (project-checks.json)', el(doc, 'details', { class: 'squad-inspector-pass' }, [
          el(doc, 'summary', { text: 'View project-checks.json' }),
          el(doc, 'div', { class: 'squad-inspector-pass-body' }, [
            el(doc, 'pre', { class: 'squad-inspector-pre', text: JSON.stringify(a.projectChecks, null, 2) }),
          ]),
        ])));
      }
      return out;
    }

    function render() {
      const nodes = activeTab === 'visual' ? renderVisualTab() : renderNodeTab();
      body.replaceChildren(...nodes);
    }

    async function open(workflow, node, defaultTab = 'node') {
      const seq = ++loadSeq;
      currentState = { workflow, node, detail: null, detailError: '', artifacts: null, artifactsError: '', loading: true };
      titleEl.textContent = node && node !== 'root' ? node : (workflow || 'Workflow');
      subEl.textContent = [workflow, node].filter(Boolean).join(' · ');
      backdrop.removeAttribute('hidden');
      drawer.removeAttribute('hidden');
      setTab(defaultTab);

      const detailPromise = source.nodeDetail
        ? source.nodeDetail(workflow, node).then((res) => ({ ok: true, res }), (err) => ({ ok: false, err }))
        : Promise.resolve({ ok: false, err: new Error('nodeDetail unavailable') });
      const resolvedWfPromise = detailPromise.then((d) => {
        const wfId = workflow || d.res?.workflow || '';
        if (!wfId || !source.artifacts) return { ok: false, err: new Error('No workflow selected') };
        return source.artifacts(wfId).then((res) => ({ ok: true, res }), (err) => ({ ok: false, err }));
      });

      const [detailOutcome, artifactsOutcome] = await Promise.all([detailPromise, resolvedWfPromise]);
      if (seq !== loadSeq) return;
      currentState.loading = false;
      if (detailOutcome.ok) {
        currentState.detail = detailOutcome.res;
        if (!currentState.workflow && detailOutcome.res?.workflow) {
          currentState.workflow = detailOutcome.res.workflow;
          subEl.textContent = [currentState.workflow, node].filter(Boolean).join(' · ');
        }
        if (detailOutcome.res?.title) titleEl.textContent = detailOutcome.res.title;
      } else {
        currentState.detailError = detailOutcome.err?.message ?? String(detailOutcome.err);
      }
      if (artifactsOutcome.ok) currentState.artifacts = artifactsOutcome.res;
      else currentState.artifactsError = artifactsOutcome.err?.message ?? String(artifactsOutcome.err);
      render();
    }

    backdrop.addEventListener('click', close);
    closeBtn.addEventListener('click', close);
    nodeTabBtn.addEventListener('click', () => setTab('node'));
    visualTabBtn.addEventListener('click', () => setTab('visual'));
    host?.addEventListener?.('keydown', (ev) => {
      if (ev.key === 'Escape' && !drawer.hasAttribute('hidden')) close();
    });
    doc.addEventListener?.('click', (ev) => {
      const target = extractInspectorTarget(ev.target, getKnownWorkflows());
      if (!target) return;
      open(target.workflow, target.node, target.defaultTab).catch(() => {});
    });

    doc.body?.append?.(backdrop, drawer);
    return { backdrop, drawer, open, close, setTab };
  }

  const api = { controlRuns, rpcCommandSource, summaryText, scopeSummaryText, formatPeers, parseDeepLink, buildDeepLink, portalInitialHash, workspaceTableLabels, mountControls, mountInbox, createLiveSync, extractInspectorTarget, mountInspector };
  if (typeof module === 'object' && module.exports) { module.exports = api; return; }

  const deepLink = parseDeepLink(root.location.search);
  const params = new URLSearchParams(root.location.search);
  const sourceMode = deepLink.archive ? 'archive' : 'live';
  if (!root.location.hash && (deepLink.page || deepLink.layer || deepLink.key)) {
    const hashParams = new URLSearchParams();
    if (deepLink.page) hashParams.set('page', deepLink.page);
    if (deepLink.layer) hashParams.set('centre', deepLink.layer);
    if (deepLink.key && deepLink.layer) hashParams.set('item', `${deepLink.layer}#${deepLink.key}`);
    const nextHash = hashParams.toString();
    if (nextHash) root.history?.replaceState?.(null, '', root.location.pathname + root.location.search + '#' + nextHash);
  }

  function startControls() {
    if (typeof root.document.createElement !== 'function') return;
    const source = rpcCommandSource(root.S0Session.fetch, { source: sourceMode });
    let latestWorkflows = [];
    const fetchStatus = async () => {
      const st = (await source.runStatus()).status;
      if (Array.isArray(st?.workflows?.workflows)) latestWorkflows = st.workflows.workflows;
      return st;
    };
    mountInspector(root.document, root, source, () => latestWorkflows);
    if (deepLink.key && source.resolve) {
      source.resolve(deepLink.key, deepLink.layer).catch(() => {});
    }
    if (sourceMode === 'archive') {
      fetchStatus().catch(() => {});
      const badge = el(root.document, 'p', { id: 'squad-archive-banner', role: 'status', text: 'Archive mode (read-only)' });
      root.document.body.append(badge);
      return;   // an archive is read only: no controls, no local presence
    }
    if (!root.S0Commands) return;   // no controls where the shell has no command code
    const sessionId = 'browser-' + root.S0Commands.requestName().slice(0, 12);
    const publishPresence = () => {
      const cur = parseDeepLink(root.location.search);
      source.presence({ session: sessionId, actor: 'person/local', document: cur.doc || '_global', path: cur.page || 'sub0squad/runs' }).catch(() => {});
    };
    publishPresence();
    root.setInterval(() => { if (!root.document.hidden) publishPresence(); }, 15000);
    const confirm = async (summary) => root.confirm(summaryText(summary));
    const controls = mountControls(root.document, source, root.S0Commands.perform, confirm, fetchStatus, () => {
      root.S0View?.refreshProvider?.();
    });
    root.document.body.append(controls.panel);
    // The standalone inbox is loopback-only, so it cannot be opened by a phone on the LAN.
    if (['localhost', '127.0.0.1', '[::1]'].includes(root.location.hostname)) root.document.body.append(mountInbox(root.document, root));
    const refreshControls = () => controls.panel.open ? controls.refresh() : fetchStatus();
    controls.panel.addEventListener('toggle', () => {
      if (controls.panel.open) controls.refresh().catch(() => {});
    });
    refreshControls().catch(() => {});
    createLiveSync({
      EventSourceCtor: root.EventSource,
      doc: root.document,
      host: root,
      fallbackMs: typeof root.EventSource === 'function' ? 5000 : 2500,
      onRefresh: () => Promise.all([refreshControls(), root.S0View?.refreshProvider?.()]),
    });
  }

  function mountViewer(extensions) {
    const route = root.S0CanvasViewer.browserRoute(root);
    if (extensions.length && route.read && route.replace) route.replace(portalInitialHash(route.read()));
    root.S0View = root.S0CanvasViewer.mount(root.document.body, {
      demo: root.SUB0CANVAS_DEMO,
      route: extensions.length ? mountWorkspaceChrome(root.document, route, extensions) : route,
      bundle: params.get('bundle'),
      fetch: root.S0Session.fetch,
      provider: root.S0CanvasProviders.createHttpProvider('/rpc', {
        schema: SCHEMA,
        members: { source: sourceMode },
        fetch: root.S0Session.fetch,
      }),
      activity: true,
      // Squad's live sync owns the visibility-aware SSE and fallback poll. A second viewer poll
      // would independently replay the same provider while the tab is hidden.
      providerPollMs: 0,
      extensions,
    });
    try { startControls(); } catch (error) { console.error('Sub0Squad controls unavailable: ' + (error?.message ?? error)); }
  }

  root.S0Session.fetch('squad-extension.json')
    .then((response) => {
      if (!response.ok) throw new Error('HTTP ' + response.status);
      return response.json();
    })
    .then((extension) => mountViewer([extension]))
    .catch((error) => {
      mountViewer([]);
      const problems = root.document.getElementById('problems');
      if (problems) {
        problems.textContent = 'Could not load Sub0Squad extension: ' + (error?.message ?? String(error));
        problems.hidden = false;
      }
    });
})(typeof window === 'undefined' ? globalThis : window);
