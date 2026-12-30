# Development Setup

## Toolchain

C++23 (`std::expected`), CMake 3.24+ (4.4 tested), Ninja, git. Both **clang and GCC** are first-class on Linux: clang is the strict
reference compiler (`CMakeLists.txt`), and GCC builds with two diagnostics demoted from errors (`-Wno-error=array-bounds`,
`-Wno-error=format-truncation`). Pick one explicitly at configure time (below); a bare `cmake` run and the `default` preset set no
compiler, so they silently use the system default, and switching compiler means a fresh build directory.

| Where | Compiler | Versions exercised |
|---|---|---|
| Linux, local development (incl. WSL) | clang or GCC | clang 21, GCC 15 |
| Linux, CI smoke (`ci.yml`) | GCC | GCC 14 |
| Linux, CI full (`ci-full.yml`) | GCC and Clang | GCC 14, Clang 19 |
| Windows, native (local and CI full) | MinGW-w64 UCRT `gcc`/`g++` | MSYS2 current in CI (unversioned) |
| Local attestation (`.ci/local.json`) | GCC leg only | as installed locally; Linux clang is covered by the CI full tier, not by this check |

Not supported: MSVC and LLVM clang on Windows (it targets the MSVC runtime; the build uses GCC-style flags and MinGW's libstdc++),
and macOS (the POSIX backend reads `/proc`).

**No compiler-version floor is enforced.** `CMakeLists.txt` requires C++23 (extensions off) and `-Wall -Wextra -Werror`, but contains
no compiler-ID or version check, so the versions above are the ones exercised, not a declared minimum: an older clang/GCC is not
rejected at configure time and may instead fail during compilation. Whether to declare and enforce a floor is an open owner
decision (issue #19, D7).

## Dependencies & CPM

- `cmake/dependencies.cmake` uses `CPMAddPackage`. During dev, Sub0 libraries follow `main` (`NO_CACHE` so new build dirs fetch latest); of the third-party code only `simdjson` is pinned to an exact commit and CPM.cmake itself to a version + SHA-256 (`cmake/get_cpm.cmake`); Boost is not a dependency at all (the Boost.Beast migration in [../core/backlog.md](../core/backlog.md) is unbuilt), and `Version.cmake` follows its default branch like the Sub0 libraries; releases pin tags.
- **Local overrides:** `CPM_<Name>_SOURCE` overrides `GIT_TAG` for sibling checkouts. The list `scripts/dev-env.sh` exports (`Sub0Pipeline`, `Sub0Pub`, `Sub0Log`, `Sub0ECS`, `Sub0Math`, `Sub0Perf`, `Sub0MemPage`, `Sub0TieredCache`, `Sub0HexGrid`, `Sub0Physics`, `Sub0Platform`, `Sub0Canvas`) is the family-wide dev-env set; this repo declares only `Sub0Pipeline`, `Sub0Pub`, `Sub0Perf`, `Sub0Platform` and `Sub0Canvas` (plus `simdjson` and `Version.cmake`), so the other overrides are inert here. **Keep `CPM_Sub0Canvas_SOURCE` set** so Canvas fixes apply on next build without re-tagging.
- Linux: `. scripts/dev-env.sh` (sets `SUB0_GITHUB_DIR` to the parent folder, overridable via `SUB0_GITHUB_DIR_OVERRIDE`; or `~/.config/sub0/cpm-env.sh`) exports `CPM_*_SOURCE` and `CPM_SOURCE_CACHE=$HOME/.cache/CPM`. Windows: user env vars `CPM_SOURCE_CACHE=%USERPROFILE%\.cache\cpm` and `CPM_<Name>_SOURCE=<GitHub>\<Name>`.
- Clean-CI configure (fetch `main` without local overrides):
  ```sh
  env $(env | grep -oE '^CPM_[A-Za-z0-9._]+' | sed 's/^/-u /') cmake -S . -B out/build/latest -G Ninja -DCMAKE_BUILD_TYPE=Release
  ```
- Record dependency revisions with any measurement: `git -C <build>/_deps/<name>-src rev-parse --short HEAD`.

## Building (Linux, Windows, WSL)

- **Linux (clang or GCC — choose explicitly; the preset/bare configure would use the system default):**
  ```sh
  . scripts/dev-env.sh
  # clang:
  cmake -S . -B out/build/dev -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
  # or GCC:
  # cmake -S . -B out/build/dev-gcc -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
  nice cmake --build out/build/dev -j$(nproc)
  ctest --test-dir out/build/dev --output-on-failure -L smoke
  ```
- **Native Windows (MinGW-w64 UCRT PowerShell):**
  ```powershell
  cmake -S . -B out/build/mingw -G Ninja -DCMAKE_CXX_COMPILER=g++ -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
  cmake --build out/build/mingw -j$(nproc)
  ctest --test-dir out/build/mingw --timeout 900 --output-on-failure -L smoke
  ```
  MinGW lacks ASan/UBSan runtimes; the `ctest` runner probes and skips them.
- **WSL:** clone/sync inside WSL (never build on `/mnt/c` or `/mnt/d`). Ensure LF line endings (`.gitattributes`). Use `-DSUB0PERF_HOST=<name>-wsl` so WSL baselines don't collide with native ones. For WSL→Windows engine access on `127.0.0.1:8092`, enable `networkingMode=mirrored` under `[wsl2]` in `%UserProfile%\.wslconfig`.
- **Benchmarks (`Sub0Perf`):** `cmake --build out/build/dev --target Sub0Squad_Bench_check` (or `_baseline`). `SUB0PERF_GIT_HOOKS` and `SUB0PERF_ON_BUILD` are off by default.

## Qt 6 (the window kit, `cpp/qt-app@1`)

The harness itself does not use Qt; projects of the window kit do. Install the development packages (Debian and Ubuntu: `qt6-base-dev`), or unpack them under
a prefix and name it: `export SUB0SQUAD_QT=<prefix>` (the directory that holds `lib/`), for the daemon and for `ctest`. `sub0squad doctor` says what it found.
Without Qt 6, `test_window_drive`, `test_window_validator` and `test_calculator_qt_accept` test only what needs none, and say so.

## Test Tiers & CI

Every test requires `build_current` (Ninja builds fail with `STALE BUILD` on unbuilt edits; Windows prints `LINK WILL FAIL` if a running binary holds the `.exe`). Always build all targets before `ctest`.

While working, `ctest --test-dir BUILD $(scripts/select_tests.py BUILD)` runs only what the changed files can affect (documents, one test's source, a
script its tests name); any source, header, registry or build change still runs everything, since every test is handed the whole program. The gate is
unchanged.

Tests carry one tier (`smoke`/`full`) and one area label in `cmake/TestTiers.cmake` (unlabelled tests fail configure):

| Area | Smoke (`-L smoke`, ~30 s) | Full adds (`ctest --preset full`, ~13 min) |
|---|---|---|
| `structure` | `build_current`, `layering`, `test_reporting`, `dependency_selftest`, `link_presentation`, `test_topic`, `test_cli_docs` | remaining `link_*` proofs |
| `kernel` | `test_job_spec`, `test_journal` | `job_store`, `shim`, `idle`, `host_guard`, `archive`, `adapter`, `m0_graph_growth` (POSIX) |
| `workflow` | `test_coverage`, `test_policy`, `test_workflow`, `test_workflow_outcomes`, `test_workflow_checkpoints`, `test_plan` | `workflow_stages`, `workflow_mends`, `process`, `predicate`, `stance`, `clarify`, `design` |
| `harness` | `test_qa` | `platforms`, `project`, `window_drive` |
| `agents` | `test_agent`, `test_mends`, `test_mends_harness`, `test_fork_text` | `canvas_agent`, `fork`, `planner`, `ladder`, `blocks`, `stream`, `agent_sandbox`, `agent_multi_sandbox` |
| `portal` | `test_portal`, `test_portal_page` (node) | `wizard` |
| `e2e` | `test_e2e` | `readme`, `scenarios`, `executors`, `single_file`, `heal`, `nearpass`, `thrash` |

Presets (`CMakePresets.json`, dir `out/build/default`): `cmake --preset default`, `cmake --build --preset default`, `ctest --preset quick` (smoke) or `ctest --preset full`. Tests bind port `0` (`SUB0SQUAD_PORTAL_PORT=0`) and private temp `SUB0SQUAD_HOME`, set `SUB0SQUAD_EXIT_WITH` for leak-free teardown, and time out CLI→daemon calls after 30 s (`SUB0SQUAD_REPLY_TIMEOUT`).

- **CI:** `ci.yml` runs smoke (Linux GCC 14) on pushes to `main` and on PRs; docs-only changes skip the push run only (PRs have no paths-ignore, so a docs-only PR still builds). `ci-full.yml` runs full (Linux GCC 14 + Clang 19, Windows MinGW-w64 UCRT) on `v*`/`milestone/*` tags, `ci:full` PRs, weekly, or dispatch. PR labels honoured by the workflows in this repo: `ci:full`, `ci:local-verified`, `ci:skip` (`ci:release` appears in no workflow here); repo var `CI_MODE` (`off`/`smoke`/`full`).
- **Pre-push gate:** `git config core.hooksPath .githooks` scans for private repo names (`~/.config/kismo/private-names.txt`) and runs quick tier (skipped for docs-only). Verify the hook with `python ../CraigHutchinson.github/tools/ci/hook_check.py --repo .`. Local attestation: `python ../CraigHutchinson.github/tools/ci/local_ci.py --level quick|full`.

## Local Engine & Running a Request

- **Current local engine (Basalt 0.6.2 + Inkling 2 Mini):**
  ```powershell
  <basalt>/Basalt.exe serve --config "<repo>\Basalt-Inkling2.config"
  ```
  Profiles (`--max-context` / `--parallel`): `32768/4` (benchmarked: 6.9 GB VRAM, 37 tok/s solo / 49 tok/s ×4), `24576/6`, `49152/2`, `98304/1`. Legacy Windows CUDA setup: `python -m sub0llmengine start|status|serve` from sibling `Sub0LlmEngine`.
- **Run a request** (build `out/build/latest` first; scripts query `/props` for slots/context/model and never start the engine):
  ```sh
  scripts/new-request.sh browser-os-1 docs/requests/browser-os.txt [--dry-run] [--wait 7200]
  # PowerShell: ./scripts/new-request.ps1 browser-os-1 docs/requests/browser-os.txt [-DryRun] [-Wait 7200]
  scripts/start-daemon.sh browser-os-1 [stop]   # or ./scripts/start-daemon.ps1 browser-os-1 [-Stop]
  ```
  Env overrides: `SUB0SQUAD_ENGINE_URL` (default `http://127.0.0.1:8092/v1`), `SUB0SQUAD_ENGINE`, `SUB0SQUAD_MAX_TOKENS`, `SUB0SQUAD_PORTAL_PORT`.
- **Hosted smoke bridge (owner-requested runs ONLY; prompts leave machine):**
  ```sh
  python validation/engines/claude_bridge.py --send-off-machine --port 8193 --max-calls 60 --log out/runs/haiku-smoke/bridge
  ```
  Model-free check: `python validation/engines/test_claude_bridge.py`.
- **Hosted Qwen bridges (owner-requested runs only):** PAYG on port 8095 (four slots) and Token Plan on port 8096 (two slots).
  The [QwenCloud runbook](../proving/qwen-smoke.md#pay-as-you-go-and-token-plan) covers secure local key entry, detached user services, engine routing, budgets and readiness checks.

## Compact Run Monitoring and Isolated T0/T1 Operator Session

- **Monitor:** `python -B validation/tiers/watch_run.py OUT_DIR [--after CURSOR --wait 30 [--wake failure]] [--details CASE/run-N] [--limit N]` (works on T0, T1/T2 homes with `--exe PATH --workflow w-000001`, product tiers, and `campaign.jsonl`).
- **Isolated T0/T1 session** (Git Bash; repo-wide lock `out/runs/t0.lock` prevents concurrent T0 runs):
  ```sh
  set -o pipefail
  session=$(mktemp -d "$PWD/out/runs/operator-$(date +%Y%m%d-%H%M%S)-XXXXXX")
  cp out/build/default/sub0squad.exe "$session/sub0squad.exe"
  export T0_EXE="$session/sub0squad.exe" T0_OUT="$session/t0" T0_PROCESS_PROFILE=simple
  export SUB0SQUAD_EDIT_ADDRESS=visible-range T0_SEED_START=5101 T0_ATTEMPTS=1
  export T0_DO_ARGS='--max-tokens 3000 --repair-turns 2'
  engine='qwen35=http://127.0.0.1:8092/v1,model=qwen35,ctx=131072,slots=4,thinking=0,cache=0'
  T0_COST_MODE=enforce bash validation/tiers/run_t0.sh . "$engine" 3 2>&1 | tee "$session/t0.log"
  # After enforced T0 PASS (T0_COST_MODE=measure writes non-admitting gate-measure.json):
  TIER_OUT="$session/t1" TIER_WAIT_SECONDS=1800 bash validation/tiers/run_tier.sh . 1 "$engine" 2>&1 | tee "$session/t1.log"
  ```
  Other tier commands: `make_t0.py . --list`, `check_t0.sh . <workspace>`, `gate_t0.py . --engine <name>`. See [../proving/block-proving-grounds.md](../proving/block-proving-grounds.md).

## Machine-wide leases for submitted jobs

Use `sub0squad submit --machine-lease exclusive -- <command> [args...]` for a job that needs the machine to
itself and relies on Squad to acquire the lease. Submit a command that acquires its own machine lease
without the option. Use `shared` for work that may overlap other shared holders but must yield to exclusive timing.
A JSON job specification can set `"machineLease": "exclusive"` or `"shared"`. Jobs opt in individually.

The shim acquires the [ADR 0005 lease](https://github.com/CraigHutchinson/.github/blob/main/docs/decisions/0005-machine-scheduling.md)
before starting the process and holds it while teardown runs. Check the exit record for surviving processes when
teardown could not be verified. A busy lease fails the job at startup and reports the holder in the job's standard-error
log. Resubmitting after the holder exits retries admission.
