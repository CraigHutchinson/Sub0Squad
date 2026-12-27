// The measurement kit's analyses on synthetic samples: what moves, what input controls, what passes through what, and the findings drawn.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { copyFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';

// The helper sits beside the browser helper in a workspace; in the source tree the browser helper is a shared part, so the two are laid out as a kit lays them.
const laid = mkdtempSync(join(tmpdir(), 's0q-measure-'));
try {
  copyFileSync(new URL('../registry/kits/web/3d@1/files/tests/helpers/measure.mjs', import.meta.url), join(laid, 'measure.mjs'));
  copyFileSync(new URL('../registry/parts/browser/files/tests/helpers/browser.mjs', import.meta.url), join(laid, 'browser.mjs'));
  const measureUrl = pathToFileURL(join(laid, 'measure.mjs')).href;
  const { kinematics, controlled, settleTime, penetrations, pointCollinearity, judge, expect } = await import(measureUrl);
  const { findChrome } = await import(pathToFileURL(join(laid, 'browser.mjs')).href);

  const frame = (t, objects) => ({ t, objects: Object.fromEntries(Object.entries(objects).map(([id, [x, roll]]) => [id, { p: [x, 0, 0], r: [0, 0, roll] }])) });
  const idle = [frame(0, { ship: [0, 0], wall: [6, 0], ground: [0, 0] }), frame(500, { ship: [0, 0], wall: [6, 0], ground: [1, 0] }), frame(1000, { ship: [0, 0], wall: [6, 0], ground: [2, 0] })];
  const driven = [frame(0, { ship: [0, 0], wall: [6, 0], ground: [0, 0] }), frame(500, { ship: [1, 0.4], wall: [6, 0], ground: [1, 0] }), frame(1000, { ship: [3, 0.2], wall: [6, 0], ground: [2, 0] })];

  const k = kinematics(driven).ship;
  assert.equal(k.displacement[0], 3);
  assert.equal(k.peakSpeed, 4);
  assert.equal(k.peakTurn[2], 0.4);
  assert.equal(controlled(idle, driven).id, 'ship', 'the scrolling ground moves the same with and without input');
  assert.equal(controlled(idle, idle), null);
  const withSpawned = [
    frame(0, { ship: [0, 0], wall: [6, 0], ground: [0, 0], asteroid: [0, 0] }),
    frame(500, { ship: [1, 0.4], wall: [6, 0], ground: [1, 0], asteroid: [30, 0] }),
    frame(1000, { ship: [3, 0.2], wall: [6, 0], ground: [2, 0], asteroid: [60, 0] }),
  ];
  assert.equal(controlled(idle, withSpawned).id, 'ship', 'newly spawned objects absent from idle are not misidentified as the controlled subject');
  assert.equal(settleTime([frame(0, { ship: [0, 0] }), frame(100, { ship: [1, 0] }), frame(200, { ship: [2, 0] }), frame(900, { ship: [2, 0] })], 'ship'), 200);

  const shape = { things: [{ id: 'ship', box: { min: [3, -1, -1], max: [7.7, 1, 1] } }], surfaces: [{ of: 'corridor', axis: 0, box: { min: [6, -4, -200], max: [6, 4, 40] } }] };
  assert.deepEqual(penetrations(shape, 'ship').map((p) => [p.axis, +p.depth.toFixed(1)]), [[0, 1.7]]);
  assert.deepEqual(penetrations({ ...shape, things: [{ id: 'ship', box: { min: [0, -1, -1], max: [2, 1, 1] } }] }, 'ship'), []);

  const kinds = judge({ visibility: [{ type: 'Points', meshes: 0, points: 1, share: 0 }, { type: 'Group', meshes: 3, points: 0, share: 0.01 }], surface: [0.3, 1],
    subject: { penetrations: [{ axis: 0, depth: 1.7 }], inView: 1, restTurn: [0, 0, 0.1] } }).map((f) => f.kind);
  assert.deepEqual(kinds, ['invisible', 'surface', 'penetration', 'not-level']);
  assert.equal(expect({ subject: { peakSpeed: 5 } }, [{ path: 'subject.peakSpeed', min: 1, max: 10 }]).length, 0);
  assert.equal(expect({ subject: null }, [{ path: 'subject.peakSpeed', min: 1 }]).length, 1, 'nothing measured fails');

  // 3D point-cloud collinearity detects degenerate 1D starlines while passing organic 3D clouds.
  const lineStars = [];
  for (let i = 0; i < 60; i++) lineStars.push(i * 2, i * 2, -i * 2);
  const cloudStars = [];
  for (let i = 0; i < 60; i++) cloudStars.push(Math.sin(i * 1.7) * 50, Math.cos(i * 2.3) * 50, Math.sin(i * 3.1 + 1) * 50);
  assert.ok(pointCollinearity(lineStars) > 0.95, `expected collinear line > 0.95, got ${pointCollinearity(lineStars)}`);
  assert.ok(pointCollinearity(cloudStars) < 0.55, `expected 3D cloud < 0.55, got ${pointCollinearity(cloudStars)}`);
  assert.ok(judge({ craft: { pointsCount: 1, starCollinearity: 0.99 } }).some((f) => f.kind === 'collinear-points'));
  assert.ok(!judge({ craft: { pointsCount: 1, starCollinearity: 0.38 } }).some((f) => f.kind === 'collinear-points'));

  // A rejecting openMeasured()/withMeasured() (e.g. a TDD stub page with no Three.js scene) or throwing withPage() must close Chrome so node --test exits cleanly.
  if (findChrome()) {
    const child = spawnSync(process.execPath, [
      '--input-type=module',
      '-e',
      `import { openMeasured, withMeasured } from ${JSON.stringify(measureUrl)};
       import { withPage } from ${JSON.stringify(pathToFileURL(join(laid, 'browser.mjs')).href)};
       for (const run of [
         () => openMeasured({ html: '<p>stub</p>' }),
         () => withMeasured({ html: '<p>stub</p>' }, () => {}),
       ]) {
         try { await run(); process.exitCode = 2; }
         catch (e) { if (!/not true within 1000 ms/.test(String(e))) { console.error(e); process.exitCode = 3; } }
       }
       try { await withPage({ html: '<p>ok</p>' }, async () => { throw new Error('cb-fail'); }); process.exitCode = 4; }
       catch (e) { if (!/cb-fail/.test(String(e))) { console.error(e); process.exitCode = 5; } }`,
    ], { env: { ...process.env, S0Q_STUB_RUN: '1' }, timeout: 20000, encoding: 'utf8' });
    assert.equal(child.signal, null, `page leak hung child process: ${child.stderr}`);
    assert.equal(child.status, 0, `unexpected exit ${child.status}: ${child.stderr}`);
  }
  console.log('measurement analyses hold');
} finally {
  rmSync(laid, { recursive: true, force: true });
}
