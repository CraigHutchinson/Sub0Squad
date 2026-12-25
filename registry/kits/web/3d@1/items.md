Keep pure domain logic (physics, rules, scoring, progression, state) separated from 3D scene/mesh builders, camera/renderer, audio, and HUD/menus. Keep root app orchestration (`index.html` + optional single orchestrator module) cohesive: never split it into many mocked pass-through micro-modules.
An item that imports another item's file depends on that item.
One developer item writes index.html, with its tester item (the tests open it in the browser), and depends on the items whose modules it loads.
