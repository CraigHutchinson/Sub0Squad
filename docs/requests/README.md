# Project Requests

Central registry of project prompts used for `sub0squad` runs and experiments.
Both request launchers accept a name from this directory or an explicit path. A file at the supplied path takes precedence over the registry.

| Name | File | Description |
|---|---|---|
| `browser-os` | [browser-os.txt](browser-os.txt) | Browser OS with 5+ apps, two 3D game experiments, animated procedural wallpapers, and a documented special feature in a single script |
| `calculator-cpp` | [calculator-cpp.txt](calculator-cpp.txt) | Scientific calculator in C++ with CMake and ctest |
| `calculator-py` | [calculator-py.txt](calculator-py.txt) | Scientific calculator in Python with unittest |
| `calculator-web` | [calculator-web.txt](calculator-web.txt) | Scientific calculator as a static web page (HTML, CSS, JS) with node tests |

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
| [plans/calculator-cpp.plan.json](plans/calculator-cpp.plan.json) | `calculator-cpp` (`cpp-cmake` split plan) |
| [plans/calculator-py.plan.json](plans/calculator-py.plan.json) | `calculator-py` (`py-unittest` split plan) |
| [plans/calculator-web-parallel.plan.json](plans/calculator-web-parallel.plan.json) | `calculator-web` parallel plan ([examples/calculator-web](../../examples/calculator-web/README.md)) |
| [plans/calculator-web-modular.plan.json](plans/calculator-web-modular.plan.json) | `calculator-web` modular plan |
| [plans/calculator-web-vcoarse.plan.json](plans/calculator-web-vcoarse.plan.json) | `calculator-web` coarse-grained plan |
