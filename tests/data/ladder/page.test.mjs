import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';

// The page is read as text: there is no browser here.
const html = fs.readFileSync(new URL('../index.html', import.meta.url), 'utf8');

test('the page shows a count and has an increment and a reset button', () => {
  assert.match(html, /id="count"/);
  assert.match(html, /id="inc"/);
  assert.match(html, /id="reset"/);
});

test('the script defines render, increment and reset', () => {
  for (const name of ['render', 'increment', 'reset']) assert.match(html, new RegExp('function ' + name + '\\s*\\('));
});

test('style and script are inline: the page loads nothing else', () => {
  assert.match(html, /<style>/);
  assert.match(html, /<script>/);
  assert.doesNotMatch(html, /<script[^>]*\ssrc=/);
  assert.doesNotMatch(html, /<link[^>]*stylesheet/);
});

test('both buttons are wired to their functions', () => {
  assert.match(html, /getElementById\('inc'\)\.addEventListener\('click', increment\)/);
  assert.match(html, /getElementById\('reset'\)\.addEventListener\('click', reset\)/);
});
