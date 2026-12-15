# Sub0Squad (working title)

**Many small minds, one whole solution.** Sub0Squad takes a request in plain words and has a squad of model workers on your own machine deliver a working
project: it plans the work, writes it in parallel, and accepts only what builds and passes its gates.

Instead of flooding small-model workers with whole files, workers collaborate through [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) folded views and section-level edits—keeping parallel multi-agent edits conflict-safe across single-file or multi-file layouts. In the latest **Sub0Canvas `0.6.3`** `order-ledger` shootout across Antigravity, Claude Code, and Codex CLI, targeted/pre-folded Canvas profiles cut input tokens by **10.1%–67.7%** (and Claude Code Haiku 5.5 cost by **-39.9%** and uncached input by **-63.3%** across `5/5` wins), while neutral prompts on the small ~160-line fixture still add **+49% to +106%** input overhead from discovery round-trips (see [evidence & plots](#demonstrated-effectiveness-multi-agent-sandboxes), [full 0.6.3 overview](docs/proving/shootout/README.md), and [results CSV](docs/proving/shootout/results/arms.csv)).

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
* **Where the result is:** `$SUB0SQUAD_HOME/state/workflows/w-000001/project` is the finished project (here `project/build/app '2^3^2'` prints 512),
  `state/workflows/w-000001/report.md` the report, and `items/<item>/attempt-N/` every attempt with its conversation, files and gate output.
* **Other starts:** `sub0squad do "write a calculator in Python"`, `sub0squad do "write a scientific calculator as a web page"`, or by name:
  `sub0squad project submit --task calculator-py`. A task with no blueprint stops at "awaiting a plan" and says where the request is.
* **Kits:** how a kind of deliverable is planned, built and checked is data (`registry/kits/`, or `<state>/kits/` for your own),
  chosen for each node of a plan; `sub0squad kit list` shows them ([design](docs/architecture/kit-core.md)).
* **A workflow of your own.** A workflow is a **process**: a file that lists its **stages** in order. A stage either runs one registered tool as a job (the
  planner, the final integration, a review) or runs the plan's items (which executor writes developers' and testers' items, which rungs of the escalation
  ladder exist, how long each kind of job may run). When a stage starts and when it is done are conditions, such as `stage.build.done && !requests.openBlocking`.
  Built in: `standard` (plan, build, integrate), `sections` (the same stages; developers' items are written as forked sections and never divided into modules),
  `reviewed` (the standard stages and a `review` stage after integration), `planned` (a bare request planned by `llm-planner`) and
  `clarified` (adds a `clarify` stage). A new one is a copy with changes, or a file you wrote:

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

* **Works, covered by the test suite:** daemon, CLI, portal, project workflows with the built-in kits (C++ application, Python application, web application, web library), three executors, the planner and
  the model-free proving grounds, on Linux and Windows.
* **Not yet reliable:** larger requests on a real local model. A browser-OS run completed with gaps (2026-12-02); the next failed at the tester gate
  (2026-12-03). The model tiers have not passed.
* Current position and next steps: [docs/core/resume.md](docs/core/resume.md); what is proven and by which test: [docs/core/status.md](docs/core/status.md).

### Demonstrated Effectiveness (Multi-Agent Sandboxes)

Latest **Sub0Canvas `0.6.3`** results on **`order-ledger`** (three concurrent workers implementing `validate`, `price`, and `manifest` in a single-file ~160-line ledger from an 8.3 KB spec; `7/7` unit tests + manifest parity). Every cell compares Canvas against its own Control; deltas are per-arm medians (with range when `n > 1`), and `n` is valid / attempted arms. Source: [docs/proving/shootout/overview/0.6.3.md](docs/proving/shootout/overview/0.6.3.md) ([results CSV](docs/proving/shootout/results/arms.csv), [method](docs/proving/shootout/method.md)).

| Host / model | Profile & server options (`0.6.3`) | n | Control input | Canvas input | vs Ctrl: input | uncached | requests | peak req | cost | Wins | Tool fails | Oracle |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `antigravity-subagent` / `gemini-3.5-flash-lite` | `prefold-v7-modular` (`compact=text;workspace=server;prefold=coordinator` `@a65ed8c`) | 1/1 * | 195,730 | 63,194 | -67.7% | -45.6% | -44.4% | -49.4% | n/a | 1/1 | 1 | 1/1 |
| `claude-code` / `claude-haiku-5-5 low` | `neutral` (`compact=0` `@5507ce0`) | 5/6 | 86,736 | 132,709 | +49.0% (+41..+53) | -5.6% (-12..+8) | +30.0% (+22..+33) | +27.5% (+23..+41) | +13.2% (+8..+21) | 0/5 | 0 | 5/5 |
| `claude-code` / `claude-haiku-5-5 low` | `targeted-text` (`compact=text;workspace=server` `@5507ce0`) | 5/5 | 86,878 | 74,711 | -14.0% (-26..-14) | -63.3% (-65..-58) | +0.0% (-10..+0) | -24.2% (-31..-24) | -39.9% (-47..-39) | 5/5 | 0 | 5/5 |
| `codex-cli` / `gpt-6.1-terra low` | `neutral` (`compact=0` `@4ecbc28`) | 1/1 | 143,792 | 296,442 | +106.2% | +132.0% | +66.7% | +67.5% | n/a | 0/1 | 0 | 1/1 |
| `codex-cli` / `gpt-6.1-terra low` | `neutral` (`compact=0` `@b022650`) | 1/1 | 143,802 | 285,567 | +98.6% | +103.6% | +66.7% | +70.1% | n/a | 0/1 | 0 | 1/1 |
| `codex-cli` / `gpt-6.1-terra low` | `neutral` (`compact=1` `@b022650`) | 1/1 | 141,696 | 258,123 | +82.2% | +75.3% | +66.7% | +29.6% | n/a | 0/1 | 0 | 1/1 |
| `codex-cli` / `gpt-6.1-terra low` | `targeted` (`compact=1` `@a65ed8c`) | 1/1 | 141,709 | 143,754 | +1.4% | +2.8% | +11.1% | -12.8% | n/a | 0/1 | 1 | 1/1 |
| `codex-cli` / `gpt-6.1-terra low` | `targeted` (`compact=1` `@b022650`) | 1/1 | 143,719 | 129,261 | -10.1% | -35.9% | +0.0% | -13.7% | n/a | 1/1 | 0 | 1/1 |
| `codex-cli` / `gpt-6.1-terra low` | `targeted-text` (`compact=text;workspace=server` `@a65ed8c`) | 1/1 | 141,709 | 127,447 | -10.1% | -26.8% | +0.0% | -15.7% | n/a | 1/1 | 0 | 1/1 |

*\* Unpaired Control (measured in an earlier session). One `claude-code` neutral attempt was voided by a Windows `PATH` `runtime_fault` before the harness fix. Codex automatic-review tokens and Antigravity coordinator pre-fold tokens are side channels noted in [arms.csv](docs/proving/shootout/results/arms.csv).*

```mermaid
xychart-beta
    title "Sub0Canvas 0.6.3 order-ledger Input Tokens (k, single-file medians)"
    x-axis ["AG Ctrl", "AG Prefold", "Haiku Ctrl", "Haiku Neut", "Haiku Targ", "Terra Ctrl", "Terra Neut", "Terra Targ"]
    y-axis "Input Tokens (k)" 0 --> 300
    bar [195.7, 63.2, 86.9, 132.7, 74.7, 141.7, 258.1, 127.4]
```

* **What `0.6.3` shows:** Across tight Controls on the ~160-line `order-ledger` fixture, `targeted-text` (`compact=text` + server `workspace`) beats Control on every tested host—winning `5/5` on Claude Code Haiku 5.5 (**-14.0%** input, **-63.3%** uncached, **-24.2%** peak request, **-39.9%** cost, `0` tool fails) and **-10.1%** input (**-26.8%** uncached, **-15.7%** peak) on Codex CLI Terra Low—while Antigravity coordinator pre-folding reaches **63,194** input (**-67.7%** vs unpaired Control). Unhinted `neutral` prompts still pay discovery overhead (`+49.0%` Haiku, `+82.2%–106.2%` Terra) because the 160-line fixture leaves little foldable headroom; larger scale headroom is addressed by the new [helper-composition](docs/proving/shootout/scenarios/helper-composition.md) (`S3`) scenario.
* **Full shootout, history & failures:** [docs/proving/shootout/README.md](docs/proving/shootout/README.md) (per-version overviews [0.6.3](docs/proving/shootout/overview/0.6.3.md) / [0.6.2](docs/proving/shootout/overview/0.6.2.md) / [0.5.0](docs/proving/shootout/overview/0.5.0.md), [version trend](docs/proving/shootout/trend.md), [order-ledger history](docs/proving/shootout/history/order-ledger.md), [failures `F01`–`F18`](docs/proving/shootout/failures.md); open follow-ups: [docs/sessions/folded-api-docs-and-tool-validation.md](docs/sessions/folded-api-docs-and-tool-validation.md), [docs/sessions/canvas-multi-action-and-dogfood.md](docs/sessions/canvas-multi-action-and-dogfood.md)).

## Developing

| | |
|---|---|
| Start here | [AGENTS.md](AGENTS.md): rules, state, briefs, build |
| Code | `src/`, `include/sub0squad/`: one unit per file with its header ([docs/architecture/components.md](docs/architecture/components.md)) |
| Data the harness reads | `registry/` (kits, fixtures, processes, diagnostics, mends) |
| CLI & tooling | [docs/tooling/cli-card.md](docs/tooling/cli-card.md) (card), [docs/tooling/cli-reference.md](docs/tooling/cli-reference.md) (foldable reference) |
| Tests | `tests/`; tiers and areas in [docs/dev/dev-setup.md](docs/dev/dev-setup.md), "Test Tiers & CI" |
| Scripts | `scripts/` (daemon, new request, development environment) |
| Experiments and model tiers | `validation/`, `experiments/`, [docs/proving/experiments.md](docs/proving/experiments.md), [docs/proving/shootout/README.md](docs/proving/shootout/README.md) |

## Documents

[docs/README.md](docs/README.md) is the index, grouped by what you are doing.

## Licence

MIT, see [LICENSE](LICENSE).
