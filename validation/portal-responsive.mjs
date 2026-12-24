// Browser proof against a running Squad portal with at least one workflow.
// Usage: SUB0SQUAD_CHROME=/usr/bin/google-chrome node validation/portal-responsive.mjs http://127.0.0.1:8784/ [screenshot-directory]
import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { join } from 'node:path';
import { openPage } from '../registry/parts/browser/files/tests/helpers/browser.mjs';

const url = new URL(process.argv[2] || 'http://127.0.0.1:8784/');
const screenshots = process.argv[3];
if (screenshots) await mkdir(screenshots, { recursive: true });

async function capture(page, name) {
  if (screenshots) await page.screenshot(join(screenshots, `${name}.png`));
}

async function ready(page) {
  await page.waitFor(() => document.querySelector('.extension-page-link') && document.body.classList.contains('squad-portal'), { timeout: 45000 });
  await page.waitFor(() => document.querySelector('[data-canvas-part="provider"]')?.innerText.includes('Connected'), { timeout: 45000 });
}

async function selectPage(page, title) {
  await page.eval(name => [...document.querySelectorAll('.extension-page-link')].find(button => button.textContent === name).click(), title);
  await page.waitFor(name => document.querySelector('.centre h1')?.textContent === name, { args: [title] });
}

async function overview(page, phone) {
  const layout = await page.eval(() => {
    const bounds = selector => document.querySelector(selector).getBoundingClientRect();
    const display = selector => getComputedStyle(document.querySelector(selector)).display;
    return {
      title: document.querySelector('.centre h1')?.textContent,
      brand: document.querySelector('.bar .brand')?.textContent,
      viewport: innerWidth,
      centreWidth: bounds('.centre').width,
      runBottom: bounds('.view-table[aria-label="Runs"] tbody tr').bottom,
      viewportHeight: innerHeight,
      overflow: document.documentElement.scrollWidth > innerWidth,
      layers: display('.layers'), pickers: display('.bar .load'), inspector: display('.inspector'),
      inbox: !!document.getElementById('squad-inbox'),
    };
  });
  assert.equal(layout.title, 'Overview');
  assert.equal(layout.brand, 'Sub0Squad');
  assert.equal(layout.layers, 'none');
  assert.equal(layout.pickers, 'none');
  assert.equal(layout.inspector, 'none');
  assert.ok(!layout.overflow);
  assert.ok(layout.runBottom < layout.viewportHeight);
  if (phone) assert.equal(layout.centreWidth, layout.viewport);
  else assert.ok(layout.centreWidth >= layout.viewport * .7);
  if (!['localhost', '127.0.0.1', '[::1]'].includes(url.hostname)) assert.equal(layout.inbox, false);
  console.log(`${phone ? 'phone' : 'desktop'} Overview`, layout);
}

const phone = await openPage({ url: url.href, width: 390, height: 844 });
try {
  await ready(phone);
  await overview(phone, true);
  await phone.eval(() => { document.documentElement.dataset.theme = 'dark'; });
  await capture(phone, 'phone-overview');
  await selectPage(phone, 'Attention');
  const table = await phone.eval(() => {
    const row = document.querySelector('.view-table tbody tr');
    return row ? { display: getComputedStyle(row).display, label: getComputedStyle(row.children[1], '::before').content } : null;
  });
  if (table) { assert.equal(table.display, 'grid'); assert.notEqual(table.label, 'none'); }
  await capture(phone, 'phone-attention');
  await selectPage(phone, 'Overview');
  await phone.click('.view-table[aria-label="Runs"] tbody tr td:first-child');
  await phone.waitFor(() => !document.getElementById('squad-inspector-drawer').hidden);
  assert.equal(await phone.eval(() => document.getElementById('squad-inspector-drawer').getBoundingClientRect().width), 390);
  await phone.click('.squad-inspector-close');
  await phone.waitFor(() => document.getElementById('squad-inspector-drawer').hidden);
  await phone.eval(() => [...document.querySelectorAll('.bar button')].find(button => button.textContent === 'Canvas tools').click());
  assert.notEqual(await phone.eval(() => getComputedStyle(document.querySelector('.layers')).display), 'none');
} finally { await phone.close(); }

const old = new URL(url);
old.hash = 'turn=1&centre=issues';
const evidence = await openPage({ url: old.href, width: 390, height: 844 });
try {
  await ready(evidence);
  assert.ok(await evidence.eval(() => location.hash.includes('centre=issues')));
  await selectPage(evidence, 'Overview');
  await overview(evidence, true);
} finally { await evidence.close(); }

const desktop = await openPage({ url: url.href, width: 1440, height: 900 });
try {
  await ready(desktop);
  await overview(desktop, false);
  await capture(desktop, 'desktop-overview');
} finally { await desktop.close(); }
