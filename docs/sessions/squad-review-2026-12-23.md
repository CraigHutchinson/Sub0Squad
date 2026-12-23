# Ledger: end-to-end review of Sub0Squad

Status: applied 2026-12-23; what is left is in [../core/backlog.md](../core/backlog.md) (the next phase). This file records each finding and how it was
weighed, and goes when the next phase has closed. Rule audit: [harness-rule-audit-2026-12-23.md](harness-rule-audit-2026-12-23.md).

Severity: **H** wrong result, lost work or a check not run; **M** wasted calls or effort, or a defect that costs later fixes; **L** hygiene.
Nothing here was proved on a model: every proof is a scripted engine, a unit test, or a count over recorded runs in `out/proving/`.

## Review findings (beyond the rule audit)

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R1 | M | `--key value` job arguments read by seven copies of one function and two other forms | Fixed: `job_args.hpp` |
| R2 | M | Stream, record, verdict and token count of a model call written out about 20 times, differing by accident: failed calls of the planner, designer and validator left no record; the prose step's tokens were not counted | Fixed: `agent::ModelCalls` (all but `fork`, which the canvas adoption step 5 replaces) |
| R3 | H | The single-document planner path built a plan its reviewer never judged (engine error: accepted), against row 158; a cut reply cost a planner turn although the planner was not at fault | Fixed: asked once more without thinking, then held. Against holding: a transient engine fault now fails planning; taken as the recorded owner rule |
| R4 | H | Three readings of the browser drive report had drifted (integration ignored `measured major:`) | Fixed: `driveDefects`. Integration still leaves measurements to the validator: failing it there would stop validation, which is what repairs them |
| R5 | M | Validator had its own FILE and READ readers: `SYMBOL` was ignored (top of file shown), old answers cut mid-line | Fixed: the planner's and the library's readers |
| R6 | H | `copyTree` swallowed errors: a gate workspace or product could be judged or delivered with files missing; a failed copy at acceptance destroyed the accepted version | Fixed: errors propagate; acceptance is staged and swapped |
| R7 | M | A node's disputed/restored state was derived twice | Fixed: `disputedOf` |
| R8 | L | `linesOf`, `trimmed`, qualified-name leaf duplicated | Fixed: `text_util.hpp` (contract, fork) |
| R9 | M | Designer prompt told both to make "a loop" its own module and never to | Fixed (audit D15) |
| R10 | H | The daemon ignores failed writes of `plan.json`, `mends.json`, `loop-script.json` and the enhancement base | Planned (next phase 3) |
| R11 | M | `planner.cpp` holds two planning engines in one function of about 1,200 lines; the plan-review request is built twice | Planned (next phase 2). Not moved now: the two orders differ in prompt bytes and no census covers the per-module path |
| R12 | M | Decision records are strings (`action`, and `askParent`'s reason and revision found by searching JSON text) | Planned (next phase 8) |
| R13 | M | The validator ranks and folds sources by file names of one past project (`app-game.js`, `hud`, `shader`) | Planned (next phase 9) |
| R14 | L | Validator walks the product tree with three functions beside `files::filesUnder` | Planned (next phase 9) |

| R15 | H | The canvas store takes UTF-8 only (its newer revision refuses the rest; before, such items were skipped), and most callers discard the answer | Fixed at the one seam, `RunStoreWriter`: text is made valid (each bad byte U+FFFD) and any refusal is printed. Replacing bytes was chosen over refusing: the record matters more than the byte, and `.bodies/` keeps text as it was |
| R16 | L | The same revision no longer delivers link or tag events that name private items | Checked, no change: the one subscription (`daemon-scheduler`) hides no tags, squad tags no item, and the daemon acknowledges by frontier |

## Rule audit outcomes (every id whose verdict was not KEEP)

**Applied:** D02 (on main; widened to module cards), D15, M12, M14, M15 (comments only), M20, V01, V02, V03, V04, V08, V09, V10, V15, V18, S01, G09, K01,
Q06, R01 (narrowed: `accept` with a finding to take now is read as `revise`; `revise` with nothing to take stays refused, since it names no work and was never
recorded). S02's note (an empty scaffold file) applied.

- V01 was weighed against the recorded plans: holding them to every check would refuse 4 of 18 that built (stub statement count) and catch 1 real missing
  dependency, so the per-module path sends problems to the authors and records what is left without holding the plan.

**Kept as it is, the audit's change not taken:**

| Id | Why |
|---|---|
| D01 | Row 188 (on main) already drops and records; no recorded case of a product that is a test tool |
| D03, D09 | Two tries with the reply shown (row 188) is untested against the recorded root failures, which predate it; re-measure before adding a mend |
| D04 | The rule comes from a real run (a deep id dropped silently, then needed); the retry now shows the reply, so its cost is small |
| D05, M03, M09, M13, Q01, Q09 | No recorded harm; each change would add a condition on guesswork |
| D12, D13 | Tested, off-by-default levers, reconciled with the prompt on 2026-12-21: removing them is the owner's call |
| R02, R03, R04, V17 | Never fired: all 110 recorded review refusals were R01's. Refuse and show the reply is the right shape |
| S05 | Deliberate: a dropped acceptance line is reported, so a rewrite can remove a wrong one |

**Planned** (next phase item in brackets): D06, M22 (1); V16, V19, V14, M17 (4); M01, M11 (5); L06, L13, G06, S06 (6); D10, K03, M16, L21, T09, G13, L14, K04,
M24 widening, Q08, M15's unnamed tokens (7); T01, G01, Q07, V05, V07 (10); D16, T02, T06, T07, T08, G12, Q05 (11: canvas adoption and prompt work).

## Not reviewed

`fork.cpp`, `canvas_agent.cpp` and `portal_provider.cpp` were read only at the seams named above; the portal page, hosted adapter, ledger, footprint and
shim, and Windows were not reviewed.

## Backlog run (2026-12-23)

- **Designer refusals since row 188** (calc-12, calc-13): none for an unknown need, so D06 is not mended. One root failure was a test part a level too
  deep (`app.calc.test`); it is now left out like any other test part.
- **"The default process reviews its plan"** was already true: `do` with a model runs `full-polish@2`, which reviews. `planned@2` stays the unreviewed
  process an owner asks for by name.
- **M15's unnamed stub tokens** stay unnamed in the shared stub rule: `common/` prompts are language-neutral, and the refusal names the token it found.
- **Triage** already matches whole words (K01), and a model run ignores the calculator blueprint, so neither is changed.
- **Item 6:** "one near-pass rule" lowers the floor from 10 tests to 3, or one failing test; small suites are now repaired rather than divided.

### What was not done, and why

- **Adoption steps 1 (rest), 2 (composer), 3, 4 (write side), 5, 6 (rest), 7, 9, 10:** each either needs Canvas API that does not exist (a consumer cost
  function and delta pricing; fold state on a session view; fork and land over several files; volatile regions; a locked-root MCP mode) or changes what
  a model is shown in a way only a paired run can judge. Step 8 (name queries for stubs) needs no new API and is the next free step.
- **D06** (unknown need): not mended, no refusal since row 188. **D12, D13** (off-by-default levers): the owner's call.
- **Later, workflow and capability entries** (carried findings, amended cards, dispute caps, metrics, portal views, running-app review, tool box,
  composer), the **kit programme** and the **programmes with their own briefs** are features, not fixes: none was started.
- **Hygiene sweeps** (`printf`, splitting `test_workflow.cpp`, a tests-to-files selector): no behaviour at stake; the selector belongs with the gate work
  another session holds.


## Round 2 (2026-12-23)

Scope: the two findings left open after round one, and the code since `650c7568` as a run goes through it. Proofs are scripted engines, unit tests and
counts over `out/proving/e2e`; no model ran.

**Major findings: 1 new (R19), fixed. With the 2 carried in (R17/R18, R20), both fixed: 0 major findings remain open.**

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R17 | M | A gate test the card did not include was not on the card of any card reader (session, fork, hosted). No recorded plan has one (`checkPlan` and the plan mends add it), so this was a gap behind a guard, not the recorded cause | Fixed at `buildCard`: the card provides `include` and the gate's tests. The canvas view ranks them with the files it is built on. A READ by the tail a gate prints (`a.test.mjs`) answers with the one file it can mean |
| R18 | M | The recorded blind failures of calc-10 and calc-12: two causes. Those runs' builds cut the middle of a long test file out of a hosted prompt (`[... 602 lines left out ...]`), fixed before this round (hosted cards are whole). And the report matched a gate's bare file name against the full path shown, counting lines that were shown | Report fixed. Recount of blind failures: calc-10 27 to 26 (all the old cut), calc-12 47 to 1 |
| R19 | H | A module the plan review asked for, whose author failed, left two empty items: the whole plan was refused, losing every card already authored | Fixed: it is left out, with dependencies on it |
| R20 | H | A hosted worker's canvas server was locked only if the command-line passed its environment on; without `--mcp-config` the operator's own servers could load | Fixed: see [canvas adoption](canvas-view-adoption.md) step 9. Carried in from round one |
| R21 | M | The validator's repair was graded by unit tests it was not shown or told of | Fixed: those the failures name are shown whole, the rest are listed to READ |
| R22 | L | A design polish reply cut at the token limit could replace the brief with a shorter one | Fixed: not used |
| R23 | L | A landing refused over another item's lines is reported as a harness fault, which pauses the workflow, and resuming would refuse again | Not changed: a valid plan's editable sets are disjoint, so no run reaches it. If parts ever share a file, it must become a send-back to the author |

Reviewed and left alone: the composer's fit, kept reads, the reviewer's folded view with reads, plan review and polish rounds, the near-pass floor and the
stricter fake DOM. Not reviewed: the portal, daemon recovery changes, Windows.


## Round 3 (2026-12-23)

Scope: the daemon's recovery and governance changes, and the calculator path as `out/proving/e2e/run.sh` configures it. That configuration was run on its own
daemon with the bridge replaced by a local server replaying the replies recorded in `calc-8` (hosted adapter included): design, per-module plan and review,
build, integrate, validate, enhance, review. The final runs succeeded, one of them through an enhancement round and its rollback. No model ran. To reach the
later stages the replay gave workers the recorded accepted files, two hand-written ones where the current gates refuse those, and scripted audit and reviewer
replies, so what a model would answer is not proved.

**Major findings: 1 new (R24), fixed. 0 major findings remain open.**

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R24 | H | Integration rebuilds the product from the accepted outputs, so an enhancement round discarded every validator repair (the redone node did not start from them), and a round that integrated but then failed validation lost the product that had passed. `calc-8` had needed seven validation jobs to pass before its round | Fixed: a passing validation writes repairs into the items' accepted files (others are kept under `repairs/`) and copies the product; an enhancement that fails validation is taken back. Against: more state in the workflow directory; without it the stage can only cost a finished run |
| R25 | M | A whole hosted reply without its last `=== END` line was thrown away (`calc-9`, 10k tokens) | Fixed: taken when the model ended by itself; one cut at the token limit is refused and says so |
| R26 | M | A node redone after a passing gate (review, enhancement) was told "Your last attempt failed its check: GATE PASS" | Fixed |
| R27 | M | A hosted worker's prompt holds the card, the included files and the failure twice: the command line builds one and the adapter adds its own | Not changed: cost, not a wrong result; which half to drop changes what the model reads and needs a paired run |
| R28 | L | After a rollback the report still lists the finding as taken up | Not changed |
| R29 | L | Both engines of `run.sh` are one bridge with 4 slots, but each has its own lease of 4, so more than 4 calls can meet it and be refused | Not changed: no recorded run was refused |

Read only, not driven: pause, resume, retry and harness-faulted root steps. The portal is off in this configuration. Not reviewed: Windows.


## Round 4 (2026-12-23)

Scope: pause, resume, retry, harness-faulted root steps and daemon restarts (driven: scripted engine, mock workers, the daemon killed mid-validation twice);
R27 to R29; one pass over `out/proving/e2e/run.sh` for ways it fails or pays twice. No model ran, and neither shared port was called.

**Major findings: 1 (R29, carried as "not changed"), fixed. 0 major findings remain open.** R29's refusal is read from the code; no recorded run met it.

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R29 | H | A refused call was taken as an engine fault. A hosted author paused its node on the owner (the run has no ladder), a completion job failed (a planner part, or a whole design or validation run again) | Fixed: asked again after a doubling wait, at most ten minutes. The completion client repeats any 429 but a used-up quota; the adapter only the bridge's own "slots busy", which costs nothing. The two leases stay: the daemon cannot know two engines are one bridge |
| R27 | M | As above (round 3) | Fixed: the adapter adds the card, a shown file or the last failure only when the command line's text does not hold it, so nothing the model read is lost. Proof: each appears once in the sent prompt (the censuses do not cover the adapter) |
| R30 | M | A hosted job was killed after 300 s, although one request may take 600 s: a paid reply thrown away | Fixed: 1500 s. Longest recorded job 124 s |
| R31 | L | A pass run again (lost or refused) was not told what had been disputed: the first job had taken the file | Fixed |
| R32 | M | A root step whose job was lost ran again without limit; a node's asks the owner after the second loss | Fixed: the same rule |
| R33 | L | The kept validated product was copied in place: a validator killed while copying left half of it to be put back | Fixed: staged and renamed |
| R28 | L | As above (round 3) | Fixed: reported as rolled back |
| R34 | M | A validator that errors or is killed at its wall during an enhancement round leaves the improved product in `product/`; the validated one is in `validated-product/` | Not changed: nothing is lost, and the job is run again |
| R35 | L | Design and planning keep nothing across a failed job: it starts again from the first call | Not changed: a feature, and R29's fix removes the likeliest cause |

Driven and right as they are: a restart adopts the running validator (its call is not sent again), pause and resume mid-validation, an enhancement that fails
validation after a restart is taken back, a harness-faulted root step stays paused across a restart and runs again by `resume` or `retry`.
A single provider fault on a hosted author still pauses its node for the owner: deliberate, so that nothing is paid again unasked.


## Round 5 (2026-12-23)

Scope: round four's left items weighed for an unattended paid run, round four's own waits and limits, and what happens when the bridge's spend or call cap is met
mid-run. Proofs are unit tests, a scripted engine and scripted adapters under a real daemon; each new test fails on the round four sources. No model ran.

**Major findings: 3 (R36, R37, R38), fixed. 0 major findings remain open.** None was met by a recorded run: they are read from the code and shown by tests.

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R36 | H | A cap or quota met mid-run failed it: the next item found no engine ("no healthy authorized engine", run failed), a planning or validation job was run again at once and failed with "exit code 1", and a held node asked for a retry that then failed the run | Fixed: the pass is queued and held, the workflow **pauses** saying why, and `project resume` (or answering a blocker) gives the engine one trial. A planning, design or validation job says `quota_exhausted` or `auth_required` and pauses too. No pass is spent |
| R37 | H | A passing fault on a hosted author (timeout, 503, reset) either paused the node at once (another worker's success had marked the engine healthy, or the cooldown had passed) or was retried without limit but the approved calls. Round four's "pauses its node, deliberate" was only the first case | Fixed: the same pass is asked again at most 5 times (cooldowns of 15 to 240 s where the engine is still marked), then the node asks the owner. Each retry reserves a call. A ladder's sibling engine is still preferred |
| R38 | H | R35 weighed again: one upstream 503 or timeout in the designer or planner failed the job, and the rerun, or the resume after a cap, paid every earlier call again | Fixed: a hosted completion is asked twice more after 500, 502, 503 or 504 (5 s, 20 s), and a job run after a lost call is given the earlier replies for identical requests (`<sandbox>/replies/`), without a call |
| R34 | M | A validator that errs or is killed during an enhancement left the unjudged product in `product/` | Fixed: a run that ends failed puts the validated one back; the other is kept as `unvalidated-product/` |

Round four's own code: the 429 waits, the 1500 s job limit and the staged copy are bounded and repeat nothing that was charged; the rerun of a lost root step
asks the owner after the second loss. No new finding.

**Second validation job after a plain failure** (not changed): in `calc-8` it never passed (0 of 3 pairs; unresolved 4 to 5, 3 to 3, 3 to 3), with harness
faults then since fixed. The second planning job did pay (`calc-4`, `calc-10`). Making validation's `retries` 0 would also drop the retry after an engine fault,
so it is the owner's call.

Left, not major:

- The bridge charges only what reports its usage: a timed-out or cut call costs nothing in its $ count, so its cap can read low. Its call limit counts it.
  Calls already in flight can pass the $ cap by their own cost.
- A cap met only at the validator's visual review is reported as not reviewed, and the run can still pass.
- The approved-call limit (`--approve-calls`) pauses as before; going on needs the daemon started again with a larger number.
- A run cancelled while paused keeps an unjudged enhancement in `product/`.


## Round 6 (2026-12-23)

Scope: round five's pause, retry and replay code re-attacked; the failures recorded in `calc-5` to `calc-13` and the combat runs held against the current build.
Proofs are unit tests, a scripted engine, the current planner over recorded plans and the current adapter over a recorded reply. No model ran.

**Major findings: 1 (R39), fixed. 0 major findings remain open.**

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R39 | H | `calc-11` would have failed again. A design of one module gives that module `index.html`; the review asked for a `dev-app-ui` to own the page. The module was added, but the page stayed where it was, so the finding could not be met: plan held, planning paid twice, no product | Fixed: where the entry module needs no other and there is no existing page, an added module whose finding names `index.html` takes the page, and the old entry is authored again. Against: it reads the finding's words; a design with a wiring module is left alone |
| R40 | L | One lost call left its marker for good, although the job asked again and got an answer: a later planning job run again for what was said was given the same replies and reached the same end | Fixed: a marker per request, removed when that request is answered |
| R41 | L | The plan review writes into the brief, so a planning job run again after a lost call matched none of its paid cards or replies | Fixed: that job starts from the brief the first was given |
| R42 | L | A used-up cap met by the planner's job on a node (an answer, a rewritten card) was taken as that move failing | Fixed: the same job is queued, and the run pauses |

The recorded failures against the current build:

| Run | Failure | Now |
|---|---|---|
| `calc-7` | tests read a `style.css` no item writes | the current plan mends give it to `dev-app-page` (run over the recorded plan) |
| `calc-9` | a whole reply without its last `END` line refused | the current adapter takes it (run over the recorded reply) |
| `calc-11` | plan held | R39 |
| `calc-8`, combat | replayed in round three; ids, unknown needs and hollow acceptance have tests | not run again |
| `calc-6`, `calc-10` | tests build their own fake DOM, and fail passes of code that might have been right | **not shown fixed**: the text of a model-written test; only a model run can tell |
| `calc-12` | a test types into whatever holds the focus | **not shown fixed**: `page.fill` and the reason sent to the tester came after the run; no model has used them |

Left, not major: after five provider faults the owner's `retry` gives one try per answer; a module added by a review is left out if the cap stops its author.



## Round 7 (2026-12-23)

Scope: the model-written page tests round six left open, attacked from the harness, and round six's page move from the other side. Proofs are unit tests,
the recorded `calc` suites against the current rules, and the current gate over a copy of `calc-12`'s workspace. No model ran.

**Major findings: 1 new (R43, a fault round six's own change brought in), fixed. 0 major findings remain open.**

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R43 | H | R39 moved the page on any mention of `index.html`. A one-module page design reviewed with "add a module for the sums, imported by the module that owns `index.html`" gave the page to the sums module and took it from the module that wires everything | Fixed: moved only where the finding says the new item owns (or is written as owner of) the page, or that no item does. Against: it reads words; another wording holds the plan, as before R39 |
| R44 | M | A test that fails because of what an earlier one left (focus, values, timers) reads as wrong code. `calc-12`: every developer pass of the page failed 11 tests or more of that kind, and those tried pass alone | The gate runs the first three failed tests of a `node-test` item each on its own and says of one that passes that leftovers fail it; a send-back tells the tester so. Nothing is accepted or refused by it: code that keeps state it should clear fails the same way. Proof: the recorded `calc-12` page now says it of its first failures; `test_kit_gate` |

The recorded suites against the current tester gate: `calc-10`'s page test, `calc-6`'s interaction test and `calc-8`'s events test are refused (a copy of the
page); `calc-12`'s passes it, and `calc-6`'s other hand-built documents (no HTML read) pass it.

Left, not major:

- A faulty test can still grade a developer to the end of the ladder: the tests go back to the tester once, and the revised suite is checked against stubs
  only. No mechanical check without a correct solution tells a wrong expectation from wrong code.
- A suite that builds its own document for a module's script, with no HTML read, is allowed: the kit's fake document is for such modules, and refusing every
  `globalThis.document` would refuse its right use.
- `page.fill` over number and text inputs was driven in Chrome (nine cases) and behaves.


## Round 8 (2026-12-23)

Scope: narrow, `9fd5c824..HEAD` (rounds five to seven) as an ordinary paid run goes through it, looking for a fault a fix brought in. Proofs are the full
suite, the recorded `calc` observations and reading. No model ran.

**Major findings: 0 new, 0 remaining.**

| # | Sev | Finding | Outcome and weighing |
|---|---|---|---|
| R45 | L | `replay` read the gate's isolated re-runs (R44) as part of the judged run, so a marked gate replayed with those tests counted twice | Fixed: left out. Proof: `test_kit_gate` fails without it |
| R46 | L | R44's mark told a developer only that an earlier test's leftovers fail the test, which reads as the test's fault when it may be state the code should clear | Reworded: says the code is at fault if it should have cleared that. Judged as before |

Checked and holding:

- Gate time: the re-runs share what is left of the gate's budget (a fifth each, at least 10 s, never past the budget of 110 s inside the job's 120 s), run only
  after a complete run with failures, and not for a tester's stub run. The slowest recorded developer test run is 7 s. The entry drive does not run when tests
  fail, so the two do not add up.
- Retry bounds: a hosted completion is asked twice more on a 5xx and its 429 waits end within ten minutes; one pass is asked again at most five times on a
  provider fault; a used-up cap pauses the run.

Left, not major: R43's rule still reads words, so "add `dev-app-x`, which the owner of `index.html` shows" would move the page. It needs a design with no module
that wires anything, and no recorded review has that wording.
