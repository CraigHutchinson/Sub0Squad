# Findings: one accountable record for everything raised

Status: phase 1 (the core, three types, the replay of finished runs) is **built** (2026-12-29); no live run uses it yet, and phases 2 to 6 are design. How the live runs move onto it, in which
order, and which open decisions are settings or experiments: the [findings desk](findings-desk.md). Owner's direction: each check made against a finding, and each hand-off, is visible, so nothing is
repeated and a hand-off to the wrong place is reviewed again, then escalated, fixed or clarified; for every similar kind of work; in one reusable module, extensible
by type. Builds on [concepts](concepts.md), [loop core](loop-core.md), the [iterative workflow](iterative-workflow.md) (sections 1, 6, 8) and
[development evidence](development-evidence.md). Sibling: the [requirements layer](../sessions/requirements-layer-2026-12-24.md), whose contests are findings (section 5).

## 1. What the recorded runs show

calc-haiku-full-17 to 22, read from their records: 286 statements raised by models (plan review, node review, worker concerns, visual review). Grouped by hand
into matters, within each run:

| Run | Raised | Matters | Repeats | Mis-routed hand-offs | of those, to a holder that had it before | Worst matter |
|---|---|---|---|---|---|---|
| 17 | 67 | 39 | 28 | 8 | 4 | `1e400` must read "too large to show", which the number input cannot tell from bad text: raised 14 times; 8 passes failed on nothing else |
| 18 | 41 | 24 | 17 | 5 | 2 | `standalone.html`, which the harness builds and no item may write: 11 times; 11 passes |
| 19 | 14 | 12 | 2 | 0 | 0 | an item's gate needs a page a later item writes: said in plan review rounds 2 and 3, not in 4; the run then failed on it |
| 20 | 49 | 23 | 26 | 8 | 5 | the standalone copy "runs no module": 21 times; 16 passes |
| 21 | 44 | 33 | 11 | 1 | 0 | `1,5` cannot be typed into a number field: asked for by the plan review, and what the run failed on |
| 22 | 71 | 40 | 31 | 5 | 1 | eight review findings on one page, raised again word by word differently at its next pass |
| All | 286 | 171 | **115 (40 %)** | **27** | **12** | 35 of 133 passes failed on one of three matters and nothing else |

A hand-off is mis-routed when its holder could not change what was at fault and the matter was raised again (13 of the 27 are the two standalone matters, so
a few dominate the count). A repeat is not always waste: a reviewer that names an unfixed fault again is right to. What is wasted is asking for a new answer.

- **Silence closes things.** 21 of the 27 answered requests were closed by the harness: 12 because "the tests were written again since", 9 because the node was
  accepted. In run 17 two were closed so and the matter came back; the product shipped with it open. `main` has since dropped the first reason, for requests only.
- **A returned hand-off is not remembered.** In run 17 the planner answered twice that the rule "lives in `src/app-fields.js`", outside the asker's card.
  Nobody who could change that card was asked; the tester was asked three times.
- **Each fix has been made for one type.** The branch `fx-full22` adds `settled`, `ruled`, `contract-unsettled` and `fixOwner`: right rules, held by the review and
  enhancement routes only.

