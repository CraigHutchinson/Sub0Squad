# Findings desk: one module for everything handed between roles

Design and staged plan of 2026-12-29, extending [findings](findings.md) (the core, its types and invariants). Owner's direction: when a fault is fixed, look for the
shared module that would make its whole class impossible; review the design first; and keep an unclear decision as a **setting**, or settle it by an **A/B experiment**,
with its pros and cons weighed ([standing rules](../core/status.md#5-standing-rules)).

**Status.** Stages 0 (ids and answers in the plan review), 1 (core and evidence), 2 (the desk, with the plan review live on it), 3 (convergence, each setting at today's behaviour until its experiment is won) and 4 (the harness's own checks of a plan) are built. Stages 5 to 8 are not on `main`: the [harness plan](harness-plan.md) has the state of each, the other open faults by class, and the order.
Sections 2 and 3 describe the code as it was before stage 2.

## 1. Conclusion

The core is the right foundation. The faults found since are its invariants, broken by hand-written code elsewhere. So there is no new concept, only three missing pieces:

1. **A desk** (`finding_desk`): the live, persisted half of the core; the only way to raise, hand off, answer, close or show an item.
2. **One resolver** (`finding_route`): who may change the thing at fault, or "nobody: the harness fixes it".
3. **One reply reader** (`finding_reply`): how any role answers a finding by its id, and what a cut-off reply may do.

The **plan review goes first**, before delegation: large plans are stuck there, it is one process, and its findings have ids and answers already.

## 2. What the plan reviews show

`python3 validation/plan_bench/bench.py churn <run>/sandbox` reads the plan revisions in a run's store. For tennis-haiku-full-2 (eight rounds, never accepted):

| Measure | Value | Meaning |
|---|---|---|
| Blockers after round 1 that quote a card, on words first written by the revision under review | **10 of 13** | The rounds mostly review their own rework. An upper bound: a sentence worded anew counts as new |
| Developer cards rewritten with no blocking or major finding of that round filed on them | **34 of 62** | Neighbours named in a finding, findings still open and minors all cause rewrites |
| Blocking findings a round | 4, 5, 2, 1, 2, 2, 1, 1 | Flat from round 4: every later round paid for churn |
| Major findings after round 1 that quote a card, on new words | 25 of 46 | The same, less strongly |
| Cost | $3.99 in 204 calls, reviews $1.93 | Half the money went on review |

**Tennis-2 is the extreme, and small plans hardly show it.** The same measures over the other runs that kept their plan revisions:

| Runs | Blocking on new words | Major on new words | Cards rewritten unasked |
|---|---|---|---|
| calc-haiku-full-16 to 24 (nine, 2 to 5 rounds) | 2 of 4 | 4 of 25 | 32 of 43 |
| emberwake-qwen-max-polish-1 (11 rounds) | 21 of 58 | 25 of 74 | 28 of 87 |
| emberwake-qwen-max-polish-3 (6 rounds) | 7 of 15 | 6 of 42 | 18 of 28 |
| lylat-qwen-max-polish-1 (10 rounds) | 8 of 16 | 19 of 65 | 36 of 73 |

So rework is between a third and three quarters of the later blockers on a large plan, not always most of them, and experiment A below needs large plans. Cards rewritten with nothing filed on them are common at
every size.

**Telling both sides makes them swap.** In plan 4 `dev-app-match` says `clearToss()` *then* `setSwing('serve','contact')`, and `dev-app-player` says `clearToss()` *only*. The
conflict went to both authors, and in plan 5 each had adopted the other's version. The hand grouping of that run has the matter six times. This is why a finding has one holder.

In 21 calculator runs that kept a plan review, two rounds ended in `accept`. "No findings left" is no usable stopping rule. "Nothing left that only the plan can fix" is.

## 3. Who does the same job today

Jobs: **I** identity, **O** open or closed, **R** routing, **D** dispute or overruling, **P** persistence, **S** showing.

| Where | Jobs | How | Fault it causes |
|---|---|---|---|
| `planner_review` `open`, `openIn`, `overruled`, `lastId` | I O P | locals of one function | lost when the job restarts; ids start again |
| `plan_checks` `stillOpen`, `wordsStand` | O | the reviewer's answer; without one, whether the quoted words stand on the card | a finding nobody answered is closed when its words go |
| `plan_checks` `nameFindings`, `sameMatter` | I | the id the reviewer names, else item and word overlap | two faults in one card can still become one |
| `plan_checks` `Overruled` | D | category, item and `sameMatter` | a reworded finding escapes its overruling |
| `planner_modules`, `plan_checks` disputes | D P | text lines, cleared by each batch | a dispute lives one round |
| `planner_review` `hearersOf`; `leavesNamed`, `leavesForFinding` | R | every module named | the swap above |
| `planner_review` `topics` | I D | shared names, counts of 3 and 6 | a third identity rule in one function |
| `planner_review` `issues` layer | O P | "not open any more" becomes `verified` | closing by silence, on the record |
| `planner_review` polish and its re-review; `planner_document` | O R | second and third copies of the round loop | the rules differ between them |
| `planner_modules` `[missing]`, `[static-check]`, `[signature]`, `[plan-check]`, `[unmet-call]` | I O R | string sets, `modulesNaming` | harness findings with no id, holder or history |
| `plan` `validate`, one string | R | the owner is read back out of prose (`planCheckSubject`) | a refusal that names the wrong card |
| `planner_slices` | I | item, category, `sameMatter` | a fourth identity rule |
| `reviewer`, `review` | I | `fingerprintOf` | recognised none of 115 repeats |
| `loop_engine` disposition, `stayDropped`, `registeredBefore` | O R D | rebuilt from decisions at each pass | the rules hold for this route only |
| `loop_engine` `settleRequests` | O | node accepted, so request closed | 21 of 27 closed on no evidence |
| `review` `findingOwner`; `enhance` `fixOwner` | R | by file; by element name | two answers to one question |
| `referee` `gaps.json`, `trialOf` | O D P | scans passes, `sentBack` sets | a history format of its own |
| `workflow_jobs`, `refusal` `trialsOf` | I D P | matches a request's title | identity by an English sentence |
| `workflow_jobs` `sentBack`, `reviseTried`, `testsRewritten` | R | counts decisions | "ask once" rebuilt by hand |
| `daemon_workflow`, `agent_card` `dispute.txt` | R S P | prose from five sources | the hand-off has no id to answer |
| `stance` `concernsNaming`; `orchestration_layer` | I R | part of a file name; `putLayer` | a concern reaches whoever is named |
| `enhance` `taken`, `rolledBack`, `unlanded` | O P | rebuilt from every pass's files | another register |
| `judged_shots` | O D P | its own file, by screenshot content | a sound rule, private to one role |
| `validator` `issues/visual-*`, `issues/val-r<n>`, `visual-findings.txt` | O P | one issue a round, opened | nothing closes one |

`verdictStands` is the good precedent: one rule, used by the planner, reviewer, enhancer and validator.

## 4. Target

```
 role reply --> finding_reply --> FindingDesk --> findings (core, pure)
 harness check ----------------->     |  \--> run store: layer `findings`, one item an entry
                                      |--> finding_route: the holder, or "fixed by the harness"
 request builder <-- shownTo(actor) --|--> handOffs(): who is asked what, one batch a holder
 report, portal  <-- gaps(), history -/
```

### The core (built in stage 1)

- **`raiser-resolved`**: the plan reviewer, asked by the finding's id, says that the plan no longer has it and quotes what decides it. It replaced `card-line-changed`, which closed a
  finding because its words were gone. Such evidence is `whole`: it names the finding, not a mark of it.
- **Whoever raised a finding may withdraw it** once a holder has returned it, if its role measures the type. Without a return there is nothing to give way to.
- **`fixed-by-harness`**: the harness withdraws a finding that asks for what the harness itself sets, citing the rule or refusal. Said again, it stays withdrawn; a measurement that fails opens it.
- **`carry`**, disposition `carried`: the plan is accepted with the finding open and one node's author has it. It needs an answer from somebody who could have changed the plan, and the accepted
  plan's key. Nobody else is asked meanwhile. `carried-resolved`, from that node's reviewer, closes it; its author's return sends it back to the plan's holders; left open it is a gap.
  Whether a finding *may* be carried (below) is the desk's to decide.
- **An id joins; quoted words and like words only suggest** (`FindingRecord::possibly`).

### `finding_desk.hpp`

As built, the desk is the store half and each process tells it in its own words (`plan_findings` for the plan review): `begin` and `conclude` a **session** (one piece of work on one text, whose
findings belong together), `raise`, `tell`, `find`, `all`. Every entry has a **cause**, the name of the step that told it (`r2/answer/F1`): a step on record is not told again, so a job that is run again
repeats its steps without asking whether they were done. `Asked`, `shownTo` and `gaps` stayed with the plan review: the work's desk is told from the run's history, not from replies, and needs none of them.

- **Written before it is acted on.** An entry is a store item in the writer's own segment, by `putItem`; opening the desk folds them. A restart knows what is open, who was asked and who refused.
- **A reply is kept before it is told.** The last review's reply is a fact of the session until its round is recorded, so a job stopped half way through its findings does not pay for it again.
- **A reply's findings outlive the reply.** Raises count even when the reply is cut off or its cards are refused; its closing entries then do not. `verdictStands` moves behind this call.
- `Asked` lists the ids the request showed. An answer to another id is dropped and recorded (`recordDropped`).
- A finding the reviewer was asked about and does not answer **stays open**, marked unanswered. No text rule closes it.

### `finding_route.hpp`

`routeOf` returns an actor, `fixedBy` with its rule, or `unowned` with a suggested module. In order:

1. The harness sets it (`deps`, ids, file names, the contract copied onto a test's card): `fixedBy`, never sent to a model.
2. A failing check that names items as data: those items.
3. An anchor or a named file: its writer. A named element: its only definer.
4. The item the finding is filed on.

It absorbs `findingOwner`, `fileOwner`, `fixOwner`, `hearersOf`, `leavesNamed` and `unownedNewModules`; `modulesNaming` is gone (stage 4). **One holder**: the other side of a mismatch is shown the finding as information
in its next request, and becomes the holder only if the first returns it with `to`. For rule 2, `Plan::validate`, `checkPlan` and `canRun` return `PlanProblem{rule, items, over, text}`; nobody parses the text.

### `finding_reply.hpp`

`PRIOR | <id> | resolved|withdrawn|open | <why>` and `DISPUTE | <id> | <why> [| <whose>]`, for every role. Each role keeps its own line for a *new* finding; an adapter row turns it into a raise.

### Carrying a finding into the build

A plan is accepted with an open finding only when all of these hold: the route is one existing module and the fix names no other module's item or file, but an import from one it depends on already; it does not say that an item cannot pass its gate
(`saysGateCannotPass`); its holder has answered at least once. The node's author and tester are then shown it beside the card. Still open at the end, it is a listed deficiency
(`carried-finding:F131`), until stage 6 lets a node's review close it. Under the setting the open **major** findings that meet the same conditions are carried too, whether or not a blocking one is.

### Context said twice

Not a finding, so not the desk's. `compose()` leaves out a block under a heading that is byte for byte in an earlier section, and records it. The module authors' request goes through
it too. It is marked section by section: the request, the brief and the neighbours' contracts are documents; code, cards and the list of a module's own obligations are not, since each line of those counts where it stands.
On the 342 author requests kept from tennis-haiku-full-2 and -3 it would have left out nothing: no block under a heading comes twice there. It is a guard, not a saving.

### Types

| Type | Raised by | Holders in order | Closed by |
|---|---|---|---|
| `plan` (version 3, built; rests on the card and on what the reviewer reads in it) | plan-reviewer | contract-owner, arbitrator, owner | `raiser-resolved`; once carried, `carried-resolved` too |
| `plan-check` (built) | harness | contract-owner, arbitrator, owner | `check-passed`: the same rule on the same items, over the same things |
| `failing-test`, `review` | as built | as built | as built |
| `visual`, `system-test`, `journey`, `refusal`, `harness` | as in [findings, section 5](findings.md#5-what-exists-and-what-becomes-of-it) | | |

## 5. Stages

Each is one merge that deletes the path it replaces. All proofs are offline.

| Stage | Change | Deleted in the same change | Proof without a model |
|---|---|---|---|
| 0. Ids in the plan review (**built**) | ids, `PRIOR`, `briefAlone`, one refusal for every oversized card | the quote-only rule | `test_plan`, `test_module_planner` |
| 1. Core and evidence (**built**) | the core changes above; the history reader takes ids and answers; `run-tennis-2` recorded and grouped by hand; `bench.py churn` | `card-line-changed`; joining by quoted words | [replay figures](findings.md#what-the-replay-of-the-six-runs-says); conformance suite over every type; golden logs; `churn` gives section 2 |
| 2. Desk, plan review live (**built**) | `finding_desk`, `finding_reply`, `finding_route` for plans; one round loop for review, polish re-review and the document planner; resume from the latest plan revision and the desk | `stillOpen`, `nameFindings`, `Overruled`, `overruledBy`, `topics`, `issueKeyOf`, the `disputes` and `refusedRevisions` closures, plan items on `issues`, two of the three loops, `--plan-review-strictness` | `test_module_planner` fixtures; **the scripted planner killed after every entry in turn: same final desk and plan**; the swap as a fixture, one author asked |
| 3. Convergence (**built**) | the `findings` settings below: edits, carry, the churn stop, what later rounds read, smaller parts; carried findings reach author and tester; author requests through `compose()` with the duplicate guard; `replay plan`; a prior finding is put to one part of a review, which shows what it is about | the hand-built author request; asking a wiring part of everything. `blockerFocus`, `sinceBest >= 4` and the settled-topic count of 6 are the control arm of B: they act under `carry=none` alone and go with it | scripted: a localised blocker is carried, one across modules holds the plan; an edit touches only its words; a carrying planner killed after every entry; the replayed run unchanged |
| 4. Harness checks of a plan (**built**) | `PlanProblem`; type `plan-check`; the planner's side loops go through the desk (`plan_check_desk`), as named passes of one session that begins with the authors | `modulesNaming`, `planCheckSubject`, `disputedCalls`, `prevFaults`, `sentStatic` | an oversized pair names both cards as data; each check's items and what it is over; the planner killed after every entry of the side loops, with a review and without |
| 5. Delegation (**built**) | failing tests, concerns, requests ([findings, phase 2](findings.md#6-phases)): `work_findings` tells the run's desk its history as it goes, by the table the replay uses, before every step of the engine | both kinds of `dispute.txt`, `concernsNaming`, `settleRequests`, `reviseTried`, `testsRewritten`, `sentBack`, the `gaps.json` scans, the inbox proposals made of concerns | scripted loops; golden action logs; `test_work_findings`: told step by step, all at once, or killed after any entry, the desk is the same |
| 6. Node review, enhancement | findings phase 3; carried findings closed by id | `review-settled.json`, `findingOwner`, `fixOwner`, the `Enhancement` lists | loop scripts; replay of run 22 |
| 7. Validation, gate rules | findings phase 5; `JudgedShots` keeps its content rule and loses its store | `issues/val-*`, `issues/visual-*`, `visual-findings.txt`, `trialsOf` | validator fixtures; the corpus replay |
| 8. Show and sweep | findings phase 6: one history view, the report from `gaps()` | leftover layers and words | portal tests; a search for each deleted name |

Stages 1 to 3 unblock large plans. Stage 2 is the large one; it is not split by leaving two loops alive.

## 6. Unclear decisions: settings, or experiments

One strict struct, `FindingPolicy`, read from a `findings` block of `process-2` and set with `process add --set findings.carry=localised`. The daemon passes it to jobs, so the planner and the engine read one value.
A default keeps today's behaviour until its experiment is won; `full-polish` switches first.

Scores are judgement, 1 to 5: convergence x3, risk to quality x3 (5 is safe), cost x2, simplicity x1; 45 at most.

| # | Decision | Options and scores | Pick | How it is settled |
|---|---|---|---|---|
| 1 | How a card is revised | **Edits** (`REPLACE`, by `amendText`; a whole field where an edit cannot be placed): 5,4,4,3 = 38. **Whole cards**: 2,3,2,5 = 24. Edits keep sound lines; the risk is a quote that does not match, or a patchwork card | Edits | `findings.revise` = `cards` (default) or `edits`; **experiment A** |
| 2 | Accept with a localised blocker | **Hold**: 1,5,2,5 = 27. **Carry localised**: 5,3,4,3 = 35. **Carry all**: 5,1,3,3 = 27. Carrying ends the rounds; the risk is a worker that builds to the faulty line | Carry localised | `findings.carry` = `none` (default) or `localised`; **experiment B**. `all` is not built |
| 3 | What later rounds review | **Whole plan**: 3,5,1,5 = 31. **Changed cards, their neighbours and open findings, then one whole review before acceptance**: 4,4,4,3 = 35. Three of 13 later blockers were on old words, so the last whole review is needed | Changed, then whole | `findings.review` = `whole` (default) or `changed`; **experiment C**, after A |
| 4 | When rounds stop | **Fixed counts**: 2,3,3,4 = 25. **Churn**: stop when a round raises at least as many new stopping findings as it closes and the rest can be carried: 4,4,4,3 = 35 | Churn | A structural rule, active only with `carry`. `--max-plan-reviews` stays as the failsafe |
| 5 | One holder, or both sides told | **Both**: 1,3,2,4 = 20. **One, then the other on return**: 4,4,4,4 = 36 | One | The core's rule; the swap is recorded |
| 6 | Minor findings in revisions | **Sent** (`strict`): 2,3,2,4 = 23. **Registered, offered in polish**: 4,4,4,4 = 36 | Registered | Invariant 6; the flag is gone, and polish is shown them. An author who writes a card again for another reason is told of the minors on it (`planner/alongside`), and the next review is asked about those; no card is written again for one. What polish leaves, and what a dropped polish had put right, is registered too, and `report.md` lists every finding still open |
| 7 | Ids shown to workers | **Shown**: 4,4,3,3 = 33. **Not**: 2,4,4,4 = 30. Close, and it changes every worker's prompt | Shown | `findings.showIds` (default off); **experiment D**, at stage 5 |
| 8 | A finding still unanswered after being asked twice | **Stay open**; **close**; **ask alone in one short call** | Ask alone, once, then a gap | Closing by silence is barred. Built: asked on its own after two judged reviews that left it out |
| 9 | How closely a first review reads a plan in parts | **Full parts**: 2,4,3,4 = 28. **Small parts**: 4,4,2,4 = 32. Faults missed in round 1 come up late, on old words; each part repeats the brief | To be measured | `findings.parts` = `full` (default) or `small`; **experiment E** |

### Decided while building stage 2

| Question | Options weighed | Taken |
|---|---|---|
| When may the same author be asked again, though no card changed? | **Never**: the reviewer's better words are lost, and every reworded finding goes to a ruling. **Always**: the old loop. **Once, when the reviewer reads something else in the card** | The last: a measured ground, `reading`, holds the reviewer's words and the card. Same words on the same card go to whoever rules |
| Findings of a revision that is put back | **Leave open**: the kept plan is charged with faults it never had. **Close**: nobody showed that. **Withdraw as `not-taken`** | Withdraw, unless the finding holds for the kept plan too. Said again, it is open again. What the dropped revision had settled is reopened |
| Which plan is resumed | **The replies replayed from the start** (the old way: brief and design were copied so that requests came out the same). **The latest revision and the desk** | The latter. The copies are gone. Replay of a lost job's replies stays, for calls that were under way |
| A plan held for its findings, planned again | **Always resumed**: a stuck plan never gets a fresh start. **Always anew** (as before). **Anew, unless asked** | `llm-planner --resume-held N` goes on for at most N rounds, which no sign of a standstill cuts short. Default: anew. A plan held for want of a review is always resumed |
| `FindingPolicy` now, or with its first setting | **Now**: settings that do nothing. **At stage 3** | At stage 3 |
| Parts of one review said to be about the same matter (`planner_slices`, `sameMatter`) | **By id only**: two parts cannot know each other's new ids. **By words, as now** | As now, inside one review; across rounds only the id joins |

### Decided while building stage 3

| Question | Options weighed | Taken |
|---|---|---|
| The three counts that stop or narrow the rounds today | **Delete**, as planned: `carry=none` is then no longer the behaviour B is measured against. **Keep them in that arm alone** | The latter. `standstill` holds them, to be deleted with the arm that loses |
| Which plan is carried, when an earlier one had fewer stopping findings (tennis-haiku-full-3: round 4 found none, and round 5 found two in the same words) | **The best**: its count is low because a review missed them. **The latest**: its faults are the ones on record, each with its fix | The latest, with what is open carried. An earlier plan that is still clean, its later blockers being on words written since, is still gone back to |
| The last request to the authors before a plan is carried | **Blocking findings only**: a major one nobody was asked of may not be carried, and reaches no worker (F131 and F132: the serve never starts). **All that is open** | All. That revision is not reviewed, as the one that answers a clean round is not |
| Polish after a plan is accepted with findings carried | **Polish**: it rewrites cards that findings point into. **None** | None; the majors are carried instead |
| A quote in an edit that is not in the card | **Take the rest**; **refuse the reply, naming the edit** | Refuse. The cards stay as they were, and the author gives every edit again or that field whole |
| What `review=changed` ends on | **What changed**: three of the 13 later blockers of tennis-haiku-full-2 were on old words. **The whole plan** | The whole: a plan is accepted only on a review of all of it, and the last review allowed is one |
| A prior finding, when the plan is read in parts | **Every wiring part, and the cards' part**: a wiring part answered `left out`, of acceptance lines and test cards it is not shown (tennis-haiku-full-3, 8 lines). **One part, which shows its evidence** | One: full cards for a finding on one module, on a test card, or quoting what the wiring part leaves out; else the wiring part. On that record each of 158 prior findings goes to one part, and the 8 to one with their card |
| How large the parts are | **As full as fits**; **twice as many over the full cards** (`parts=small`): 12% more tokens on that record, with card parts of 29,000 to 38,000 tokens for 51,000 to 65,000 | A setting; experiment E |

### Decided while building stage 4

| Question | Options weighed | Taken |
|---|---|---|
| What makes two failures of a check one matter | **Rule and items**, as sketched: two unmet calls of one card are one finding, closed when either is mended. **Rule, items and what it is over** | The latter (`PlanProblem::key`); the text, which holds counts, is a measured ground |
| An author whose cards still fail the check it was asked of | **Ask again each round** (as before, until every line was the same). **Never again on the same cards.** **Once more when the check says something else** | The last: a card cut from 1900 tokens to 1700 is progress and earns another look, the same words do not. Then whoever else the check names, then nobody: a kept signature is written into the contract by the harness |
| A dispute of what the harness found | **It stands until measured again**: a call read from prose would be sent for ever. **It settles it**: an author could talk away a stub that does not parse | By rule: an `unmet-call` is read from prose, so its author's word withdraws it; what is measured stays open, and is not asked of that author again |
| What no author can put right (ids, dependencies, tests, gates) | **Ask all authors** (as before, a line that named nobody went to everyone). **Nobody** | Nobody: it is on record as the harness's own (`harnessSets`), and the plan is refused if it cannot run |
| When the session of a plan begins | **At its first review**: what was found while the cards were written has no record. **At the first card**, marked as authoring until a review begins | The latter. A job stopped while authoring asks nobody twice; `--resume-held` still needs a review |
| Whose a stub is that no card lists | **The entry module's** once a plan is taken up again (as before): the wrong author was asked. **On record** | On record, as a fact of the session (found by the kill test) |

### Decided while building stage 5

| Question | Options weighed | Taken |
|---|---|---|
| How the live run tells the desk | **At each hand-off, in the code that makes it**: a second set of rules beside the replay's, and what is told is lost with a daemon killed between the act and the telling. **The replay itself, over the run's history, before each step of the engine**: one table of rules; each entry named by its cause, so telling again adds only what is new | The latter. `replay findings` on a finished run and the live desk cannot disagree |
| When a test's author may be asked again | **Twice at most** (as before, by counting decisions). **By the finding's grounds** (`mayAsk`) | By grounds. Tests written again that fail in the same way with the same values are not sent back again: the ladder goes on to the contract's owner. A rewritten card is new ground, so its tests' author is asked once more after it |
| Tests sent back where no failing test is on record (a gate that ran none, a job that ended without a verdict) | **Nothing to hand over**: the author is told nothing. **A `direction`**: who asks, and what for | A `direction`, once a node |
| Concerns of a worker | **An inbox proposal each** (as before): nobody had to answer it, and the harness closed it when the node was accepted. **A finding** | A finding; the owner's inbox holds what waits for the owner |
| A question whose node was accepted | **Closed by the harness** (as before: 21 of 27 closed on no evidence). **Open until somebody answers** | Open, and named when the run ends |
| Accepted parts told of an enhancement of what they use | **A note to each consumer** (as before). **Nothing until the tests are written** | Nothing: they face the new tests, and are asked only if they fail them |
| Order of a run's records | **By their time, ties included**: a verdict written in the second of a send-back was told before or after it, by when one looked. **A verdict of that very second waits for its job's end** | The latter: a run told as it goes and one read when it is over give one history |
| `Judgement::settles`, `findingOwner` and `fixOwner`, arbitration of a node's review | **Now**; **with the node review** | With stage 6, which moves the findings they are about |

### Hand-offs that lost what they were about

Found by the reviews of `calc-haiku-full-26` and `emberwake-qwen-max-polish-3`, and put right where every role passes:

| Fault | Where else it could occur | The one place now |
|---|---|---|
| A revised contract did not reach the tests that check it (`dev-app-form` at revision 2, `test-app-form` at 1) | every revision: `revise`, `rearchitect`, `answer`, a referee's amended line; the architect's own check of one; the simulated daemon | `revisedPlan` (`division.hpp`). The tests' card carries the new contract, and their revision rises when the goal, contract, acceptance or examples changed; the engine then sends them back to their author before the developer works. Not after a referee's ruling, which judged the tests with the line. Nothing starts on an item in the step that revises it |
| A draft that passes the rewritten tests was still put to a model, for review findings of an earlier pass, which the draft had answered | every executor | `startFrom`: only findings on that draft or a later one keep it from being handed on |
| "The script was not shown" became work for an author | the pass's critique, the enhancement round | `saysNotShown`: registered, and on record only. One that also names what is missing is work as before |
| "a3 is not tested" was sent to a node with another `a3` | findings and concerns for another owner, what a tester is told of a developer's failure, a tester's open concerns on a developer's card | `namingStatements`: the first mention says whose it is and quotes it |
| The referee ruled against the product, knowing only the signature of the kit's `createDom()` | any helper of the kit | the helpers the tests on trial use are shown and may be quoted (`helpersOnTrial`) |
| Every dependency of a command-line worker folded to a line count, and `=== READ` offered where nothing answers it | any prompt built for a role that cannot ask | the prompt is sized from the engine's `ctx`; what does not fit keeps every export's signature; `ViewOpen::canRead` says whether a view may offer `READ` |

**Asked again, or judged again?** Tests whose contract was revised could be left to the next gate (cheaper by one tester's pass when they still hold), or go back to
their author at once. The latter is taken: left
to the gate (`calc-haiku-full-26`), the developer's work to the new contract was failed by tests of the old one. No A/B was run: it costs a tester's pass where the tests still hold.

Left as it is: other accepted cards on which a revision amends a line take the new words and are not reopened; the enhancer's critic reads sources cut to its room, with
no signatures in place of what is cut.

### Experiments

**The arm switch.** `replay plan DIR --set findings.X=Y [--rounds N]` copies a run's planning to `DIR/replays/plan-<setting>-<time>` (or `--out`), takes the copy back to where review round 1 had
been told and nobody had been asked (`--after N` for a later round), and plans on there with the setting. The arms share the design, the cards and the rounds before the cut; the run itself is only read. It prints
what each round found and whether the plan was accepted, and `bench.py churn` reads the copy like any run. `--prepare` makes the copy and prints the command without asking a model.

| | Arms | Main measure | Must not get worse | Screening size and cost *(estimates)* |
|---|---|---|---|---|
| **A** revise | cards, edits | new blocking and major findings on words the revision wrote, a round (`bench.py churn`) | stopping findings open after 3 rounds; refused revisions | 3 different large plans, 3 rounds an arm: about $7 |
| **B** carry | none, localised | runs that reach an accepted product | passes per accepted item; carried findings open at the end | 3 calculator pairs: about $5; one tennis pair if they pass |
| **C** review | whole, changed | review cost per closed finding | blockers only the last whole review finds | A's copies, 3 rounds an arm: about $5 |
| **E** parts | full, small | blocking and major findings after round 1 on words round 1 had read (`bench.py churn`) | review cost of three rounds | A's copies, 3 rounds an arm: about $5 |
| **D** showIds | off, on | repeats a matter (`replay findings`) | first-pass acceptance; prompt tokens | 3 calculator pairs: about $5 |

- **Screening is not proof.** Three pairs can drop an arm or justify more. Adoption as proven needs the [repository's bar](../proving/experiments.md), about 20 pairs; until then the setting is marked provisional.
- **Decided before running:** an arm is adopted provisionally if its main measure falls in all three pairs and no guard is worse in two.
- **One setting at a time**: A, B, C, E. F and G are [context access](context-access.md#7-settings-and-experiments)'s; all are listed in the [harness plan](harness-plan.md#5-settings-and-experiments). Hosted runs need the owner's word each session.

#### How to run

Any run planned by module **by a build with stage 3** serves as the start: it keeps its findings and says what its planner was asked with. The runs kept from before have neither, and are refused by name (checked on
tennis-haiku-full-2 and -3), so the first step of A, C and E is three new large plans. `RUN` is a run's `sandbox`. An engine that sends prompts off the machine is never taken from the run: name it with `--engine` and
`--review-engine`, with its bridge up.

| | Each pair | Read | Adopt provisionally when |
|---|---|---|---|
| **A** | `replay plan RUN --set findings.revise=cards --rounds 3`, then the same with `=edits` | `python3 validation/plan_bench/bench.py churn COPY`: findings on new words a round, and cards rewritten unasked. Guard: the stopping findings of the last round in the printed table; `edits quote words` in the copies' refused calls | fewer on new words in all three pairs, and no more stopping findings in two |
| **B** | `process add carry-none --from full-polish` and `process add carry-localised --from full-polish --set findings.carry=localised`; the same task under each. For the plan alone: `replay plan RUN --set findings.carry=none --rounds 5` against `=localised` | the run's outcome; passes per accepted item; `carried-finding:` among the deficiencies of its accepted nodes | more runs reach an accepted product, and passes per item are no more in two pairs |
| **C** | `replay plan RUN --set findings.review=whole --rounds 3` against `=changed`, both with A's winner set too | review cost of the copy's calls over findings closed. Guard: blocking findings of the last whole review on words an earlier round's plan had (`churn`) | cheaper a closed finding in all three, and the last review finds no more old faults in two |
| **E** | `replay plan RUN --set findings.parts=full --rounds 3` against `=small`. The first review is what the setting is for, so also plan the same task twice, one process copy an arm | findings after round 1 on old words. Guard: review cost | fewer late ones in all three, for no more than a quarter more review cost |

**D** needs whole runs: `process add ids-on --from full-polish --set findings.showIds=on`, and the same task under `full-polish` and under `ids-on`. Read `replay findings RUN`: the repeats a matter. Adopt
provisionally when they fall in all three pairs, with no worse a first-pass acceptance and no more than a tenth more prompt tokens in two.

`--set` says the arm whole: a setting not named is at its default, whatever the run had. The cost column above is an estimate, for Haiku; no arm has been run.

## 7. Risks, and what not to do

| Risk | Answer |
|---|---|
| The reviewer says `resolved` when it is not | It must quote the deciding words; a whole review before acceptance looks again; the gates judge the work itself |
| One holder picks the wrong side of a mismatch | It returns the finding and names the other, who is asked next: one round, not a swap |
| Stage 2 rewrites the code that proving depends on | The kill test is written before the loop is replaced, beside the existing planner fixtures |
| Findings pile up now that silence closes nothing | Registered ones are never handed off. Watch hand-offs per accepted node, which must fall |
| Carried findings hide a bad plan | Only localised ones, listed as deficiencies; B's guard counts those that survive |
| Edits leave a card that contradicts itself | The plan checks run on the result; a field may still be replaced whole |

**Do not** add a second register, a base class per type or a message bus: types are data, routing is a table, the store is the queue. Do not let a model decide that two findings are one, or score how sure
it is. Do not feed the desk from old paths "for now". Do not route provider failures, compiler diagnostics or host faults through findings (`failure_class` owns them). Do not raise round caps or prompt
limits to pass a stuck plan: the rounds are not short, they are circular. Do not tune identity rules on tennis-2 alone.
