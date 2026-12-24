# Requirements layer: standing earned from evidence (2026-12-24)

Status: design, open (2026-12-24). Nothing built, run or called. Provisional decisions are marked; the owner may change any. Companions:
[harness resilience](harness-resilience-2026-12-24.md) (M1 refusals on trial, M5 the obligation register), [run fault classes](run-fault-classes-2026-12-24.md)
(K8, K9, K10), [canvas file-path audit](canvas-file-path-audit-2026-12-24.md) (one record, layers by kind of content),
[development evidence](../architecture/development-evidence.md) (fact, inference and unknown; "agent confidence never upgrades evidence").

Owner's question: where requirements and rules are set from failures and observed behaviour, should each item carry a weighting, validity or
correctness aspect, so a newly generated requirement can be contended, and once verified gains solidity through a validation record that can be
traced from the canvas through the requirements layer and its items? **Answer: yes, but as a standing earned from evidence, not a score.** One
layer holds every requirement, of the product and of the harness, each with an origin, a standing, links to its evidence, and a history of who
changed its standing and why. Only items with a fixed or accepted standing may block. Whether the product meets an item is a second, separate
question.

## 1. Why: the two runs

- **calc-haiku-full-1** (`--scope ambitious`): the request asks for "one static web page" with "two number inputs". The framer wrote R1 to R19.
  R10 to R19 are marked `(proposed)`. R9, "the page opens directly from disk with no server", is not marked and is in no word of the request. R6
  (`-0` detected) and the "no DOM access" half of R7 are inferences that are not marked either. Nothing reads the `(proposed)` marker: it is text
  in `frame-system.md`, and `obligationsOf` drops it. The design polish answered R9 with classic scripts. A plan review then made "classic
  scripts, no export" binding as `## Decisions (binding: ...)`, appended to `design-brief.md` by `planner_review.cpp` with no check. That
  contradicts the kit's module format, which is a fixed fact, and the card parse check refused every revision. The same decision block also
  "amends R2" from number inputs to text inputs, which overrides the request. **An invented requirement was enforced as fact, and a judge's
  decision overrode both the kit and the request.** K10 has since patched the symptoms: judges are shown the kit brief, and a finding whose
  revision is refused twice is overruled (`overruled` map). The cause is still there: a requirement has no origin or standing a reader can check.
- **calc-haiku-8**: R1 ("HTML, CSS and plain browser JavaScript") reached no module, card or check, so the page shipped unstyled. K8 added
  `obligationsOf` and `Covers:` so that each obligation has an owner. What is still missing is that each obligation has a check. Observables
  are numbered `o1...` by position in `validator.cpp`, acceptance statements `a1...` per card and root clauses `R<n>` (`rootClauseIds`). Brief
  obligations also use `R<n>`, a second namespace with the same spelling. Journeys `covers:` `o`-ids, and tests `covers:` `a`- or `R`-ids. So no
  reader can go from R1 to the check that proves it.

These are two halves of one gap. Requirements come from six sources, and every reader treats them as equally true. Each reader also keeps
its own numbering of them.

## 2. What exists, and is reused

| Piece | Where | Becomes |
|---|---|---|
| Store items with state `open, held, done, verified, dropped`, a `Transition` (actor, reason, stamp), tags, typed links, backlinks, anchors with derived `isOrphaned` | Sub0Canvas `store.hpp` | the item, its standing, its record and its expiry, with nothing new needed in the library |
| `obligationsOf`, `coveredIds`, `unownedObligations` | `design.cpp` | the parser of the framer's lines, now also reading origin and quote |
| `issues` layer of plan findings, already set `verified` when resolved | `planner_review.cpp` | stays the home of findings; a finding that asks for a rule makes a requirement `derived-from` it |
| `harness` diagnostics layer | `harness_diagnostics.cpp` | its reports that name a requirement id are linked `discusses` to the item: data, never a change of standing |
| `Refusal`, `RuleOnTrial`, the `uphold`/`retry` answer | `refusal.hpp`, `workflow_jobs.cpp` | how a harness rule is contested; the answers become that rule's record |
| Corpus replay (`tests/data/corpus/`, `refused.tsv`) | `test_kit` | the evidence a new refusing rule needs before it may refuse |
| Kit `facts`, `planBrief`, `judge` | `registry/kits/*/kit.json`, `facts.md` | kit-origin items, fixed for a run |
| Clarify answers, inbox resolutions | `clarify`, `daemon_governance` | owner-origin items |

