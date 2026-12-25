Browser 3D JavaScript (ES modules) with **vendored offline ThreeJS r170** and `GLTFLoader` already in the workspace (zero internet, zero build step):
- Import ThreeJS in every 3D module via `import * as THREE from '/vendor/three.module.min.js'` (never `window.THREE` or `globalThis.THREE`, which are undefined in ES modules); import `GLTFLoader` via `/vendor/GLTFLoader.js` when loading `.glb` assets from `/assets/`. A test's own page may import both.

3D Rendering & UX Invariants:
- Use `THREE.WebGLRenderer` with antialiasing, pixel ratio capped at 2, viewport sizing, and `PCFSoftShadowMap` shadows. On `resize` set `camera.aspect` and give the renderer the window size with `false` as the third argument of `setSize`: a size read back from the canvas never grows again.
- Build rich 3D scenes with `THREE.Group` hierarchies, `MeshStandardMaterial`, shadow-casting directional sunlight + `HemisphereLight`, a sky/environment backdrop (`scene.background`), and `side: THREE.DoubleSide` on thin planes so no face is culled.
- Hide any full-screen menu/splash overlay (`display: none`) after Start/Play so `document.elementFromPoint(cx, cy)` reaches `<canvas>`.
- Wire every authored module into the live application from `index.html`, never swallow initialization errors in an empty `catch`, and drive real visual/DOM updates in `requestAnimationFrame`.
- Support desktop + touch controls where appropriate, and keep pure logic (physics, rules, scoring) free of DOM and WebGL.
