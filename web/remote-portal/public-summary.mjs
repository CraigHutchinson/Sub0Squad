// The outbound Site boundary. Only the owner-approved primitive status fields cross it.
const identifier = /^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,95}$/;
const approvedStates = new Set(['accepted', 'active', 'awaiting-owner', 'awaiting-plan', 'blocked', 'cancelled', 'cancelling',
  'completed', 'disabled', 'done', 'exhausted', 'failed', 'healthy', 'held', 'lost', 'paused', 'pending', 'queued', 'running',
  'stale', 'succeeded', 'unavailable', 'waiting', 'cooldown', 'degraded', 'offline', 'unknown']);
const key = value => typeof value === 'string' && identifier.test(value) ? value : null;
const number = value => Number.isSafeInteger(value) && value >= 0 ? value : null;
const timestamp = value => typeof value === 'number' && Number.isFinite(value) && value >= 0 && value <= Number.MAX_SAFE_INTEGER ? Math.round(value) : null;
const safeState = value => approvedStates.has(value) ? value : 'unknown';
const sequence = value => Array.isArray(value) ? value : [];

function approvedJob(job) {
  const done = number(job.progress?.done), total = number(job.progress?.total);
  return { id: key(job.id), item: key(job.item), role: key(job.role), state: safeState(job.state),
    elapsedSec: number(job.elapsedSec), attempt: number(job.attempt),
    progress: done !== null && total > 0 && done <= total ? { done, total, phase: key(job.progress.phase) } : null };
}

function approvedRun(run) {
  const items = sequence(run.items).map(item => ({ id: key(item.id), state: safeState(item.state), attempts: number(item.attempts) })).filter(item => item.id);
  const stages = sequence(run.stages).map(stage => ({ name: key(stage.name), state: safeState(stage.state) })).filter(stage => stage.name);
  const activity = run.activity ?? {};
  return { id: key(run.id), state: safeState(run.state), stage: run.stage && key(run.stage.name) ? { name: key(run.stage.name), state: safeState(run.stage.state) } : null,
    stages, items, total: items.length, accepted: items.filter(item => item.state === 'accepted').length,
    failed: items.filter(item => item.state === 'failed').length, active: number(run.active), queued: number(run.queued),
    gaps: null, cost: null, calls: null, openRequests: null,
    engines: sequence(run.engines).map(engine => ({ name: key(engine.name), state: safeState(engine.state), eligible: typeof engine.eligible === 'boolean' ? engine.eligible : null })).filter(engine => engine.name),
    activity: { tokensIn: number(activity.tokensIn), tokensOut: number(activity.tokensOut), jobs: sequence(activity.jobs).map(approvedJob).filter(job => job.id) },
  };
}

/** Apply the same field allowlist at the host sender and the hosted writer. */
export function publicSnapshot(snapshot) {
  if (snapshot?.schema !== 'squad-remote-summary-1' || !Array.isArray(snapshot.sources)) throw new Error('Invalid summary');
  const sources = snapshot.sources.map(source => {
    if (!key(source.id) || typeof source.project !== 'string' || !source.project.trim() || source.project.length > 100)
      throw new Error('Invalid source identity');
    return { id: source.id, project: source.project, sampledAt: timestamp(source.sampledAt),
      freshness: ['live', 'stale', 'offline'].includes(source.freshness) ? source.freshness : 'offline',
      runs: sequence(source.runs).map(approvedRun).filter(run => run.id) };
  });
  if (new Set(sources.map(source => source.id)).size !== sources.length) throw new Error('Duplicate source identity');
  return { schema: 'squad-remote-summary-1', sources };
}
