// Local spike: only this process reads the native portal's compact status RPC.
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { pathToFileURL } from 'node:url';

const SCHEMA = 'canvas-event-provider-1';
const ID = /^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,95}$/;
const states = new Set(['accepted', 'active', 'awaiting-owner', 'awaiting-plan', 'blocked', 'cancelled',
  'cancelling', 'completed', 'disabled', 'done', 'exhausted', 'failed', 'healthy', 'held', 'lost', 'paused',
  'pending', 'queued', 'running', 'stale', 'succeeded', 'unavailable', 'waiting', 'cooldown', 'degraded', 'offline']);
const terminal = new Set(['succeeded', 'failed', 'cancelled', 'done', 'completed', 'lost']);
const list = value => Array.isArray(value) ? value : [];
const id = value => typeof value === 'string' && ID.test(value) ? value : null;
const state = value => states.has(value) ? value : 'unknown';
const count = value => Number.isSafeInteger(value) && value >= 0 ? value : null;
const openRequest = value => ['open', 'raised', 'pending'].includes(value);
const runningJob = job => ['active', 'running', 'cancelling'].includes(job.state);

function projectActiveJob(job) {
  const done = count(job.progress?.done), total = count(job.progress?.total);
  const validProgress = done !== null && total !== null && total > 0 && done <= total;
  return { id: id(job.id), item: id(job.item), role: id(job.role), state: state(job.state),
    elapsedSec: count(job.elapsedSec), attempt: count(job.attempt),
    progress: validProgress ? { done, total, phase: id(job.progress.phase) } : null };
}

/** Explicit, primitive-only projection. No source text, task titles, paths, raw errors or request bodies. */
export function projectStatus(reply, source, now = Date.now()) {
  const group = reply?.status?.workflows;
  if (reply?.ok !== true || reply.schema !== SCHEMA || reply.op !== 'squad.runStatus' ||
      !Array.isArray(group?.workflows) || !Array.isArray(reply?.status?.jobs?.jobs) ||
      typeof group.asOf !== 'number' || !Number.isFinite(group.asOf) || group.asOf <= 0 || group.asOf * 1000 > now + 60000)
    throw new Error('No valid sampled status');
  const sampledAt = Math.round(group.asOf * 1000);
  const jobs = reply.status.jobs.jobs;
  const runs = [];
  const seen = new Set();
  for (const raw of group.workflows) {
    const runId = id(raw?.id);
    if (!runId || seen.has(runId)) throw new Error('Invalid workflow identity');
    seen.add(runId);
    if (!Array.isArray(raw.items) || !Array.isArray(raw.stages)) throw new Error('Incomplete workflow');
    const items = raw.items.map(item => ({ id: id(item?.id), state: state(item?.status), attempts: count(item?.attempts) }));
    if (items.some(item => !item.id) || new Set(items.map(item => item.id)).size !== items.length)
      throw new Error('Invalid work identity');
    const stages = raw.stages.map(stage => ({ name: id(stage?.name), state: state(stage?.state) })).filter(stage => stage.name);
    const activeStage = stages.find(stage => stage.state === 'failed') || stages.find(stage => ['active', 'running'].includes(stage.state)) || stages.find(stage => stage.state === 'waiting') || stages.at(-1);
    const runJobs = jobs.filter(job => job?.workflow === runId && !terminal.has(job.state));
    const engines = Object.entries(raw.engineHealth ?? {}).filter(([name]) => id(name)).map(([name, health]) => ({
      name, state: state(health?.status), eligible: typeof health?.eligible === 'boolean' ? health.eligible : null,
    }));
    const maxCalls = count(raw.offMachineBudget?.maxCalls);
    const reservedCalls = count(raw.offMachineBudget?.reservedCalls);
    const accepted = items.filter(item => item.state === 'accepted').length;
    const activeJobs = runJobs.filter(runningJob);
    runs.push({ id: runId, state: state(raw.state), stage: activeStage ?? null, stages, items,
      total: items.length, accepted, failed: items.filter(item => item.state === 'failed').length,
      // The current compact RPC omits gap and cost evidence. Missing measurements stay unknown.
      gaps: count(raw.acceptedWithGaps), cost: null, active: activeJobs.length,
      queued: runJobs.filter(job => job.state === 'queued').length,
      openRequests: Array.isArray(raw.requests) ? raw.requests.filter(request => openRequest(request?.status)).length : null,
      activity: { tokensIn: count(raw.tokensIn), tokensOut: count(raw.tokensOut), jobs: activeJobs.map(projectActiveJob).filter(job => job.id) },
      engines, calls: maxCalls !== null && reservedCalls !== null ? { max: maxCalls, reserved: reservedCalls } : null,
    });
  }
  return { id: source.id, project: source.project, sampledAt, origin: group.source === 'live' ? 'live' : 'recorded', runs };
}

/** The local registry contains only operator-selected portal ports and display labels. */
export function validateSources(sources) {
  if (!Array.isArray(sources) || !sources.length) throw new Error('Expected a non-empty sources array');
  const seen = new Set();
  return sources.map(source => {
    if (!id(source?.id) || seen.has(source.id) || typeof source.project !== 'string' ||
        !source.project.trim() || source.project.length > 100 || !Number.isInteger(source.port) || source.port < 1 || source.port > 65535)
      throw new Error('Invalid or duplicate source');
    seen.add(source.id);
    return { id: source.id, project: source.project, port: source.port };
  });
}

