import assert from 'node:assert/strict';
import { mkdir, readFile } from 'node:fs/promises';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { openPage } from '../registry/kits/web/3d@1/files/tests/helpers/browser.mjs';
import { createPortal, createSampler } from '../web/remote-portal/server.mjs';
import { fixtureProvider, listen } from './remote-portal-fixture.mjs';

const screenshots = process.argv[2];
if (screenshots) await mkdir(screenshots, { recursive: true });
const flight = await fixtureProvider();
const graphics = await fixtureProvider({ failed: true });
const sampler = createSampler([
  { id: 'flight', project: 'Flight test', port: flight.port },
  { id: 'graphics', project: 'Rendering test', port: graphics.port },
]);
await sampler.refresh();
const portal = await createPortal(sampler);
const url = `http://127.0.0.1:${await listen(portal)}/`;
try {
  for (const [width, height] of [[390, 844], [1440, 900]]) {
    const page = await openPage({ url, width, height });
    try {
      await page.waitFor(() => document.querySelector('#run-title').textContent === 'Flight test');
      const initial = await page.eval(() => ({
        overflow: document.documentElement.scrollWidth > innerWidth,
        buttons: document.querySelectorAll('.source button').length,
        firstMetric: document.querySelector('.metric').innerText,
        progress: document.querySelector('#progress').getAttribute('aria-valuenow'),
        metricTop: document.querySelector('.metric').getBoundingClientRect().top,
        height: innerHeight,
      }));
      assert.equal(initial.overflow, false);
      assert.equal(initial.buttons, 2);
      assert.match(initial.firstMetric, /1\/3/);
      assert.equal(initial.progress, '33');
      assert.ok(initial.metricTop < initial.height);
      assert.match(await page.eval(() => document.querySelector('#tokens-in').textContent), /42[,.]?180/);
      assert.equal(await page.eval(() => document.querySelector('progress.job-progress').value), 2);
      if (screenshots) await page.screenshot(join(screenshots, `overview-${width}.png`));
      await page.eval(() => document.querySelectorAll('.source button')[1].click());
      await page.waitFor(() => document.querySelector('#run-title').textContent === 'Rendering test');
      assert.equal(await page.eval(() => document.querySelector('#run-state').textContent), 'failed');
      assert.match(await page.eval(() => document.querySelector('#work-list').innerText), /dev-flight/);
      assert.match(await page.eval(() => document.querySelector('#engines').innerText), /exhausted/);
      assert.equal(await page.eval(() => document.documentElement.scrollWidth > innerWidth), false);
      if (screenshots) await page.screenshot(join(screenshots, `attention-${width}.png`));
      assert.deepEqual(page.errors, []);
      console.log(`Remote portal ${width}×${height}: project switch, duplicate workflow identity, attention, no overflow`);
    } finally { await page.close(); }
  }
  const root = fileURLToPath(new URL('../web/remote-portal/', import.meta.url));
  const html = (await readFile(join(root, 'index.html'), 'utf8')).replace('<body>', '<body data-demo="true">');
  const demo = await openPage({ root, html, width: 390, height: 844 });
  try {
    await demo.waitFor(() => document.querySelector('#run-title').textContent === 'Flight demo');
    const before = await demo.eval(() => ({ tokens: document.querySelector('#tokens-out').textContent, progress: document.querySelector('.job-progress').value }));
    await demo.waitFor(previous => document.querySelector('#tokens-out').textContent !== previous.tokens && document.querySelector('.job-progress').value > previous.progress, { args: [before], timeout: 5000 });
    assert.match(await demo.eval(() => document.querySelector('#activity-note').textContent), /Simulated/);
    await demo.eval(() => document.querySelector('#activity-title').scrollIntoView({ block: 'center' }));
    if (screenshots) await demo.screenshot(join(screenshots, 'demo-activity-390.png'));
    await demo.eval(() => document.querySelector('#restart-demo').click());
    assert.equal(await demo.eval(() => document.querySelector('#tokens-out').textContent), before.tokens);
    assert.deepEqual(demo.errors, []);
    console.log('Android demo: token counter and job progress visibly advance');
  } finally { await demo.close(); }
} finally {
  sampler.stop();
  portal.close();
  flight.server.close();
  graphics.server.close();
}
