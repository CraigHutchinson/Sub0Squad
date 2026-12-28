# Project Requests

Central registry of project prompts used for `sub0squad` runs and experiments.
Both request launchers accept a name from this directory or an explicit path. A file at the supplied path takes precedence over the registry.

| Name | File | Description |
|---|---|---|
| `browser-os` | [browser-os.txt](browser-os.txt) | Browser OS with 5+ apps, two 3D game experiments, animated procedural wallpapers, and a documented special feature in a single script |
| `calculator-cpp` | [calculator-cpp.txt](calculator-cpp.txt) | Scientific calculator in C++ with CMake and ctest |
| `calculator-py` | [calculator-py.txt](calculator-py.txt) | Scientific calculator in Python with unittest |
| `calculator-web` | [calculator-web.txt](calculator-web.txt) | Scientific calculator as a static web page (HTML, CSS, JS) with node tests |
| `emberwake-3d` | [emberwake-3d.txt](emberwake-3d.txt) | Original 3D space-and-canyon rail shooter with an AI pilot, targeting and combat, a boss and a HUD |
| `tennis-3d-championship` | [tennis-3d-championship.txt](tennis-3d-championship.txt) | Playable 3D WebGL2 tennis championship (Human vs AI, AI vs AI, 3-round bracket, scoring, history, restart) |

## Usage

```sh
# By name (resolved from docs/requests/<name>.txt)
scripts/new-request.sh my-run browser-os --dry-run

# Or by explicit path
scripts/new-request.sh my-run docs/requests/browser-os.txt --dry-run
```

## Reference Plans

Recorded JSON plans archived under [plans/](plans):

| Plan | Fixture / Variant |
|---|---|
| [plans/calculator-cpp.plan.json](plans/calculator-cpp.plan.json) | `calculator-cpp` (`cpp/app` split plan) |
| [plans/calculator-py.plan.json](plans/calculator-py.plan.json) | `calculator-py` (`py/app` split plan) |
| [plans/calculator-web-parallel.plan.json](plans/calculator-web-parallel.plan.json) | `calculator-web` parallel plan ([examples/calculator-web](../../examples/calculator-web/README.md)) |
| [plans/calculator-web-modular.plan.json](plans/calculator-web-modular.plan.json) | `calculator-web` modular plan |
| [plans/calculator-web-vcoarse.plan.json](plans/calculator-web-vcoarse.plan.json) | `calculator-web` coarse-grained plan |
