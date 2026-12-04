# Project Requests

Central registry of project prompts used for `sub0squad` runs and experiments.
Both `scripts/new-request.sh` and `scripts/new-request.ps1` resolve prompt names or paths from this directory.

| Name | File | Description |
|---|---|---|
| `browser-os` | [browser-os.txt](browser-os.txt) | Browser OS with 5+ apps, 2 functional 3D games (including a GTA clone), animated procedural wallpapers, and a documented special feature in a single script |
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
