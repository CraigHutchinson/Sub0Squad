# Sub0Squad CLI — Foldable Reference

Complete, concise reference verified directly from `src/` (`sub0squad.cpp`, `cli*.cpp`, `cmd_*.cpp`, `first_use.cpp`, `wizard.cpp`, `engine.cpp`, `paths.cpp`). Structured with unique headings and 1-line summaries so Sub0Canvas folding (`foldedViewFor` / `READ ... SYMBOL`) exposes a compact capability table and lets workers zoom into any section on demand. Quick card: [cli-card.md](cli-card.md).

## Lifecycle and Daemon

Health checks, detached daemon/portal lifecycle, and state archiving.

- `wizard` `[--yes] [--script FILE] [--engine NAME=URL] [--portal-port 8780] [--no-portal]` — interactive checklist + `do ... --process clarified`, optional wait/down.
- `doctor` `[--engine NAME=URL] [--portal-port 8780]` — checks binary, state dir, daemon, memory (≥2048 MiB), disk (≥1024 MiB), each kit's host tools, portal port, engine `/models` & `/slots`.
- `preflight` `[--engine NAME=URL] [--wait 0] [--portal-port 8780]` — runs `doctor`, verifies build-ID match, no active workflows/jobs, no hung lock, and an idle engine slot (polls every 2 s up to `--wait`).
- `up` `[--max-jobs 4] [--frontier off|stub|owner_approved_run] [--portal-port 8780|0] [--portal-host 127.0.0.1 | --portal-lan] [--no-portal]` — starts detached `serve` + `portal` (logs in `<state>/up/`).
- `down` `[--cancel]` — pauses running workflows (`project resume ID` continues them after the next `up`), cancels their active jobs (a cancelled job costs no attempt), waits up to 20 s, shuts down daemon, stops portal PID. A workflow awaiting a plan is left as it is. `--cancel` ends running, paused and awaiting-plan workflows by request instead; `project resume` re-opens the ones that had a plan (a workflow cancelled before it was ever planned must be submitted again).
- `serve` `[--max-jobs 2] [--mem-shed-mib 1536] [--frontier off|stub] [--exit-with PID]` — foreground daemon.
- **One hosted run, owner-requested only:** `--frontier owner_approved_run --approve-workflow w-000001 --approve-engine NAME=PROGRAM_OR_URL --approve-data public|synthetic --approve-calls N`, on `up` or `serve`. All four are required, `--approve-engine` once per engine; a hosted worker starts only from the approved program; private data is refused; other workflows stay local. Submit with `--allow-off-machine --data-class public`.
- `ping` (JSON) · `check` (JSON, triggers watchers) · `stop` (shuts down daemon only; leaves jobs & portal running).
- `portal` `[--port 8780|0] [--host 127.0.0.1 | --bind ADDR | --lan] [--port-file FILE] [--engine-url URL]... [--work-registry FILE]` — Sub0Canvas viewer shell (`/`), `/healthz`, generated workflow sites on `port + 1` (`/site/<wf>/...`, distinct origin + strict CSP), and same-origin `POST /rpc` (`canvas-event-provider-1`): read ops (`manifest`, `changes`, `document`, `state`, `live`, `transcript`, `scope`, `peers`, `resolve`), ephemeral local presence (`presence`, `presence@1`), and confirmed daemon-forwarded controls (`commands`, `prepare`, `run` for `run.start`, `run.cancel`, `inbox.answer`; no shell execution). `?archive=1` (`source: "archive"`) enforces read-only mode (disables controls, presence, and live feeds). Defaults to loopback `127.0.0.1`; `--lan` binds `0.0.0.0` (owner-approved for firewalled LANs) and enforces matching `Host`/`Origin` same-origin checks on `POST /rpc`.
- `archive` `[--label TEXT]` (alnum/`-`/`_`, max 40 chars) — moves `<state>` to `<parent>/archive/<UTC>[-label]/state`, keeps `processes/`; refuses if daemon is running.

## Workflows and Inbox

Submitting, monitoring, and customising multi-stage project workflows and inbox requests.

