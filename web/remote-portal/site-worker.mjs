// Owner-private Sites adapter. Platform authentication is required before any request reaches this worker.
// The build inlines publicSnapshot and the shared portal's three browser assets.
const SNAPSHOT_KEY = 'squad-status.json';
const MAX_BODY = 2 * 1024 * 1024;

export function createSiteWorker(assets, publicSnapshot) {
  const respond = (body, status = 200, type = 'application/json') => new Response(body, { status, headers: {
    'content-type': type, 'cache-control': 'no-store', 'x-content-type-options': 'nosniff', 'referrer-policy': 'no-referrer',
    'content-security-policy': "default-src 'self'; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'",
  } });
  return { async fetch(request, env) {
    const path = new URL(request.url).pathname;
    if (path === '/api/summary' && request.method === 'PUT') {
      // Service access is authenticated at Sites dispatch; reject browser-initiated writes.
      if (request.headers.has('oai-authenticated-user-id') || request.headers.has('origin')) return respond('Forbidden', 403, 'text/plain');
      if (!env.BUCKET) return respond('Storage unavailable', 503, 'text/plain');
      try {
        const reader = request.body?.getReader();
        if (!reader) return respond('Missing summary', 400, 'text/plain');
        const decoder = new TextDecoder();
        let text = '', size = 0;
        for (;;) {
          const { value, done } = await reader.read();
          if (done) break;
          size += value.byteLength;
          if (size > MAX_BODY) { await reader.cancel(); return respond('Summary too large', 413, 'text/plain'); }
          text += decoder.decode(value, { stream: true });
        }
        text += decoder.decode();
        const snapshot = publicSnapshot(JSON.parse(text));
        await env.BUCKET.put(SNAPSHOT_KEY, JSON.stringify({ receivedAt: Date.now(), snapshot }));
        return respond(JSON.stringify({ ok: true }));
      } catch { return respond('Invalid or unavailable summary', 400, 'text/plain'); }
    }
    if (request.method !== 'GET') return respond('Read-only', 405, 'text/plain');
    if (path === '/api/summary') {
      try {
        const stored = await env.BUCKET?.get(SNAPSHOT_KEY);
        if (!stored) return respond(JSON.stringify({ schema: 'squad-remote-summary-1', sources: [] }));
        const { receivedAt, snapshot } = await stored.json();
        const summary = publicSnapshot(snapshot);
        for (const source of summary.sources) {
          const active = source.runs.some(run => run.state === 'running');
          const interval = active ? 10000 : 30000;
          const age = Math.max(Date.now() - receivedAt, source.sampledAt === null ? Infinity : Date.now() - source.sampledAt);
          if (age > interval * 6) source.freshness = 'offline';
          else if (source.freshness === 'live' && age > interval * 2) source.freshness = 'stale';
        }
        return respond(JSON.stringify(summary));
      } catch { return respond('Status unavailable', 503, 'text/plain'); }
    }
    const asset = assets[path];
    return asset ? respond(asset.body, 200, asset.type) : respond('Not found', 404, 'text/plain');
  } };
}
