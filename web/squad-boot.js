// Bootstrap the Sub0Canvas viewer shell for Sub0Squad (Front Door F1, SQ0-SQ3) and its controls (F3, SQ5): start a run, cancel one, answer the inbox.
// The first-party extension may run script in the shell (owner, 2026-12-02); the extension manifest stays data only. A control is a provider-seam command
// (Sub0Canvas docs/clean/provider-seam, S29/S30): prepared, shown to the reader, and run only when they confirm.
'use strict';
(function (root) {
  const SCHEMA = 'canvas-event-provider-1';

  /** The runs of a `state runs` reply's `status`, with what each can be asked: `{id, state, active, requests: [open request]}`. */
  function controlRuns(status) {
    const runs = status?.workflows?.workflows;
    if (!Array.isArray(runs)) return [];
    return runs.map((run) => ({
      id: String(run.id ?? ''),
      state: String(run.state ?? ''),
      title: String(run.taskText || run.task || ''),
      active: !['done', 'failed', 'cancelled', 'canceled', 'completed'].includes(String(run.state ?? '')),
      requests: (Array.isArray(run.requests) ? run.requests : []).filter((r) => r.status === 'open' || r.status === 'raised' || r.status === 'pending'),
    })).filter((run) => run.id);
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
    };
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

  /** The controls dock: start form, then each active run with Cancel and its open requests with an answer box. Redraws from `status`. */
  function mountControls(doc, source, perform, confirm, readStatus) {
    const panel = el(doc, 'details', { id: 'squad-controls', class: 'squad-controls' });
    panel.append(el(doc, 'summary', { text: 'Controls' }));
    const note = el(doc, 'p', { class: 'squad-controls-note', role: 'status' });
    const body = el(doc, 'div');
    panel.append(note, body);

    const act = async (command, request) => {
      try {
        const answer = await perform(source, command, request, confirm);
        note.textContent = answer === null ? 'Not sent.' : 'Done.';
        await refresh();
      } catch (error) {
        note.textContent = 'Refused: ' + (error?.message ?? String(error));
      }
    };

    const text = el(doc, 'textarea', { 'aria-label': 'New run request', rows: '3', maxlength: '4000', placeholder: 'What should the squad build?' });
    const agent = el(doc, 'select', { 'aria-label': 'Agent' }, [
      el(doc, 'option', { value: 'mock', text: 'mock (no model)' }),
      el(doc, 'option', { value: 'llm', text: 'llm (local model)' }),
    ]);
    const start = el(doc, 'button', { type: 'button', text: 'Start', on: { click: () => { if (text.value.trim()) act('run.start', { text: text.value.trim(), agent: agent.value }); } } });
    const form = el(doc, 'div', { class: 'squad-start' }, [text, agent, start]);
    const list = el(doc, 'div', { class: 'squad-runs' });
    body.append(form, list);

    async function refresh() {
      const runs = controlRuns(await readStatus());
      list.replaceChildren();
      for (const run of runs.filter((r) => r.active)) {
        const row = el(doc, 'div', { class: 'squad-run' }, [
          el(doc, 'strong', { text: run.id }),
          el(doc, 'span', { text: ' ' + run.state + (run.title ? ': ' + run.title.slice(0, 80) : '') + ' ' }),
          el(doc, 'button', { type: 'button', text: 'Cancel', on: { click: () => act('run.cancel', { workflow: run.id }) } }),
        ]);
        for (const request of run.requests) {
          const answer = el(doc, 'input', { type: 'text', 'aria-label': 'Answer to ' + request.id, maxlength: '4000' });
          row.append(el(doc, 'div', { class: 'squad-request' }, [
            el(doc, 'span', { text: (request.kind ? request.kind + ': ' : '') + (request.title || request.id) + ' ' }),
            answer,
            el(doc, 'button', { type: 'button', text: 'Answer', on: { click: () => { if (answer.value.trim()) act('inbox.answer', { workflow: run.id, rid: request.id, answer: answer.value.trim() }); } } }),
          ]));
        }
        list.append(row);
      }
    }
    return { panel, refresh };
  }

  const api = { controlRuns, rpcCommandSource, summaryText, mountControls };
  if (typeof module === 'object' && module.exports) { module.exports = api; return; }

  const params = new URLSearchParams(root.location.search);
  const sourceMode = params.get('archive') === '1' ? 'archive' : 'live';

  function startControls() {
    if (sourceMode === 'archive') return;   // an archive is read only
    if (!root.S0Commands || typeof root.document.createElement !== 'function') return;   // no controls where the shell has no command code or no DOM
    const source = rpcCommandSource(root.S0Session.fetch);
    const status = async () => {
      const response = await root.S0Session.fetch('/rpc', {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({ schema: SCHEMA, op: 'state', name: 'runs', id: 'controls' }),
      });
      return (await response.json()).status;
    };
    const confirm = async (summary) => root.confirm(summaryText(summary));
    const controls = mountControls(root.document, source, root.S0Commands.perform, confirm, status);
    root.document.body.append(controls.panel);
    controls.refresh().catch(() => {});
    root.setInterval(() => { if (!controls.panel.open || !root.document.hidden) controls.refresh().catch(() => {}); }, 3000);
  }

  function mountViewer(extensions) {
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
      providerPollMs: sourceMode === 'archive' ? 0 : undefined,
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
