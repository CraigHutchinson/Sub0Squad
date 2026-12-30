Browser 3D ES modules with **vendored offline ThreeJS r170** and `GLTFLoader`:
- Use one import form in browser and `node --test` (the kit's Node resolver maps `/src/` and `/vendor/` to workspace root): `import * as THREE from '/vendor/three.module.min.js'` (`window.THREE` is undefined); `/vendor/GLTFLoader.js` for `.glb` assets from `/assets/`.
- `THREE.WebGLRenderer` (antialias, pixelRatio ≤ 2, `PCFSoftShadowMap`); on `resize` update `camera.aspect` and pass `false` as the third argument of `setSize`.
- Build scenes with `THREE.Group`, `MeshStandardMaterial`, directional shadow light + `HemisphereLight`, `scene.background`, `side: THREE.DoubleSide` on thin planes. Hide full-screen menus (`display: none`) after Start so `<canvas>` is reachable.
- Never swallow init errors; animate in `requestAnimationFrame`; `index.html` loads every module. Support touch and desktop; keep pure logic free of DOM/WebGL.
- Tests of moving 3D worlds: place targets relative to live entities (not fixed coordinates), step time explicitly, align waits to module lifetimes.
