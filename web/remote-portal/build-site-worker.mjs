// Produces the dependency-free Site Worker entry from the same local browser assets and projection.
import { readFile, writeFile } from 'node:fs/promises';

const output = process.argv[2];
if (!output) throw new Error('Usage: node web/remote-portal/build-site-worker.mjs <worker/index.js>');
const read = name => readFile(new URL(name, import.meta.url), 'utf8');
const [html, css, app, demo, projection, worker] = await Promise.all(
  ['index.html', 'styles.css', 'app.mjs', 'demo.mjs', 'public-summary.mjs', 'site-worker.mjs'].map(read));
const demoHtml = html.replace('<body>', '<body data-demo="true">').replace('Remote overview</span>', 'Android preview · synthetic data</span>');
const assets = { '/': { type: 'text/html; charset=utf-8', body: html }, '/demo': { type: 'text/html; charset=utf-8', body: demoHtml },
  '/styles.css': { type: 'text/css; charset=utf-8', body: css }, '/app.mjs': { type: 'text/javascript; charset=utf-8', body: app },
  '/demo.mjs': { type: 'text/javascript; charset=utf-8', body: demo } };
await writeFile(output, `${projection}\n${worker}\nconst assets = ${JSON.stringify(assets)};\nexport default createSiteWorker(assets, publicSnapshot);\n`);
