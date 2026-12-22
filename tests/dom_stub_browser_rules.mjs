// The kits' fake DOM must not accept a write a browser refuses: code written to satisfy the fake then fails in the browser (intervention 150).
import { createDom } from '../registry/kits/web/app@1/files/tests/helpers/dom-stub.mjs';
import assert from 'node:assert/strict';
const { document } = createDom();
const b = document.createElement('button');
assert.equal(document.activeElement, document.body);
b.focus();
assert.equal(document.activeElement, b);
assert.throws(() => { document.activeElement = null; }, TypeError);
console.log('the fake DOM refuses what a browser refuses');
