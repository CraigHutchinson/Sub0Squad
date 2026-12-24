// The web kits' browser helper types what it is given. A character's code is a key code only for letters and digits: '.' is 46, Delete's, so a typed
// decimal once lost its point and a correct product failed its test. Without a browser on the machine there is nothing to check.
import assert from 'node:assert/strict';
import { openPage, findChrome } from '../registry/kits/web/app@1/files/tests/helpers/browser.mjs';
import { readFileSync } from 'node:fs';

const root = new URL('../registry/kits/web/', import.meta.url);
const helper = (kit) => readFileSync(new URL(kit + '/files/tests/helpers/browser.mjs', root), 'utf8');
assert.equal(helper('3d@1'), helper('app@1'), 'the two web kits carry one helper');

if (findChrome()) {
  const typed = "-1.5 (a%b) 'c' & #d $e !f \"g\"";
  const page = await openPage({ html: '<meta charset="utf-8"><input id="t">' });
  await page.click('#t');
  await page.type(typed);
  assert.equal(await page.eval(() => document.querySelector('#t').value), typed);
  // fill reaches its field whatever holds the focus, and replaces what was there
  await page.setContent('<input id="a" value="old"><button id="b">b</button>');
  await page.click('#b');
  await page.fill('#a', '-7.5');
  assert.equal(await page.eval(() => document.querySelector('#a').value), '-7.5');
  // a selector that matches nothing is said in words, with what the page has
  await assert.rejects(page.fill('#nope', '1'), /nothing matches #nope; the page has input#a/);
  await page.fill('#a', '');
  assert.equal(await page.eval(() => document.querySelector('#a').value), '');
  await page.close();
}
process.exit(0);
