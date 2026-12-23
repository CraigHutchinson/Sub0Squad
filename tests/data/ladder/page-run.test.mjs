import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import { createDom } from './helpers/dom-stub.mjs';

// A test that RUNS the page's inline script against the harness's fake DOM, so a function that parses but throws is found by a test and not only by a reader.
const html = fs.readFileSync(new URL('../index.html', import.meta.url), 'utf8');
const script = (html.match(/<script>([\s\S]*?)<\/script>/) || [])[1] ?? '';

function load() {
  const { document, add } = createDom();
  add('output', { id: 'count' });
  add('button', { id: 'inc' });
  add('button', { id: 'reset' });
  const context = vm.createContext({ document, String });
  vm.runInContext(script + '\nthis.increment = increment; this.reset = reset; this.current = () => count;', context);
  return { document, context };
}

test('increment adds one and shows it', () => {
  const { document, context } = load();
  context.increment();
  assert.equal(context.current(), 1);
  assert.equal(document.getElementById('count').textContent, '1');
});

test('reset sets the count to zero and shows it', () => {
  const { document, context } = load();
  context.increment();
  context.increment();
  context.reset();
  assert.equal(context.current(), 0);
  assert.equal(document.getElementById('count').textContent, '0');
});