- `do "<task text>"` — triages request; switches `--agent llm` (without `--blueprint`) from `standard` to `planned`. Accepts all `project submit` flags + `--allow-build-mismatch`.
Use `--ladder FILE` with a `ladder-1` JSON file whose candidates name the supplied engine profiles (fields: [multi-engine-backbone.md](../architecture/multi-engine-backbone.md#52-engine-ladder-configuration-ladder-1); an unknown field is refused). With a ladder every role takes its engine from it unless `--engine-for` names one, and only an engine the owner's consent permits. For CLI workers use `--engine name=/absolute/path/to/executable,kind=cli-adapter,model=MODEL` for a trusted local adapter. Hosted adapters must declare `offmachine=1`; a Claude model and the `cli-claude` kind always require off-machine authorization. Each CLI worker writes its allowed files under the attempt's `out` directory. Use a blueprint or a server profile for planning. Both `doctor` and `preflight` accept repeated `--engine` options and report CLI readiness and missing prerequisites without model calls.

- `project submit` `[--task NAME] [--sandbox DIR] [--inject ITEM[:N]]... [--max-local 2] [--scope asked|relevant|ambitious] [--polish none|standard|high|max] [--agent mock|llm] [--blueprint] [--engine SPEC|PROFILE]... [--engine-for ROLE=NAME]... [--allow-off-machine] [--executor session|canvas|fork] [--process standard|adaptive|full-polish|sections|reviewed|planned|clarified|designed] [--mends FILE] [--treatment baseline|index|planfirst] [--stance baseline|specialist|closed] [--harness-diagnostics] [--repair-turns 2] [--size-budget 1800] [--max-tokens 3000] [--ladder FILE] [--data-class private|synthetic|public] [--ask] [--defaults] [--allow-build-mismatch] [--loop-script FILE] [--budget-tokens N] [--budget-cost C] [--budget-wall SECONDS] [--stop-after STAGE|NODE] [--start-from STAGE] [--base DIR]`. `--base DIR` (with `--sandbox`) builds on an existing product: its `src/`, `index.html` and tests are the starting files of every workspace, and its tests stay as regression checks.
  - `--harness-diagnostics` (a developer option, off by default, kept in the spec so `resume` and `retry` keep it): every model call of the run (planner, designer, reviewers, validator, architect and referee, workers, forked sections, hosted command-line workers) is also asked to report faults in the harness itself, as `=== CONCERN: harness ===` lines `missing|contradictory|refused|wasted: <file, helper, rule or instruction> - <evidence>`. The paragraph is `registry/prompts/stance/harness-diagnostics.md` (about 180 tokens per call (709 characters)); a call with nothing to report writes nothing. The block is taken out of the reply before it is parsed, so JSON, file blocks and edit lines read as before; a report is never routed as a concern, never shown to a model and never changes a verdict or a count. Reports, with the harness's own signals (a reply cut off at its limit, the same refusal given to the next reply), are published on the run store's `harness` layer (one item per report by the writer of the actor that made the call, `data` a `harness-report-1` object naming the evidence's stored body), the one record of them: `<sandbox>/harness-diagnostics.md` groups it, most reported first; `project status` counts it; the portal (Attention) and `project bundle` show it like any layer; `validation/run_kpis.py RUN_DIR...` groups it per run and lists what recurs across runs.
  - The workflow runs under the loop engine ([design](../architecture/loop-core.md)), the only engine; the process is a `process-2` (`standard` by default; `iterative`: an independent reviewer, findings taken or registered by value and cost, rules that end the loop, acceptance statements evidenced by tests that `covers:` them; hello world stays as cheap as under `standard`). A request the engine asks of a parent is answered by that parent only; the answer never voids an accepted node. `--loop-script FILE` (a `loop-script-1`, validated at submit) is what the scripted reviewers, authors and arbitrators say; `--budget-tokens`, `--budget-cost` and `--budget-wall` set the root's envelope (0: the process's own). 
- `project status [ID]` `[--detail] [--json]` — works offline from journal. A workflow also has `nodes` (JSON) and, with `--detail`, a `nodes:` list: the root first (`id` empty, shown `(root)`), then every plan node with `work`, `stage` (`frame`, `shape`, `critique`, `decide`, `delegate`, `integrate`, `done`), `state` (`pending`, `running`, `accepted`, `failed`, `held`, `stale`), `outcome` (`accepted`, `accepted-with-deficiencies`, `failed`), `pass` and `passBudget`, contract `rev`, `stale`, `deficiencies` and the spend of its subtree (`tokens`, `costUnits`, `wallSeconds`: tokens and cost from the workflow's ledger, so a daemon restart never resets them). The compact view adds one `nodes:` line only when a node is stale, held or has deficiencies. The portal's work overview rows carry the same node fields.
- `project plan ID --file plan.json` — supplies deferred plan to an `awaiting-plan` workflow.
- `project pause ID` — pauses a running workflow cleanly (`paused` state).
- `project resume ID [--stop-after STAGE|NODE]` — resumes a `paused` or `cancelled` workflow from its checkpoint (a workflow that never got its plan has nothing to resume: submit it again) (optionally setting the next `--stop-after` stage or node boundary).
- `project recheck-engine ID ENGINE` — after checking the provider or restoring access, arm one half-open trial for the named configured engine. The command itself sends no model request, and normal workflow authorisation and caps still apply.
- `project retry ID [NODE|root.STEP...] [--no-downstream] [--stop-after STAGE|NODE] [--guide NODE TEXT]` — resets failed or named nodes and, by default, their transitive downstream dependents in-place. A root step is named `root.STEP` (as in `project status`): its jobs are reset by role, with the later steps unless `--no-downstream`; a bare retry also resets a failed root step. Allowed in every state but `running` and `awaiting-plan`; the plan and clarify steps are refused while their plan or brief exists (retry the items instead), and a planner whose plan was rejected (or a failed one) is retried; so a `succeeded` workflow can be re-opened. Repeat `--guide` for specific reset roots to record scoped owner guidance before the first new attempt starts.
- `project bundle WF [--scope plan|node:ID|product|all] [--out FILE]` — offline-readable; exports a self-contained Markdown review bundle from the workflow directory and Canvas store (`planning` & `issues` layers, plan/review artefacts, node contracts/accepted files, or `product/` files) to `FILE` or `stdout`.
- `project items WF [--layer L]... [--kind K]... [--node ID] [--state S]... [--find TEXT] [--private] [--texts] [--json]` — offline; the run's recorded items, by layer (`planning`, `gate`, `review`, `guidance`, `issues`, `concerns`, `harness`, `bench`, `control`, …): key, state, title; `--json` adds writer, time, tags, links both ways and the item's data, `--texts` the text each names. A run from before the record (2026-12-24) is refused by name, here and by every command that names a run: it is not converted. Items tagged `private/` (a text naming this machine's directories) are counted, and shown only with `--private`.
- `project show WF KEY [--json]` — offline; one item whole: its text, who wrote it and when, its last transition, what it links to and what links to it.
- `project accepted WF [NODE] [--json]` — offline; the files each node has had accepted; `--json` with their texts.
- `project check-record WF [--report] [--json]` — offline; whether the run's files are what its record holds: a working copy (`plan.json`, …) that is not its item's latest revision, an acceptance, accepted list and edit log that disagree, a concern the `concerns` layer lacks. Exits `0` when they agree, `1` naming each difference; `--report` also publishes them on the `harness` layer. `WF` is a workflow id or the directory of a recorded run (as for `project bundle`).
- `project wait ID` `[--timeout 0]` — polls every 300 ms; exits `0` succeeded / `4` paused (or idle on an open blocking request) / `1` failed|cancelled / `2` unknown ID / `3` daemon down / `124` timeout.
- `project watch ID` `[--since CURSOR] [--timeout 0] [--grace 300] [--json]` — returns on next milestone (`0`), terminal (`1`), daemon offline ≥ grace (`3`), or timeout (`124`), always printing `cursor`.
- `project cancel ID` (JSON) · `project answers [--forget]`.
- A planner declares what its harness cannot deliver (`limitations` in `plan.json`) and raises one `requirement` request; a blocking one holds every item until `request answer … --resolution retry|stop`.
- `request list [WF]` (offline-capable; an open request also shows its detail and its choices, each with the `--resolution` it sends) · `request raise WF [--kind question] [--from user] [--title T] [--detail D] [--blocking] [--option O]... [--scope a,b]` (JSON) · `request answer WF RID --answer TEXT [--resolution retry|uphold|stop]` (JSON; `uphold` only where the request offers it: a gate rule on trial is right. Such a request judges a rule, so its answer must give `--resolution`: an answer in words alone is refused, naming the choices).
- `process list` · `process show NAME` (JSON) · `process tools` · `process check FILE` · `process mends [--json | --check FILE]` · `process add NAME [--from standard] [--without STEP]... [--set PATH=VALUE]... [--describe TEXT] | [--file FILE]`.

## Local project parts

`part` works offline without a daemon. A reference is `owner/name@version`. Omitting the owner selects
`local` and omitting the version selects `1`. Use lower-case letters, numbers, dots, underscores and hyphens.
All commands accept `--json`. Scope is a local namespace within one installation. It does not isolate accounts
that share filesystem access.

```bash
sub0squad part capture w-000001 transform --name studio/transform@1 --project map --licence MIT
sub0squad part list --project map --target browser --query transform
sub0squad part show studio/transform@1 --project map --fold
sub0squad part promote studio/transform@1 --project map --personal
sub0squad part verify studio/transform@1 --json
```

- `part capture WF NODE --name REF [--project ID] [--licence TEXT] [--dependency NODE=REF]...` packages
  accepted files and matching tests from a workflow ID or recorded directory. Project defaults to the workflow
  directory name. Supply a project ID for a directory with an unsuitable name. The default licence is
  `unspecified` unless mesh provenance supplies it. Bind every non-tester dependency to an already captured
  revision in that project. Capture needs a whole item and a current pass with recorded contract and input
  identities. Re-run the kit gate if that evidence is missing or stale. Unpinned base products are excluded.
  Keep JavaScript imports static and relative or use Node built-ins. Capture checks import paths conservatively.
  A release records the producing gate's result. Each consumer still needs to test the part in its own target.
- `part list [--project ID] [--task T] [--theme T] [--target T] [--kit KIT] [--query TEXT]` intersects the
  kit's facets with a text search on reference, purpose and contract. Without a project, list personal releases.
  `part list --helpers [--query TEXT]` lists embedded kit helpers separately.
- `part show REF [--fold]` reads the manifest. Folding verifies the files and renders source and tests through
  Canvas. `part verify REF` rechecks the stored bytes and all dependency pins. Neither runs code.
  Use `--project ID` for that project's releases and add `--drafts` to inspect drafts.
- `part promote REF --project ID --personal` makes the revision and its pinned dependencies available in your
  personal catalogue in one operation. A version conflict leaves the entire personal catalogue unchanged.
  Nothing is sent elsewhere.

### Using a local part

Submit with `--parts` to freeze eligible personal `web/library@1` releases alongside the workflow's kits.
Use mock workers or local HTTP completion engines. CLI adapters and known hosted bridges are refused.
Leave web networking disabled. Add `--parts-project ID` to select that project's releases in place of
the personal catalogue. Both exclude drafts, assets and external libraries. Without `--parts`, submission
skips the catalogue entirely.

```bash
sub0squad project submit --task custom --sandbox "$PWD/counter" --parts
sub0squad part list --workflow-dir "$PWD/counter" --target browser
sub0squad part show studio/transform@1 --workflow-dir "$PWD/counter" --json
sub0squad part verify studio/transform@1 --workflow-dir "$PWD/counter"
```

For a human handoff, read `needs-plan.md`. In a `plan-4` consumer item's `parts` array, set
`decision` to `reuse` and `origin` to `local`. Copy the exact `ref`, `sha256`, `contract` and
`examples` from the snapshot. Set `module` to the source path, `test` to a path in this item's
`gate.tests`, `reason` to the fit, and `rejected` to the alternatives and reasons. Leave all locked
source paths out of writer lists, scaffolds and supplied files. A browser test must open the delivered
`index.html` and exercise a function in the selected module. Submit with `project plan ID --file plan.json`.

For a fresh implementation use `decision` of `build` or `replace`, `origin` of `project` and omit
the pin. Record a mandatory missing component as a blocking plan limitation.
The workflow retains the decisions in `parts.lock.json`. If a retained file is missing or has changed,
restore the workflow copy and resume. Updating the live catalogue cannot repair a different pin.

### Developing a part

Use a local engine and a fresh sandbox. A planner can propose a release directly. For example, set
`ENGINE` to a local engine profile and run the following with the daemon up.

```bash
sub0squad do "Fork studio/scale@1 as team/scale@1. Reject strings and keep numeric results." \
  --process planned --agent llm --engine "$ENGINE" --parts --parts-project studio --sandbox "$PWD/fork"
```

For a handoff, provide an independent Node test importing the module from `../src/`. Each command below
uses the workflow ID from its preceding submission. Substitute the actual IDs. Wait for success and
review the accepted files before each capture. Choose a licence you have authority to grant.

```bash
sub0squad project submit --task custom --parts --parts-project studio --sandbox "$PWD/first" \
  --agent llm --engine "$ENGINE" --executor canvas
sub0squad part create studio/scale@1 --module src/scale.js --contract "Export twice(x) returning 2*x" \
  --request "Double a number" --test scale.test.mjs --submit w-000001
sub0squad project status w-000001
sub0squad part capture w-000001 component --name studio/scale@1 --project studio --licence MIT

sub0squad project submit --task custom --parts --parts-project studio --sandbox "$PWD/next" \
  --agent llm --engine "$ENGINE" --executor session
sub0squad part develop studio/scale@1 --mode refine --name studio/scale@2 \
  --request "Reject strings" --test strings.test.mjs --submit w-000002 \
  --contract "Export twice(x) returning 2*x. Throw TypeError for strings." --migration "Convert strings first."
sub0squad project status w-000002
sub0squad part capture w-000002 component --name studio/scale@2 --project studio
sub0squad part diff studio/scale@1 studio/scale@2 --project studio --json
```

Omit `--submit` to print a `plan-4` document for review. For development, choose the predecessor from
the personal catalogue, `--project ID` or `--workflow-dir DIR`. With `--submit WF` the helper uses that
workflow's snapshot. Use `project pause`, `project resume` and `project retry` on the same workflow to
continue work. A worker never releases or promotes a proposal.

| Developer item's single `parts` entry | Identity and starting source |
| --- | --- |
| `create`, origin `project` | Fresh `outputRef`, no predecessor |
| `refine` or `improve`, origin `local` | New version of the same owner/name, editable copy |
| `fork` or `extend`, origin `local` | Different owner/name, editable copy |
| `replace`, origin `local` | Different owner/name, independent implementation |

Agents can read `=== READ: @brief/parts.md ===` and a specific `=== READ: @brief/parts/OWNER/NAME@VERSION.json ===`.
Set `decision`, `outputRef`, `module` and `reason`. Match the output card's `contract` and `examples`.
Set `test` to a new `tests/*.test.mjs` in the writer's gate. Model planners assign it to a tester
dependency. An operator can supply it in `given`. At least one case in this file must pass. Mark
regression cases that already pass with `// intent: preserve`.

For revisions, copy the exact `ref` and `sha256`, supply `migration` when the contract or examples
change, and assign every original source path to the writer. Omit inherited source and tests from
the proposal. Adoption supplies them and retains the original tests even for replacement. The resulting
release inherits the predecessor's licence. Review the recorded request and migration before sharing.
This workflow supports self-contained in-house `web/library@1` parts with `.js` or `.mjs` files under `src/`.

`part consumers REF --workflow-dir DIR [--workflow-dir DIR ...] --json` checks the named workflow locks
for direct and transitive runtime pins. Ancestry alone does not count. Neither this command nor `part diff`
changes a consumer or establishes compatibility. Recheck each affected project separately.

### One approved hosted worker

Only for an owner-requested run with trusted in-house `web/library@1` releases. Review the whole project,
including the plan, worker context, dependency contracts, tests and possible failure diagnostics, for the
approved audience. Use `part show REF --project PROJECT --json` to check the exact digest, dependencies
and licence. Repeat `--approve-part` for every dependency. Approval covers one workflow in one installation.
Use a fresh home containing the reviewed project releases, a fresh sandbox and a trusted one-call adapter.
For example, with the next workflow ID, adapter path, model and reviewed manifest hash in shell variables

```bash
sub0squad serve --frontier owner_approved_run --approve-workflow "$id" \
  --approve-engine "worker=$adapter" --approve-data synthetic --approve-calls 1 \
  --approve-part "demo:demo/step@1=$digest"
# In another terminal using the same home
sub0squad project submit --task custom --parts --parts-from demo --agent llm \
  --engine "worker=$adapter,kind=cli-adapter,model=$model,ctx=65536,slots=2,offmachine=1" \
  --allow-off-machine --data-class synthetic
sub0squad project plan "$id" --file reviewed-plan.json
```

The standard process waits for a human plan. Supply the same reuse fields as for local consumption.
The daemon accepts only public or synthetic data, a single explicitly hosted adapter, and eligible
project releases with MIT, Apache-2.0, BSD-2-Clause, BSD-3-Clause, ISC or 0BSD licence labels. The owner
remains responsible for checking rights and notices. A ladder, preloaded plan, existing base, hosted
planner or private data is refused. After restart, arm the same workflow, worker, data class and exact
set of pins again. Previous call reservations still count. Replay stays local.

### Checking an in-house draft

For your own source, supply a `part.json` descriptor in the import directory, for example

```json
{"ref":"local/scale@1","purpose":"Scale a value","contract":"twice(x) returns twice x","licence":"internal",
 "kit":"web/library@1","sources":["src/scale.js"],"tests":["tests/scale.test.mjs"]}
```

`part import DIR --project ID --in-house` records only the named files as a draft. Use `--in-house` only
for trusted work you control. `part check REF --project ID --in-house` **runs the retained tests and code**
in a fresh kit workspace and releases the revision locally if it passes. Draft checking currently supports
`web/library@1`. This workspace does not confine untrusted code. External libraries and remote publishing
remain [planned](../sessions/kit-parts/roadmap.md).

## Kit Discovery

- `kit list [--task TASK] [--theme THEME] [--target TARGET] [--runner RUNNER] [--query TEXT] [--workflow-dir DIR] [--json]` lists built-in and installed user kits in ID order. The facets intersect and compare exact values case-insensitively. Text search requires every ASCII word in the query to occur in the ID, runner, target or discovery tags. Kits without discovery tags can also match words in their description. An empty result is successful and returns `[]` with `--json`.
- `kit show ID [--workflow-dir DIR] [--json]` takes an exact versioned ID such as `web/app@1`. Inspect the runner, host tools, limits, allowed child kits, scaffold requirements and specialist guidance before choosing. JSON gives the canonical manifest, content hash and roles of supplied files. `kit show ID --sources` prints an installed kit piece by piece: each field, paragraph and file, with the shared part (`registry/parts`) or the kit it comes from. A pinned kit is already resolved, so it has none to show. Both commands read the pinned workflow catalogue when `--workflow-dir` is present.
- User manifests can set `tasks` and `themes` to arrays of capability labels and `discoveryBrief` to planning guidance. Keep discovery labels positive. Triage still uses `requestWords`.

```bash
sub0squad kit list --task visualization --theme SVG --target browser --runner node-test --json
sub0squad kit list --query '3D geometry'
sub0squad kit show web/app@1
```

A manual planning handoff points to the pinned catalogue. For a model planner, opt in by appending `--kit-discovery` to the plan job's `args` in a custom process. Starting with the built-in `planned` process, run the following with a configured local engine profile named `local`.

```bash
sub0squad process show planned | python3 -c '
import json
import sys

process = json.load(sys.stdin)
process["name"] = "planned-discovery"
plan = next(stage for stage in process["stages"] if stage["name"] == "plan")
assert plan["job"]["tool"] == "llm-planner"
plan["job"]["args"].append("--kit-discovery")
json.dump(process, sys.stdout)
' > planned-discovery.json
sub0squad process add planned-discovery --file planned-discovery.json
sub0squad do "Build an interactive browser diagram with inline SVG" --agent llm --engine local --process planned-discovery
```

The JSON and prose planners can read the pinned catalogue before drafting. A reply that consists of lookup lines spends the existing read allowance. The final reply follows the normal plan or prose contract.

```text
=== READ: kit-catalogue ===
=== READ: kit-catalogue SYMBOL list target=browser;theme=SVG;query=inline svg ===
=== READ: kit-catalogue SYMBOL list target=browser;page=2 ===
=== READ: kit-catalogue SYMBOL show web/app@1 ===
=== READ: kit-catalogue/web/app@1 LINES 1-20 ===
```

The existing web app kit supports inline SVG inside an HTML deliverable with real-browser checks. The web library kit supports 2D and 3D geometry as ES-module data and functions with deterministic Node tests. A standalone SVG or mesh deliverable needs a fixture that proves file delivery and checks the chosen format with a suitable parser or viewer. An image-generation kit needs a verified local model and execution path, explicit asset delivery, and observable QA for the produced image before it can be advertised as selectable.

## Process Jobs

Low-level durable process-job submission, logs, and lifecycle control.

- `submit` `[--spec FILE | -- <cmd> args...] [--cwd DIR] [--wall 0] [--memory-mib 0] [--grace 5] [--tool process] [--tier stub|local] [--env K=V]... [--lease RES=CAP] [--machine-lease] [--service] [--resume-arg ARG]... [--state-file PATH] [--state-schema NAME] [--allow-build-mismatch]`.
- `status [ID]` `[--json]` — works offline from journal + shim records.
- `logs ID` `[--stderr] [--follow|-f] [--run N]` — reads `<runDir>/stdout.log|stderr.log` directly (no daemon needed).
- `wait ID` `[--timeout 0]` — exits `0` succeeded / `1` other / `3` daemon down / `124` timeout.
- `cancel ID` (JSON) · `resume ID` (JSON; enforces build-ID match).

## Analysis and Proving

Replay, quality checks, proving blocks, scenarios, coverage, and utilities.

- `prompts list` prints every embedded prompt (`registry/prompts/**.md`, [design](../architecture/prompt-sources.md)) with the value names its tags read, partials followed. `prompts show ID [--set NAME=TEXT]... [--set-list NAME=A,B]... [--flag NAME]...` renders one with those values; a missing value, a value no tag reads or an unknown prompt exits `1`.
- `replay WF NODE` `[--seeds 1] [--think] [--decompose] [--fork] [--parallel 0] [--sequential-reason TEXT] [--engine PROFILE] [--max-tokens 3500] [--repair-turns 2] [--treatment baseline] [--stance baseline|specialist] [--accepted ITEM:FILE=PATH]...` — exits `0` if ≥1 variant passes, `1` if none, `2` setup error.
- `replay findings WF|DIR|FILE` `[--extract FILE]` — what a finished run raised, how often again, who was asked, and the hand-offs the [findings](../architecture/findings.md) rules refuse. Reads the run's record and journal, calls no model and changes nothing; `--extract` writes the trimmed history it read (`run-history-1`), which it also takes in place of a workflow. Exits `0`, `1` when the extract cannot be written, `2` when the run cannot be read.
- `replay plan WF|DIR --set findings.NAME=WORD|context.NAME=WORD...` `[--rounds N] [--after 1] [--out DIR] [--engine PROFILE] [--review-engine PROFILE] [--prepare] [-- PLANNER ARGS]` — one arm of an [experiment on plan convergence](../architecture/findings-desk.md#experiments): copies the run's planning, takes the copy back to its review round `--after`, and plans on there with the setting, for at most `--rounds` reviews and no polish. The run is only read. An engine that sends prompts off the machine has to be named here. `--prepare` makes the copy and prints the command. Exits as the planner does (`1`: the plan is held), `2` when the arm cannot be made.
- `qa DIR|WORKFLOW` — checks source tree or accepted outputs for duplication/long functions.
- `recall WF words...` `[--item NODE] [--limit 20]` — searches conversations, replies, gate outputs, briefings.
- `plan-lint FILE` `[--tps 5.0] [--slots 0] [--sigma 0.6]` — audits plan parallelism & critical path.
- `blueprint NAME` (JSON, the plan of a fixture: `calculator-web`, `calculator-cpp`, `calculator-py`, `text-stats-web`, and the fixture ladder's `hello-cpp`, `hello-cpp-fn`, `os-mini-web`) · `guard [--memory-mib N] [--reserve-mib 2048] [--disk-path P] [--disk-mib N]`.
- `fetch-model --url https://... --out FILE --sha256 H [--any-host 1]` (defaults to `huggingface.co/`).
- `block list` · `block run [--block -1] [--fixtures DIR] [--out out/scenarios] [--cases 1000] [--exe PATH]` → `block-results.json`.
- `scenario list` · `scenario selftest [--only F]` · `scenario run --engine SPEC [--only F] [--trials 10] [--parallel 2] [--min-lower 0.6] [--executor session|canvas] [--treatment baseline] [--stance baseline|specialist] [--repair-turns 2] [--max-tokens 3500] [--seed 1000] [--out out/scenarios]` → `scenario-results.json` · `scenario compare A.json B.json`.
- `run coverage DIR` — exits `1` if any model call is unreachable from canvas nodes.
- `optimize-job --workflow-dir DIR --item ID --engine SPEC [--rounds 1] [--treatments baseline,index,planfirst] [--max-tokens 3500] [--repair-turns 0] [--timeout 1700]` → `optimization.json`.
- `--version` · `--selftest`.

## Internal Worker Commands

Plumbing subcommands dispatched by `sub0squad.cpp` and invoked by the daemon/shims (not normal user entry points).

- **Scope & polish levers:** `--scope` (default `relevant`) controls feature ambition (how far a run may go beyond its request); `--polish none|standard|high|max` (defaulting from `--scope`: `none` for `asked`, `standard` for `relevant`, `high` for `ambitious`) independently controls post-validation craft critique rounds, worst-first node cap, rebuild permission, and closing audit (`${scope}`, `${polish}`).
- **LLM workers:** `llm-planner` (`--kit-discovery`), `llm-agent` (`--executor session|canvas`), `llm-fork` (`--attempt-wall 900`, `--section-wall 150`, `--contract-sections 1`, `--member-sections 1`, `--thrash-control 1`), `llm-designer`, `llm-architect --mode decompose|rearchitect|answer|revise|arbitrate` (`revise`: the parent answers a child's contract request, `--request TEXT`, writes `contract.json`; `arbitrate --question conflict|dispute|converged|oscillation|ceiling|child-failed`, `--item ""` is the root, writes `arbitration.json`), `llm-reviewer --workflow-dir D --item I --attempt N --engine E [--independence other-engine|fresh-context] [--panel 1|2] [--scope off|echo|reviewed]` (a fresh context shown the contract, the pass's files and the gate's evidence, never the author's conversation; writes `review.json`; exit 3 after one correction means no usable review). `llm-agent --scope echo|reviewed` asks the author for a `=== SCOPE ===` block once per contract revision and writes `scope.json`; the next pass is told the previous review's `now` findings. *(Note: `llm-canvas` does not exist; canvas mode is `llm-agent --executor canvas`.)*
- `llm-validate --workflow-dir D --request TEXT --engine E [--validation-rounds 2] [--repair-attempts 3] [--drive-strict 1]` — validate the integrated product with test, browser-drive and repair evidence. A zero validation-round count skips validation.
- `enhance --workflow-dir D [--engine PROFILE] [--request TEXT] [--scope-level LEVEL] [--polish LEVEL] [--rounds N] [--min-value N] [--max-nodes-per-round N]` — after validation: runs a fresh-context craft critic (when an engine and `--polish` > `none` are set, else pure zero-model backlog drain) over rendered screenshots, drive/measure telemetry, and registered findings; writes one guidance per selected node (with rebuild permission on `high`/`max`) into `enhancement.json` and records craft score progression + remaining weak areas in `report.md`; in a process step with `"accept": "enhance"` the daemon disputes those nodes (restoring accepted versions if re-integration/validation fails) and re-runs integration and validation.
- **CLI workers:** `cli-agent --backend <claude|adapter> [--adapter-cmd TOKEN]... [--probe] [--workflow-dir DIR --item ID --attempt N] [--workspace DIR --artifacts DIR] [--model M] [--prompt TEXT | --prompt-file PATH] [--mcp-config PATH] [--restricted 0|1] [--timeout SEC]` → `adapter-probe-1` or `agent-outcome-1`.
- **Mock workers:** `mock-worker`, `mock-planner --task T|--plan FILE --out D/plan.json` (records a blueprint, or the plan in a file, as the plan of the run in D), `mock-designer`, `mock-architect` (also `--mode revise|arbitrate`), `mock-agent` (`--scope`; per node and pass `ok`, `bug` or `same`, and concerns, from the workflow's `loop-script.json`, format `loop-script-1`), `mock-reviewer [--panel 1|2] [--independence K]` and `mock-arbitrator --question Q` (the script's review or arbitration, else accept with no findings and `fail`). No model call; the loop engine starts them under `--loop-core 1` (an author is told `--scope echo|reviewed` when the process asks for a scope check).
- **Planning, mends, kits, shim:** `plan-questions`, `mend-apply`, `kit-gate --workflow-dir D --item I --attempt N [--no-publish 1] [--ratchet 1] [--budget-ms B]`, `kit-integrate --workflow-dir D [--budget-ms B] [--drive 1]` (the one gate and integrator; every test node is judged by the test-intent rule, the one rule), `kit list` and `kit show ID` (the installed kits, built-in and `<state>/kits`), `kit replay <workflow-dir>... [--rules intent] [--observe] [--json]` (judge recorded attempts again; `--observe` re-runs the kept workspaces and times them), `exec-shim <runDir>`.

## Environment Variables

All `SUB0SQUAD_*` runtime, experiment, and test-override variables.

- **Core:** `SUB0SQUAD_HOME` (isolates `state/` & `run/`), `SUB0SQUAD_PORTAL_PORT` (`8780`), `SUB0SQUAD_PORTAL_HOST` (`127.0.0.1`), `SUB0SQUAD_REPLY_TIMEOUT` (`30` s), `SUB0SQUAD_EXIT_WITH` (`0`), `SUB0SQUAD_CAPTURE` (set `0` to disable `model-calls.ndjson`), `SUB0SQUAD_BROWSER_GPU` (`0` renders in software), `SUB0SQUAD_WEB_NETWORK` (`1` lets a page under test reach the internet; off by default), `SUB0SQUAD_CHROME`, `SUB0SQUAD_BLENDER` (path to an installed Blender executable for the mesh kit), `SUB0SQUAD_QT` (the prefix that holds Qt 6, for the window kit, when it is not installed where CMake looks; `doctor` checks it), `CPM_SOURCE_CACHE` (the packages a C++ project may use; `~/.cache/CPM`). Internal: `SUB0SQUAD_OFFLINE` (set for a project's build, which downloads nothing).
- **Experiment & Canvas (forwarded through `shim.cpp`):** `SUB0SQUAD_ISSUE_LAYER` (`0` off / `1` on / `2` adaptive default), `SUB0SQUAD_ISSUE_INLINE` (`3`), `SUB0SQUAD_FIXSITE` (`1`), `SUB0SQUAD_THINKPLAN`, `SUB0SQUAD_EDIT_ADDRESS` (`visible-range`), `SUB0SQUAD_T0_SIMPLE`, `SUB0SQUAD_CANVAS_TARGET` (`1`).
- **Test overrides & internal:** `SUB0SQUAD_BUILD_ID`, `SUB0SQUAD_FAKE_MEMAVAILABLE_FILE`, `SUB0SQUAD_TEST_POLL_SHIMS`, `SUB0SQUAD_WRITE_GOLDENS=1`; internal: `SUB0SQUAD_RUN_DIR`, `SUB0SQUAD_EVENT_FD`, `SUB0SQUAD_LEASE_INDEX`, `SUB0SQUAD_IN_SHIM`, `SUB0SQUAD_UP_ACTIVE`, `SUB0SQUAD_SCENARIO_ACTIVE`.

## Exit Codes and Failure Contracts

Standard exit codes and daemon/safety enforcement across CLI commands.

- `0` ok (or milestone in `project watch`, ≥1 pass in `replay`) · `4` paused or idle on an open blocking request (`project wait`) · `1` runtime/check failure or `ok:false` · `2` usage/bad arg/unknown workflow ID · `3` daemon unreachable · `64` standalone usage/precondition error (`EX_USAGE`) · `124` timeout (run continues).
- **Build-ID mismatch:** `submit`, `do`, `project submit`, `resume` send `buildId`; mismatch exits `1` (restart with `down && up`, or `--allow-build-mismatch` on submit/do).
- **Off-machine refusal:** `offmachine=1` or non-loopback host exits `2` unless `--allow-off-machine` is passed. Built-in HTTP client enforces `http://` loopback (`127.0.0.1`, `localhost`, `::1`).
- **Memory shedding:** `serve` sheds plain jobs below `--mem-shed-mib` (1536 MiB) and `--service` jobs below half that.

## Engine Spec Format

Syntax and keys parsed by `EngineProfile::parse` (`src/engine.cpp`).

Syntax: `NAME=http://HOST:PORT/PATH[,key=value]...` (or profile name `PROFILE` reading `<state>/engines/PROFILE.profile`). Endpoint must be `http://`; unknown keys fail parse.

| Key | Type / Default | Purpose |
|---|---|---|
| `model` | string (`NAME`) | OpenAI model id |
| `kind` | string (`external-server`) | `external-server` \| `spawned-server` |
| `ctx` | int (`4096`) | Context window tokens |
| `slots` | int ≥1 (`1`) | Max concurrent sequences |
| `thinking` | bool (`false`) | Enable reasoning output |
| `temp` / `top_p` / `top_k` | float / float / int | Sampling (`-1` = mode default) |
| `presence` / `min_p` | float (`0.0`) | Penalties / min-p |
| `effort` | string (`""`) | Reasoning effort (`xhigh\|medium\|low`) |
| `seed` | int64 (`-1`) | Base seed (`≥0` deterministic per item/turn) |
| `cache` | bool (`true`) | `cache_prompt` |
| `reply` | int >0 (`0`) | Server per-reply token cap |
| `reasoning` | int ≥0 \| `auto` (`""`) | Reasoning token budget |
| `offmachine` | bool (`false`) | Marks off-machine prompts (needs `--allow-off-machine`) |
| `telemetry` | string (`""`) | Telemetry adapter name |
