# Method

## Unit and comparison

An **arm** is a group of concurrent workers run under one configuration (usually three, each assigned one function). Its metrics are the sums over the workers.
A **Control** arm uses the host's ordinary file tools; a **Canvas** arm has no built-in file tool, only the Sub0Canvas MCP server. A Canvas arm names the Control
it is compared with (`control_ref`) and whether that Control ran in the same session (`paired`). An overview delta is computed per Canvas arm against its own
Control and then summarised, so a Control that happened to be cheap or dear in one session moves only its own pair.

## Cells, versions and what an overview may show

A **cell** is one configuration: scenario fixture and layout, host, model, effort, prompt profile, server options and the Sub0Canvas revision. The version is the
Sub0Canvas release the server belongs to; a development revision keys to the release it precedes. An overview of version V lists the cells that have a valid Canvas
arm at V and the profile classes `neutral`, `tuned` and `prefold`; `iteration` rounds (a prompt or server experiment in a series) appear in [history](history/) only.
When an overview covers more than one revision it says so, and the revision is part of each cell. Controls carry no Canvas version; they match on fixture, host,
model and effort, and a Control run under another harness revision is a different row.

The prompt profiles (`neutral`, `targeted`, `targeted-text`, `compact`, `prefold`) and server options (`compact`, `workspace`, `isolated`, `returnFold`) are defined, with sample prompts, in [profiles.md](profiles.md).

## Metrics

Absent means unavailable, never zero. Definitions apply to the arm total.

| Metric | Meaning | Caveat |
|---|---|---|
| `requests` | Model requests. | Antigravity reports turns; see its runner page. |
| `input_total` | Input tokens including cached input, summed over requests. | The Antigravity tables' "prompt tokens (sum)". A longer context resent each request counts each time. |
| `input_uncached` | Input not served from cache. | Closer to billed work; cache rates differ by provider. |
| `output` | Output tokens including reasoning. | |
| `peak_request_input` | Largest input of one request. | Antigravity: peak context. Compare with the worker's context cap. |
| `cost_usd` | Provider-reported cost. | Claude Code only today; null elsewhere. |
| `tool_failures` | Tool calls that returned an error. | Counts a failed call followed by a successful retry once. |
| `tests_passed` | The independent oracle passed. | A cheaper arm that fails its oracle is not a win. |

