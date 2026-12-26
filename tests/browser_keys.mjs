// The web kits' browser helper types what it is given. A character's code is a key code only for letters and digits: '.' is 46, Delete's, so a typed
// decimal once lost its point and a correct product failed its test. Without a browser on the machine there is nothing to check.
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { openPage, findChrome } from '../registry/parts/browser/files/tests/helpers/browser.mjs';

if (findChrome()) {
  const typed = "-1.5 (a%b) 'c' & #d $e !f \"g\" é \u{1F600}";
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
  // goto takes what a link takes; a change of the fragment alone keeps the page, as a browser does (calc-haiku-full-4: a bare '#...' failed twelve attempts)
  await page.setContent('<title>one</title><p id="p">x</p>');
  await page.eval(() => { window.kept = true; });
  await page.goto('#op=modulo');
  assert.deepEqual(await page.eval(() => [location.hash, window.kept]), ['#op=modulo', true]);
  await page.reload();
  assert.deepEqual(await page.eval(() => [location.hash, window.kept ?? null]), ['#op=modulo', null]);
  await page.goto('__page.html?x=1');
  assert.equal(await page.eval(() => location.pathname + location.search), '/__page.html?x=1');
  await page.goto(page.origin + '/__page.html#a=1');
  assert.equal(await page.eval(() => location.hash), '#a=1');
  await assert.rejects(page.goto('http://'), /page\.goto: "http:\/\/" is no address; give a path/);
  // each refusal says what is taken, in the test's own terms
  await assert.rejects(page.waitFor(500), /takes a condition .* not 500/);
  await assert.rejects(page.click('#nope'), /^Error: nothing visible matches #nope/);
  await assert.rejects(page.click(100, 50), /100 is no place: give a selector or \{ x, y \}/);
  await assert.rejects(page.press('Entr'), /'Entr' is no key this helper knows: .*Enter/);
  await assert.rejects(page.press('a+b'), /'a' is not held with another key; .*Control/);
  // the names a key is often called by reach the page as the key
  await page.eval(() => { window.keys = []; addEventListener('keydown', (e) => window.keys.push([e.key, e.ctrlKey, e.keyCode])); });
  for (const chord of ['Esc', 'Ctrl+k', 'Space', 'F5', '+']) await page.press(chord);
  assert.deepEqual(await page.eval(() => window.keys), [['Escape', false, 27], ['k', true, 75], [' ', false, 32], ['F5', false, 116], ['+', false, 0]]);
  // what a page asks for and does not get is an error of the page: scripts, the modules they import and style sheets, by either way of opening it; a missing
  // picture is not (calc-haiku-full-5: a page opened from disk ran none of its modules and held "no script errors")
  const root = mkdtempSync(join(process.env.S0Q_SCRATCH || tmpdir(), 's0q-unloaded-'));
  try {
    writeFileSync(join(root, 'index.html'), '<link rel="stylesheet" href="gone.css"><script src="gone.js"></script><script type="module" src="./a.js"></script><img src="gone.png">');
    writeFileSync(join(root, 'a.js'), "import './gone2.js';\n");
    const served = await openPage({ root });
    await served.waitFor(() => document.readyState === 'complete');
    assert.deepEqual([...served.errors].sort(), ['script did not load: /gone.js (status 404)', 'script did not load: /gone2.js (status 404)', 'style sheet did not load: /gone.css (status 404)']);
    await served.close();
    const fromDisk = await openPage({ url: pathToFileURL(join(root, 'index.html')).href });
    assert.equal(fromDisk.errors.length, 3);
    assert.match(fromDisk.errors.join('\n'), /script did not load: file:.*\/a\.js \(a page opened from disk \(file:\) cannot load a module/);
    await fromDisk.close();
  } finally { rmSync(root, { recursive: true, force: true }); }
  await page.close();
  const named = await openPage({ path: 'package.json', root: new URL('../registry/parts/web-page/files', import.meta.url).pathname });
  assert.equal(await named.eval(() => JSON.parse(document.body.innerText).type), 'module');
  await named.close();
}
process.exit(0);
