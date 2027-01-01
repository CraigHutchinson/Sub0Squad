# Sub0Squad CLI — API Card

Compact command card for a CLI agent (16k-context friendly). Every command below is verified against `src/`.
**Need exact flags, env vars, or failure contracts?** Zoom into [cli-reference.md](cli-reference.md) via `READ` (e.g. `=== READ: docs/tooling/cli-reference.md SYMBOL Workflows and Inbox ===`).

## Quick Workflow

```sh
export SUB0SQUAD_HOME="$PWD/out/home"          # isolate state/ and run/
sub0squad preflight [--engine NAME=URL]        # doctor + build match + idle slot check
sub0squad up [--frontier off] [--portal-port 0] [--portal-lan]# start detached daemon + portal
sub0squad do "task..." --agent llm --engine "$ENGINE" --executor fork --process planned
sub0squad do "task..." --process iterative [--loop-script F] [--budget-tokens N] [--budget-cost C] [--budget-wall S]  # the loop core is the one engine
sub0squad project watch w-000001 --json        # event-driven follow (returns cursor)
sub0squad project wait w-000001 --timeout 900  # block until terminal (0=ok, 1=fail, 4=paused, 124=timeout)
sub0squad project status w-000001 --json       # works offline from journal
sub0squad down [--cancel]                      # pause running workflows (resumable), cancel their jobs, stop daemon & portal
```

## Command Map

| Task | Commands | Zoom-in section in `cli-reference.md` |
|---|---|---|
| Health & daemon | `doctor`, `preflight`, `up`, `down`, `serve`, `ping`, `check`, `stop`, `portal`, `archive`, `wizard` | `Lifecycle and Daemon` |
| Workflows & inbox | `do`, `project submit\|status\|plan\|pause\|resume\|retry\|bundle\|items\|show\|accepted\|check-record\|wait\|watch\|cancel\|answers`, `request list\|raise\|answer`, `process list\|show\|tools\|check\|mends\|add` | `Workflows and Inbox` |
| Raw process jobs | `submit`, `status`, `logs`, `wait`, `cancel`, `resume` | `Process Jobs` |
| Analysis & proving | `replay`, `qa`, `recall`, `plan-lint`, `blueprint`, `kit list\|show\|replay`, `part list\|show\|capture\|verify\|promote\|import\|check\|create\|develop\|diff\|consumers`, `prompts list\|show`, `guard`, `fetch-model`, `block list\|run`, `scenario list\|selftest\|run\|compare`, `run coverage`, `optimize-job` | `Analysis and Proving` |
| Role jobs (internal, run by the engine) | `mock-reviewer`, `llm-reviewer`, `mock-arbitrator`, `mock-architect\|llm-architect --mode revise\|arbitrate` | `Internal Worker Commands` |
| Engine spec | `NAME=http://HOST:PORT/PATH[,model=...,ctx=...,slots=...,reply=...,step=...,offmachine=0\|1]` (`step`: the prompt size in tokens above which the provider charges more, 100000 for Haiku 5.5; turns are kept under it and a plan review is cut into even parts; unset: only the window counts) or profile name in `<state>/engines/NAME.profile` | `Engine Spec Format` |

## Key Invariants & Exit Codes

- **Exit codes:** `0` ok · `1` runtime/check failure · `2` usage/bad arg/unknown workflow ID · `3` daemon unreachable · `64` standalone usage/precondition error · `124` timeout (run keeps going).
- **Catalogue:** `kit list --query TEXT` searches installed kits. `kit show ID` reads one exact kit; `--sources` names the part each piece comes from. Add `--workflow-dir DIR` to inspect a pinned catalogue.
- **Local reuse** — `project submit --task TASK --parts` freezes eligible personal libraries for a local workflow.
  Inspect them with `part list --workflow-dir DIR` and `part show REF --workflow-dir DIR --json`.
  [Bind a consumer test and exact revision](cli-reference.md#using-a-local-part) before execution.
- **[Local development](cli-reference.md#developing-a-part)** enables agents to propose a new library or
  a revision with `--parts`. Add `--parts-project ID` for the project's own releases. Use `part create`
  or `part develop REF --mode refine|improve|extend|fork|replace` for a plan handoff. Inspect with
  `part diff OLD NEW` and `part consumers REF --workflow-dir DIR`. Capture and promotion are explicit.
- **Hosted reuse** requires a [separately approved project](cli-reference.md#one-approved-hosted-worker),
  `--parts --parts-from PROJECT` and one `--approve-part PROJECT:OWNER/NAME@VERSION=SHA256` on the daemon
  for every release and dependency. The personal catalogue stays local.
- **Prompts:** `prompts list` names every embedded prompt (registry/prompts) with the values its tags read; `prompts show ID [--set NAME=TEXT]... [--set-list NAME=A,B]... [--flag NAME]...` renders one.
- **Offline-readable:** `status`, `project status`, `project bundle`, `project items\|show\|accepted\|check-record`, `request list`, `logs`, and `portal` read the journal/logs/store directly when the daemon is stopped.
- **Build-ID guard:** after a rebuild, run `sub0squad down && sub0squad up` (stale daemon rejects `submit`/`do`/`resume` with exit `1`).
- **Safety:** off-machine engines require `--allow-off-machine` (owner-requested runs only); frontier stays `off` or `stub` unless the owner requests one hosted run (`owner_approved_run`, [cli-reference.md](cli-reference.md)). `stop` leaves jobs/portal running; `down` ends jobs and pauses workflows. State × verb: `pause` running; `resume` paused or cancelled; `retry` any but running or awaiting-plan (also `root.STEP`; not the plan/brief steps); `cancel` running, awaiting-plan or paused.
- **Canvas mode:** there is no `llm-canvas` subcommand—use `--executor canvas` (or `session` / `fork`).
