// The kit rules, checked in Node on a candidate kit directory. Provided by the harness; agents do not write it.
// lintKit(dir) returns a list of problems, empty when the candidate passes. It reads files only: it never runs the tool a kit is for.
import { readFileSync, readdirSync, existsSync, statSync } from 'node:fs';
import { join, basename, dirname } from 'node:path';

export const BUILTIN_RUNNERS = ['node-test', 'ctest', 'unittest'];
const ID = /^[a-z][a-z0-9-]*\/[a-z][a-z0-9-]*@[1-9][0-9]*$/;
const COMMAND_KEYS = new Set(['command', 'cmd', 'exec', 'shell', 'script', 'run', 'args', 'argv']);
const REQUIRED_TEXT = ['description', 'brief', 'facts', 'discoveryBrief'];
const REQUIRED_LIST = ['targets', 'needs', 'cannot', 'tasks', 'themes', 'requestWords'];

const readJson = (path) => JSON.parse(readFileSync(path, 'utf8'));

// A command hidden anywhere in the manifest breaks the rule that a kit names a runner and nothing else.
function commandKeys(value, path, out) {
  if (Array.isArray(value)) value.forEach((v, i) => commandKeys(v, `${path}[${i}]`, out));
  else if (value && typeof value === 'object') {
    for (const [k, v] of Object.entries(value)) {
      if (COMMAND_KEYS.has(k)) out.push(`${path}.${k}: a manifest carries no command; name a runner`);
      commandKeys(v, `${path}.${k}`, out);
    }
  }
}

// A text field is inline or "@file:<name>" naming a file beside the manifest.
function text(dir, manifest, field, problems) {
  const v = manifest[field];
  if (typeof v !== 'string' || v.trim() === '') { problems.push(`kit.json: ${field} is missing or empty`); return; }
  if (v.startsWith('@file:')) {
    const f = join(dir, v.slice(6));
    if (!existsSync(f)) problems.push(`kit.json: ${field} names ${v.slice(6)}, which does not exist`);
    else if (readFileSync(f, 'utf8').trim() === '') problems.push(`${v.slice(6)}: empty`);
  }
}

function lintFixtures(dir, problems) {
  const fx = join(dir, 'fixtures');
  if (!existsSync(join(fx, 'golden'))) problems.push('fixtures/golden: missing; the gate needs one deliverable it must accept');
  const mutants = join(fx, 'mutants');
  const names = existsSync(mutants) ? readdirSync(mutants).filter((n) => statSync(join(mutants, n)).isDirectory()) : [];
  if (names.length === 0) problems.push('fixtures/mutants: at least one faulty deliverable the gate must reject');
  const cases = [['golden', join(fx, 'golden'), 'accept'], ...names.map((n) => [`mutants/${n}`, join(mutants, n), 'reject'])];
  for (const [label, path, want] of cases) {
    if (!existsSync(path)) continue;
    const expect = join(path, 'expect.json');
    if (!existsSync(expect)) { problems.push(`fixtures/${label}/expect.json: missing`); continue; }
    let e;
    try { e = readJson(expect); } catch { problems.push(`fixtures/${label}/expect.json: not JSON`); continue; }
    if (e.verdict !== want) problems.push(`fixtures/${label}/expect.json: verdict must be "${want}"`);
    if (want === 'reject' && !e.kind) problems.push(`fixtures/${label}/expect.json: a mutant names the failure kind it must produce`);
  }
}

export function lintKit(dir) {
  const problems = [];
  const file = join(dir, 'kit.json');
  if (!existsSync(file)) return ['kit.json: missing'];
  let m;
  try { m = readJson(file); } catch (e) { return [`kit.json: not JSON (${e.message})`]; }
  if (m.schema !== 'kit-1') problems.push('kit.json: schema must be "kit-1"');
  if (typeof m.id !== 'string' || !ID.test(m.id)) problems.push('kit.json: id must look like family/kind@1');
  else if (m.id !== `${basename(dirname(dir))}/${basename(dir)}`) problems.push(`kit.json: id ${m.id} must equal the directory <family>/<kind>@<n>`);
  for (const f of REQUIRED_TEXT) text(dir, m, f, problems);
  for (const f of REQUIRED_LIST) if (!Array.isArray(m[f]) || m[f].length === 0) problems.push(`kit.json: ${f} must be a non-empty list`);
  commandKeys(m, 'kit.json', problems);
  const unproven = !BUILTIN_RUNNERS.includes(m.runner);
  if (typeof m.runner !== 'string' || m.runner === '') problems.push('kit.json: runner is missing');
  else if (unproven && !existsSync(join(dir, 'runner-request.md'))) problems.push(`kit.json: runner ${m.runner} is not built in; write runner-request.md`);
  lintFixtures(dir, problems);
  return problems;
}

// What the catalogue shows: a kit with no recorded live output, or with a runner that is not built in, is unproven.
export function kitStatus(dir) {
  const m = readJson(join(dir, 'kit.json'));
  const recorded = join(dir, 'fixtures', 'recorded');
  if (!BUILTIN_RUNNERS.includes(m.runner)) return 'unproven';
  return existsSync(recorded) && readdirSync(recorded).length > 0 ? 'proven' : 'unproven';
}
