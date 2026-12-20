import assert from 'node:assert/strict';
import test from 'node:test';
import { createPortal, createSampler, projectStatus, validateSources } from '../web/remote-portal/server.mjs';
import { fixtureProvider, listen, statusFixture } from './remote-portal-fixture.mjs';

const source = { id: 'a', project: 'Flight test', port: 8784 };

test('only explicit status fields cross the projection boundary', () => {
  const now = Date.now();
  const summary = projectStatus(statusFixture(now, { failed: true }), source, now);
  const run = summary.runs[0];
  assert.equal(run.stage.name, 'build');
  assert.equal(run.stage.state, 'failed');
  assert.deepEqual([run.accepted, run.total, run.failed, run.active, run.queued, run.openRequests], [1, 3, 1, 1, 1, 1]);
  assert.deepEqual(run.engines, [{ name: 'qwen', state: 'exhausted', eligible: false }]);
  assert.equal(run.gaps, null);
  assert.equal(run.cost, null);
  assert.deepEqual(run.calls, { max: 100, reserved: 37 });
  assert.doesNotMatch(JSON.stringify(summary), /PRIVATE_PAYLOAD|ownerControls|taskText|endpoint|argv|8784/);
  assert.throws(() => projectStatus({ ok: true, status: { workflows: { workflows: [] } } }, source), /sampled status/);
  assert.throws(() => validateSources([source, source]), /duplicate/);
});

test('retains last successful snapshot through stale and offline states', async () => {
  let now = Date.now();
  let unavailable = false;
  const sampled = now;
  const sampler = createSampler([source, { id: 'b', project: 'Other project', port: 8785 }], {
    now: () => now, idleInterval: 1000,
    read: async () => { if (unavailable) throw new Error('PRIVATE_PAYLOAD'); return statusFixture(sampled); },
  });
  await sampler.refresh();
  assert.deepEqual(sampler.snapshot().sources.map(entry => [entry.id, entry.runs[0].id, entry.freshness]), [['a', 'w-000001', 'live'], ['b', 'w-000001', 'live']]);
  now += 2100;
  assert.equal(sampler.snapshot().sources[0].freshness, 'stale');
  unavailable = true;
  await sampler.refresh();
  const retained = sampler.snapshot().sources[0];
  assert.equal(retained.freshness, 'offline');
  assert.equal(retained.sampledAt, sampled);
  assert.equal(retained.runs[0].accepted, 1);
  assert.doesNotMatch(JSON.stringify(retained), /PRIVATE_PAYLOAD/);
});

test('HTTP gateway serves cached allowlisted summary and rejects all other operations', async t => {
  const provider = await fixtureProvider();
  t.after(() => provider.server.close());
  const sampler = createSampler([{ ...source, port: provider.port }]);
  await sampler.refresh();
  const portal = await createPortal(sampler);
  t.after(() => portal.close());
  const url = `http://127.0.0.1:${await listen(portal)}`;
  for (const path of ['/', '/styles.css', '/app.mjs']) assert.equal((await fetch(url + path)).status, 200);
  const first = await fetch(url + '/api/summary');
  assert.equal(first.headers.get('cache-control'), 'no-store');
  assert.match(first.headers.get('content-security-policy'), /frame-ancestors 'none'/);
  assert.equal((await first.json()).sources[0].runs[0].accepted, 1);
  assert.equal((await fetch(url + '/api/summary')).status, 200);
  assert.equal(provider.calls, 1);
  for (const path of ['/rpc', '/api/state', '/api/summary?source=2', '/server.mjs', '/sources.json'])
    assert.equal((await fetch(url + path)).status, 404);
  assert.equal((await fetch(url + '/api/summary', { method: 'POST', body: '{}' })).status, 405);
  assert.equal((await fetch(url + '/api/summary', { headers: { 'sec-fetch-site': 'cross-site' } })).status, 403);
  provider.setUnavailable(true);
  await sampler.refresh();
  const retained = await (await fetch(url + '/api/summary')).json();
  assert.equal(retained.sources[0].freshness, 'offline');
  assert.equal(retained.sources[0].runs[0].total, 3);
});
