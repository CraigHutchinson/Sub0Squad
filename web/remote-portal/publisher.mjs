// Outbound-only sender for the owner's private Site. Never sends native status or credentials in JSON.
import { readFile } from 'node:fs/promises';
import { publicSnapshot } from './public-summary.mjs';

const [site, tokenFile] = process.argv.slice(2);
if (!site || !tokenFile) throw new Error('Usage: node web/remote-portal/publisher.mjs <private-site-url> <token-file>');
const destination = new URL('/api/summary', site);
if (destination.protocol !== 'https:' || !destination.hostname.endsWith('.chatgpt.site') || destination.username || destination.password)
  throw new Error('Expected a private Sites HTTPS origin');
const token = (await readFile(tokenFile, 'utf8')).trim();
if (!token) throw new Error('Service credential missing');
let timer, stopped = false, last = '';
for (const signal of ['SIGINT', 'SIGTERM']) process.once(signal, () => { stopped = true; clearTimeout(timer); });

async function cycle() {
  let interval = 30000;
  try {
    const response = await fetch('http://127.0.0.1:8794/api/summary', { signal: AbortSignal.timeout(4000), redirect: 'error' });
    if (!response.ok) throw new Error('Local gateway unavailable');
    const snapshot = publicSnapshot(await response.json());
    // A retained running workflow still merits the active refresh interval so a recovering
    // native sample reaches Android promptly. The gateway's own upstream backoff is independent.
    if (snapshot.sources.some(source => source.runs.some(run => run.state === 'running'))) interval = 10000;
    const body = JSON.stringify(snapshot);
    if (body !== last) {
      const sent = await fetch(destination, { method: 'PUT', redirect: 'error', signal: AbortSignal.timeout(10000),
        headers: { 'content-type': 'application/json', 'OAI-Sites-Authorization': `Bearer ${token}` }, body });
      if (!sent.ok) throw new Error(`Site rejected status (${sent.status})`);
      last = body;
      console.log(`${new Date().toISOString()} published ${snapshot.sources.length} status source(s)`);
    }
  } catch (error) { console.error(`${new Date().toISOString()} status upload failed: ${error.message}`); }
  if (!stopped) timer = setTimeout(cycle, interval);
}

await cycle();
