const $ = id => document.getElementById(id);
const element = (tag, text = '', className = '') => {
  const node = document.createElement(tag);
  node.textContent = text;
  if (className) node.className = className;
  return node;
};
const badge = value => element('span', value, `badge ${value}`);
const formatTime = value => value ? new Date(value).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' }) : 'Never sampled';
let sources = [], selection = null, lastResponse = '', connected = false;

const runKey = (source, run) => JSON.stringify([source.id, run.id]);
const priority = run => run.state === 'running' ? 0 : run.failed || run.openRequests ? 1 : 2;
const ordered = source => [...source.runs].sort((a, b) => priority(a) - priority(b) || a.id.localeCompare(b.id));
const sourcePriority = source => source.freshness === 'offline' ? 3 : Math.min(2, ...source.runs.map(priority));

function renderProjects() {
  const focused = document.activeElement?.dataset?.runKey;
  $('project-count').textContent = String(sources.length);
  const list = $('projects');
  list.replaceChildren();
  for (const source of [...sources].sort((a, b) => sourcePriority(a) - sourcePriority(b))) {
    const card = element('section', '', 'source');
    const title = element('div', '', 'source-label');
    title.append(element('span', source.project), badge(source.freshness));
    card.append(title);
    if (!source.runs.length) card.append(element('p', source.freshness === 'live' ? 'No runs' : 'No status available', 'muted'));
    for (const run of ordered(source)) {
      const key = runKey(source, run);
      const button = element('button', run.id);
      button.type = 'button';
      button.dataset.runKey = key;
      button.setAttribute('aria-pressed', String(selection === key));
      button.append(element('span', `${run.state} · ${run.accepted}/${run.total} accepted`));
      button.addEventListener('click', () => { selection = key; render(); });
      card.append(button);
    }
    list.append(card);
  }
  if (focused) [...list.querySelectorAll('button')].find(button => button.dataset.runKey === focused)?.focus();
}

function selectedRun() {
  for (const source of sources) {
    const run = source.runs.find(run => runKey(source, run) === selection);
    if (run) return { source, run };
  }
  return null;
}

function row(label, status, info = '') {
  const result = element('div', '', 'row');
  result.append(element('span', label), badge(status));
  if (info) result.append(element('span', info, 'muted'));
  return result;
}

function renderWork() {
  const selected = selectedRun();
  if (!selected) return;
  const filter = $('work-filter').value;
  const work = selected.run.items.filter(item => filter === 'all' ||
    (filter === 'attention' ? ['failed', 'blocked', 'held', 'stale'].includes(item.state) : item.state === filter));
  $('work-list').replaceChildren(...work.map(item => row(item.id, item.state, item.attempts === null ? '' : `${item.attempts} attempts`)));
  if (!work.length) $('work-list').append(element('p', 'No matching items.', 'muted'));
}

function render() {
  const runs = sources.flatMap(source => ordered(source).map(run => ({ source, run })));
  if (!selectedRun()) {
    const first = runs.sort((a, b) => priority(a.run) - priority(b.run) || Number(b.source.freshness === 'live') - Number(a.source.freshness === 'live'))[0];
    selection = first ? runKey(first.source, first.run) : null;
  }
  renderProjects();
  const selected = selectedRun();
  $('run-content').hidden = !selected;
  $('run-state').hidden = !selected;
  $('empty').hidden = !!selected;
  if (!selected) {
    $('run-title').textContent = 'No run available';
    $('run-meta').textContent = '';
    $('empty').textContent = 'Waiting for a status sample from a registered project.';
    return;
  }
  const { source, run } = selected;
  $('run-title').textContent = source.project;
  $('run-meta').textContent = `${run.id} · ${source.freshness} · ${formatTime(source.sampledAt)}`;
  $('run-state').className = `badge ${run.state}`;
  $('run-state').textContent = run.state;
  const metrics = [ ['Accepted', `${run.accepted}/${run.total}`], ['Failed', run.failed], ['Active jobs', run.active], ['Queued jobs', run.queued] ];
  $('metrics').replaceChildren(...metrics.map(([label, value]) => {
    const card = element('div', '', 'metric');
    card.append(element('div', String(value), 'value'), element('div', label, 'label'));
    return card;
  }));
  $('run-secondary').textContent = [run.stage ? `Stage: ${run.stage.name} (${run.stage.state})` : 'Stage unavailable',
    run.openRequests === null ? 'Requests unavailable' : `${run.openRequests} open requests`,
    run.gaps === null ? 'Gap count unavailable' : `${run.gaps} with gaps`,
    run.cost === null ? 'Cost unavailable' : `Cost: ${run.cost}`].join(' · ');
  const progress = run.total ? Math.round(run.accepted / run.total * 100) : 0;
  $('progress-fill').style.width = `${progress}%`;
  $('progress').setAttribute('aria-valuenow', String(progress));
  $('stages').replaceChildren(...run.stages.map(stage => {
    const card = element('div', '', 'stage');
    card.append(element('strong', stage.name), badge(stage.state));
    return card;
  }));
  if (!run.stages.length) $('stages').append(element('span', 'No stage data', 'muted'));
  $('engines').replaceChildren(...run.engines.map(engine => row(engine.name, engine.state, engine.eligible === null ? '' : engine.eligible ? 'Eligible' : 'Ineligible')));
  if (!run.engines.length) $('engines').append(element('p', 'No engine data', 'muted'));
  $('budget').textContent = run.calls ? `${run.calls.reserved} / ${run.calls.max} approved calls reserved` : 'Call budget unavailable';
  renderWork();
}

$('work-filter').addEventListener('change', renderWork);

async function refresh() {
  try {
    const response = await fetch('/api/summary', { cache: 'no-store', signal: AbortSignal.timeout(4000) });
    if (!response.ok) throw new Error('Unavailable');
    const body = await response.text();
    if (!connected || body !== lastResponse) {
      const next = JSON.parse(body);
      if (next.schema !== 'squad-remote-summary-1' || !Array.isArray(next.sources)) throw new Error('Invalid summary');
      lastResponse = body;
      sources = next.sources;
      render();
    }
    connected = true;
    const live = sources.filter(source => source.freshness === 'live').length;
    $('connection').textContent = `${live}/${sources.length} sources live`;
  } catch {
    connected = false;
    // Keep what the user was reading and label it as retained when the gateway fails.
    sources = sources.map(source => ({ ...source, freshness: 'offline' }));
    if (sources.length) render();
    $('connection').textContent = 'Gateway offline';
  } finally {
    setTimeout(refresh, connected && sources.some(source => source.runs.some(run => run.state === 'running')) ? 5000 : 15000);
  }
}

void refresh();