async function readStatus(source) {
  const response = await fetch(`http://127.0.0.1:${source.port}/rpc`, {
    method: 'POST', redirect: 'error', signal: AbortSignal.timeout(4000),
    headers: { 'content-type': 'application/json' }, body: JSON.stringify({ schema: SCHEMA, op: 'squad.runStatus' }),
  });
  if (!response.ok || !response.body) throw new Error('Upstream unavailable');
  // Bound the compact response without trusting an upstream Content-Length header.
  const chunks = [];
  let size = 0;
  for await (const chunk of response.body) {
    size += chunk.length;
    if (size > 2 * 1024 * 1024) throw new Error('Status response too large');
    chunks.push(chunk);
  }
  return JSON.parse(Buffer.concat(chunks).toString('utf8'));
}

/** One shared poll per source, independent of connected browser count. Retain only the projected snapshot. */
export function createSampler(sources, { read = readStatus, now = Date.now, activeInterval = 5000, idleInterval = 15000 } = {}) {
  const entries = validateSources(sources).map(source => ({ source, snapshot: null, failed: false, timer: null, pending: null }));
  let stopped = false;
  async function poll(entry) {
    if (entry.pending) return entry.pending;
    entry.pending = (async () => {
      try {
        const snapshot = projectStatus(await read(entry.source), entry.source, now());
        // A fallback or outdated sample cannot overwrite a newer retained live observation.
        if (!entry.snapshot || snapshot.sampledAt >= entry.snapshot.sampledAt) entry.snapshot = snapshot;
        entry.failed = false;
      } catch { entry.failed = true; }
    })();
    try { await entry.pending; } finally { entry.pending = null; }
  }
  async function schedule(entry) {
    await poll(entry);
    if (stopped) return;
    const active = !entry.failed && entry.snapshot?.runs.some(run => run.state === 'running');
    entry.timer = setTimeout(() => void schedule(entry), active ? activeInterval : idleInterval);
  }
  return {
    start() { for (const entry of entries) void schedule(entry); },
    stop() { stopped = true; for (const entry of entries) clearTimeout(entry.timer); },
    refresh() { return Promise.all(entries.map(poll)); },
    snapshot() {
      const time = now();
      return { schema: 'squad-remote-summary-1', sources: entries.map(({ source, snapshot, failed }) => ({
        id: source.id, project: source.project, sampledAt: snapshot?.sampledAt ?? null,
        freshness: !snapshot || failed ? 'offline' : snapshot.origin !== 'live' || time - snapshot.sampledAt > idleInterval * 2 ? 'stale' : 'live',
        runs: snapshot?.runs ?? [],
      })) };
    },
  };
}

const assets = new Map([
  ['/', ['index.html', 'text/html; charset=utf-8']],
  ['/styles.css', ['styles.css', 'text/css; charset=utf-8']],
  ['/app.mjs', ['app.mjs', 'text/javascript; charset=utf-8']],
]);

export async function createPortal(sampler) {
  const files = new Map(await Promise.all([...assets].map(async ([path, [file, type]]) =>
    [path, { type, body: await readFile(new URL(file, import.meta.url)) }])));
  return createServer((request, response) => {
    const send = (code, type, body) => {
      response.writeHead(code, { 'content-type': type, 'cache-control': 'no-store', 'x-content-type-options': 'nosniff',
        'referrer-policy': 'no-referrer', 'content-security-policy': "default-src 'self'; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'" });
      response.end(body);
    };
    const port = request.socket.localPort;
    if (![ `127.0.0.1:${port}`, `localhost:${port}` ].includes(request.headers.host) || request.headers['sec-fetch-site'] === 'cross-site')
      return send(403, 'text/plain', 'Forbidden');
    if (request.method !== 'GET') return send(405, 'text/plain', 'Read-only');
    if (request.url === '/api/summary') return send(200, 'application/json', JSON.stringify(sampler.snapshot()));
    const asset = files.get(request.url);
    if (asset) return send(200, asset.type, asset.body);
    return send(404, 'text/plain', 'Not found');
  });
}

if (process.argv[1] && pathToFileURL(process.argv[1]).href === import.meta.url) {
  const configPath = process.argv[2];
  if (!configPath) throw new Error('Usage: node web/remote-portal/server.mjs <sources.json> [port]');
  const config = JSON.parse(await readFile(configPath, 'utf8'));
  const sampler = createSampler(config.sources);
  const server = await createPortal(sampler);
  const port = Number(process.argv[3] ?? 8794);
  if (!Number.isInteger(port) || port < 1 || port > 65535) throw new Error('Invalid port');
  server.listen(port, '127.0.0.1', () => { console.log(`Remote portal spike: http://127.0.0.1:${port}/`); sampler.start(); });
  for (const signal of ['SIGINT', 'SIGTERM']) process.once(signal, () => { sampler.stop(); server.close(); });
}