Side channels not in the totals (Codex automatic-review tokens, a coordinator's pre-fold) are named in the row's notes.

## Tool-call evidence

Totals say that an arm cost more; the call trace says why. Each Claude Code arm records `calls_by_tool`, `result_chars` (tool output returned to the workers),
`turn1_input` (the first request of a worker: system prompt, tool schemas and task, the fixed floor every later request resends) and `wasted_calls`,
computed by `trace_analysis.py` from the worker streams with scenario-independent rules:

| Rule | A call is wasted when |
|---|---|
| `error` | it returned an error, so its request bought nothing |
| `repeat` | the same tool was called with identical arguments before |
| `reread` | a native `Read` re-read a file already read whole |
| `outline` | a fold opened nothing and a later call read sections: the first call cost a request the second would have served alone |
| `postedit` | a read followed the worker's last edit |

`python3 validation/antigravity_sandbox/trace_analysis.py show LOG...` prints one worker's sequence with the flags, which is how a miss is diagnosed.
`shootout_store.py retrace` recomputes the columns of every arm whose compact logs are retained.

## CLI identity gate

The Canvas CLI has no version command, so a run could silently measure a stale binary. Before any paid run, `cli_identity.py` checks that no CLI source under `lib/`, `apps/` or `cmake/` is newer than the executable, and that the executable folds a one-function file. A failure stops the run; `--allow-stale-cli` overrides the staleness check only, and the override is recorded. Each arm's provenance stores `canvas_cli`: checkout, revision, dirty flag, executable SHA-256, and the override flag. `claude_suite.py` runs the gate once up front and prints the identity line.

## Spot checks and gates

`shootout_spot.py --where series=NAME [--compare series=OTHER]` evaluates a selection per cell against each arm's own Control and exits with the number of failed
gates, so an iteration loop can run a few pairs and stop on the result:

| Gate | Passes when (median over the cell's pairs) |
|---|---|
| `oracle` | every Canvas arm passed its tests |
| `input`, `cost` | input including cache, and cost, are no higher than the Control's |
| `waste` | no wasted calls in any Canvas arm |
| `requests`, `calls` | no more requests, and no more tool calls per worker, than the Control |
| `floor` | first-request input is at most 1,000 tokens above the Control's |
| `results` | tool results are no larger than the Control's |

`oracle`, `input` and `cost` are the outcome; the rest are the mechanism, which names the cause of an outcome miss before another model run is spent.
A spot check uses the profile class `iteration` and a `series` name, so it stays in the history pages and out of the version overviews.

## Validity

A run is `void` only for a closed set of reasons with evidence: `launch_error`, `runtime_fault`, `timeout`, `quota_interrupt`, `harness_error`. A model that fails the oracle
is a valid arm with `tests_passed` false. The overview shows valid over attempted arms so voiding is visible.

## Scenario provenance

A scenario has a meaningful slug ([registry](scenarios/registry.json)). Its fixture identity is the SHA-256 over the LF-normalised, materialised sandbox a worker is handed
(`fixture_identity.py`), so a result is traceable to exact bytes. The registry lists every known hash per layout with the reason it changed; CTest fails when a fixture changes
without a registered hash. Rows measured before hashes were recorded say `inferred`. `fixture_eol` records the line endings served, since CRLF changes token counts.

## Adding a scenario

A scenario needs no runner code. Create `validation/antigravity_sandbox/scenarios/<slug>/` with:

- `fixture/`: the sandbox a worker is handed, stubs included (LF line endings; the runner normalises).
- `scenario.json`: `slug` (equal to the directory name), `title`, `summary`, `layout`, `design_file`, `oracle` (an argv list run inside a copy of the finished sandbox), `tasks` (`worker`, `target`, `file`, one file per worker), `task_noun`.
- `solution/` (optional): files that overwrite the stubs and make the oracle pass.

`python3 validation/antigravity_sandbox/scenario_spec.py` proves that every fixture fails its oracle untouched and passes with its solution (CTest `test_scenario_specs`).
`shootout_store.py register-fixture <slug> <layout> --note ...` registers its hash and creates the registry entry; `claude_shootout.py run --scenario <slug>` and `claude_suite.py`
(add the scenario to `MATRIX`) then run it. The generic waste rules and gates apply unchanged. Unassigned files are checked byte for byte; several workers sharing one file are not supported
by this route because their unassigned code cannot be checked generically.

## Frontier axes

A token delta alone hides which axis moved. Each result is a point in this space, and a claim holds only at the point it was measured. Vary one axis at a time.

| Axis | Values seen | Why it moves the result |
|---|---|---|
| Foldable headroom (code a worker need not read) | `order-ledger` about 160 lines; `helper-composition` 4.5k to 63k tokens | A fold saves only what would otherwise be read. |
| Control strength | Antigravity Control re-sends a growing context for about 6 turns per worker; Haiku Control reads once, edits once (3 requests) | A weak Control inflates any saving; a tight one leaves tooling overhead to measure. |
| Tool surface | Canvas MCP schema 4 tools about 1.3k tokens (0.5.x), 5 tools about 2.1k tokens (0.6.x); host built-in tool schemas | Resent each request: a fixed cost, or a saving where Canvas replaces larger built-ins. |
| Prompt profile and server options | `neutral`, `compact`, `targeted`, `targeted-text`, `prefold`; `compact`, `isolated`, `returnFold`, workspace | Decide zoom round trips and result size; see [profiles.md](profiles.md). |
| Model tier and effort | gemini-3.5-flash-lite, Claude Haiku 5.5 low, gpt-6.1-terra low; local 27B and 9B queued | Weaker models explore more, in both arms. |
| Host | Antigravity subagents, Codex CLI, Claude Code, local runtime | System-prompt floor, caching, approval reviews and schema delivery differ. |
| Metric | input incl. cache, uncached, output, requests, peak, cost, wall time | They disagree: Haiku `targeted-text` is lower on input incl. cache, much lower uncached, lower cost. |
| Correctness and safety | oracle, parity, unrelated-byte preservation, tool failures | A cheaper run that breaks other bytes is not a win. |
| Concurrency | three workers, one module or several | Contention and claims show only when workers share a file. |

## 0.6.4 first pass with Luna and Qwen

The first pass uses one fresh Control and one Canvas arm per fixture and profile.
The eight configurations cover order-ledger and report-pipeline in separate
stage files, helper-composition spread across 4, 16 and 64 modules, the
16-module shared layout, text-toolkit and cart-pricing-js. Both profiles
(`neutral` and `targeted-text`) run even when their Controls have identical
instructions. This gives 16 pairs and 100 worker sessions per model. Do not
pool these observations with the earlier fixed-context or single-file pilots.

The coordinator runs arms serially, Control first, and workers concurrently
inside an arm. It checks the clean Canvas revision, fingerprints fresh fixtures
and checks protected files. The test process sees the fixture read-only in a
separate Bubblewrap namespace with no network or desktop session. Times cover
worker execution including tools and exclude the oracle. The harness was
under development at capture time, so the rows mark the harness dirty.
The retained summaries contain runner and adapter hashes, tool outcomes,
usage and oracle verdicts. They omit credentials, raw prompts and source.
Only the oracle determines correctness. A low token count on a failing arm
does not establish a saving for completed work.

- **QwenCloud** uses `qwen4-35b-a3b` with thinking off. Each worker chooses
  among three scoped functions. Control can read files, search for literal
  text and replace the assigned definition. Canvas can fold, grep and edit
  through the release MCP server. The coordinator binds the actor, workspace
  and allowed files. Tool counts include proposals rejected by the adapter.
  The loop stops at an accepted edit, a response without tool calls or five
  turns. Each turn allows 1,536 completion tokens. Missing edits and wrong
  answers remain in the observations. The provider's usage fields supply
  the token counts. The daily ledger also charges transport retries.
- **Codex** uses `gpt-6-luna` at low effort through the CLI with user config
  ignored. Control uses native tools. Canvas receives the MCP server and
  instructions to use it exclusively. Post-run auditing checks the tool
  boundary. The Codex harness records turn usage and checks request telemetry
  against local rollouts. Missing request telemetry is left blank.

Compare each model against its own Control. The two hosts have different
tool interfaces, turn budgets and stopping conditions. Individual cells are
directional observations. Revisit a cell only if uncertainty would change
the decision or if the harness invalidated a measurement.

For an offline rehearsal set `SUB0CANVAS_EXE` and `SUB0CANVAS_MCP` to the
0.6.4 executable and server, then run from the repository root with a fresh
output directory. This uses reference answers and the actual tool and oracle
paths. Live runs require separate owner approval and explicit host selection.

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/run_064.py --out out/runs/rehearsal-064
```

### Qwen turn-limit rerun

The turn limit only stops a runaway loop from spending tokens. It is not part of
the task, and finishing workers on other hosts make more calls than the first
pass allowed. Eleven Qwen arms in that pass had a worker that used all five turns
without an edit: nine Canvas and two Control. They are `void` (`harness_error`).
`recheck_064.py` reran just those arms from the same fixture bytes with 12 turns,
and the reruns stand in for them in the overview and trend (a second
rerun replaces the first the same way) (series `Qwen
turn-limit rerun`). `n` shows the voided attempt, and `*` marks a Canvas arm whose
Control ran in the other session. Only unfinished arms were rerun, so a wrong
answer that finished inside five turns got no second sample.

Eight of the 11 passed the oracle and `cart-pricing-js` (`neutral`, Canvas)
submitted every edit and failed it. Two Canvas arms still had a worker reach 12
turns. Their sessions were continued from the journal under the 40-turn limit
(`TURN_CAP`), and each stuck worker then edited within five more turns:
`text-toolkit` (`targeted-text`) passed and `helper-composition` shared
(`neutral`) failed the oracle.

### Private transcripts and reproducibility

The matrix keeps its transcripts under
`~/.local/state/sub0squad/matrix-state/v<release>/`, readable only by the owner.
A process lock prevents overlapping writers. Nothing is deleted automatically, so
a stopped run can continue later; remove a release's directory by hand once its
results are settled. Budget reservations and the keyring are independent of it.

For Qwen, each arm journals the materialized original fixture, workspace,
request messages, provider replies, usage, tool calls, results and accepted
source changes. Each step writes intent before dispatch. Restarting the same
collection replays completed steps without another billable call or edit.
`recheck_064.py` uses this to raise a turn limit: it copies the recorded run's
checkpoint and continues each stopped worker from its last turn, paying only for
new calls. A changed input or unresolved intent stops automatic replay. A missing
provider result cannot be reconstructed safely. The initial five-turn
collection predates this journal and has only usage and ordered tool
summaries. Missing conversations are not inferred.

For Codex the CLI supplies the prompt and JSONL stream. The local runner
retains these, including the thread identifier, and checks completed turns
before recording. It can reuse a completed Control after a pre-launch
Canvas failure. It cannot replay a partially executed native CLI turn.
The CLI's own account and session storage is managed separately.

Public records contain derived events and counts. They exclude private
transcript text, session identifiers, tool arguments, returned code, keys
and transport headers. A Control shell command can edit a file without a
dedicated file-change event. Inspect the oracle before interpreting edit counts.

## Iterating on faults

The loop for finding and fixing harness faults is in [iterate.md](iterate.md).
