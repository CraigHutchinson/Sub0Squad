Plan a modular 3D browser application using vendored offline ThreeJS (`vendor/three.module.min.js`).
- Keep pure domain logic (physics, rules, scoring, progression, state) separated from 3D scene/mesh builders, camera/renderer, audio, and HUD/menus.
- Keep root app orchestration (`index.html` + optional single orchestrator module) cohesive — never split orchestration into many mocked pass-through micro-modules.
- Provide a neutral stub in `scaffold` for every source module (exporting every symbol with `undefined`/empty bodies so `intent: new` tests fail on stubs before implementation).
- Include `index.html` in the final entry item, depending on all sibling `dev-*` modules so every authored module is wired into the live application.
