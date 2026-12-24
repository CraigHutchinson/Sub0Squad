// The kits' fake DOM must not accept a write a browser refuses: code written to satisfy the fake then fails in the browser (intervention 150).
import { createDom } from '../registry/parts/dom-stub/files/tests/helpers/dom-stub.mjs';
import assert from 'node:assert/strict';
const { document } = createDom();
const b = document.createElement('button');
assert.equal(document.activeElement, document.body);
b.focus();
assert.equal(document.activeElement, b);
assert.throws(() => { document.activeElement = null; }, TypeError);
// and what a browser does, it does: code right in a browser failed against a fake that had no removeAttribute
const box = document.createElement('div'), one = document.createElement('input'), two = document.createElement('span');
box.appendChild(one);
one.setAttribute('aria-describedby', 'e');
assert.equal(one.hasAttribute('aria-describedby'), true);
one.removeAttribute('aria-describedby');
assert.equal(one.getAttribute('aria-describedby'), null);
assert.equal(one.toggleAttribute('required'), true);
one.after(two);
assert.deepEqual([box.firstChild, box.lastChild, one.nextElementSibling, two.parentElement], [one, two, two, box]);
box.replaceChildren(two);
assert.equal(box.firstChild, two);
// add() takes every element a browser has, custom ones too; an id given as the tag is a misuse once the id is looked for, and only then
for (const tag of ['blockquote', 'script', 'style', 'meta', 'circle', 'calc-display', 'input-a'])
  assert.equal(createDom().add(tag).tagName, tag.toUpperCase());
assert.throws(() => createDom().add('#input-a'), /S0Q-MISUSE: add\(tag, props\)/);
const misused = createDom();
misused.add('input-a');
assert.throws(() => misused.document.getElementById('input-a'), /S0Q-MISUSE: add\('input-a'\)/);
assert.throws(() => misused.document.querySelector('#input-a'), /S0Q-MISUSE: add\('input-a'\)/);
assert.equal(misused.document.getElementById('other'), null);   // what nothing made is null, as in a browser
const custom = createDom();
custom.add('calc-display', { id: 'calc-display' });
assert.equal(custom.document.getElementById('calc-display').tagName, 'CALC-DISPLAY');
assert.equal(custom.document.querySelector('calc-display').tagName, 'CALC-DISPLAY');
assert.equal(createDom().add('input', { id: 'input-a' }).id, 'input-a');
console.log('the fake DOM refuses what a browser refuses, and does what it does');