## 3. The item

One item per requirement on a `requirements` layer of the run store, put with `putItem`. It is not put with `putLayer`, whose reconciliation
would mark items that are not offered as done. Key: `req/<scope>/<id>`, where scope is `product` or a node id, or `harness/<rule-id>`, or
`kit/<kit>/<fact>`. The id is stable and never reused. It replaces the `R`/`a`/`o`/root-clause numbering (section 7).

- **Origin** (in `data`): `request`, `owner`, `kit`, `design` (an inference by the framer, designer or planner), `review` (a finding or binding
  decision), `learned` (from a failed run: an interventions row, a trial). A model only claims an origin; **the harness checks it**. A
  `request` item must quote a span that occurs word for word in the request (`R2: ... [from: "two number inputs"]`). Without such a quote, the
  item is `design`. That is one substring test, with nothing judged. R9 of full-1 would have been `design` at birth.
- **Standing**, mapped onto the store's states so the library's transition record is the validation record:

| Standing | Store state | May block | Who moves it there, on what evidence |
|---|---|---|---|
| fixed | `verified`, tag `fixed` | yes | the harness at birth, for `request` (quote checked), `kit` (from kit data) and `owner` (an answer) |
| proposed | `open` | no: may be planned and built, never cited to refuse, bind or fail | the harness at birth, for `design`, `review` and `learned` |
| contested | `held` | no, while held; a fixed item stays binding while contested | a contest item linked `contests` with its evidence |
| accepted | `done` | yes | the owner; or the scope policy (provisional: `ambitious` accepts a proposed item that conflicts with no fixed one, recorded as the plan decision's); or a rule's corpus replay passing |
| verified | `verified` | yes | the run review (the owner or the independent reviewer, as every run is reviewed today); for a harness rule, an `uphold` |
| rejected, superseded | `dropped` (superseded: the new item `supersedes` it) | no | the owner; evidence against it (below); a conflict lost |

- **Two separate axes.** Standing answers "was it right to have this?" **Met** answers "does this product meet it?" Met is never stored on
  the item. It is derived per run from backlinks: `implements` (the module that owns it), `tests` (a test, journey or rubric line) and that
  check's result on an `evidence` or `test` layer item. A requirement can be met and rejected (built, but not wanted), or verified and unmet
  (wanted, but failing). The validator's one table shows both, per item: owned, checked, result, standing.
- **Weight.** No number is assigned by a model. The "weight" the owner asked about is the ordered standing, plus counts derived from the
  record: how many contests it survived, and for a rule how many refusals were upheld or overturned. That is the precision signal the checks
  registry of the 2026-12-22 review needs.
- **Traceable from the canvas.** The portal's overview already renders layers (`layered-doc-1`). An item shows its standing and origin, its
  `derived-from` source (a request span, a kit fact, a finding, an interventions row), every transition with its actor and reason (the event
  log), and its backlinks ("what implements this, what tests it, what contests it").

## 4. Rules of standing

1. **Only fixed, accepted or verified items block.** A gate refusal, a blocking plan finding, a binding decision or a validator failure must cite
   such an item. A citation of a proposed item is shown as advice and never refuses. This one rule would have stopped full-1's chain at the
   first plan review.
2. **A contest carries evidence, and the evidence decides who settles it.** A contest is a `CONCERN: wrong` that names the id, the pattern
   `disputes()` already reads, or a finding with category `contests`. Against a proposed or accepted item, a judge (plan decide, arbitrator)
   settles it, and evidence can settle it alone: a revision the harness refused twice for the item (K10's backstop, moved here), a witness
   that fails (M2), a fixed item it contradicts. Against a fixed item, only the owner settles it, through the existing inbox request
   (`uphold` / `amend`). During the run the fixed item stays binding. The decision that "amended R2" becomes a contest the owner sees, not
   text appended to the brief.
3. **Conflicts are found mechanically only where items are structured.** Examples: two items naming the same file owner, a kit fact's field
   (module format, delivery) and a decision about the same field, two `contradicts` links. Precedence: owner, then request, then kit, then
   verified, then accepted, then proposed. The loser is `superseded` with a link, never deleted. Two items of the same standing go to plan
   decide, and then to the owner. Prose conflicts outside those fields are left to reviewers, and the design does not claim to catch them.
4. **Carrying to the next run without becoming dogma** (no fixed counts, per the standing rule on structural guards):
   - an item learned in a run carries into the next run of the same product **as proposed**, with its record. It regains standing only through
     new evidence or the run review;
   - items verified by a run review carry as accepted, never fixed. A new request can contest them;
   - **expiry is structural**: an item anchored to code (a file or symbol) stops binding when Canvas reports it orphaned; a kit item is keyed
     by kit hash, so a changed kit supersedes it; a changed request supersedes the `request` items it no longer quotes;
   - **demotion**: a harness rule whose refusals were overturned since its last upheld refusal is put back to proposed (a hint, not a refusal)
     until the corpus or an `uphold` restores it. Idleness never demotes: a rule is not wrong for not firing.
5. **The harness moves standing, models do not.** A model's duties are three: quote the request span, name the ids it relies on (`covers:`,
   findings) and contest by id. Each is a copy-a-pattern task that a Haiku-class model already does in `covers:` lines and concerns.

## 5. Harness rules: the same layer, a longer life

Gate rules, plan checks, refusals, interventions rows and kit briefs are requirements the harness places on models. Each refusing rule id
(`supplied-uses`, `page-copy`, the plan checks once they return `Refusal`s) is a `harness/<rule>` item in every run that loads it. Its
cross-run record is a checked-in ledger, `registry/rules.json` (`rules-1`): id, origin row, fixture, standing, and upheld and overturned
counts by run, aggregated by `run_kpis.py` and committed by a person. Git is the record. A new rule is born proposed. It refuses only after
its corpus replay passes, which is the existing `test_kit` step, now recorded as its evidence. Trials (`RuleOnTrial`) read and write its
standing in place of scanning requests (`trialsOf`). The harness model's own diagnostics reports (`CONCERN: harness`) that name a rule are
linked to it. They are evidence for the operator's review and never change its standing, as the diagnostics design requires.

### Kit-origin items that do not fit a project (owner addition)

A kit's rules are fixed within a run, but a kit can be wrong for a project (row 214: the brief said the opposite of what the drive accepts), and
there is always scope for a kit to evolve. Hence two authorities:

- **Within a run** a `kit/...` item stays fixed. A contest against it is recorded with its evidence (the refused revisions, the
  witness, the diagnostics reports that name it) and becomes an inbox request to the owner. The owner's choices are: uphold (the kit stands,
  so the plan must fit it), accept a **limitation** (the run goes on with the item waived for this product, as a deficiency, per the
  dispositions of development evidence), or stop. No model and no judge changes a kit fact during a run, so a run's kit hash still
  describes what it ran on.
