# Sub0Squad (working title)

**Many small minds, one whole solution.** Sub0Squad takes a request in plain words and has a squad of model workers on your own machine deliver a working
project: it plans the work, writes it in parallel, and accepts only what builds and passes its gates.

Instead of flooding small-model workers with whole files, workers collaborate through [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) folded views and section-level edits—keeping parallel multi-agent edits conflict-safe across single-file or multi-file layouts and inside a 16k budget (**41.7%–50.6% fewer prompt tokens** and **21%–32% lower peak context** vs standard file editing on multi-agent sandboxes; see [evidence & plots](#demonstrated-effectiveness-multi-agent-sandboxes), [full shootout & matrix](docs/proving/mcp-shootout.md), and [raw catalogue](validation/antigravity_sandbox/failure_catalogue.json)).

**Experimental, no release.** What works and what does not is in [Status](#status). The name is a placeholder.

| I want to | go to |
|---|---|
| try it without a model | [First use](#first-use-no-model) |
| see multi-agent savings & plots | [Demonstrated Effectiveness (plots & tables)](#demonstrated-effectiveness-multi-agent-sandboxes) |
| build something with my local model | [Run a request on a local model](#run-a-request-on-a-local-model) |
| understand how it works | [How it works](#how-it-works) |
| work on the code | [Developing](#developing) |
| find a document | [docs/README.md](docs/README.md) |

## How it works

```text
request -> plan -> items written in parallel -> gates (build, tests) -> integration -> finished project + report
                        ^                          |
                        +------ repair <-----------+
```

* A **daemon** holds the jobs, schedules them against shared resources (cores, memory, model slots) and journals everything; the **CLI** (`sub0squad`) talks to
  it, and a **portal** page shows the work graph and each worker's conversation.
* A workflow is a **process**: a file listing its stages. Change the file and the workflow changes, with no code change.
* The **engine** is any OpenAI-compatible server on your machine. The squad never starts or stops it, and nothing leaves the machine by default.
* Built from the Sub0 family: [Sub0Pipeline](https://github.com/CraigHutchinson/Sub0Pipeline) schedules, [Sub0Pub](https://github.com/CraigHutchinson/Sub0Pub)
  carries events, Sub0Canvas is the shared document the workers write into. Goals and method: [docs/core/project.md](docs/core/project.md).

## Requirements and build

C++23 with **clang or GCC on Linux**, or MinGW-w64 UCRT `g++` on Windows; CMake 3.24 or later, Ninja, git. Python and node are used by some
project types and tests. Tested versions and the unsupported toolchains (MSVC, Windows clang) are in the toolchain table in
[docs/dev/dev-setup.md](docs/dev/dev-setup.md#toolchain): CI tests GCC 14 and Clang 19, and local development also uses clang 21 and GCC 15.
CMake enforces C++23 but no minimum compiler version, so use a tested version or newer rather than relying on configure to reject an old one.

```sh
# Linux, clang (the strict reference compiler); for GCC use -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake -S . -B out/build/dev -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release
cmake --build out/build/dev
ctest --test-dir out/build/dev --output-on-failure
```

On Windows use `-DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++` ([docs/dev/dev-setup.md](docs/dev/dev-setup.md), "Building (Linux, Windows, WSL)"; the same page covers building against local
checkouts). Build everything before `ctest`: after a partial build the tests report `STALE BUILD` instead of running old programs.

## First use (no model)

**Easiest:** `sub0squad wizard` (by its path in the build directory) walks you to a first finished project. It starts nothing without your yes, uses the mock
agent unless you give it a running model server, and asks the planning question a vague request leaves open. `--yes` takes every default.

The same by hand:

<!-- first-use:begin -->
From a clean checkout to a finished project, with **no model**: the mock agent writes the reference deliverables, and everything else is
real (the plan, the scheduler, the gates that compile and test each item, the integration build). The commands below are run, exactly as written, by the
test `test_readme`, so they cannot rot.

```sh
export PATH=$PWD/out/build/dev:$PATH          # after the build above
export SUB0SQUAD_HOME=$PWD/out/home           # where this instance keeps its state (default: ~/.local/state)

sub0squad doctor                              # checks memory, tools, ports; says what to fix
sub0squad up                                  # starts the daemon and the portal in the background
sub0squad do "write a calculator in C++"      # triage picks the blueprint, the plan loads itself, the work starts
sub0squad project wait w-000001 --timeout 900 # blocks until the project ends (seconds with the mock agent)
sub0squad project status                      # the workflow and each item
```

* **Watch it live:** `up` prints the portal's address (http://127.0.0.1:8780/ unless `SUB0SQUAD_PORTAL_PORT` or `--portal-port` says otherwise; `0` lets the system pick a free port, as the tests do, and `up` prints the one it got). It shows the
  work graph; click a node for its conversation, which follows the model's tokens as they are generated.
* **Where the result is:** `$SUB0SQUAD_HOME/state/workflows/w-000001/project` is the finished project (here `project/build/calc_cli '2^3^2'` prints 512),
  `state/workflows/w-000001/report.md` the report, and `items/<item>/attempt-N/` every attempt with its conversation, files and gate output.
* **Other starts:** `sub0squad do "write a calculator in Python"`, `sub0squad do "write a scientific calculator as a web page"`, or by name:
  `sub0squad project submit --task calculator-py`. A task with no blueprint stops at "awaiting a plan" and says where the request is.
* **A workflow of your own.** A workflow is a **process**: a file that lists its **stages** in order. A stage either runs one registered tool as a job (the
  planner, the final integration, a review) or runs the plan's items (which executor writes developers' and testers' items, which rungs of the escalation
  ladder exist, how long each kind of job may run). When a stage starts and when it is done are conditions, such as `stage.build.done && !requests.openBlocking`.
  Built in: `standard` (plan, build, integrate), `sections` (the same stages; developers' items are written as forked sections and never divided into modules)
  and `reviewed` (the standard stages and a `review` stage after integration). A new one is a copy with changes, or a file you wrote:

  ```sh
  sub0squad process list                        # built-in processes and the files in $SUB0SQUAD_HOME/state/processes/
  sub0squad process add my-flow --from reviewed --set build.ascent.maxRoundTrips=5 --describe "reviewed, five integration round trips"
  sub0squad do "write a calculator in Python" --process my-flow
  sub0squad project wait w-000002 --timeout 900
  sub0squad process show my-flow                # the file: every stage and parameter, so it says what runs
  ```

  The engine has no stage of its own: it walks the process's stages, so `--without integrate` (a process with a stage fewer), a stage added in the file
  (`process tools` lists what a job stage may run; `process check FILE` says what is wrong with a file; `process add NAME --file FILE` registers it) or another
  condition is a new workflow with no code changed. `project status --json` shows each stage's state and, for one that waits, the condition it waits on. The
  workflow keeps a copy of its process, so editing the file later changes nothing that is already running. With the mock agent the executors are not used (the
  mock writes reference files); the stages, the ladder's rungs and the wall times are.
* **If something is wrong:** `sub0squad doctor` again; `sub0squad status` and `sub0squad logs ID` show the jobs; the daemon's log is under `state/up/`.
  After a rebuild restart the daemon (`down`, `up`): a submit from a different build than the running daemon is refused and says so. `sub0squad archive --label NAME`
  (daemon stopped) sets the finished runs aside under `$SUB0SQUAD_HOME/archive/` and leaves a fresh, empty state.

```sh
sub0squad down                                # ends every running workflow and job (and says which), then stops the daemon and the portal
```
<!-- first-use:end -->

## Run a request on a local model

1. Build into `out/build/latest`, which the scripts use (the build above with that directory).
2. Start your model server ([docs/dev/dev-setup.md](docs/dev/dev-setup.md), "Local Engine & Running a Request"; llama.cpp's `llama-server` also serves what is needed).
3. Run a prompt file. [docs/requests/browser-os.txt](docs/requests/browser-os.txt) is the example; put your own beside it. Use a new run name each time.

PowerShell 7.3 or later:

```powershell
./scripts/new-request.ps1 browser-os-1 docs/requests/browser-os.txt
```

bash (Git Bash on Windows, or Linux):

```sh
scripts/new-request.sh browser-os-1 docs/requests/browser-os.txt
```

The script reads the server's slots and context size, starts the daemon and portal, submits the request and prints how to follow, cancel and stop it. The result
is under `out/runs/<name>/state/workflows/w-000001/` (`project/` and `report.md`). Check the settings first with `-DryRun` or `--dry-run`. Details and
overrides: [docs/dev/dev-setup.md](docs/dev/dev-setup.md), "Local Engine & Running a Request".

By hand, naming the engine yourself (`ctx` and `slots` must be what the server really offers):

```sh
sub0squad doctor --engine qwen=http://127.0.0.1:8092/v1
sub0squad up --frontier off                   # a pass must mean the model: the stub tier never supplies the answer
sub0squad do "write a scientific calculator in C++" --agent llm --engine qwen=http://127.0.0.1:8092/v1,model=qwen,ctx=8192,slots=4 --executor fork
```

`--executor` chooses how an item is written: `session` (one conversation), `canvas` (small checked transactions on a revisioned document) or `fork` (a skeleton,
then one function per session, side by side). `--max-tokens` sets the workers' reply room but does not reach the planner ([docs/core/resume.md](docs/core/resume.md)).

## Status

* **Works, covered by the test suite:** daemon, CLI, portal, project workflows over C++/CMake, Python and static web harnesses, three executors, the planner and
  the model-free proving grounds, on Linux and Windows.
* **Not yet reliable:** larger requests on a real local model. A browser-OS run completed with gaps (2026-12-02); the next failed at the tester gate
  (2026-12-03). The model tiers have not passed.
* Current position and next steps: [docs/core/resume.md](docs/core/resume.md); what is proven and by which test: [docs/core/status.md](docs/core/status.md).

### Demonstrated Effectiveness (Multi-Agent Sandboxes)

Early validation across two concurrent Python scenarios (**model:** `gemini-3.5-flash-lite` via Antigravity MCP `0.5.0` live / `0.5.3` deterministic replay & selftest; `3` parallel workers per arm; byte-identical verified output across multi-file and single-file shared-canvas layouts):

1. **Scenario 1 — 3-Stage Pipeline** ([multi_agent_harness.py](validation/antigravity_sandbox/multi_agent_harness.py), compact ~2 KB spec, ~25 LOC stub, `9/9` unit tests):
   - Iterative schema/prompt hardening (`R0` -> `R4`/`R5`) cut `Canvas-B` tool failures from `3` (`R0`) to `0` (`R4`), achieving **-14% to -17% lower peak context** (`6,101–6,482` vs `7,356–7,571`) and **-10% to -18% fewer prompt tokens** (`68,467–74,570` vs `81,230–83,107`).
2. **Scenario 2 — Inventory & Order Ledger** ([ledger_harness.py](validation/antigravity_sandbox/ledger_harness.py), ~8.3 KB / 8-section spec, ~160+ LOC, `Class.method` + untouched helpers, `7/7` unit tests, **strictly neutral prompts**):

| Arm (`3 × gemini-3.5-flash-lite`, `7/7` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Outcome |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| Control A (`multi-file`, `read_file`/`edit_file`) | 14 | 12 / 0 | 5,904 | 10,474 | 123,839 | baseline | baseline | PASS |
| Control B (`single-file`, `read_file`/`edit_file`) | 18 | 15 / 0 | 5,898 | 14,329 | 195,730 | baseline | baseline | PASS |
| Canvas A (`multi-file`, `canvas_fold`+`edit_section`) | 12 | 9 / 0 | 4,840 | 7,146 | 72,147 | -41.7% | -31.8% | PASS |
| Canvas B (`single-file`, `canvas_fold`+`edit_section`) | 13 | 10 / 0 | 4,844 | 11,266 | 96,685 | -50.6% | -21.4% | PASS |

```mermaid
xychart-beta
    title "Scenario 2 Total Prompt Tokens (k, 3 x gemini-3.5-flash-lite)"
    x-axis ["Ctrl A (Multi)", "Ctrl B (Single)", "Canvas A (Multi)", "Canvas B (Single)"]
    y-axis "Prompt Tokens (k)" 0 --> 200
    bar [123.8, 195.7, 72.1, 96.7]
```

```mermaid
xychart-beta
    title "Scenario 2 Peak Context vs 16k Cap (k: bars = Peak, line = 16k Cap)"
    x-axis ["Ctrl A (Multi)", "Ctrl B (Single)", "Canvas A (Multi)", "Canvas B (Single)"]
    y-axis "Peak Context (k)" 0 --> 18
    bar [10.5, 14.3, 7.1, 11.3]
    line [16.0, 16.0, 16.0, 16.0]
```

* **Multi-Action & View Parity (`M1`–`M6` + Follow-Up):** Scenario 2 removes Scenario-1 prompt heuristics (`neutral-control-worker` vs `neutral-canvas-worker`) and confirms **0/19 Canvas tool failures** with **41.7%–50.6% total prompt-token savings** on `gemini-3.5-flash-lite` (`Ctrl-B-W3` neared the 16k limit at `14,329`). Across `M1`–`M6` (capped by `Sub0Canvas 0.6.2` live IDE reload with `isolated: true` virtual-scope folding and `returnFold: false`), batched `M1` cut `S2-Canvas-B` to **84,354** prompt tokens (**-12.8%** vs `Canvas-B`, **-56.9%** vs `Ctrl-B`, `0` fails), and `M6` proved clean single-file vs multi-file parity within **14 peak tokens** (`W2`: `8,530` vs `8,516`, `4` turns each, `16/16` replay), leaving live `canvas_batch`/`script` A/B trials, `S3`/`S4`, VS Code VSIX, and port-`8092` local runs queued in [failure_catalogue.json](validation/antigravity_sandbox/failure_catalogue.json).
* Baseline vs. current metrics and compatibility matrix: [docs/proving/mcp-shootout.md](docs/proving/mcp-shootout.md) (historical `R0`–`R5`/`M1`–`M6` progression, plots, and `F01`–`F18` failure analysis: [docs/proving/mcp-shootout-history.md](docs/proving/mcp-shootout-history.md); open follow-ups: [docs/sessions/folded-api-docs-and-tool-validation.md](docs/sessions/folded-api-docs-and-tool-validation.md), [docs/sessions/canvas-multi-action-and-dogfood.md](docs/sessions/canvas-multi-action-and-dogfood.md)).

## Developing

| | |
|---|---|
| Start here | [AGENTS.md](AGENTS.md): rules, state, briefs, build |
| Code | `src/`, `include/sub0squad/`: one unit per file with its header ([docs/architecture/components.md](docs/architecture/components.md)) |
| Data the harness reads | `registry/` (processes, diagnostics, mends) |
| CLI & tooling | [docs/tooling/cli-card.md](docs/tooling/cli-card.md) (card), [docs/tooling/cli-reference.md](docs/tooling/cli-reference.md) (foldable reference) |
| Tests | `tests/`; tiers and areas in [docs/dev/dev-setup.md](docs/dev/dev-setup.md), "Test Tiers & CI" |
| Scripts | `scripts/` (daemon, new request, development environment) |
| Experiments and model tiers | `validation/`, `experiments/`, [docs/proving/experiments.md](docs/proving/experiments.md), [docs/proving/mcp-shootout.md](docs/proving/mcp-shootout.md) |

## Documents

[docs/README.md](docs/README.md) is the index, grouped by what you are doing.

## Licence

MIT, see [LICENSE](LICENSE).
