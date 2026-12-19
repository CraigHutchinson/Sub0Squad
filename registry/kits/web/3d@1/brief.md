Browser 3D JavaScript (ES modules) with **vendored offline ThreeJS r170** and `GLTFLoader` already in the workspace (zero internet, zero build step):
- Import ThreeJS in browser modules via `/vendor/three.module.min.js` (and `GLTFLoader` via `/vendor/GLTFLoader.js` when loading `.glb` assets from `/assets/`).
- Already in the workspace (do not recreate): `package.json` (`node --test`), `serve.mjs`, a stub `index.html`, `vendor/three.module.min.js`, `vendor/GLTFLoader.js`, and two test helpers:
  1. `tests/helpers/browser.mjs` — real headless Chrome with WebGL2: `import { openPage } from './helpers/browser.mjs'`; `openPage()` loads `index.html`, `openPage({ html })` loads custom HTML. Always close every page (`after(() => page.close())` or `finally`). Supports CSS selectors and `text=<label>` pseudo-selectors.
  2. `tests/helpers/dom-stub.mjs` — fast fake DOM for pure logic/physics/scoring tests that need no WebGL context.

3D Rendering & UX Invariants:
- Use `THREE.WebGLRenderer` with antialiasing, pixel ratio capped at 2, viewport sizing, and `PCFSoftShadowMap` shadows. Handle `resize` events so `camera.aspect` and canvas backing size stay crisp.
- Build rich 3D scenes with `THREE.Group` hierarchies, `MeshStandardMaterial`, directional sunlight (casting shadows) + `HemisphereLight`, a sky/environment backdrop (`scene.background`), and `side: THREE.DoubleSide` on thin planes so no faces vanish from backface culling.
- Hide any full-screen menu/splash overlay (`display: none`) after Start/Play so `document.elementFromPoint(cx, cy)` reaches `<canvas>`.
- Wire every authored module into the live application from `index.html` (no dead/orphaned modules) and drive real visual/DOM updates in `requestAnimationFrame`.
- Support desktop + touch controls where appropriate, and keep pure logic modules decoupled from DOM/WebGL for fast Node unit tests.
