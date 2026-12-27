// The project's static server, for the integrator's check and for a person (`node serve.mjs 8080`). Tests do not use it: tests/helpers/browser.mjs serves
// the workspace itself.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const types = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.json': 'application/json' };

/** The file a request names under `root`, null when it names none to serve. Decoded and normalised before anything is checked: no spelling of a path
 * (`/%2Ftests/x`, `/a/../tests/x`) passes a check that another fails. */
function fileOf(root, requested) {
  let rel;
  try { rel = path.posix.normalize(decodeURIComponent(new URL(requested, 'http://localhost').pathname).replaceAll('\\', '/')); } catch { return null; }
  if (rel.includes('\0') || /^\/tests(\/|$)/i.test(rel)) return null;
  const file = path.join(root, rel.endsWith('/') ? rel + 'index.html' : rel);
  return file.startsWith(path.join(root, path.sep)) ? file : null;
}

export function startServer(port = 0, root = path.dirname(fileURLToPath(import.meta.url))) {
  const base = path.resolve(root);
  const server = http.createServer((req, res) => {
    const file = fileOf(base, req.url);
    if (!file) { res.writeHead(404); res.end('not found'); return; }
    fs.readFile(file, (err, data) => {
      if (err) { res.writeHead(404); res.end('not found'); return; }
      res.writeHead(200, { 'Content-Type': types[path.extname(file)] || 'application/octet-stream' });
      res.end(data);
    });
  });
  return new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(port, '127.0.0.1', () => { server.off('error', reject); resolve(server); });
  });
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const server = await startServer(Number(process.argv[2] || 8080));
  console.log('http://127.0.0.1:' + server.address().port);
}