- **Across runs** a contest that the owner did not reject is a **kit change proposal**: an item `kit-proposal/<kit>/<n>` linked to the
  contested fact and to its evidence in each run. The run review decides whether to act on it. A change is made as a kit project under
  `kit/designer@1` (the kit-creation kit, [kit-designer.md](../architecture/kit-designer.md)), whose proof is the kit's fixtures plus the
  corpus replay of the recorded runs. It may also be made by hand, with the same proof. The new kit version supersedes the old fact, and
  the proposal is closed with a link to the commit. Where a project needs a variant rather than a change, the answer is a kit that extends
  another kit (backlog: "Kit evolution and extension").

## 6. The case against, weighed

- **Complexity.** It is a new layer with six standings and a precedence order. Against that: it replaces scattered mechanisms (section 7),
  and the store already has states, transitions and links. Risk: it grows into its own rulebook. Mitigation: no standing exists without
  a test that changes behaviour, and the precedence is one table.
- **Tokens.** A model sees a requirement as one line with a suffix, `R9 (proposed)`, about 3 tokens a line, about 60 for full-1's 19 lines.
  Judges get one sentence: "only lines without `(proposed)` bind; a finding against a fixed line goes to the owner", about 30 tokens a call.
  The framer's quotes cost about 8 output tokens a line, once per run. Rejected and superseded items leave the rendered brief, which saves
  tokens. Net: under 1 % of a planner job's prompt.
- **Haiku-class ability.** The model never reasons about standing. Quoting a span is easier than the paraphrase it writes today, and a model
  that cannot quote produces a `design` item. That fails safe: such an item cannot block.
- **The quote test is brittle.** A paraphrase loses `request` origin. That is the intended failure direction (a requirement loses blocking
  power, not gains it). A line that mixes request and inference must be split, and the framer is told so.
- **Over-formal for a calculator.** The cost is per item, not per project, and the failures it addresses ended the two runs above. Measure
  before going past phase 1.
