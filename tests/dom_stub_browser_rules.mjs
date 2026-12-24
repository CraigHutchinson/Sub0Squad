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
assert.throws(() => createDom().add('input-a'), /FAKE-DOM MISUSE: add\(tag, props\)/);   // an id passed as the tag
assert.equal(createDom().add('input', { id: 'input-a' }).id, 'input-a');
console.log('the fake DOM refuses what a browser refuses, and does what it does');
