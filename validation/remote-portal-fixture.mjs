import { createServer } from 'node:http';

export function statusFixture(now = Date.now(), { failed = false, name = 'w-000001' } = {}) {
  return { schema: 'canvas-event-provider-1', op: 'squad.runStatus', ok: true, status: {
    workflows: { source: 'live', asOf: now / 1000, workflows: [{
      id: name, taskText: 'PRIVATE_PAYLOAD', note: 'PRIVATE_PAYLOAD', ownerControls: true,
      state: failed ? 'failed' : 'running', stages: [{ name: 'plan', state: 'done' }, { name: 'build', state: failed ? 'failed' : 'active' }, { name: 'integrate', state: 'waiting' }],
      items: [{ id: 'test-flight', status: 'accepted', attempts: 1, title: 'PRIVATE_PAYLOAD' }, { id: 'dev-flight', status: failed ? 'failed' : 'running', attempts: 2 }, { id: 'dev-render', status: 'pending', attempts: 0 }],
      requests: [{ status: 'open', title: 'PRIVATE_PAYLOAD', detail: 'PRIVATE_PAYLOAD' }],
      engineHealth: { qwen: { status: failed ? 'exhausted' : 'healthy', eligible: !failed, endpoint: 'PRIVATE_PAYLOAD' } },
      offMachineBudget: { maxCalls: 100, reservedCalls: 37, token: 'PRIVATE_PAYLOAD' },
      tokensIn: 42180, tokensOut: 14620,
    }] }, jobs: { jobs: [{ id: 'j-1', workflow: name, item: 'dev-flight', role: 'agent', state: 'running', elapsedSec: 18, attempt: 2,
      progress: { done: 2, total: 4, phase: 'edit', detail: 'PRIVATE_PAYLOAD' }, lastNote: 'PRIVATE_PAYLOAD' },
      { id: 'j-2', workflow: name, state: 'queued', spec: { argv: ['PRIVATE_PAYLOAD'] } }, { id: 'j-3', workflow: name, state: 'succeeded' }] },
  } };
}

export async function listen(server) {
  await new Promise((resolve, reject) => { server.once('error', reject); server.listen(0, '127.0.0.1', resolve); });
  return server.address().port;
}

export async function fixtureProvider(options = {}) {
  let unavailable = false;
  let calls = 0;
  const server = createServer(async (request, response) => {
    let body = '';
    for await (const chunk of request) body += chunk;
    if (request.method !== 'POST' || request.url !== '/rpc' || JSON.parse(body).op !== 'squad.runStatus') {
      response.writeHead(400).end(); return;
    }
    calls++;
    if (unavailable) { response.writeHead(503).end(); return; }
    response.writeHead(200, { 'content-type': 'application/json' }).end(JSON.stringify(statusFixture(Date.now(), options)));
  });
  const port = await listen(server);
  return { server, port, get calls() { return calls; }, setUnavailable(value) { unavailable = value; } };
}