- **Already patched.** K10 stops full-1's specific chain. It does so with three local rules (kit brief shown, refused twice overrules,
  framer marks proposals), and none of them generalises to the next source of invented requirements. Phase 1 replaces all three.

## 7. What it replaces and deletes

| Today | Becomes | Deleted |
|---|---|---|
| `## Errata` and `## Decisions (binding ...)` appended to `design-brief.md` (`planner_review.cpp`) | `review`-origin items: proposed, or accepted by plan decide when they conflict with no fixed item; the brief is rendered from the layer | both append blocks, `brief-as-left.md` rewrites |
| `(proposed)` text read by nothing | standing, set by the harness | the prompt's marking rule becomes the quote rule |
| `overrule` / `overruled` map (K10 backstop) | a contest settled by evidence (refused twice) | the map and its plumbing |
| `R`/`a`/root-clause/`o` numbering; `rootClauseIds`; positional `o<n>` in `validator.cpp` | one key per item; `covers:` names keys | the duplicate `R` namespace, positional numbering |
| `observableTable` and the Obligations table | one coverage view: owned, checked, result, standing | both tables |
| M5's "obligation register" (resilience study) | this layer, with the validity axis added | M5 as a separate design |
| Five coverage ratchets (`droppedCoverage`, `keepCoverage`, `rewrittenJourneys`, ...) | "an accepted item's check is never removed or weakened" on the layer | in phase 3, each in the change that moves it |
| `trialsOf` request scans | the rule item's standing and record | the scan |

## 8. Phased plan

| Phase | Step | Size | Measure |
|---|---|---|---|
| 0 | **Census over recorded runs, no harness change.** A model-free script (`validation/requirements_census.py`, reading the run store through the common reader once it lands, `design-brief.md` until then) classifies each brief line of calc-haiku-1 to 9 and full-1 by the quote test, and each Errata and Decision line by conflict with the kit's fixed fields and the request. | A day | Counts per run: lines, request-quoted, unmarked inferences, binding lines against fixed items. Expected for full-1: R6, R9 and half of R7 unmarked; both decisions against fixed items. If the census finds no such lines elsewhere, stop at phase 1 step 1. |
| 1 | Framer quotes; `obligationsOf` returns origin and standing; items are put on `requirements`; the rendered brief adds the suffix; rule 1 (only fixed or accepted block) in plan review, decide and the gate's citations. Errata and Decisions become items. K10's map goes. The kit choice says its source (section 9, item 10). | Days | Replay full-1's planner fixture: no binding decision against the kit; R9 advisory. Census figures go to `run_kpis.py`. |
| 2 | The met axis: `implements` and `tests` links from cards, journeys and tests; one coverage view; an unchecked fixed item is a harness finding at plan acceptance (a missing link, not text matching). Coverage links are claimed or evidenced; findings say `observed` or `read`; visual verdicts list the shots seen (section 9, items 2, 4, 6). | A week | calc-haiku-8 replay: R1 reported "owned, no check" before any build. |
| 3 | Harness rules: `registry/rules.json`, standing from the corpus and trials, demotion; kit proposals; the ratchets move; concerns that name an id become contests (section 9, items 3, 5). | One to two weeks | Overturned-refusal share per rule; the longest identical-refusal streak stays at 2 or under. |
| 4 | Cross-run carry for enhancement runs: verified items import as accepted, learned items as proposed; expiry by orphaned anchors. | Later | A second run on the same product neither re-litigates verified items nor inherits unverified ones as binding. |

## 9. Other claims the pipeline treats as equally true (owner follow-on)

A survey of claims that a role makes and another acts on. For each: who asserts it, what acts on it, whether source and standing would have
changed a recorded outcome, and where it belongs. The same test applies throughout: **weight only what has a source the harness can check and
a decision that would come out differently.** Weighting costs tokens and code, and a number nobody can check is invented precision. So no claim
below gets a model-assigned score. Review findings already carry a model's `value` 1 to 3 and `cost` S/M/L (`review.hpp`), and those stay
advisory inputs to the guard, not standing.

Ranked by expected gain in resolution and accuracy:

