# Can the harness find its own faults? Review of the workflow and prompts, 2026-12-22

The combat slice's plan (run 6) had five faults that were found by a person reading it. This review asks why no agent found them, and what else in the workflow
loses the same kind of signal. Evidence: the recorded prompts, verdicts and journals of runs 6 (`out/proving/combat/`), and the review benchmark
(`validation/plan_bench/review_bench.py`).

## Found and fixed

| Gap | Evidence | Change |
|---|---|---|
| The plan reviewer judged without tracing: verdict asked first, thinking off, no existing source | 0.3 of 5 faults found on average, 1 across three trials | Four written passes (request, shared values, change over time, existing calls), verdict last, thinking on, source of changed modules shown: 3.5 of 5 on average, all five across four trials |
| A reply cut off before its verdict counted as accept | default verdict `accept` | No verdict is `none`, and the round is repeated |
| Hosted workers had no role and no push-back | 0 concerns in 44 worker prompts | They get the same stance as the built-in agent, plus "check before you write" |
| The concern format said it would not be answered | wording | It says who receives it |
| Worker concerns were never routed to the planner in the real-model process | `decide.requests` false in `full-polish` | True |
| Hosted workers never saw review findings or guidance | a test writer returned a byte-identical file from pass 2 to pass 9 | Delivered (the commit before this one) |
| Test nodes were reviewed as code: a statement is met only by a passing test, and test-first tests fail | every statement unmet on test nodes | The reviewer has wording for a node that writes tests |
| Every stop rule was off; only the pass budget ended a node | one test item took 21 passes | `converged` 2, `oscillation` 2, `diminishing`; an unchanged file is converged whatever new finding arrives |
| Module authors were not told they own agreement between cards | the five faults | Stated in the authoring rules |
| Testers of a changed module did not see it | invented values for what must be kept | Its source is included on the tester's card |
| A design that divided a slice into new modules only, so nothing called them; no rounds of review could fix it | run-7: "no item edits `src/app-loop.js`" in all seven rounds | The design is refused unless existing modules reach the new ones; a reviewer's `no item edits src/<file>` adds an owner |
| The static check reported the project type's own files as missing, every round | run-7 log, the vendored ThreeJS | They count as present |
| A sub-module refused its division twice and the whole run failed | run-8, first attempt | It is kept whole and recorded |
| The unwired-module refusal did not say what was missing | run-8: the loop had a section and no `Needs:` line | The refusal names the sections without one, and is asked once |

## Open, in the order they are likely to matter

1. **Nothing learned in a slice reaches the next one.** `--base` carries files only. Registered findings, unanswered concerns, limitations and owner corrections of
   the previous workflow should open the next slice's planning. This is the largest compounding gap.
2. **The node reviewer, test audit and visual review are unmeasured.** The node reviewer still asks for its verdict first, with thinking off. Each needs a small
   set of cases with known faults before its wording is changed, as the plan reviewer now has.
3. **A concern on a passing attempt is recorded and read by nobody.** Only a tester's request or a failing attempt reaches the planner.
4. **Worker prompts carry waste:** the task is stated twice, and every writer gets the whole project-type brief (14 % of the characters in run 6), including rendering
   rules for a constants test. Measure before trimming.
5. **The design brief carries the design review raw.** Run-7: 13,000 characters became 73,000, with questions left open ("decide which"), sent with every authoring
   call. Condense it into settled decisions, and measure that nothing needed is lost.
6. **Ten passes per leaf** is the ceiling. With the stop rules on, record the passes actually used and lower it.

## Limits of this evidence

The benchmark's one case is the plan the faults came from, so it shows what the reviewer can find, not how it does on a new plan. Trials are few. The stop rules and
the tester wording are tested for behaviour, not yet measured on a run. A replan and build of the combat slice is the next measurement.
