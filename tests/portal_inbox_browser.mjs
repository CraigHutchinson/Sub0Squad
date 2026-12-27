// The portal's inbox in a real browser (web/squad-boot.js): a request shows its detail and offers its options as buttons, and an option that carries a
// resolution sends it. A rule on trial is judged with uphold or retry; an answer in words alone once voided the worker's charged attempts, so a request
// that judges a rule has no plain Answer. Without a browser on the machine there is nothing to check.
// Invoked by ctest as `test_portal_inbox_browser`: node portal_inbox_browser.mjs <repository root>
import assert from 'node:assert/strict';
import { withPage, findChrome } from '../registry/parts/browser/files/tests/helpers/browser.mjs';

const root = process.argv[2];
if (!root) { console.error('usage: node portal_inbox_browser.mjs <repository root>'); process.exit(64); }

if (findChrome()) {
  // squad-boot.js exports its controls, without starting the viewer, where a `module` is defined.
  await withPage({ root, html: '<meta charset="utf-8"><body><script>window.module = { exports: {} };</script><script src="/web/squad-boot.js"></script></body>' }, async (page) => {
    await page.eval(async () => {
      const trial = {
        id: 'r-2', status: 'open', kind: 'blocker', title: "Rule supplied-uses of the gate of 'a' is disputed", detail: 'GATE FAIL: tests/app_test.py relies on `run_app`\n  line 3: x',
        needsResolution: true, options: ['retry', 'uphold', 'stop the workflow'],
        choices: [{ option: 'retry', resolution: 'retry' }, { option: 'uphold', resolution: 'uphold' }, { option: 'stop the workflow', resolution: 'stop' }],
      };
      const contract = {
        id: 'r-3', status: 'open', kind: 'proposal', title: "contract request of 'b' (failed)", detail: 'add a field', needsResolution: false,
        options: ['revise the contract', 'decline'], choices: [{ option: 'revise the contract', resolution: '' }, { option: 'decline', resolution: '' }],
      };
      const status = { workflows: { workflows: [{ id: 'w-000001', state: 'running', requests: [trial, contract] }] }, jobs: { jobs: [] } };
      window.sent = [];
      const dock = window.module.exports.mountControls(document, {}, (source, command, request) => { window.sent.push({ command, request }); return { ok: true }; },
        () => true, async () => status);
      document.body.append(dock.panel);
      dock.panel.open = true;
      await dock.refresh();
    });
    const requests = await page.eval(() => [...document.querySelectorAll('.squad-request')].map((r) => ({
      text: r.textContent, detailOpen: r.querySelector('details')?.open ?? null,
      buttons: [...r.querySelectorAll('button')].map((b) => b.textContent + '=' + (b.dataset.resolution ?? '')),
    })));
    assert.equal(requests.length, 2);
    // The trial: its detail is open and readable, its options are its only buttons.
    assert.ok(requests[0].text.includes('line 3: x') && requests[0].detailOpen === true, JSON.stringify(requests[0]));
    assert.deepEqual(requests[0].buttons, ['retry=retry', 'uphold=uphold', 'stop the workflow=stop']);
    // An answer in words keeps its Answer button; its options are put into the box.
    assert.deepEqual(requests[1].buttons, ['revise the contract=', 'decline=', 'Answer=']);
    assert.equal(requests[1].detailOpen, false);

    // Uphold with nothing typed: the option is the answer, and the resolution is sent.
    await page.click('.squad-request:nth-of-type(1) button[data-resolution="uphold"]');
    await page.waitFor(() => window.sent.length === 1);
    assert.deepEqual(await page.eval(() => window.sent[0]), { command: 'inbox.answer', request: { workflow: 'w-000001', rid: 'r-2', answer: 'uphold', resolution: 'uphold' } });
    // Retry with the owner's words: they are the answer.
    await page.fill('input[aria-label="Answer to r-2"]', 'repaired the rule');
    await page.click('.squad-request:nth-of-type(1) button[data-resolution="retry"]');
    await page.waitFor(() => window.sent.length === 2);
    assert.deepEqual(await page.eval(() => window.sent[1].request), { workflow: 'w-000001', rid: 'r-2', answer: 'repaired the rule', resolution: 'retry' });
    // An option in words is not sent on its own: it fills the box, and Answer sends it with no resolution.
    await page.click('.squad-request:nth-of-type(2) button[data-resolution=""]');
    assert.equal(await page.eval(() => document.querySelector('input[aria-label="Answer to r-3"]').value), 'revise the contract');
    assert.equal(await page.eval(() => window.sent.length), 2);
    await page.click('.squad-request:nth-of-type(2) button:last-of-type');
    await page.waitFor(() => window.sent.length === 3);
    assert.deepEqual(await page.eval(() => window.sent[2].request), { workflow: 'w-000001', rid: 'r-3', answer: 'revise the contract' });
  });
}
process.exit(0);
