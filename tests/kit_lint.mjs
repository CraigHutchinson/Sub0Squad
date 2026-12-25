// The kit designer's lint (registry/kits/kit/designer@1/files/tests/helpers/kit-lint.mjs) on candidate kits that name built-in parts:
//   node --test tests/kit_lint.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { kitStatus, lintKit } from '../registry/kits/kit/designer@1/files/tests/helpers/kit-lint.mjs';

const OWN = {
  schema: 'kit-1', id: 'web/toy@1', description: 'A toy.', brief: 'Make a toy.', facts: 'It is a toy.', discoveryBrief: 'For toys.',
  targets: ['browser'], cannot: ['fly'], tasks: ['toy'], themes: ['play'], requestWords: ['toy'],
};

/// The lint's problems with the candidate kit `manifest`, whose fixtures are in order.
function lint(t, manifest) {
  const root = mkdtempSync(join(tmpdir(), 's0q-kit-lint-'));
  t.after(() => rmSync(root, { recursive: true, force: true }));
  const dir = join(root, 'web', 'toy@1');
  const put = (path, value) => { mkdirSync(dirname(join(dir, path)), { recursive: true }); writeFileSync(join(dir, path), JSON.stringify(value)); };
  put('kit.json', manifest);
  put('fixtures/golden/expect.json', { verdict: 'accept' });
  put('fixtures/mutants/broken/expect.json', { verdict: 'reject', kind: 'tests-failed' });
  put('fixtures/recorded/report.json', {});
  return { problems: lintKit(dir), status: kitStatus(dir) };
}

test('a kit takes its runner and needs from the parts it names', (t) => {
  assert.deepEqual(lint(t, { ...OWN, parts: ['node-test', 'es-module'] }), { problems: [], status: 'proven' });
});

test('a kit that names no part gives them itself', (t) => {
  assert.deepEqual(lint(t, { ...OWN, runner: 'node-test', needs: ['node'] }).problems, []);
  const { problems } = lint(t, OWN);
  assert.ok(problems.some((p) => p.includes('runner is missing')) && problems.some((p) => p.includes('needs must be')), problems.join('\n'));
});

test('what a part gives is not given again, and a part that is not there is named', (t) => {
  assert.deepEqual(lint(t, { ...OWN, parts: ['node-test'], runner: 'node-test', needs: ['chrome'] }).problems, ['kit.json: runner is given twice, by part node-test and the kit']);
  assert.ok(lint(t, { ...OWN, parts: ['node-test', 'python'] }).problems.includes('kit.json: runner is given twice, by part node-test and part python'));
  assert.ok(lint(t, { ...OWN, parts: ['node-test', 'unity'] }).problems[0].startsWith('kit.json: unity is not a built-in part (browser, '));
});
