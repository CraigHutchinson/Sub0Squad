Browser 3D JavaScript (ES modules) with **vendored offline ThreeJS r170** and `GLTFLoader` in the workspace:
- Import ThreeJS in every 3D module via `import * as THREE from '/vendor/three.module.min.js'` (`window.THREE` is undefined); import `GLTFLoader` via `/vendor/GLTFLoader.js` when loading `.glb` assets from `/assets/`. A test's own page may import both.

Rendering and UX:
- Use `THREE.WebGLRenderer` with antialiasing, pixel ratio capped at 2, and `PCFSoftShadowMap` shadows. On `resize` set `camera.aspect` and give the renderer the window size with `false` as the third argument of `setSize`: a size read back from the canvas never grows again.
- Build scenes with `THREE.Group` hierarchies, `MeshStandardMaterial`, shadow-casting directional light + `HemisphereLight`, a backdrop (`scene.background`), and `side: THREE.DoubleSide` on thin planes so no face is culled.
- Hide a full-screen menu (`display: none`) after Start so `document.elementFromPoint(cx, cy)` reaches `<canvas>`.
- Never swallow an initialization error in an empty `catch`; make visual and DOM updates in `requestAnimationFrame`. `index.html` loads every module.
- Support touch as well as the desktop, and keep pure logic (rules, physics) free of DOM and WebGL.
