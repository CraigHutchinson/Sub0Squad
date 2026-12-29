# Findings desk: one module for everything handed between roles

Design and staged plan of 2026-12-29, extending [findings](findings.md) (the core, its types and invariants). Owner's direction: when a fault is fixed, look for the
shared module that would make its whole class impossible; review the design first; and keep an unclear decision as a **setting**, or settle it by an **A/B experiment**,
with its pros and cons weighed ([standing rules](../core/status.md#5-standing-rules)).

**Status.** Stages 0 (ids and answers in the plan review), 1 (core and evidence) and 2 (the desk, with the plan review live on it) are built. Stages 3 to 8 are design.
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
repeats its steps without asking whether they were done. `Asked`, `shownTo` and `gaps` become the desk's own when the second process needs them (stage 5); until then they would have one caller.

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

It absorbs `findingOwner`, `fileOwner`, `fixOwner`, `hearersOf`, `modulesNaming`, `leavesNamed` and `unownedNewModules`. **One holder**: the other side of a mismatch is shown the finding as information
in its next request, and becomes the holder only if the first returns it with `to`. For rule 2, `Plan::validate`, `checkPlan` and `canRun` return `PlanProblem{rule, items, over, text}`; nobody parses the text.

### `finding_reply.hpp`

`PRIOR | <id> | resolved|withdrawn|open | <why>` and `DISPUTE | <id> | <why> [| <whose>]`, for every role. Each role keeps its own line for a *new* finding; an adapter row turns it into a raise.

### Carrying a finding into the build

A plan is accepted with an open finding only when all of these hold: the route is one existing module and the fix names no other module's item or file; it does not say that an item cannot pass its gate
(`saysGateCannotPass`); its holder has answered at least once. The node's author and tester are then shown it beside the card. Still open at the end, it is a listed deficiency.

### Context said twice

Not a finding, so not the desk's. `compose()` leaves out a block under a heading that is byte for byte in an earlier section, and records it. The module authors' request is still put together by hand and
moves onto `compose()` in the same stage, or the guard misses the larger half.

### Types

| Type | Raised by | Holders in order | Closed by |
|---|---|---|---|
| `plan` (version 3, built; rests on the card and on what the reviewer reads in it) | plan-reviewer | contract-owner, arbitrator, owner | `raiser-resolved`; once carried, `carried-resolved` too |
| `plan-check` (new) | harness | contract-owner, arbitrator, owner | `check-passed`: the same rule on the same items |
| `failing-test`, `review` | as built | as built | as built |
| `visual`, `system-test`, `journey`, `refusal`, `harness` | as in [findings, section 5](findings.md#5-what-exists-and-what-becomes-of-it) | | |

## 5. Stages

Each is one merge that deletes the path it replaces. All proofs are offline.

| Stage | Change | Deleted in the same change | Proof without a model |
|---|---|---|---|
| 0. Ids in the plan review (**built**) | ids, `PRIOR`, `briefAlone`, one refusal for every oversized card | the quote-only rule | `test_plan`, `test_module_planner` |
| 1. Core and evidence (**built**) | the core changes above; the history reader takes ids and answers; `run-tennis-2` recorded and grouped by hand; `bench.py churn` | `card-line-changed`; joining by quoted words | [replay figures](findings.md#what-the-replay-of-the-six-runs-says); conformance suite over every type; golden logs; `churn` gives section 2 |
| 2. Desk, plan review live (**built**) | `finding_desk`, `finding_reply`, `finding_route` for plans; one round loop for review, polish re-review and the document planner; resume from the latest plan revision and the desk | `stillOpen`, `nameFindings`, `Overruled`, `overruledBy`, `topics`, `issueKeyOf`, the `disputes` and `refusedRevisions` closures, plan items on `issues`, two of the three loops, `--plan-review-strictness` | `test_module_planner` fixtures; **the scripted planner killed after every entry in turn: same final desk and plan**; the swap as a fixture, one author asked |
| 3. Convergence | the `findings` settings below: edits, carry, the churn stop; carried findings reach author and tester; author requests through `compose()` with the duplicate guard | `blockerFocus`, `judgedSinceBest >= 4`, the settled-topic count of 6 | scripted: a localised blocker is carried, one across modules holds the plan; an edit touches only its words |
| 4. Harness checks of a plan | `PlanProblem`; type `plan-check`; the planner's side loops go through the desk | `modulesNaming`, `planCheckSubject`, `disputedCalls`, `prevFaults`, `sentStatic` | an oversized pair names both cards as data; a case for each check |
| 5. Delegation | failing tests, concerns, requests ([findings, phase 2](findings.md#6-phases)) | both kinds of `dispute.txt`, `concernsNaming`, `settleRequests`, `reviseTried`, `testsRewritten`, `sentBack`, the `gaps.json` scans | scripted loops of runs 17, 18 and 20; golden action logs; the kill test |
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
| 6 | Minor findings in revisions | **Sent** (`strict`): 2,3,2,4 = 23. **Registered, offered in polish**: 4,4,4,4 = 36 | Registered | Invariant 6; the flag is gone, and polish is shown them |
| 7 | Ids shown to workers | **Shown**: 4,4,3,3 = 33. **Not**: 2,4,4,4 = 30. Close, and it changes every worker's prompt | Shown | `findings.showIds` (default off); **experiment D**, at stage 5 |
| 8 | A finding still unanswered after being asked twice | **Stay open**; **close**; **ask alone in one short call** | Ask alone, once, then a gap | Closing by silence is barred. Built: asked on its own after two judged reviews that left it out |

### Decided while building stage 2

| Question | Options weighed | Taken |
|---|---|---|
| When may the same author be asked again, though no card changed? | **Never**: the reviewer's better words are lost, and every reworded finding goes to a ruling. **Always**: the old loop. **Once, when the reviewer reads something else in the card** | The last: a measured ground, `reading`, holds the reviewer's words and the card. Same words on the same card go to whoever rules |
| Findings of a revision that is put back | **Leave open**: the kept plan is charged with faults it never had. **Close**: nobody showed that. **Withdraw as `not-taken`** | Withdraw, unless the finding holds for the kept plan too. Said again, it is open again. What the dropped revision had settled is reopened |
| Which plan is resumed | **The replies replayed from the start** (the old way: brief and design were copied so that requests came out the same). **The latest revision and the desk** | The latter. The copies are gone. Replay of a lost job's replies stays, for calls that were under way |
| A plan held for its findings, planned again | **Always resumed**: a stuck plan never gets a fresh start. **Always anew** (as before). **Anew, unless asked** | `llm-planner --resume-held N` goes on for at most N rounds, which no sign of a standstill cuts short. Default: anew. A plan held for want of a review is always resumed |
| `FindingPolicy` now, or with its first setting | **Now**: settings that do nothing. **At stage 3** | At stage 3 |
| Parts of one review said to be about the same matter (`planner_slices`, `sameMatter`) | **By id only**: two parts cannot know each other's new ids. **By words, as now** | As now, inside one review; across rounds only the id joins |

### Experiments

**The arm switch.** A planning job resumes from the desk and the plan revision, so an arm is a **copy of one run directory taken after review round 1**, resumed with another setting. Both arms
share design, cards and first review. It needs `replay plan DIR --set findings.X=Y [--rounds N]`, about the size of `replay findings`. It is built with the first setting, at stage 3: before that there is nothing to set. The resuming half is there: the
planner's own command on the copy, with `--resume-held N` when that run held its plan. Tested: `test_module_planner` moves a held run and goes on there.

| | Arms | Main measure | Must not get worse | Screening size and cost *(estimates)* |
|---|---|---|---|---|
| **A** revise | cards, edits | new blocking and major findings on words the revision wrote, a round (`bench.py churn`) | stopping findings open after 3 rounds; refused revisions | 3 different large plans, 3 rounds an arm: about $7 |
| **B** carry | none, localised | runs that reach an accepted product | passes per accepted item; carried findings open at the end | 3 calculator pairs: about $5; one tennis pair if they pass |
| **C** review | whole, changed | review cost per closed finding | blockers only the last whole review finds | A's copies, 3 rounds an arm: about $5 |
| **D** showIds | off, on | repeats a matter (`replay findings`) | first-pass acceptance; prompt tokens | 3 calculator pairs: about $5 |

- **Screening is not proof.** Three pairs can drop an arm or justify more. Adoption as proven needs the [repository's bar](../proving/experiments.md), about 20 pairs; until then the setting is marked provisional.
- **Decided before running:** an arm is adopted provisionally if its main measure falls in all three pairs and no guard is worse in two.
- **How to run:** one process copy an arm (`process add NAME --from full-polish --set ...`). `scripts/campaign.py` has no process option yet. One setting at a time: A, B, C. Hosted runs need the owner's word each session.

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
