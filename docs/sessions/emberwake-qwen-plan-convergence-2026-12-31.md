# Follow-up Session: Emberwake on Qwen Token Plan: plan review does not converge

Status: open (2026-12-31). Raised by the owner after the first Token Plan run; no owner decision yet on the options below.

**Goal:** get an Emberwake (`docs/requests/emberwake-3d.txt`, the brief that replaced Lylat Wars) run on the hosted Qwen Token Plan past planning, with
the normal levers first (`full-polish --scope relevant --polish standard`), then the max levers (`--scope ambitious --polish max`) only on success.

## What happened (run `lylat-qwen-tp-1`, workflow `w-000001`, 2026-12-31)

- Code: `main` at `c754fb45` (nothing newer on `origin`, nor in Sub0Canvas `main`), built from a working tree that carried ~20 uncommitted files from
  other sessions (engine/plan/workflow headers, `src/architect.cpp`, `src/ask_context.cpp`, cmake, docs). Binary `out/build/dev/sub0squad` v0.1.0-918-gc754fb45-dirty.
- Provider: Token Plan bridge `:8096` (`qwen_token_plan_adapter.py`, worker `slots=2`, ctx 65536; planner `plan-token-plan` ctx 131072), per
  [model-providers.md](../dev/model-providers.md#workflow-engine-specs-token-plan-primary). Bridge window: cap \$1.00 list-price / 800 calls.
- Triage chose the `web/app@1` kit (not `web/3d@1`); worth checking if that is intended for a three.js game.
- Result: **failed in planning, "planner failed twice"**, 0 items. Design finished; the plan was reviewed 9 times and never accepted.
  Cost: 327 calls, ~7.05M tokens in, ~1.16M out, \$0.61 of the \$1.00 window. Same failure as the 2026-12-28 hosted Qwen Lylat run
  ([evidence](requirements-layer-2026-12-24.md#12-lylat-qwen-evidence-2026-12-28)).

## What the traces show

Evidence: `out/runs/lylat-qwen-tp-1/state/workflows/w-000001/` (`plan-trace-r1..r9.md`, `plan-review.json`, `plan.candidate.json`, `harness-diagnostics.md`).
This is outside source control; copy what you need before the directory is cleaned.

| Round | Findings | Blocking | Major | Verdict |
| --- | --- | --- | --- | --- |
| r1 | 61 | 19 | 33 | revise |
| r2 | 49 | 5 | 39 | revise |
| r3 | 31 | 5 | 10 | revise |
| r4 | 45 | 4 | 14 | revise |
| r5 | 45 | 6 | 11 | revise |
| r6 | 51 | 4 | 18 | revise |
| r7 | 43 | 6 | 17 | revise |
| r8 | 38 | 2 | 17 | revise |
| r9 | 35 | 2 | 16 | revise |

- **The plan improved.** Round-1 composition gaps (AI gunner and boss spawn never called, no start routing, damage never applied to shield/hull) were closed. By
  r9 the reviewer confirmed matching shared values (projectile shape, id ranges, boss fields, radio events) and matching timings (heat, boost, combo).
- **The reviewer never settled.** 35–50 findings every round from r3 on, mostly wording-level or interface-level (an overlapping 0.66 threshold, empty `title`/`goal` on
  a test item, an unspecified `renderer.setSize` third argument, a debug cube left in the scene, an unnamed mirror target field).
  Each revision of a 72-card plan opens new small gaps. The two blocking findings at r9 are the same kind.
- **Two dependency mends stayed open:** `dev-app-collision` imports `src/app-environment-walls.js` and `dev-app-weapons` imports `src/app-score.js` without waiting for them.
- `dev-app-weapons` was over its card budget (~2650 tokens against 2460; diagnostics only).
- The planner's own limit is `--max-plan-reviews` (default 6, "runaway failsafe; stops early on accept or repeated findings", `src/planner.cpp:351`); the run went
  to 9 rounds with the resumed attempt. The loop stops on accept or repeated findings, and here neither occurred because the findings kept changing.

## Options (not decided)

| Option | Pros | Cons |
| --- | --- | --- |
| A. Retry the plan step only (`project retry` / `--start-from plan`) with the design kept | Cheapest, reuses design; tests whether the failure is repeatable | Likely fails the same way; spends more of the \$1.00 window (\$0.39 left, 473 calls at the time) |
| B. Retry with a higher `--max-plan-reviews` | No code change | The trend is flat after r3, so more rounds probably burn budget without convergence |
| C. Resume from `plan.candidate.json` accepting it when blocking = 0 (convergence rule) | Matches the observed state (2 blocking at r9); stops churn on wording-level findings | Needs a harness change (engine code other sessions are editing); risks accepting a plan with real interface gaps, so it needs the owner's say |
| D. Split or shrink the plan (fewer cards, one owner per shared value) | Attacks the cause: a 72-card plan gives the reviewer too many seams | Planner/design change; may lose Emberwake feature coverage |
| E. Different planner engine (PAYG `:8095`, or a stronger hosted model) for the plan step only | Isolates model vs harness | PAYG spends dollars; breaks "Token Plan first" unless fallback is justified |

Recommended order: A (cheap diagnostic) → if it fails the same way, C or D as a harness change under the [harness-reviewer brief](harness-resilience-2026-12-24.md#independent-harness-reviewer-owner-2026-12-28-provisional).
First check whether `plan-lint` or an existing flag already covers "blocking-only acceptance" before writing code (not yet checked).
Use `sub0squad replay` (`src/plan_replay.cpp`) to try plan-review changes against this recorded run without new model calls.

## Addendum: resumed with more rounds (2026-12-31, later)

- **The review was not repetition:** in r9 only 1 of 35 findings resembled an earlier round's; the desk resolved most of the ~75 it asked about each round.
- **Raising `--max-plan-reviews` alone does nothing.** The planner stops when six findings that were ruled on keep coming back (`raisedThoughRuled() >= 6`,
  `src/planner_review.cpp` `standstill`, "a settled disagreement is still open; the plan is held"). Rounds given on request bypass that: use
  `llm-planner ... --resume-held N` (`src/planner.cpp:374`). `sub0squad replay plan WF --after 9 --rounds N --prepare` makes the copy; its printed command
  must be run by hand (`--` planner args replace the defaults), adding `--allow-off-machine` and `--resume-held N`.
- **Result** (copy `out/runs/lylat-qwen-tp-1/replay-plan-r9`, \$0.10, 30 calls): r10 had **0 blocking** (49 findings), r11 had 1 blocking; then the **static check refused the plan**
  and the run stopped at round 11 of 14: `dev-app-collision` imports `src/app-weapons.js` without depending on `dev-app-weapons`; `dev-app-score` calls `fire()` owned by weapons.
- **Root cause found: genuine dependency cycles in the plan.** `dev-app-weapons` already depends on `dev-app-collision` and on `dev-app-score`, so adding the dependencies the check
  asks for would make cycles (weapons→collision→weapons, weapons→score→weapons). The planner cannot mend this with `deps`; the contracts must change (collision and
  score must not import weapons: pass the deactivate/fire callbacks in, or move the shared projectile pool to `dev-app-weapons-projectiles`). These are the same two
  mends that stayed open in the first run (`collision`↔`environment-walls`/`weapons`, `weapons`↔`score`).
- **So the planner's feedback is circular:** the static check tells the author to add a dependency that would create a cycle. This is a harness fault (the mend text should name the cycle and
  say to remove the import or invert the call), more than a reviewer convergence problem.
- **Harness fix landed (2027-01-02):** `checkWebScaffoldImports` (`import-without-dependency`), `checkWebModules` (`load-without-dependency`), and `unmetCalls` / `UnmetCall::toText`
  (`unmet-call`, bare and qualified) in `src/plan_checks.cpp` and `include/sub0squad/plan_checks.hpp` are now cycle-aware: when the target already depends on the caller, the diagnostic names
  the dependency cycle and tells the author to remove the import/call and invert it (callback/parameter, shared state, or lower shared module) instead of asking for an impossible `deps` edge.
  Covered by unit tests in `tests/test_plan.cpp` and `tests/test_project.cpp`.
- **Session cleanup (2027-01-02):** stopped the `out/runs/lylat-qwen-tp-1` daemon and portal cleanly (`sub0squad down`). Bridge `:8096` left running untouched (357 calls, \$0.71 of \$1.00 used, \$0.29 left).

## How to reproduce or continue

Standing rules: Token Plan bridge first; never stop or restart bridge services; the Qwen bridge budget is per port and persisted.
The daemon was started armed for one hosted run (outside the default sandbox, since loopback and `systemd --user` are not reachable inside it):

```sh
export SUB0SQUAD_HOME=$PWD/out/runs/NAME          # a new NAME each run
X=$PWD/out/build/dev/sub0squad
A=$PWD/validation/antigravity_sandbox/qwen_token_plan_adapter.py
W="qwen-token-plan=$A,kind=cli-adapter,model=qwen4-35b-a3b,ctx=65536,slots=2,offmachine=1"
P="plan-token-plan=http://127.0.0.1:8096/v1,model=qwen4-35b-a3b,ctx=131072,slots=2,offmachine=1"
$X up --portal-port 0 --frontier owner_approved_run --approve-workflow w-000001 --approve-data public --approve-calls 800 \
  --approve-engine qwen-token-plan=$A --approve-engine plan-token-plan=http://127.0.0.1:8096/v1
$X preflight --engine "$W" --engine "$P" --allow-off-machine
$X do "$(cat docs/requests/emberwake-3d.txt)" --agent llm --engine "$W" --engine "$P" --allow-off-machine --data-class public \
  --executor fork --process full-polish --scope relevant --polish standard --repair-turns 2
```

Notes: without `--frontier owner_approved_run` the submit is refused (`off-machine policy is 'off'`). `cmake` is a snap and is not on the sandbox `PATH`;
build with `PATH=$PATH:/snap/bin nice cmake --build out/build/dev -j8` outside the sandbox. `scripts/new-request.sh` expects `out/build/latest`, which does not exist here.
`project status` can hang for a long wait on a busy daemon; use `timeout 30`. Run `sub0squad down` when finished (the daemon for `lylat-qwen-tp-1` may still be up).

## Next steps

1. Check bridge usage (`curl :8096/usage`), the daemon state, and run `down` if it is still up.
2. Decide among A–E with the owner; do A first.
3. Only after a run passes normal levers: second run at `--scope ambitious --polish max` (new `NAME`, fresh approval and call budget; check the \$1.00 window first,
   since a max-polish run needs far more than a plan).
4. Update [backlog.md](../core/backlog.md) with the outcome and delete this brief when closed.
