// The web kits' browser helper types what it is given. A character's code is a key code only for letters and digits: '.' is 46, Delete's, so a typed
// decimal once lost its point and a correct product failed its test. Without a browser on the machine there is nothing to check.
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { withPage, findChrome } from '../registry/parts/browser/files/tests/helpers/browser.mjs';

if (findChrome()) {
  const typed = "-1.5 (a%b) 'c' & #d $e !f \"g\" é \u{1F600}";
  await withPage({ html: '<meta charset="utf-8"><input id="t">' }, async (page) => {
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
    await page.setContent('<input id="a"><input id="n" type="number">');
    await assert.rejects(page.fill('#n', '2,5'), /S0Q-MISUSE: page\.fill: the number field #n keeps "25" of "2,5"/);
    await page.fill('#n', '2e');   // bad input, which a person can type: the field holds no value and that is what a test is after
    await page.fill('#n', '2.5');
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
    await assert.rejects(page.waitFor('() => window.ready'), /S0Q-MISUSE: page\.waitFor received a stringified arrow function/);
    await assert.rejects(page.waitFor('#start-menu'), /S0Q-MISUSE: page\.waitFor takes a JS predicate function, not a CSS selector/);
    await assert.rejects(withPage({ html: '<p>x</p>' }), /S0Q-MISUSE: withPage\(options, fn\) requires a callback function/);
    await assert.rejects(page.click('#nope'), /^Error: nothing visible matches #nope/);
    await assert.rejects(page.click(100, 50), /100 is no place: give a selector or \{ x, y \}/);
    await assert.rejects(page.press('Entr'), /'Entr' is no key this helper knows: .*Enter/);
    await assert.rejects(page.press('a+b'), /'a' is not held with another key; .*Control/);
    // every failure ends in one line that says which page it was, whether it was in order, and what the elements it is about hold (calc-haiku-full-6: thirty
    // attempts at "not true within 5000 ms" of a page that was the scaffold's stub)
    const failed = async (act) => { try { await act(); } catch (e) { return e.message.split('\n').at(-1); } assert.fail('it did not fail'); };
    await page.setContent('<p id="p">one\n  two</p><input id="i" value="7"><button id="b" aria-pressed="false">b</button><script>console.log("began")</script>');
    assert.equal(await failed(() => page.waitFor(() => document.getElementById('p').textContent === 'three', { timeout: 50 })),
      'the page: /__page.html; page errors: none; console: began; scripts loaded: none; #p holds "one two"');
    assert.match(await failed(() => page.waitFor("document.querySelector('#b').getAttribute('aria-pressed') === 'true'", { timeout: 50 })), /; #b holds "b" aria-pressed="false"$/);
    assert.match(await failed(() => page.waitFor((id, want) => document.getElementById(id).value === want, { timeout: 50, args: ['i', '8'] })), /scripts loaded: none; #i holds "7"$/);
    assert.match(await failed(() => page.eval(() => document.querySelector('#gone').value)), /^the page: .*; #gone is not on the page$/);
    await page.eval(() => { for (let i = 0; i < 9; i++) console.error('wrong '.repeat(99)); document.getElementById('p').textContent = 'long '.repeat(999); });
    for (const act of [() => page.click('#nope'), () => page.fill('#nope', '1'), () => page.pixels('#nope'), () => page.waitFor(() => document.getElementById('p') === 1, { timeout: 50 })]) {
      const line = await failed(act);
      assert.match(line, /^the page: \/__page\.html; page errors: wrong .* and 6 more; console: wrong /);
      assert.ok(line.length < 1000, `${line.length}`);
    }
    // a text is found in whatever shows it, a control before anything else; the notice of a page without scripts too (calc-haiku-full-9: a correct page was refused)
    await page.setContent('<h1>Title</h1><button id="b"><span>Go</span></button><p>Go</p><section><p id="n">A <b>bold</b> note</p></section><p hidden>Gone</p>');
    const same = async (text, css) => assert.deepEqual(await page.box('text=' + text), await page.box(css));
    await same('title', 'h1');
    await same('Go', '#b');
    await same('a bold note', '#n');
    assert.equal(await page.box('text=Gone'), null);
    await page.click('text=Title');
    await page.setContent('<main>x</main><noscript><p>Needs JavaScript.</p></noscript>');
    assert.equal(await page.box('text=Needs JavaScript.'), null);
    await page.send('Emulation.setScriptExecutionDisabled', { value: true });
    await page.reload();
    assert.ok((await page.box('text=Needs JavaScript.')).height > 0);
    await page.send('Emulation.setScriptExecutionDisabled', { value: false });
    await page.setContent('<p id="p">x</p>');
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
      await withPage({ root }, async (served) => {
        await served.waitFor(() => document.readyState === 'complete');
        assert.deepEqual([...served.errors].sort(), ['script did not load: /gone.js (status 404)', 'script did not load: /gone2.js (status 404)', 'style sheet did not load: /gone.css (status 404)']);
        assert.match(await failed(() => served.click('#nope')), /^the page: \/index\.html; page errors: .*did not load.*; scripts loaded: \/a\.js$/);
        await assert.rejects(served.eval(() => fetch('/%').then((r) => { throw new Error('status ' + r.status); })), /status 400/);   // no path: refused, and the test process lives
      });
      await withPage({ url: pathToFileURL(join(root, 'index.html')).href }, async (fromDisk) => {
        assert.equal(fromDisk.errors.length, 3);
        assert.match(fromDisk.errors.join('\n'), /script did not load: file:.*\/a\.js \(a page opened from disk \(file:\) cannot load a module/);
      });
    } finally { rmSync(root, { recursive: true, force: true }); }
  });
  await withPage({ path: 'package.json', root: new URL('../registry/parts/web-page/files', import.meta.url).pathname }, async (named) => {
    assert.equal(await named.eval(() => JSON.parse(document.body.innerText).type), 'module');
  });
  await assert.rejects(withPage({ html: '<p>x</p>' }, async () => { throw new Error('boom'); }), /boom/);
}
process.exit(0);
