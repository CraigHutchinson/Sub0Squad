# Hosted element tests on the Qwen 35B cloud endpoint

How to run one element of the loop on the hosted model, what a valid run is and what to keep. Web calculator scale, tiny, one element at a time. The harness is
[`scripts/element_run.py`](../../scripts/element_run.py) (standard library only); its test is `test_element_run`. Results go to
[element-runs/results.csv](element-runs/results.csv), whose new columns are in [element-runs/columns.md](element-runs/columns.md) (the others keep the meaning
of the [shootout's](shootout/results/columns.md)).

## Access is session-scoped

The owner approved the hosted Qwen 35B endpoint (`qwen4-35b-a3b`, Singapore, through the loopback bridge) **for the session that was asked, and for these element tests
only**. The permission does not carry over: each later session asks the owner again, and the harness refuses a real run without `--authorised-by` and `--session-id`.
Prompts and code leave the machine, so the data class is `public`: the request and the plan are synthetic text, and a private class is refused by the daemon. The key stays in
the bridge process ([qwen-smoke.md](qwen-smoke.md)); nothing here reads, prints or stores it. Never touch the shared engine on port 8092.

## The engines

A hosted run names two engines, as the earlier runs did (the harness builds both for `--hosted-qwen`):

- `qwen=<adapter>,kind=cli-adapter,model=qwen4-35b-a3b,ctx=65536,slots=2,offmachine=1`: the workers, one hosted request per job through `validation/antigravity_sandbox/qwen_token_plan_adapter.py` by default on Token Plan port 8096 (or `squad_adapter.py` with `slots=4` on PAYG fallback port 8095 via `--bridge-port 8095`).
- `plan=http://127.0.0.1:8096/v1,model=qwen4-35b-a3b,ctx=131072,slots=2,offmachine=1`: the Token Plan bridge (default; `:8095` for PAYG fallback), a completion engine. The planner is routed to it (`--engine-for planner=plan`),
  and so are the architect and the arbitrator unless a route says otherwise: a command-line adapter cannot complete chat messages, and until the fix of 2026-12-16 an unrouted
  architect took the adapter and every `llm-architect` job failed with "only http:// URLs are supported".

No ladder file is used: a ladder needs a hosted rung approved per engine, and one engine per role is what these tests measure. The daemon's launch lock is armed for the one workflow
and each engine once (`up --frontier owner_approved_run --approve-workflow w-000001 --approve-engine NAME=PROGRAM_OR_URL ... --approve-data public --approve-calls N`); the run is submitted with
`--allow-off-machine --data-class public`. Completion calls (planner, architect) are not counted against `--approve-calls`: the bridge's own `--cap` and `--max-calls` are their limit.
`--approve-calls` defaults to the element's `--max-calls`, so the record never claims a larger allowance than the bridge's.

## Checks first

The harness does 2 to 6 itself and refuses to start if one fails (exit 2, nothing written). Do 1 and 7 by hand.

1. **Build of the current commit.** Tree clean and committed; `cmake -S . -B out/build/dev` (the version is fixed at configure), one build at a time using all available cores (`-j$(nproc)`), never while a local model run needs the host.
   `out/build/dev/sub0squad --version` shows `g<short hash of HEAD>` and no `-dirty`. A dry run may use another binary and is then marked not comparable.
2. **Identity pinned in [element-runs/identity.json](element-runs/identity.json):** the hash of `process show` for `standard`, `planned` and `iterative`, the content hash of every kit
   (`kit show ID`), and one hash over the prompt census (`tests/data/prompts/census`). A difference refuses the run. After reviewing a change to a prompt, kit or process:
   `ctest --test-dir out/build/dev -R prompts_census`, then `python3 scripts/element_run.py --pin`, and commit the pin with the change.
3. **Approval of this session** recorded: `--authorised-by` names who said yes in this session and `--session-id` the session.
4. **Bridge up with this element's budget** (see [model providers](../dev/model-providers.md#qwen-token-plan-and-payg)): Token Plan on port 8096 first (`slots=2`), or PAYG fallback on port 8095 (`slots=4`), with the caps below (open an idle new window with `--reset-budget --cap USD --max-calls N` per [budget administration](../dev/model-providers.md#budget-and-readiness-administration)). The harness reads `GET /usage` (loopback, no model call) before and after, and refuses when it does not answer.
5. **Engines reachable, no model call:** `sub0squad preflight --engine <qwen spec> --engine <plan spec>` (the harness runs it in the run's own state directory): the adapter's prerequisites, the bridge's
   `/models` and `/slots`, no other daemon holding the machine. `doctor` is the same without the machine check.
6. **Budgets set:** the run gets `--budget-tokens`, `--budget-wall` and `--max-tokens`; the harness watches the caps below; the bridge stops at its own cap with HTTP 402.
7. **Nothing else running** that needs the host; ports 8092, 8096/8095 (the bridges) and 8780 are not otherwise used: each run starts its own daemon with `--no-portal` in `out/element-runs/<id>/home`.

## Running one element

```sh
python3 scripts/element_run.py E1 --dry-run                    # the mock engine: proves the path, nothing is sent, not comparable
python3 scripts/element_run.py E1 --hosted-qwen --authorised-by "<who said yes>" --session-id "<this session>"
```

`--cap-tokens`, `--cap-cost`, `--cap-wall` and `--cap-stall` change a cap for one run (0 turns it off); `--list` prints the elements. The record is `out/element-runs/<date>-<element>-<n>/`:
`record.json` (metrics, access, provenance, oracle, comparable), `ledger.ndjson`, `verdicts/`, `decisions.json`, `status.json`, `journal.ndjson`, `model-calls.ndjson` when the run kept them,
and the state directory `home/`. One row is appended to the results CSV. Exit 0: valid record; 1: invalid (a cap was passed or the oracle failed); 2: refused.

## Elements

Caps are tokens (in plus out), USD at the model card's list price (input $0.06, cached $0.003, output $0.36 per million), wall seconds and seconds without progress. Every element
costs well under two cents. The request of E1 is [element-runs/request-calculator-tiny.txt](element-runs/request-calculator-tiny.txt); E3, E4 and E7 build the `calculator-web` blueprint with
real workers (its plan is deterministic, so the planner is not paid again); E2 and E5 are one tool job each over a fixture made from a finished mock run of that blueprint.

| Element | Tokens | USD | Wall s | Stall s | Bridge `--cap` / `--max-calls` |
|---|---:|---:|---:|---:|---|
| E1 | 40000 | 0.012 | 300 | 150 | 0.02 / 12 |
| E2 | 20000 | 0.006 | 240 | 200 | 0.01 / 4 |
| E3 | 60000 | 0.015 | 420 | 200 | 0.03 / 12 |
| E4 | 110000 | 0.02 | 600 | 240 | 0.04 / 20 |
| E5 | 25000 | 0.008 | 240 | 200 | 0.012 / 4 |
| E6 | 0 | 0.0 | 0 | 0 | none |
| E7 | 40000 | 0.01 | 300 | 200 | 0.02 / 10 |

## E1 Planner writes a valid plan-4

- **Request:** the tiny calculator page above. **Command:** `do "<request>" --agent llm --engine qwen=... --engine plan=... --engine-for planner=plan --allow-off-machine --data-class public --process plan-only --max-tokens 12000 --repair-turns 2 --budget-tokens 40000 --budget-wall 300`.
  `plan-only` is `planned` with its plan stage alone, which the harness writes into the run's state: the workflow ends with the plan and no worker can start.
- **Success:** `plan.json` has schema `plan-4`, `plan-lint` exits 0 (the planner only hands over a plan that passed `checkPlan`); the planner's turns and refusals are in `planner.json` and the store.
- **Measures:** tokens in and out and turns to a valid plan, refusals per turn, items and levels in the plan.

## E2 Architect revises a contract after an interface gap

- **Request:** the interface-gap text in the harness (`INTERFACE_GAP`: the page tests expect `evaluate(text)` to return a number or throw, the contract of `dev-engine` does not say). **Command:** `llm-architect --mode revise --workflow-dir <fixture> --item dev-engine --attempt 1 --request <text> --engine plan=... --timeout 240`.
- **Success:** exit 0 and `pass-1/contract.json` (`contract-1`) with decision `revised` or `declined` and a non-empty answer; `revised` with a changed `card.contract` is the case the loop needs.
- **Measures:** tokens, correction turns, the decision, whether the revision names the missing behaviour. This is the job the 2026-12-14 run could not start.

## E3 Test-intent rule on model-written tests

- **Command:** `project submit --task calculator-web --agent llm ... --process standard --max-local 2 --budget-tokens 60000`; stopped when `test-engine` is settled.
- **Success:** the tester node has a verdict. **Measures:** the intents the tests declare (`new`, `preserve`, `fix`, `guard`, none stated), the tests the rule refused as not doing what their intent says
  (`mismatch`), gate pass, fail and skip, and tests run, failed and skipped, from the verdict and its observation.

## E4 Retry after a gate failure and the moves used

- **Command:** as E3 with `--max-local 3`, stopped when `dev-engine` is settled.
- **Success:** at least one gate failure was followed by another attempt. A first-pass accept is a valid record that did not exercise the element (`oracle.exercised` false): rerun, do not claim it.
- **Measures:** attempts per item (`retries`), the decisions that are moves (`moves`) and which, the failure classes, tokens per attempt.

## E5 Reviewer critique of a finished pass

- **Command:** `llm-reviewer --workflow-dir <fixture> --item dev-engine --attempt 1 --independence fresh-context --engine plan=...`. Run as a tool job: the daemon refuses a hosted or command-line reviewer
  (`reviewJob`: "a review by a CLI or hosted engine is not built"), so a review under `iterative` on this endpoint is not yet possible; the gap is in the [backlog](../core/backlog.md).
- **Success:** exit 0 and a `review-1` with a verdict. **Measures:** findings, findings with an anchor (a trace), `now` against registered, tokens. "Budget kept" cannot be read from a tool job: E7 reads budgets.

## E6 Visual inspection: BLOCKED

Nothing carries an image to a model today. The browser helper's `page.screenshot()` runs inside a test and its bytes are not kept as evidence; the engine request, `squad_adapter.py` and the bridge forward
text messages only. Missing: a job that keeps screenshots as evidence with the verdict, a request form with image parts through the engine and the bridge, and a check that the endpoint's model reads images.
`element_run.py E6` writes a BLOCKED record and no run. See the backlog item.

## E7 Budgets and termination records

- **Command:** as E3 over the whole blueprint with `--budget-tokens 12000`, to the end of the workflow.
- **Success:** a budget stop is recorded, or the run stays inside the envelope; spending over 125 % of it with no stop recorded fails. A run that never reaches the budget is valid and not exercised.
- **Measures:** spend against allowed per node and for the root (`project status --json`), the decision that ended each node, the stop reason.

## What makes a run valid and comparable

- **Valid:** the harness did not stop it for a cap or lack of progress, the oracle did not fail, and the record is complete. A model that fails the element is a valid record with `oracle.passed` false.
- **Comparable:** a hosted run of a clean commit with the binary built from it and every provenance field filled: commit, process id and hash, kit ids and hashes, prompt census hash, the exact command lines,
  request and fixture hash, date. Anything missing, a dry run, a dirty tree or a binary of another commit marks the record `not_comparable` with the reasons; it is kept, never used as a baseline.
- **Not comparable across:** another commit, prompt census, process or kit hash. Records name the Sub0Canvas revision of the checkout when the run is written up.

## Stopping a runaway run

The harness stops a workflow with `project cancel w-000001` (then `down` for its own daemon) when a cap is passed or nothing has been written for the stall time, and ends a tool job by terminating the child it started.
By hand: `SUB0SQUAD_HOME=out/element-runs/<id>/home out/build/dev/sub0squad project cancel w-000001`, then `... down`. The bridge stops itself at `--cap` or `--max-calls`
and its own terminal ends it (Ctrl+C prints its totals). Stop only what you started; the bridge is the owner's.

## After a run

Look at `record.json` first, then the ledger and verdicts. File each real-model failure in [the backlog](../core/backlog.md) with its record id; update the results CSV in the commit. Check the provider's usage
page against the bridge's report: the harness's cost is an estimate. The permission ends with the session.

## Findings

### E1, first run (`2026-12-16-E1-1`, commit 78568cf)

The plan was written and passed `plan-lint`; the run passed its token cap (51017 against 40000: 38086 in and 12931 out over 5 calls) and is kept as void. It used the planner wording from before
pull request #29, so a later run is not a like-for-like measure of the fixes below: the planner's prompt changed as well as its reply reading.

| Fault | Cause | Fixed by |
|---|---|---|
| Turn 1 refused as too serial | The 2.0x bar applied to a tiny request whose plan cannot reach it | The bar is waived when no item is large (complexity 3) and even without its non-test dependencies the plan stays under it (`barWaived`) |
| Turns 2 and 3: edits not applied | New FILE blocks after EDIT blocks were refused; a FILE header named inside a sentence opened a block | FILE blocks may follow one another; a header counts only on its own line |
| Turn 4: edits not applied | Each new file was wrapped in an EDIT as a FILE block of the same path | Read when the EDIT names no lines or all of them; the repair message shows one correct reply |
| Ledger: `local`, stub, on this machine, no cost | Provenance came from the job's tier and reports, not the engine's profile | An off-machine engine's job is recorded `hosted`, off-machine, with notional cost units |
| Tester jobs started after the plan | The harness stopped `planned` from outside, after the daemon had gone on | E1 runs `plan-only` |
| Record allowed 40 calls, bridge 12 | Two separate defaults | One: the element's `--max-calls` |

The recorded replies are fixtures (`tests/data/planner/e1/`). No cap is changed: the overspend was the refusals. The first call took 6503 tokens (4988 in, 1515 out), and under the waiver that plan is taken.

