# Harness plan: what is open, by class of fault

The one index of the plan that began with the findings and context work (2026-12-29 and 30). It holds the status of every part, the open faults grouped by class with the shared module that should own each class, the
experiments and the owner's decisions. Designs stay in their own documents: [findings core](findings.md), [findings desk](findings-desk.md), [context access](context-access.md). Work outside this plan is in the
[backlog](../core/backlog.md).

Checked against the code of `main` at `238bc687`, 2026-12-30. Line numbers are of that commit. Nothing here was measured by a new run: run figures are read from kept records.

## 1. How a fault is handled

1. **Name the class**, not only the case, and search the code for the same class elsewhere ([standing rules](../core/status.md#5-standing-rules)). Older classes are in the [resilience study](../sessions/harness-resilience-2026-12-24.md).
2. **An Opus-class review designs first**, with the options weighed in writing.
3. **One shared module** makes the class impossible. The change that adds it deletes the paths it replaces.
4. **What stays unclear is a setting**, whose default is today's behaviour, or an A/B experiment. It is not decided by taste.
5. **Proof is offline first**: a fixture from the record that showed the fault, a kill test where state is kept, the corpus replay for any rule that refuses. A paid run comes last.

A row leaves this page when its work lands on `main`. `git log` and the [interventions](../proving/interventions.md) keep the history.

## 2. Status

### Stages

| Stage | Findings | Context | State on `main` |
|---|---|---|---|
| 0 to 3 | ids; core; desk and plan review; convergence settings | 3b-1 one scope, 3b-2 one desk | **built**; the settings are at their defaults |
| 4 | the harness's own checks of a plan | plan reviewer and card authors may ask (`context.ask=all`) | **built** |
| 5 | delegation: failing tests, concerns, requests ([as decided](findings-desk.md#decided-while-building-stage-5)) | architect, referee, arbitrator, forked sections; files laid for command-line workers | **built**; `findings.showIds` and `context.ask` are at their defaults |
| 6 | node review, enhancement; carried findings closed by id | reviewer's index and obligations; a pass beside an unread request is asked again | **built** (A2, A3, B4 reviewer, Context Stage 6, `carried-resolved`, unified `finding_route`, Audit #12 deleted, `review-settled.json` and `Enhancement` lists migrated onto `FindingDesk`; B-loser + `standstill` deletion deferred until large-plan E2E proof) |
| 7 | validation, gate rules | check judge, auditor, repair, visual reviewer, critic, designer; `standalone.html` and screenshots recorded | **built** (Findings Stage 7 `kValidationDesk` + `trialsOf` on `kWorkDesk`, Audit #6 desk persistence, Context Stage 7 across all validation/enhance/design roles + `vision=0` + `@shots/` + `standalone.html`, B4, E3, E4, E5; `context.ask` stays at its default) |
| 8 | one history view, the report from `gaps()`, sweep | the portal shows what was asked; two reports | open |

What each stage changes, deletes and proves: [findings](findings-desk.md#5-stages), [context](context-access.md#8-stages).

### The audit of 2026-12-29

A read-only audit of ten Haiku runs (981 planner, reviewer and validator calls, $12.53) for faults outside the findings design.

| # | Fault | State on `main` | Left |
|---|---|---|---|
| 1 | Review parts packed past the model's price step | built, off (`step=`; `composer.cpp:115`) | experiment P |
| 2 | Card refused for text the harness copied, or for a few bytes | built (`Plan::ownCardTokens`, `Plan::overLimit`) | – |
| 3 | "Without thinking" ignored by the Claude bridge | **open, parked by the owner** | [K1](#k-cost-and-limits) |
| 4 | Prompt cache written at the one-hour price | built (`claude_cli.py:171`) | [K2](#k-cost-and-limits) |
| 5 | A killed job leaves nothing to replay | built (the `open` marker, `model_calls.cpp`) | – |
| 6 | A refused repair forgotten at the next validation round | **built** (`RefusedEditRecord` persisted on `kValidationDesk` by check content hashes, `validator.cpp`) | – |
| 7 | A continued reply priced as one long prompt | built for Claude | the Gemini bridge passes no call count (`gemini_bridge.py:335`, `:339`, `gemini_cli.py:439`). Harmless while no Gemini price has a step |
| 8, 10 | Cut replies and JSON read by hand in each role | built (`reply.hpp`: `readReply`, `jsonObject`) | – |
| 9 | Retries inside retries | built: transport retries are `engine.cpp`'s alone; the validator asks again only with a smaller request | – |
| 11 | The reply store's key left out the effort | built (`requestKey`) | – |
| 12 | Guards and settings with no effect | **built** (`ownerOfFault`, `ownerOfLine` deleted at Step 5) | – |
| 13 | Context said twice | built (the duplicate guard in `compose()`) | – |

### The Emberwake review (`emberwake-qwen-max-polish-3`)

33 of 34 build items were accepted; the integrator `dev-app-index` failed after its passes with 23 of the 31 tests that ran passing. Its planning ran on earlier builds and its last stretch on `55ac4a8b`, all before findings stages 2 to 4.

| Seen | State | Item |
|---|---|---|
| A suite that ran out of time was called an endless loop, on 6 passes | **built** (`684bb1b9`) | [D1](#d-a-cause-guessed-from-a-symptom) |
| 17 of 17 trial rulings said `product`, none quoting the draft | **built** (`fx-referee`) | [A1](#a-a-judgement-that-does-not-rest-on-what-it-judges) |
| The judge was not shown the hooks a test runs in | **built** (`fx-referee`) | [B1](#b-an-excerpt-without-what-gives-it-meaning) |
| 16 calls repeated a refusal, most of it "must hold the whole corrected test" | **built** (`fx-referee`) | [C1](#c-a-whole-reply-refused-for-one-part) |
| The reviewer could not see the cards the integrator calls | **built** (Step 3) | [B2](#b-an-excerpt-without-what-gives-it-meaning) |
| Stubs reported missing that the plan has | **built** (Step 3) | [B3](#b-an-excerpt-without-what-gives-it-meaning) |
| A test's step did nothing, and the test went on | **built** (Step 3) | [E1](#e-a-check-that-checks-nothing-and-passes) |
| Test objects placed at fixed points while the ship flies on; a wait of 0.8 s for a projectile that lives 10 s | **built** (Step 3) | [E2](#e-a-check-that-checks-nothing-and-passes) |
| `index.html` listed as supplied though an item writes it | mended (a865ee40: a review part passes the whole plan to `existingSection`) | 25 of 123 kept requests had it, each a part without the page's item, all sent before the daemon was restarted on `55ac4a8b`. No planning has run since: look for it in the next large run |
| Disputes that name no finding on record, or a card since rewritten | built since (stages 2 and 4) | confirm in the next large run |

## 3. Open faults by class

Each class names one owner. "Elsewhere" is a search of `src`, `registry` and `validation`, not only the case that was seen.

### A. A judgement that does not rest on what it judges

**Shared module: `evidence` (`src/evidence.hpp`, built).** The one matcher of quoted words: spaces, quotation marks and layout do not count, and `quotesCode` says whether words show a place in code or only a bare name. The referee and
`checkRepeats` (`enhance.cpp`) use it; A2 and A3 are to. `quotesIn` (`plan_checks.cpp`), `quotedIn` (`run_history.cpp`) and `placesToEdit` (`brief_amend.cpp`) stay: they extract quotes or find where to edit, which is another job. The rule beside `verdictStands`:
*a ruling that something is at fault quotes the thing at fault.*

| Item | Fault and evidence | Change | Offline test |
|---|---|---|---|
| **A1** | A ruling `product` needs a quote from a card, the request, the kit, the observation or a loaded module (`rulingOn`, `referee.cpp:646`). The card always holds one, so it proves nothing about the draft. Emberwake: 17 of 17 on passes 5, 6 and 9. The restart test was ruled `product` twice, with the reason that the draft *does* set the score to 0. A test so ruled is `upheld` and is no longer set aside when its author returns it as it was (`referee.cpp:854`) | **Built.** `product` carries a second quote, `draft`: the line at fault, or the function that should do it and does not. Without one it is asked once more, then recorded as `undecided`: it upholds nothing, and the worker is not told its code is at fault. Not asked where the tests ran against stubs, or in a trial of passing tests (`contradictionOf`). The worker is told the line | `test_trial`: the three Emberwake judgements are refused as they stand; one with a draft line holds; an undecided one does not enter `upheld` |
| **A2** | The arbitrator overturns a finding with reasons and no quote, and is told that it cannot read the work (`arbitrate-system.md`) | **Built.** Its overturn on a dispute quotes the work or the contract (`evidence::quotesFrom`), refused via `architect/overturn-needs-quote` when missing | `test_reviewer` |
| **A3** | `PRIOR … resolved` must quote the deciding words by its prompt, but `finding_reply.cpp` does not look for them in the plan | **Built.** Checked by `evidence::quotesFrom` in `PlanFindings::take`; an answer whose words do not stand in the plan, brief or design leaves the finding open | `test_module_planner` |

Order: A1 first; then A3; A2 with stage 6. Weighed for A1: *a prompt line only* is cheap, and this judge already ignored "look at the draft"; *a refusal* costs one more call when the
judge is right but quotes badly; *undecided after one more* bounds that cost. The last.

### B. An excerpt without what gives it meaning

**Shared owners: `TestBlock` for a test, `ContextScope` for the rest.** Whoever cuts a text says what was left out and how to read it. An excerpt holds everything that runs with it.

| Item | Fault and evidence | Change | Offline test |
|---|---|---|---|
| **B1** | `helpersOf` (`referee.cpp:258`) follows the names a test uses. `before(…)`, `beforeEach(…)`, `after(…)` and a `describe` around the test bind no name, so `statementsOf` gives them none and they are never shown. Two reports in Emberwake (`app-input`, `app-hud`) | **Built** (`test_source.hpp`). `testsIn` gives each test the hooks in force, of the file and of each enclosing group, and what they use. They join the test's id: a changed hook is a changed test. Python's `setUp` and autouse fixtures, and the class of a `TEST_F`, by the same rule | `test_trial`: a hook at file level, one in a group, one of another group left out; a changed hook changes the ids of its own tests only |
| **B2** | **Integrator visibility.** *Built with stage 5: a command-line worker's prompt is sized from its engine and keeps the signature of every export it builds on.* A part of a review lists other items as id, files and deps (`indexOf`, `planner_slices.cpp`). `dev-app-index` called 14 functions of `dev-app-world` and `dev-app-story`, whose cards that part did not hold | A part that shows an item also holds the contract lines its calls name; the rest by `READ` (`context.ask=all`, built). The integrator's own author and worker get the same: the exports it calls and what each already does (its draft pushed bolts the combat module had pushed, and stepped them twice) | `review_parts` on the kept Emberwake plan: each called name is in the part or its index; tokens a part before and after |
| **B3** | `partOf` drops the stubs of items outside the part and does not say so: a reviewer reported three stubs missing that the plan had | `plan-slice` says that a listed item's stubs exist too | prompt census |
| **B4** | Fixed cuts whose reader is not told how to get the rest: `architect.cpp:187` to `189` (an eighth of the window each), `reviewer.cpp:131`, `:149`, `cli_backend.cpp:858`, `enhancer.cpp:116` to `141`, `loop_engine.cpp:649`, `validator.cpp` | **Built.** `fitText` takes `readPath` and names `=== READ: <path> ===` in the cut under `context.ask=all` across `reviewer.cpp`, `enhancer.cpp`, `designer.cpp`, and `validator.cpp` (`context.ask=current` unchanged) | `test_reviewer`, `test_validator`, `test_context_scope`; `context.ask=current` keeps every prompt as it is |

Roles not shown the kit's brief or signatures are in the [backlog](../core/backlog.md#left-from-the-run-fault-classes).

Order: B1 with A1 and C1, as one change to the trial; B3 at any time; B2 before the next large run; B4 inside stages 6 and 7.

### C. A whole reply refused for one part

**Shared module: one set of amendments.** `brief_amend` takes or refuses each edit by itself, and `Hearing` (`architect.cpp:394`) each ruling. Generalise that: a reply is parts, each with its target (file, test, card field),
each made, or refused with its reason; only the refused ones are asked for again.

| Item | Fault and evidence | Change | Offline test |
|---|---|---|---|
| **C1** | A corrected test that comes with an import, a helper or a hook is refused: the file then has other statements than before (`referee.cpp:665`). Up to 38 cases were refused in one reply, and again in the next. The judge often cannot mend a test without its setup | **Built** (`correctionIn`, `correctTest`, `Judgement::amended`). Setup is a **file-level amendment** of the same judgement: imports, helpers and hooks go in once for the file, by name, and the tests by title; what the file has already is left out. Rulings that give one helper otherwise are refused. All are checked together by the kit's precheck. Every other test keeps its assertions, and what a changed helper may touch is `trial.setup`. A test cut short of its closing line (`}` for `});`) is completed. The plan's "typed parts" became one text read as a small file: that is what the judge already sent | `test_trial`: a test with an import, a helper, a hook; a shared helper under both settings; a helper that empties another test's check is refused; two saved Emberwake replies. All 32 replies refused for this, replayed by hand: 265 of 279 cases hold now, 27 replies whole |
| **C2** | One field of the wrong JSON type refuses both cards and the stubs (`plan.cpp:355`): three of the repeated card refusals in Emberwake | A string where a list is wanted is read as a list of one, and recorded. Any other mismatch names the field and asks for that field | `test_module_planner` |
| **C3** | "expected 2 items" does not say what came (`planner_modules.cpp:434`); the reply had repeated one item | Take the pair by id; name what is extra or absent | `test_module_planner` |
| **C4** | The hosted adapter skips a file whose edits do not match, and says only that the file is lacking (`write_files`, `squad_adapter.py`) | **Built.** Name failed `EDIT` blocks (missing base file, missing `SEARCH/REPLACE` hunks, unmatched `SEARCH` snippet, empty result) in `errorDetail` unless a later block writes the file | the adapter's cases in `test_qwen_smoke.py` |
| **C5** | Stale `where` in `src/plan.cpp:355` misreports extra `}` syntax errors inside `card` as `INCORRECT_TYPE` on `card.notes`, `card.examples`, or `include` (5 refusals in Step 4 Qwen/Haiku runs; Qwen emptied `notes` to `[]` while keeping `}}`) | **Built.** Reset `where` at every nesting boundary and guard `items` array elements against premature `}` closure | `test_plan` |

Of the 14 cases still refused, 6 change setup that a test not on trial runs with, 6 give one hook in two ways and 2 correct nothing. Weighed for C1: *refuse and explain better* leaves the judge without a legal way to give what it must give; *take the whole file back* lets it rewrite tests nobody disputed;
*typed parts* costs one more shape in the reply. The last.

### D. A cause guessed from a symptom

**Shared owners: `GateObservation` and `judge` for a gate, `failure_class` for a provider.** An advice line follows from what was measured. Where the measurement cannot tell two causes apart, it says both.

| Item | Fault and evidence | Change | Offline test |
|---|---|---|---|
| **D1** (**built**) | `run.timedOut` always advised "look for a loop" (`verdict.cpp:703`). Emberwake's suite opens about 35 pages one after another at 2 to 10 s each and was ended at 109.5 s, after test 31 | Tests that kept finishing are told apart from a hang: how many of how many ran, the time of each, and the tests' author is told to share setup | `test_judge` |
| **D2** | The same suite would still not fit its gate. The budget is fixed at 110 s (`kit_gate.hpp:37`), whatever the number of tests | After D1. Options: *share a page* (the author's work, cheap), *run files side by side* (memory), *a budget from the measured time a test and the declared tests, under the job's wall* (structural). Pick the first with the last as a setting, default today's | `test_kit_gate` with a slow fake runner |
| **D3** | A second copy of "the provider refused" by words (`planner_review.cpp:115`) beside `failure_class.cpp:68`; `engine.cpp:632` decides on the word "quota" | **Built.** Both `planner_slices.cpp` and `engine.cpp` ask `providerStop`, `providerRefusedRequest` deleted, and `"declined the request (refusal)"` added to `policyRefusal` | `test_failure_class`, `test_engine_ladder` |
| **D4** | The cause of a failure is the first line that holds "Error" (`runner_node.cpp:105`, `runner_unittest.cpp:59`, `test_report.cpp:218`), and a build failure is known by words (`verdict.cpp:203`, `:219`) | The runner's own structured report where it has one; else the line is marked as a guess | kit fixtures, the corpus replay |
| **D5** | Plan accepted after `HTTP 402 quota_exhausted` (`alpine-glider-3d-small`) or `verdict=none` cut-off (`browser-desktop-small` r4) when the prior round had `0` blocking findings (`planner_review.cpp:728`); also `standsIn` (`planner_review.cpp:367`) returns `false` on unquoted blockers over byte-identical cards (`alpine-glider-3d-edits` rolled back to unmodified `plan@r1`) | **Built.** Never accept on provider outage or unreviewed `verdict=none`; `standsIn` treats unmodified target cards as standing without a verbatim quote; `putBack()` restores pre-rollback severity | `test_plan`, `test_module_planner` |

Still open in this class after the suite-timeout fix (found by text search, so maybe incomplete):

| Where | What it asserts | Why open |
|---|---|---|
| `src/workflow_jobs.cpp` | a gate with no verdict "was killed, or could not start" | not yet changed |
| `src/cli_backend.cpp` | any nonzero exit is `engine_unavailable` | not yet changed |
| `src/runner_check.hpp` | a check that timed out is `compileError` | the class drives routing |
| `src/fork.cpp` | a section's spent budget is `engine_timeout` | the class drives routing |
| `src/failure_class.cpp` | an unrecognised provider error is `engine_unavailable` | the class drives routing |
| `src/verdict.cpp` (`refuseLoad`) | a crashed ctest program is headed "a file failed while loading" | gate-text readers match the heading |
| `src/daemon_jobs.cpp` | "supervisor vanished" when only the watch failed | not investigated |
| `src/overseer.cpp` | `SyntaxError` anywhere in gate text means a load failure | changes triage |

### E. A check that checks nothing, and passes

**Shared model: held, failed, or nothing checked.** The drive already keeps `held` apart from `aside` (`runner_node.cpp:606`). Make that the result of every check, with one rule: *nothing checked never passes and never proves*.

| Item | Fault and evidence | Change | Offline test |
|---|---|---|---|
| **E1** | Emberwake's restart test looks up a button, clicks it only `if (restartBtn)`, records that it was not found, and goes on to assert the score. The judge then blamed the product | A detector for a step that is skipped when its element is absent, and helpers (`browser.mjs`) that press by selector and fail with `S0Q-MISUSE` when nothing matches | the corpus replay must refuse no accepted test; `test_judge` with this test |
| **E2** | Test objects at fixed coordinates in a moving world, and waits shorter than what they wait for | No sound static rule is known. A line in the 3D kit's test brief: place relative to the live object, stop or step time by hand, take lifetimes from the module. A1 and B1 make the judge see it | prompt census, then a paired run |
| **E3** | `mustHide` on a selector that matches nothing is only a remark (`runner_node.cpp:631`); the Qt drive does not even say so (`window_drive_plugin.hpp:400`); `canvasUnobscured` with no canvas is the same (`runner_node.cpp:651`). `domTextContains` with a selector is a substring test, so it can hold by accident; `domTextIs` exists | **Built.** Unmatched `mustHide` (when the selector never matched in the journey) and `canvasUnobscured` with no canvas fail/report as unchecked on both web and Qt drives rather than passing silently | `test_runner_node`, `test_window_drive` |
| **E4** | A final visual review that did not happen is reported and does not count as unresolved (`validator.cpp:1690`) | **Built.** Recorded as a `visual-review-not-run` `harness` finding on `kValidationDesk` and listed as a deficiency in `validation-report.md` and `report.md` (covering outages, missing shots, and `vision=0`), without failing the product | `test_validator` |
| **E5** | A failed check judge leaves a line on standard error and nothing in the record (`validator.cpp:1079`). The same was recorded of a failed referee on 2026-12-24, not re-checked | **Built.** Recorded as a `check-judge/r<n>` `harness` finding on `kValidationDesk` | `test_validator` |
| **E6** | Mutating `eval` journey in Chrome Drive (`calc-qwen-2-localised`: `document.documentElement.style.width='320px'`) was marked `scripted` (covers nothing) yet still snapped `drive-narrow-viewport.png` and left the DOM mutated for `drive.png`, triggering 17× visual-review repair failures on a centered page; in `calc-qwen-2-none`, validator wrote an impossible `selectionStart === 0` check on `<input type="number">` and the edit-refusal guard trapped its own correction | **Built.** Chrome Drive skips screenshots for `scripted` journeys and resets/reloads any tainted page before subsequent journeys or `drive.png`; validator allows `correctChecks` and impossible DOM-selection fixes on `sys-*` tests while preserving non-empty tests | `test_runner_node`, `test_validator` |

### F. Identity, routing and state rebuilt in each role

**Shared module: the findings desk.** Built for the plan; the other roles still do it by hand. All of it is stages 6 to 8, and the full list is in the [desk's section 3](findings-desk.md#3-who-does-the-same-job-today). Still on `main`:

| Path | Where | Goes at |
|---|---|---|
| `findingOwner`, `fixOwner`, `fingerprintOf` | `loop_engine.cpp:501`, `enhance.cpp:229`, `:335`, `review.cpp:405` | 6 |
| `issues/val-*`, `issues/visual-*`, `visual-findings.txt`, `trialsOf`, the store of `JudgedShots` | `validator.cpp`, `workflow_jobs.cpp`, `judged_shots.cpp` | **7 (built)** |

Offline proof is the desk's kill test, the golden action logs and `replay findings`. 7 needs 6; 8 needs all.

### G. A role that cannot ask

**Shared modules: `ContextScope`, `ContextDesk`, `askWithContext`.** On `main` every role (plan reviewer, card authors, architect, referee, arbitrator, forked sections, node reviewer, check judge, test auditor, validator repair, visual reviewer, craft critic, and designer) can ask behind `context.ask=all` (stages 4 to 7 built; default stays `context.ask=current`), including `holdsPass` re-asking on a pass beside an unread `READ`, `vision=0` multimodal gating, `@shots/` binary bodies, and `standalone.html` recording. Per-role audit: [context access, section 3](context-access.md#3-audit-every-role-that-calls-a-model).
A hosted adapter's worker is one request to a model without tools, and is no longer offered `READ`: it can ask only if the adapter sends a second request, which no stage yet covers. Weigh that once experiment F shows whether workers ask.

### H. The harness's own texts contradict each other

**Shared owner: the prompt census, with two new rules.** A prompt that names a heading is only sent with that heading; and a kit's brief states preferences as such, below the design.

| Item | Fault and evidence | Change | Offline test |
|---|---|---|---|
| **H1** | `web/3d@1/plan.md` asks every plan for "sculpted procedural geometry … instead of bare primitives" and `?stage=<n>`; the tennis design is built from primitives with no stages. 11 calls of tennis-haiku-full-3 reported it, the most of any matter, and 2 more called it wasted | Geometry follows the design; the sculpting advice applies to natural terrain only; `?stage` only where the design has stages. Sent to modules that draw, not to data modules | census; the kit fixtures |
| **H2** | The same brief's `/vendor/` import cannot load under `node --test`, so authors mixed two paths | One import form that both resolve, given by the kit (an import map or a relative path), stated once | kit fixture that loads one module both ways |
| **H3** | The card author's prompt speaks of `# Obligations it meets` when the request has none, and "the harness gives `test-<slug>` the same two" was read as text to be supplied (Emberwake, 3 reports) | The line about obligations is sent with that section only; "copies them onto" in place of "gives" | a census rule: every heading a rendered prompt names in backticks is in the request |

### I. Model-written code read by pattern

**Shared module: one reader of source from the syntax tree** (`code_names.hpp` is its start). Regular expressions still decide in `plan_checks.cpp` (33 uses; `contractNames` `:644`, `checkWebScaffoldImports` `:1013`,
`contradictedExample` `:1325`), `supplied.cpp` (10), `verdict.cpp` (6), `division.cpp` (6), `mends.cpp`, `stubs.cpp` (`importsOf` `:26`), and the reader of test files (`test_source.cpp`). B1, C1 and E1
all need to know a file's hooks, helpers and steps, so **this reader is built for them first** (`test_source.hpp`: tests, hooks, helpers and imports, and their correction), and the others move to it one by one. It reads by layout, **not yet from the syntax tree**: Sub0Canvas gives
declarations and uses, not statements or hooks. The next step is a `statementsOf` there, behind this same interface. Each rule moved joins `checkCorpus`. Test: the same answers over the corpus, and the case that made the move worth it.

### J. Things dropped without a word

**Shared owner: `recordDropped`, and one way to write to the store.** About 38 store writes in 14 files discard their result (`(void)…putItem`, `keepArtefact`, `writeArtefact`), 14 of them in `validator.cpp` and 8 in `designer.cpp`. A failed write
is then a gap in the record nobody knows of. Change: a writer that reports once a job that its record is incomplete, and marks the run so; `check-record` reads the mark. Test: a store that refuses the nth write, for every n of a
scripted run. Also here: C4, the qwen bridge's unforwarded fields, unknown keys ignored by `Plan::read`, the designer's section reader and the repair-review proposal. The last three were recorded on 2026-12-24 and not re-checked.

### K. Cost and limits

**Shared owners: `EngineProfile` for what a call may cost, `turnBudget` for its size.**

| Item | Fault and evidence | Change | State |
|---|---|---|---|
| **K1** | The bridge reads `reasoning_effort` only (`claude_bridge.py:106`) and otherwise runs at medium. 881 of 981 calls asked for no thinking and wrote about 4.2M hidden tokens, about $2.1 of $12.53 *(estimates)*. The hosted adapter sends no effort either (`squad_adapter.py`) | `effortFor(profile, role)` in `engine.cpp`; bridges and adapter pass it on. By role, card authors first. Test: the stand-in command line records the effort of each request | **parked by the owner**, 2026-12-28; experiment H |
| **K2** | Five-minute cache writes may lose reads of a role called seldom. Cache read of plan calls: 15 to 28% in calc-haiku-full-17 to 24, 16% in 25 and 8% in 26; the runs differ in size, so this is not yet a fall | Compare by role with `run_kpis.py` over the next runs; `SUB0SQUAD_CLAUDE_CACHE_1H=1` switches back. Further cache layout: [backlog](../core/backlog.md#proving-ladder-goal-state) | to confirm |
| **K3** | A plan reviewer reached its reply limit in 4 calls of Emberwake (rounds 3 and 4) | Smaller parts (`findings.parts=small`) ask for shorter replies: read this in experiment E | open |

## 4. Order

| Step | Work | Needs |
|---|---|---|
| 1 | Land D1 | **done** (`684bb1b9`) |
| 2 | **The trial**: the source reader's first part (`test_source`), `evidence`, `trial_policy`, B1, C1 and A1 as one change; the Emberwake judgements and replies are its fixture | **done** (`6138e9a4`) |
| 3 | **Before the next large run**: B2, B3, H1 to H3, E1, E2, C2, C3, D2 | **done** (Step 3) |
| 4 | Three new large plans, then experiments A, B, C, E and F's plan half on copies of them; P beside them | **done** (Haiku 5.5 through weekly limit, then Qwen `qwen4-35b-a3b` on `:8095`, pinned binary `e21c9d04`; independently audited in clean context): **P pass w/ guard caveat** (`4.75/5` mean / `5/5` any vs `3.25/5` / `4/5`; `3.50×` raw tokens on 85.9k case, but Haiku's verified **5.0× price cliff > 100k** makes `step=100000` ~3× cheaper in USD on real 103k–141k plans); **A 3/3 Haiku — provisional `edits`** (literal `new_words` floored `1,0,0` vs `1,1,0`, guards passed, overwhelming win: `3/3` vs `1/3` accepted, `-62%` calls, `-45%` USD, `4.3%` vs `40%` unasked rewrites, `7–10%` vs `37–48%` max churn; Pair 3 exposed `standsIn` rollback bug); **C 3/3 Haiku — fail / 100% no-op** (`0/9` rounds sent `plan-changed`: `modulesToReview` hub 1-hop collapse + `scopeOf` injecting all open findings into `named`); **E 3/3 (2 Haiku + 1 Qwen) — fail 0/3** (`17→20`, `4→8`, `35→46` late old-word B+M; Haiku pairs were no-ops without `step=100000`, Qwen Pair 3 shared unsliced R1 though eliminated `finish=length` cut-offs `2→0`); **F plan half 3/3 (2 Haiku + 1 Qwen) — fail** (`0/41` `READ` calls = `0.0% < 2%` drop bar); **B 3/3 Qwen calc pairs + matched Qwen `tennis-3d` pair — inconclusive / defer deletion** (calc tied `2/3` vs `2/3` with **0** carried findings in all 8 calc runs; `tennis-3d` `localised` converged via earlier `churned` `blockerFocus`, then carried 12 post-acceptance majors of which **7/12** were unsafe/contradictory: `F48`↔`F61`, `F68` sign flip, `F47`↔`F31`, and `F28`/`F34`/`F54` bypassing `saysGateCannotPass`) |
| 5 | Stage 6 with A2, A3, B4 for the reviewer; the loser of B deleted with `standstill` | **done (except B-loser deletion, deferred)** (A2, A3, B4 reviewer, Context Stage 6, `carried-resolved`, unified `finding_route`, Audit #12 deleted, `review-settled.json` and `Enhancement` lists migrated onto `FindingDesk`; Step 4 fixes C5, D5, E6, `putBack` severity, Exp C `modulesToReview`/`scopeOf`, cross-part `PRIOR` routing, Exp B `saysGateCannotPass`/`localised` hardening, and early `churned`-triggered `blockerFocus` decoupled from `carry=localised` built; `full-polish` provisionally switched to `findings.revise=edits`; B-loser + `standstill` deletion deferred until large-plan E2E proof) |
| 6 | Stage 7 with E3 to E5; then stage 8 | Stage 7 + E3–E5 + B4 + Audit #6 **done**; stage 8 open |
| 7 | At any time, in passing: D4, J, the rest of I (C4, D3 **done**) | – |

## 5. Settings and experiments

No arm has been run. Costs are estimates at Haiku prices. Three pairs screen; adoption as proven needs the [repository's bar](../proving/experiments.md), about 20 pairs. One setting at a time.

| | Setting, default first | Main measure | Must not get worse | Size and cost | How to run |
|---|---|---|---|---|---|
| **A** | `findings.revise` = `cards`, `edits` | findings on words the revision wrote, a round | stopping findings after 3 rounds; refused revisions | 3 large plans, about $7 | [desk, how to run](findings-desk.md#how-to-run) |
| **B** | `findings.carry` = `none`, `localised` | runs that reach an accepted product | passes an accepted item; carried findings left open | 3 calculator pairs, about $5, then a tennis pair | same |
| **C** | `findings.review` = `whole`, `changed` | review cost a closed finding | old faults only the last review finds | A's copies, about $5 | same |
| **E** | `findings.parts` = `full`, `small` | late findings on words round 1 had read | review cost | A's copies, about $5 | same |
| **D** | `findings.showIds` = `off`, `on` | repeats a matter | first-pass acceptance; prompt tokens | 3 calculator pairs, about $5 | one process copy an arm (`process add NAME --from full-polish --set findings.showIds=on`), then `replay findings` |
| **T** | `trial.setup` = `own`, `shared` | rulings refused for shared setup | tests of an accepted item that fail after a ruling | read from the pairs of A to F first; no runs of its own yet | process copies, `--set trial.setup=shared` |
| **F** | `context.ask` = `current`, `all` | `missing` reports a call that the run could have answered | first-pass acceptance; tokens; share of calls over the step | 3 calculator pairs, about $5; plan half about $2 | process copies; plan half `replay plan RUN --set context.ask=all --rounds 3` ([context, section 7](context-access.md#7-settings-and-experiments)) |
| **G** | `context.index` = `none`, `mounts`, `entries` (not built) | requests answered as a share of calls | prompt tokens | F's pairs, about $5 | after F |
| **P** | engine profile `step=` unset, `100000` | known faults found by the review | tokens a trial | 4 trials an arm on the kept case, whose size needs `step=60000` | `review_bench.py`, whose header has the commands (`--parts`) |
| **H** | effort by role: as now, low where thinking is off | refusals a card; blocking findings in review round 1 | the same two | card authoring only | not built; parked (K1) |

**What the kept records already say.** `bench.py churn` on tennis-haiku-full-3 (eight rounds, not accepted): stopping findings went 23, 8, 1, 0, 3, 2, 2, 2. After round 1, 8 of 15 blocking findings that quote a card were on words the
revision had just written, and 27 of 64 rewritten developer cards had no blocking or major finding of that round. That is the case A and B are for. Small plans show little of it: calc-haiku-full-25 and 26 were both accepted and passed the usage test.

## 6. Owner decisions outstanding

Each has a default, so none blocks offline work.

| # | Decision | Default until decided | Recommendation |
|---|---|---|---|
| 1 | Hosted runs for the three large plans and experiments A, B, C, E, F, P (about $29 for the screens and P's few requests, beside the plans themselves) | done (Step 4 complete on Haiku 5.5 + Qwen `:8095`) | re-run C after `modulesToReview`/`scopeOf` fix, E after `step=100000` + fresh R1, and B on a large-plan E2E pair after tightening `localised()`/`saysGateCannotPass()` |
| 2 | Which arms `full-polish` takes once they win a screen | `findings.revise=edits` switched provisionally; others at defaults | switch `findings.revise=edits` provisionally (**done** after fixing `standsIn`); keep `carry=none`, `review=whole`, `parts=full`, `context.ask=current` for plan roles |
| 3 | `step=100000` in the Haiku runs' `--engine` | unset | adopt provisionally: P passed recall (`4.75/5` vs `3.25/5`) and Haiku 5.5 has a verified 5.0× price cliff above 100k input tokens (~3× USD savings on real 103k–141k plans) |
| 4 | The effort lever (K1, H) | parked | take it up after A to C have settled |
| 5 | Whether a judge may change setup that tests not on trial run with (C1) | refused (`trial.setup=own`) | allow (`shared`), with every other test's assertions kept |
| 6 | What an unreviewed product is at the end (E4) | **built** as a listed deficiency (`visual-review-not-run` on `kValidationDesk`, `validation-report.md`, `report.md`) | a listed deficiency |

Decided already: [findings, section 8](findings.md#8-decided-by-the-owner-2026-12-29).

## 7. Not verified

- That a draft quote (A1) would have turned Emberwake's wrong rulings: the fixture shows they would be refused, not what the judge would then say. Which of them were wrong is the reading of one review.
- That a judge given the new prompt quotes the draft well, or mends setup soundly: no model has been called with it. The replay shows that replies are taken, not that the corrected tests pass.
- That the integrator's faults (B2) come from what it was shown.
- "No caller" and "elsewhere" are text searches. The two branches in progress were read as they stood, unmerged and still changing.
