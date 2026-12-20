// Synthetic, browser-local Android receiving fixture. Never reads a Squad host.
const taskIds = ['test-flight', 'dev-flight', 'test-camera', 'dev-camera', 'test-input',
  'dev-render', 'test-lighting', 'dev-lighting', 'test-enemies', 'dev-enemies', 'test-integration', 'dev-integration'];
const initialAccepted = 5;
const duration = 30;
const slots = 3;

function stages(buildState) {
  return [{ name: 'design', state: 'done' }, { name: 'plan', state: 'done' },
    { name: 'build', state: buildState }, { name: 'integrate', state: buildState === 'done' ? 'done' : 'waiting' },
    { name: 'validate', state: buildState === 'done' ? 'done' : 'waiting' }];
}

export function demoSnapshot(elapsedMs, now = Date.now()) {
  const elapsed = Math.max(0, Math.floor(elapsedMs / 1000));
  const jobs = [];
  let tokensIn = 42180, tokensOut = 14620, reserved = 23;
  const items = taskIds.map((id, index) => {
    if (index < initialAccepted) return { id, state: 'accepted', attempts: 1 };
    const ordinal = index - initialAccepted;
    const start = Math.floor(ordinal / slots) * duration - (ordinal % slots) * 8;
    const seconds = elapsed - start;
    if (seconds < 0) return { id, state: 'pending', attempts: 0 };
    const worked = Math.min(seconds, duration);
    tokensIn += 2400 + worked * 112;
    tokensOut += worked * 68;
    reserved++;
    if (seconds >= duration) return { id, state: 'accepted', attempts: 1 };
    jobs.push({ id: `j-demo-${ordinal + 1}`, item: id, role: id.startsWith('test-') ? 'tester' : 'developer', state: 'running',
      attempt: 1, elapsedSec: seconds, progress: { done: worked, total: duration, phase: seconds < 22 ? 'authoring' : 'checking' } });
    return { id, state: 'running', attempts: 1 };
  });
  const accepted = items.filter(item => item.state === 'accepted').length;
  const queued = items.filter(item => item.state === 'pending').length;
  const complete = accepted === items.length;
  const flightStages = stages(complete ? 'done' : 'active');
  const flight = { id: 'w-000001', state: complete ? 'succeeded' : 'running', stage: complete ? flightStages.at(-1) : flightStages[2], stages: flightStages,
    items, total: items.length, accepted, failed: 0, gaps: 0, cost: null, active: jobs.length, queued, openRequests: 0,
    engines: [{ name: 'demo-engine', state: 'healthy', eligible: true }], calls: { max: 100, reserved }, activity: { tokensIn, tokensOut, jobs } };
  const renderingStages = stages('failed');
  const renderingItems = taskIds.map((id, index) => ({ id, state: index < 3 ? 'accepted' : index < 5 ? 'failed' : index === 5 ? 'held' : 'pending', attempts: index < 3 ? 1 : index < 6 ? 2 : 0 }));
  const rendering = { id: 'w-000001', state: 'failed', stage: renderingStages[2], stages: renderingStages, items: renderingItems,
    total: renderingItems.length, accepted: 3, failed: 2, gaps: 1, cost: null, active: 0, queued: 0, openRequests: 2,
    engines: [{ name: 'demo-engine', state: 'exhausted', eligible: false }], calls: { max: 100, reserved: 41 }, activity: { tokensIn: 42860, tokensOut: 13824, jobs: [] } };
  return { schema: 'squad-remote-summary-1', sources: [
    { id: 'demo-flight', project: 'Flight demo', sampledAt: now, freshness: 'live', runs: [flight] },
    { id: 'demo-rendering', project: 'Rendering demo', sampledAt: now - 300000, freshness: 'stale', runs: [rendering] },
  ] };
}