The runs were made by builds before `main` of today, and one person's grouping is an estimate. `replay findings` now counts the same runs by rule:
[section 6](#what-the-replay-of-the-six-runs-says) compares the two.

## 2. Words, defined once

Rows marked *new* are in the [concepts](concepts.md) table too. The rest are used as they are.

| Word | Meaning here | Shared with |
|---|---|---|
| Item | a Sub0Canvas `StoredItem`: key, layer, state, links, data. Never a unit of work: that is a **node** | canvas; concepts retires "item" for a node |
| Finding | one matter somebody raised about a subject, with its whole history. Today's `Finding`, `PlanFinding`, `Concern` are how it is *raised* | review; canvas item on the `findings` layer |
| Matter | what makes two findings the same one (section 4) | `sameMatter` |
| Check *(new)* | one actor's recorded answer to a finding: `upheld`, `returned` or `not at fault`, its evidence and what it rested on | the reviewer, referee, arbitrator and planner jobs of today |
| Holder *(new)* | the actor (role and node) that has to answer now | concepts' **actor**. Canvas's claim holder is a lease that a clock ends, so a claim is not used: it would close by silence |
| Holders *(new)* | a type's ordered list of who may be asked. The owner's "ladder"; concepts keeps **ladder** for engines and **move** for the decide stage | the same shape as `decide.moves` |
| Disposition | `now`, `registered`, `declined`, `askParent` | `Disposition`, unchanged |
| Ruling | a check that settles the matter and may amend a text | concepts' **decision**; `Arbitration`, `TestRuling`, `ContractChange` |
| Evidence | a harness artefact by its record key: verdict, observation, screenshot, revision | development evidence's *E(r)*; the acceptance floor |
| Revision | a contract's `rev`, or an artefact's `@r<n>` | loop core, `run_artefacts.hpp` |
| Gap | a finding still open when nobody is left to ask | `gaps.json`, deficiencies |

## 3. The module

### The core: pure, in the domain layer

`findings.hpp`, beside `policy`, `moves` and `termination`: no file, clock or model. It folds entries into a `FindingRecord` and answers questions about it.

| Event | From | To | Refused when |
|---|---|---|---|
| raise | nothing | `open` | the matter exists: becomes *attach* |
| attach | any | unchanged, or *reopen* when a ground changed or the measurement behind it fails again | never; keeps who said it, where and in what words |
| hand off | `open` | `open`, with a holder | that holder has answered and what its answer rested on is as it was; somebody has it already; it is not among the type's holders |
| carry | `open`, no holder | `open`, `carried`, held by the author of one node: the plan is accepted with it | nobody who could change the plan has answered it; it names no accepted plan; no evidence of the type closes a carried one |
| check | with a holder | `open`, holder cleared | it cites no evidence |
| return | with a holder | `open`, next holder | it gives no reason; it may name whose the matter is, which is tried first if that is a holder. A carried one goes back to the type's holders |
| rule | with a holder | `done`; `open` if what it was made on has changed since | its author does the work or writes the tests; it puts a test in another's place and its author is no judge; the type may not amend what it amends |
| amend | `done` | `done`, the ruling now resting on the text as edited; `open` when the text's own checks refused the edit: the ruling does not stand, and counts as its author's answer | it is not by the ruling's author, the ruling changes no text, or its edit is made already |
| close | `done`, or `open` | `verified` once every subject is met; at once by evidence about the finding itself | it is not the type's evidence, is not given by whoever measures that, names no record or no ground, or is about something that was neither raised nor ruled in |
| withdraw | any but `verified` | `dropped` | it gives no reason, or is by none of these: a judge among the type's holders that has not answered on the same grounds; whoever raised it and measures the type, once a holder has returned it; the harness, citing the rule or refusal by which it sets the thing itself (`fixed-by-harness`) |
| reopen | `done`, `verified`, `dropped` | `open` | nothing the ruling, or what closed it, rested on has changed |

States are the store's `ItemState`; `held` is used while an owner's blocking request is out. The questions: `nextHolder`, `mayAsk(holder)`, `whyNotAsk`, `isGap`,
`openAt(node)`. A caller tells an entry and is told why it is refused; it cannot set a state. A refused entry stays in the history.
An entry told twice counts once, and a late one is put where it belongs: the state is that of the entries in order, however they arrived.

**Invariants** (the core's; no type can switch one off):

1. A repeat attaches. Nobody is asked again unless what the last answer rested on has changed.
2. It never goes back to a holder that returned it on the same grounds.
3. Only evidence closes it. A missing mention, words that are no longer there, a rewritten test and an accepted node are not evidence.
4. With no holder left it is a gap, named in the report with everyone who was asked.
5. Every entry stays, and whoever is asked sees the earlier answers.
6. A finding that is only `registered` is never handed off: it attaches, waits and is reported, at no cost.

**What an answer rested on** is what makes 1 and 2 hold. A ground is named by its word and which one it is (`card-line/dev-app-fields/…`), with its content id and who
changed it. One nobody had seen when the answer was given is learned, not changed; and a change the holder made itself is no new ground for asking it again.
An answer rests on what stood when its holder was asked: one that arrives after a change is stale, and the holder may be asked again. A judge that finds an
earlier answer wrong says so (`overturns`), and that holder may be asked again; only a judge may, and only of a role before its own in the type's list. Each check records the content ids of the texts it rested on, out of its type's list, and only those can
reopen the question. In run 17 the page's tester rewrote the test for each hand-off, and after two of the three it still expected the same words, since the card asked for them. Had the return rested on the *test's
text*, each rewrite would have allowed another round. It rests on the card's line; so nothing changes until the card does, and the card's holder is next.

**What the harness sets is nobody's to answer.** A finding it withdraws so stays withdrawn when it is said again or its card changes, since neither makes the request possible. A test that fails again opens it.

**What fails again is seen.** A ruling and a pass stand only until the measurement behind the finding fails again: then it is open, with nothing else changed. Whoever
answered is not asked again on the same grounds, so it goes to the next holder, and at the end it is a gap.

Termination follows. There are finitely many holders. A text (`card-line`, `kit-facts`) changes only when somebody changes it. A measurement (`observed-values`, `work`) can
differ at every pass, so while the texts are as they were it earns each holder one more look, not one for each change. Overturning goes only upwards through the list. No pass or
round count is needed.

### The types: data

The owner's direction is one data-driven workflow at any depth, on any kind of work ([section 1](iterative-workflow.md#1-what-the-owner-asked-for-and-what-todays-code-does)); a finding follows it: the same record at the root, a branch or a leaf.
One file each, `registry/findings/<type>.json` (`finding-type-1`), read strictly as `process-2` is. The values come from closed lists, each name one row of a C++ table
(as `moves.cpp` has a guard per name), because reading a verdict is code while choosing and ordering are not.

```json
{"schema": "finding-type-1", "name": "failing-test", "version": 1,
 "subject": "test-id", "raisedBy": ["gate", "author", "tests-author", "reviewer"],
 "restsOn": ["card-line", "kit-facts", "observed-values"],
 "holders": ["author", "referee", "tests-author", "contract-owner", "owner"],
 "closedBy": ["test-passed", "ruled-test-replaced"],
 "mayAmend": ["test", "card"], "shownAs": "finding/failing-test"}
```

`test-passed` counts for the same test id only; a rewritten test counts when a ruling put it there. `raiser-resolved` and `carried-resolved` are readings of the finding, named by its id: they say what decides it. `shownAs` is a prompt file.
Which type a raise has follows from `raisedBy` and `subject`: who said it, and what it marks. A file is refused when none of its evidence is about its subject, or when its
holders include no judge. A new type is a file, plus a table row only when it needs a new kind of raiser, subject or evidence. A process may shorten a type's
holders (no `arbitrator`, no owner inbox) and never reorder or extend them (not built: no process needs it yet). `contract-owner` resolves to **whoever may change the text at fault**, through `findingOwner`
and `fixOwner`, never to "the planner for the asker's card", which is the run 17 fault.

**One conformance suite** loads every file in `registry/findings/` and drives it through the same generated histories: each invariant, every holder returning, each closing
evidence missing or given by the wrong role, a changed and an unchanged ground, reopening, failing again, late and repeated entries, and several findings told in any order
(`test_findings`). A type file is covered by being there. The suite also runs on a type that exists only as text in the test, and `test_finding_replay` replays a run with it.

### The record

- A finding is an item on a `findings` layer of the run store, key `finding/<type>/<n>`. Each entry is an item that `repliesTo` it, with its evidence linked. State
  changes go through `setState`. All of this exists in Sub0Canvas.
- It is written with `putItem`, never `putLayer`: `putLayer` marks an item that is not offered again as done, which is closing by silence.
- The run store is the one record. The journal keeps jobs and decisions, which name finding ids; the engine already reads this store for reviews and rulings. An owner
  request stays a journal record and becomes how a hand-off reaches the owner, carrying the id.
- Raisers write to their own segment. Only the process that runs the stage (daemon, planner, validator) hands off, rules or closes. A raise that arrives late folds in as an *attach*.

### Where each definition lives

| Sub0Canvas, reused with no change | Sub0Squad |
|---|---|
| item, state, transition with actor and reason, links and backlinks, content ids, segments and merge, layer views | what a finding, holder, check, ruling and gap are; the core; the types; routing to nodes and roles; prompts |

By its yardstick a rule moves to Sub0Canvas when a second client needs it. The candidate is "which state changes are allowed" as a policy file beside `ClaimPolicy` and
`LinkPolicy`. Link receipts already detect a changed target, but our artefact revisions never change once written, so a receipt on one never goes stale; content ids are used instead.

## 4. Identity across rewording

On the 115 repeats above, `fingerprintOf` recognised **none**: models never repeat themselves word for word. A close Python copy of `sameMatter` recognised 26 and joined 8
statements to a wrong matter as well; matching on shared quoted names, 39 and 21. So text similarity cannot decide. In order:

1. **The id, by being shown.** Whoever raises or answers is shown the open findings on its subject, one line each with an id, and says `same as F12` or raises a new one. The
   run 22 plan reviewer already wrote "Re-emits prior F2".
2. **The subject's structural id**: `TestBlock::id` or the failing assertion's expected and actual values, a refusal's rule, path and match, a statement id, a
   journey id. A test that asks what nobody can do (`S0Q-MISUSE`) is known by what it asks for. The three worst matters (43 of the 115 repeats) are each about one test.
3. **`fingerprintOf`**, for a job that is run again.
4. **A quoted span and `sameMatter` only suggest** (`FindingRecord::possibly`): "possibly F12" is put to the next holder with the finding. Neither merges. A quoted line says where a fault is, not
   which: in run 23 it joined two pairs of different faults. A span counts when it is several words, stands once in the cards, and is not itself a quotation there.

Only a finding of the same type is the same one: other evidence closes another type's. A fault the plan review names and a gate later fails on is therefore two findings, not
linked yet. What a finding is *about* is fixed by the first raise that names a subject; a test that attaches later, such as one rewritten under the same title, closes nothing.
A statement that names two findings goes to the first, and the second keeps its marks. A finding's id is the key of the entry that first raised it, so it does not depend on arrival.

A merge is a `duplicates` link, undone by removing it. A missed merge costs one more question; a wrong one hides a fault, so doubt means a new finding.

## 5. What exists, and what becomes of it

| Today | Where | Becomes | Deleted |
|---|---|---|---|
| Node review findings, taken or settled | `review.cpp`, `loop_engine.cpp`, `reviewer.cpp` | type `review` | `review-settled.json`, the overturned and repeated lists, `ruled`/`settled` of `fx-full22` |
| Oscillation by fingerprint | `termination.cpp` | the rule stays, reading reopened findings | `PassRecord::raised` and `resolved` |
| Registered findings and enhancement rounds | `enhance.cpp`, `enhancer.cpp` | the `registered` disposition; a round is a hand-off | `Enhancement::registered`, `taken`, `latest`, `rolledBack`, `unlanded`; rebuilding the list from every pass's files |
| Idea register (designed, not built) | [iterative workflow, section 8](iterative-workflow.md#8-the-idea-register) | findings with disposition `registered`, seen as a layer view | a separate `ideas` layer |
| Craft and visual findings | `validator.cpp`, `enhancer.cpp` | type `visual`, closed by a later judged screenshot of the same state | `visual-findings.txt`, what `JudgedShots` holds, `issues/visual-*` |
| Plan review findings | `planner_review.cpp`, `plan_checks.cpp` | type `plan`; their ids and the reviewer's `PRIOR` answers are recorded already | `Overruled`, `nameFindings`, `stillOpen`, `priorOpen`; marking `issues` verified when a round does not repeat them |
| Module authors' disputes, brief edits | `plan_checks.cpp`, `brief_amend.cpp` | a return; an amendment | `disputesIn` as its own route. `amendTexts` and `amendByRuling` stay: they are how a ruling edits |
| Tests on trial and set aside | `referee.cpp`, `workflow_jobs.cpp` | type `failing-test`; setting aside is the gap | `gaps.json` scans, the `sentBack` pass sets, `Judgement::settles` |
| Worker concerns | `stance.cpp`, `orchestration_layer.cpp` | a raise, typed by what it names; `better-idea` is registered | the `concerns` layer, `concernsNaming` |
| Requests and planner answers | `loop_engine.cpp`, `workflow_jobs.cpp`, `daemon_governance.cpp` | a hand-off to the contract's owner, or to the owner by request | `proposal` requests, `settleRequests` |
| Tests sent back, `dispute.txt` | `workflow_jobs.cpp`, `daemon_workflow.cpp` | a hand-off; its text is the finding as shown | the `dispute` artefacts; `reviseTried` and `testsRewritten` in the moves, which ask `mayAsk` |
| Arbitration, contract changes | `review.cpp`, `architect.cpp` | rulings: record formats kept, linked as evidence | nothing |
| Rules on trial (gate disputes) | `refusal.cpp` | type `refusal`, held by the owner | `suspectRefusal`'s and `trialsOf`'s scans of earlier passes |
| Validation failures, judged checks | `validator.cpp` | types `system-test` and `journey` | `issues/val-r<n>`, the judged-journey sets |
| Quality scan | `qa.cpp` | registered findings | its own report form |
| Deficiencies | `review.cpp` | derived from open findings and the floor | `contract-unsettled` as a special case |
| Harness diagnostics | `harness_diagnostics.cpp` | type `harness`: one holder, outside the run. Still never shown to a model or allowed to change a verdict | its own grouping key |
| Requirement contests | requirements layer, not built | type `requirement` | that design's own contest mechanism |

Not findings: compiler `Diagnostic`s and `CompileFinding`s (raw evidence, made again each gate), `RecordFault`s, and provider or host failures, which `failure_class` already routes.

**Moves and findings.** Moves still choose what a *node* does next. Findings say who may be asked about a *matter*. `tests-disputed`, `tests-repeat` and `revise-tests` hold
only when `mayAsk(tests-author)` does, so the ladder skips a holder that has already returned the matter.

## 6. Phases

The order is that of the [stages](findings-desk.md#5-stages): phase 4 goes before phase 2. Each ends with its row of deletions in the same change, so there is never a second path for one type. None needs a model call. `fx-full22` is merged: its
rules (parent settles, `fixOwner`, what a judge settled is not taken again) become core behaviour or the `contract-owner` resolver, and its fixtures come across.

| Phase | Work | Proof |
|---|---|---|
| 1. Core and replay (**built**) | the core, the type files for `failing-test`, `review` and `plan`, the conformance suite, and `replay findings <workflow>`, which folds a finished run's record and prints matters, repeats, hand-offs and the first hand-off each invariant would have refused. **Live runs write and read nothing new** | golden logs from trimmed records of runs 17 to 22, and of runs 16 and 23 held out, with the hand grouping beside them; counts compared with section 1; on 17 and 20 the core refuses the second hand-off to the tester and names the card's owner |
| 2. Delegation | `failing-test`, concerns and requests go live, with ids shown to workers | scripted loops of the run 17, 18 and 20 matters; golden action logs, every changed line reviewed; resume after a crash mid hand-off |
| 3. Node review and enhancement | types `review` and the register | `fx-full22` fixtures; the 12.x loop scripts; replay of run 22 |
| 4. Plan review | type `plan`, over a run's rounds | planner fixtures; run 19's fault stays open through round 4 |
| 5. Validation and gate rules | `visual`, `system-test`, `journey`, `refusal`, `harness` | validator fixtures; the corpus replay |
| 6. Show and sweep | one portal view of a finding's history; the report's gaps from it; leftover words and layers removed | `check-record`; the portal tests; a search for each deleted name |

Phase 2 changes prompts, so it also needs paired model runs before it is called better; those are the owner's to allow.

### What phase 1 is made of

`findings.hpp` is the core and the types; `run_history.hpp` reads a finished run's record and journal into neutral events (`run-history-1`), the only part that knows
where a run keeps things; `finding_replay.hpp` turns each kind of event into entries through one table of adapters, and is where the holders of a type are resolved to
nodes, from the owners the history reader finds with the live rules (`findingOwner`, `fileOwner`, `fixOwner`). A new type is its file in `registry/findings/` and its prompt; the replay names
no type. A new kind of event is one adapter row. Phase 2 tells the same core from the live run, and
the replay stays as its check.

### What the replay of the six runs says

| Run | Repeats: hand (without visual) | Joined by the replay | Only suggested: rightly / wrongly | Hand-offs that came back: hand / replay | to a holder that had it before: hand / replay |
|---|---|---|---|---|---|
| 17 | 28 (22) | 12 | 2 / 0 | 8 / 8 | 4 / 4 |
| 18 | 17 (17) | 9 | 2 / 0 | 5 / 5 | 2 / 2 |
| 19 | 2 (2) | 0 | 1 / 0 | 0 / 0 | 0 / 0 |
| 20 | 26 (26) | 17 | 1 / 0 | 8 / 9 | 5 / 6 |
| 21 | 11 (11) | 1 | 2 / 0 | 1 / 1 | 0 / 0 |
| 22 | 31 (31) | 13 | 10 / 2 | 5 / 0 | 1 / 0 |
| All | 115 (109) | **52** | **18 / 2** | 27 / 23 | 12 / 12 |
| **16, held out** | 12 (12) | **2** | **5 / 2** | not counted by hand / 0 | not counted by hand / 0 |
| **23, held out** | (12) | **2** | **4 / 4** | not counted by hand / 2 | not counted by hand / 0 |
| **tennis-2**, plan review only | (45) | **0** | **23 / 3** | none | none |

- **Nothing is joined wrongly, and less is joined.** A shared quotation joined until 2026-12-29: 61 in-sample, 10 held out with 2 wrong, 5 in tennis-2. Both wrong ones were in the plan review of run 23, where
  two statements quote one acceptance line and find different faults in it. Now 52, 4 and 0 are joined, and none wrongly. Suggestions are right in 50 of 61 cases, and wrong too often to merge by: 6 of 15 held out.
- **52 of 109 (48 %) is in-sample.** The identity rules were written while looking at these six runs, so it says what the rules can reach, not what to expect. An earlier build found 65 with 1
  wrong; it also joined findings across types, which the core no longer does.
- **Held out: 4 of 24 (17 %) joined, and 9 more suggested.** The statements of runs 16 and 23 were grouped by hand after the rules were settled and before their replay was read, and the rules were not
  changed for them. The grouping is by the author of the rules, and hand-offs were not counted by hand, so this says nothing about routing.
- **Tennis-2 is what plan findings are without ids**: 45 repeats, none with anything structural in common. It ran before the reviewer was shown ids, so it cannot say how well ids join; the next recorded
  run can. Its grouping was made after an earlier build's replay had been read, so it is no blind count.
- **Those missed** are mostly rewordings with nothing structural in common; that is the direction doubt should fall, and what showing ids (phase 2) is for.
- **The mis-route totals hide errors that offset each other.** 12 against 12 is run 20 one over and run 22 one under; 27 against 23 is run 20 one over and run 22 five under. Within run 17 the
  equal 8 is made of different cases: the replay counts a referee that ruled on nothing, and leaves out the last send-back to the page's tester, after which nobody raised the matter although it shipped open.
  Run 22's five are not seen to come back because what came back was reworded. The hand count kept no list of its 27, so they cannot be matched one by one: read these columns as rough agreement, not as accuracy.
- **Closed on evidence: 19** (12 review, 7 failing-test). Five plan findings used to count as closed because the words they quoted were gone, and 50 of tennis-2; only the reviewer's answer closes one now, and
  these runs hold none, so all theirs stay open in the replay. A review finding closes when a later review finds its statement met, and for missing evidence only when that review cites a test.
  One that names no statement of the contract has nothing to close it: it stays open and is reported.
- **Requests closed by the harness: 21 of 27**, as counted by hand.
- **What the core would have refused:** 9 of the 37 hand-offs (3 in run 17, 1 in run 18, 5 in run 20). The second hand-off to the tester is refused in runs 17 and 20, and the owner of the card
  that asks for it is next: `dev-app-fields`, which run 17 never asked, and `test-app-shell`, whose card holds the line in run 20. This says what the rules refuse, not that the
  runs would then have passed.

## 7. Risks, and what to cut

- **It becomes a tracker that everything feeds.** Most of the 286 were minor. Invariant 6 keeps those free; the measure is hand-offs per accepted node, which must fall.
- **Models misuse ids.** An unknown id, or one on another subject, is a new finding. If showing them does not lower repeats, structural ids still cover the three worst matters.
- **A wrong return skips the right holder.** The next holder sees the return and may rule that it was wrong, which is new ground, so the first holder can be asked again.
- **More tokens per prompt.** Only findings on the subject are shown, one line each; full histories go to judges.
- **The engine reads a store other processes write.** The fold does not depend on order between writers, and the conformance suite checks that.
- **The harness is at fault** (run 18 and 20): no in-run holder can fix it. It must reach the `harness` type quickly, not after 16 passes: "no node may change this file" is
  known from the plan, so the resolver goes straight there.

Cut first, in order: the process's right to shorten holders (one list per type until a process needs otherwise), `sameMatter` suggestions, the `qa` type, and phase 6's
portal view. Left out: weights or confidence scores, a clock on hand-offs, matching across runs, and a model that decides whether two findings are the same.

## 8. Decided by the owner (2026-12-29)

1. **The word** is `holders`; "ladder" stays the engines'.
2. **The top.** An unresolved finding is reported. It reaches the owner's inbox only when it contradicts the request.
3. **Accepting with an open finding** is allowed; the finding is listed as a deficiency.
4. **Across runs.** Open findings do not carry over yet: they end with the run and its report.
