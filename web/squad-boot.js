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
        const parts = [n.stage || n.state, n.stage && n.state ? n.state : '', n.passBudget > 0 ? `p${n.pass}/${n.passBudget}` : '', n.stale ? 'stale' : '', n.waitingOn ? 'wait:' + n.waitingOn : ''].filter(Boolean);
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

  /** The controls dock: start form, routing status and controls for active runs, refreshed from `status` in-place. */
  function mountControls(doc, source, perform, confirm, readStatus, onMutated) {
    const panel = el(doc, 'details', { id: 'squad-controls', class: 'squad-controls' });
    panel.append(el(doc, 'summary', { text: 'Controls' }));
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
            reqNodes.push(el(doc, 'div', { class: 'squad-request' }, [
              el(doc, 'span', { text: (request.kind ? request.kind + ': ' : '') + (request.title || request.id) + ' ' }),
              answer,
              el(doc, 'button', { type: 'button', text: 'Answer', on: { click: () => { if (answer.value.trim()) act('inbox.answer', { workflow: run.id, rid: request.id, answer: answer.value.trim() }); } } }),
            ]));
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
      if (closed) return;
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
      if (!initial) runRefresh('sse');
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

  const api = { controlRuns, rpcCommandSource, summaryText, scopeSummaryText, formatPeers, parseDeepLink, buildDeepLink, mountControls, mountInbox, createLiveSync };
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
    if (deepLink.key && source.resolve) {
      source.resolve(deepLink.key, deepLink.layer).catch(() => {});
    }
    if (sourceMode === 'archive') {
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
    const status = async () => {
      const response = await root.S0Session.fetch('/rpc', {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({ schema: SCHEMA, op: 'state', name: 'runs', id: 'controls', source: sourceMode }),
      });
      return (await response.json()).status;
    };
    const confirm = async (summary) => root.confirm(summaryText(summary));
    const controls = mountControls(root.document, source, root.S0Commands.perform, confirm, status, () => {
      root.S0View?.refreshProvider?.();
    });
    root.document.body.append(controls.panel);
    root.document.body.append(mountInbox(root.document, root));
    controls.refresh().catch(() => {});
    createLiveSync({
      EventSourceCtor: root.EventSource,
      doc: root.document,
      host: root,
      fallbackMs: typeof root.EventSource === 'function' ? 5000 : 2500,
      onRefresh: () => Promise.all([controls.refresh(), root.S0View?.refreshProvider?.()]),
    });
  }

  function mountViewer(extensions) {
    const hasEventSource = typeof root.EventSource === 'function';
    root.S0View = root.S0CanvasViewer.mount(root.document.body, {
      demo: root.SUB0CANVAS_DEMO,
      route: root.S0CanvasViewer.browserRoute(root),
      bundle: params.get('bundle'),
      fetch: root.S0Session.fetch,
      provider: root.S0CanvasProviders.createHttpProvider('/rpc', {
        schema: SCHEMA,
        members: { source: sourceMode },
        fetch: root.S0Session.fetch,
      }),
      activity: true,
      providerPollMs: sourceMode === 'archive' ? 0 : (hasEventSource ? 5000 : undefined),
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
