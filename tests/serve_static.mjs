// The web kits' static server: a request that is no path is refused and the server lives on, and no spelling of a path reaches the tests or leaves the project.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import http from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { startServer } from '../registry/parts/web-page/files/serve.mjs';

const base = mkdtempSync(join(tmpdir(), 's0q-serve-')), root = join(base, 'app');
mkdirSync(join(root, 'tests'), { recursive: true });
mkdirSync(join(base, 'app-other'));
writeFileSync(join(root, 'index.html'), 'the page');
writeFileSync(join(root, 'a b.js'), 'a script');
writeFileSync(join(root, 'tests', 'x'), 'a test');
writeFileSync(join(base, 'secret'), 'outside');
writeFileSync(join(base, 'app-other', 'x'), 'beside');
const server = await startServer(0, root);
// Sent as written: fetch would tidy the path first.
const get = (path) => new Promise((done, failed) => http.get({ host: '127.0.0.1', port: server.address().port, path, agent: false }, (res) => {
  let text = '';
  res.on('data', (part) => { text += part; }).on('end', () => done([res.statusCode, text]));
}).on('error', failed));
try {
  for (const path of ['/%', '/%E0%A4%A', '//', '/%00', '/tests/x', '/%2Ftests/x', '/%2ftests%2fx', '//tests/x', '/./tests/x', '/a/../tests/x', '/a%2F..%2Ftests/x', '/%5Ctests%5Cx', '/Tests/x', '/tests',
    '/../secret', '/%2e%2e/secret', '/..%2Fsecret', '/..%5Csecret', '/../app-other/x', '/none'])
    assert.equal((await get(path))[0], 404, path);
  assert.deepEqual(await get('/'), [200, 'the page']);
  assert.deepEqual(await get('/index.html?x=1'), [200, 'the page']);
  assert.deepEqual(await get('/a%20b.js'), [200, 'a script']);
} finally {
  server.close();
  rmSync(base, { recursive: true, force: true });
}