| # | Claim | Asserted by, acted on by | Would source and standing change an outcome? | Fit |
|---|---|---|---|---|
| 1 | **Brief errata, binding decisions, plan findings that bind** | plan reviewer and decide; every card author | Yes: calc-haiku-full-1 (sections 1, 4) | this layer, phase 1 |
| 2 | **Coverage credit**: `Covers:`, test `covers:`, journey `covers` | designer, tester, check writer; the acceptance floor, the observable table | Yes: calc-haiku-8 o8 "proved" by a rewritten journey (K9), R1 unchecked (K8). A credit is a claim until its check has run and been seen to assert the item: standing `claimed` / `evidenced` on the link | this layer, the "met" axis, phase 2 |
| 3 | **Refusals and gate verdicts** | gate rules, the harness; loop, ladder, blame | Yes: calc-haiku-4, nine identical refusals of a correct test (row 213) | this layer, `harness/<rule>` items, phase 3 (M1's record) |
| 4 | **Review and arbitration findings, referee rulings, check-judge rulings** | node reviewer, arbitrator, referee, check judge; send-backs, repairs, accept/fail | Partly. A finding that cites a proposed requirement must not refuse (rule 1, phase 1). Beyond that, the source that matters is the **evidence kind**: an observed value (drive, test output, witness) against a reading of code. Two cases: calc-8, the check judge ruled with no observed value (rows 180 to 182); calc-haiku-7 F6, a false major on an intentionally empty line. Tag each finding `observed` or `read`. A `read` finding that an observed passing check contradicts goes to the arbitrator, not straight to a send-back | the `review` layer of the canvas audit, with an evidence-kind field; phase 2 |
| 5 | **Worker concerns and disputes** | any worker; routed to the owner of what they name | Yes, routing more than weight: rows 209 and 210, and `concernOwner` routes to the first file mentioned (fault classes, section 5, item 7). A concern naming a requirement or rule id becomes a contest (rule 2). Other concerns stay unweighted: raising one should stay cheap | this layer for id-naming concerns; the rest unchanged |
| 6 | **Visual review verdicts** | multimodal reviewer; validator pass or fail | Yes, as evidence completeness, not weight: calc-haiku-9, 4 of 15 shots reviewed (K12); calc-haiku-7, a cut-off reply passed (K7). A verdict records which shots it saw; a rubric line verdict counts as met only for shots seen | `evidence` layer; the K7/K12 fixes already do most of it |
| 7 | **Diagnostics reports** | the harness model, Haiku-class, as agent | Only as triage: calc-haiku-6 gave 28 reports, nearly all about three faults. The useful weight is **recurrence across calls and runs**, which `run_kpis.py` already groups. Linked `discusses` to the item they name; never standing, as their design requires | `harness` layer as built; link only |
| 8 | **Mends and repair guidance** | the mends table, the daemon from owner answers; the worker card | Low. A mend is code with a fixture (its standing is its test). Guidance from an owner answer is already owner origin. A mend's record (fired, then the pass accepted or not) is worth showing; no new standing | `registry/mends.json` evidence counts in `run_kpis.py`; later |
| 9 | **Plan estimates and sizing** (about 350 tokens plus 30 a test; `divideAt`) | the harness's formula; division | Not by weight: a wrong estimate is corrected by measuring (the engine's `/tokenize`, already used for views), not by trusting it more or less | stays unweighted; measure instead |
| 10 | **Kit selection** (`kitOfDesign`, `requestWords`) | triage from words; the whole run | Rarely, but costly when wrong. The choice should say its source (named in the request, inferred from words, or the default) so the owner or the framer can contest an inferred one before planning | one `kit` origin field on the run's kit choice, reported; phase 1, small |
| 11 | **Engine and model capability and health** | the ladder, the ledger; who gets which rung | Already evidence-based: typed infrastructure faults, voided attempts, the ledger's cut-offs and refusals. A cut-off read as an engine outage was a misclassification (K7), not a missing weight | stays as is |
| 12 | **Accepted records and context views** | the run record; every later reader | No. Accepted work is the result of evidence (the gate) and is already the one truth. Its weakness is two other copies that disagree (canvas audit), which needs one record, not a weight | the canvas audit's plan |

Folded into the phases: items 1 and 10 in phase 1; items 2, 4 and 6 in phase 2 (evidence kind and seen-evidence on findings, claimed or
evidenced coverage links); items 3 and 5 in phase 3; item 8 when the ledger exists. Items 7, 9, 11 and 12 add nothing here.

## 10. Decisions (provisional, as recommended)

1. Standing is earned from evidence and moved only by the harness, the owner or the run review; no model-assigned score.
2. Request origin is proved by a verbatim quote; anything else starts proposed.
3. Only fixed, accepted or verified items may block.
4. Kit facts are fixed for a run; contesting them across runs goes through kit change proposals and `kit/designer@1`.
5. Met and standing are kept apart; met is derived per run and never stored on the item.
