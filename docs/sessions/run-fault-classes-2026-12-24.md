# Run faults as classes: collation, sweep and fixes (2026-12-24)

Status: done for this pass (2026-12-24). Branches `fix/run-classes`, then `fix/run-classes-2` for calc-haiku-8 (section 6) and `fix/run-classes-3` for calc-haiku-full-1 (sections 7 and 8), `-4` (section 9), `-5` (section 10) and `-6` (section 11). It follows the [resilience study](harness-resilience-2026-12-24.md) and the
[canvas file-path audit](https://github.com/CraigHutchinson/Sub0Squad/blob/76613b35/docs/sessions/canvas-file-path-audit-2026-12-24.md), and covers the faults that the real runs `calc-14` to `calc-21` and `calc-haiku-1` to
`calc-haiku-7` showed (under `out/proving/e2e/`), the [interventions](../proving/interventions.md) rows 175 to 231 and the harness-diagnostics reports
of `calc-haiku-6` (28) and `calc-haiku-7` (7). Each fault had been patched where it appeared. This pass asks what class each belongs to, sweeps the
harness (prompts, kit briefs, gates, the drive, bridges, the validator, the planner) for other live instances, and fixes the class, one mechanism per
class where possible. The sweeps were done by read-only subagents, one per class; every lead used here was checked in the code before it was acted on.

## 1. Collation: fault, evidence, class

| # | Fault | Evidence | Class |
|---|---|---|---|
| 1 | A test imported `serveStatic` from `serve.mjs`, which exports only `startServer`; a test called the fake DOM's `add('input-a')` | calc-haiku-1 (row 204), calc-20 (row 201), row 219 | **K1** a supplied interface described in prose, not read from its code |
| 2 | "the one-file page cannot load paths" was read as "paste the modules into index.html" | calc-haiku-5, eleven attempts (row 214) | **K2** one fact, two texts (here: the brief against the plan brief and the plan check) |
| 3 | The Claude bridge dropped the screenshots of a visual review | calc-haiku-2 (row 206) | **K5** a silent drop at a boundary |
| 4 | The checker misread the check file; repairs narrowed seven journeys to two | calc-haiku-3 (rows 207, 208) | **K3** a format the prompt states one way and the reader reads another |
| 5 | A new guard read `app-page.js` in a comment as `page.js` | calc-haiku-4 (rows 213, 218) | **K4** a detector that guesses from raw text |
| 6 | Design brief file layout against kit layout; `Source file: src/app-page.js` against the kit brief; `Dev deps` against the dependency rule; two items owning `index.html` | calc-haiku-6, planning failed twice; 25 of 28 reports (rows 229, 230) | **K2** |
| 7 | Review findings and plan-check lines sent to roles that could not act | calc-haiku-3 (row 209); calc-haiku-6 reports 15, 17, 19, 28 | **K6** the one who sees it cannot act |
| 8 | "scaffold listed but not shown"; a reviewer not shown the helper it must judge | calc-haiku-6 reports 4 and 25 (left unfixed until now) | **K6** the one who must judge never sees it |
| 9 | A plan accepted that no program could satisfy: inline the modules, while the drive refuses a page that does not load them | calc-haiku-5 `plan.json`, `nodes/dev-app-page/pass-1` to `-11` | **K2** (its cause), with K4 (the drive's check) |
| 10 | A review job that failed (three replies past the 2,500-token cap, bridge HTTP 502 `engine_unavailable`, exit 2) counted as a clean review: the item was accepted unreviewed, no deficiency | calc-haiku-7 `bridge/calls.jsonl` lines 21 to 23, `nodes/test-app-page/pass-1/failure.json`, `src/loop_engine.cpp` | **K7** a check that judged nothing is counted as a pass; a cut-off misreported as an engine fault (K5) |
| 11 | A bare `{selector, text}` object for `domTextContains` crashed the whole drive | calc-haiku-7 reports 5, 6, 7 | **K3** |
| 12 | `"abc"` and `"1e400"` typed into a number input left it empty; the journey "proved" observable o6 without reaching the page | calc-haiku-7 `product/project-checks.json`, independent review F2 | **K3** (the drive ignored what the step did) |
| 13 | The test audit was not told how a test reads DOM text or whether `page.type` replaces a value | calc-haiku-7 reports 2, 3 | **K6** (the validator was not given the supplied signatures workers get) |
| 14 | The designer's polish step talked about canvas sizing, cameras and render loops to a calculator | calc-haiku-7 report 1 | **K2** (kit-specific text given to every project) |
| 15 | `domTextContains` is a substring test: `"10"` passes a check for `"0"`; the plan added unrequested styling at scope `asked`; a false major on an intentionally empty result line; one repair line counts 5 tests where others count 62 | calc-haiku-7 review F3, F5, F6 | listed (section 4) |

## 2. The classes, their sweep, and what was fixed

Each class says whether it needs a **central responsibility** (one module that owns the concern) or a local fix, and what was built.

### K7. A check that judged nothing is counted as a pass

**Sweep** (every judge: node reviewer, arbitrator, referee, repair reviewer, check judge, test audit, visual review, plan review, plan polish, design
polish, gate). Confirmed: the node review (`loop_engine.cpp`: only `lost` was retried, only `succeeded` read, so a `failed` job left the default
`accept`; the `unreviewed` deficiency was given only when `acceptance.reviewer` is `not-author`, which `full-polish` does not set), and the visual review
(`validator.cpp`: a reply with no `VISUAL_VERDICT` line, or cut off, passed; any `fail` in the verdict line failed, so `pass (nothing would fail)` failed).
The bridge (`claude_cli.py`) reported the command line's "response exceeded the N output token maximum" error as `engine_unavailable`, HTTP 502, so a
cut-off read as an engine outage. Already right: plan review (held after an unjudged round), plan polish and design polish (keep the earlier text),
arbitrator (the reviewer's finding stands, or the item fails), the gate (no verdict is a fault), the test audit (exit 2).

**Fixed.** A failed review is asked once more; a second failure accepts the node with `unreviewed`, whatever the process's `acceptance.reviewer`
(`FloorInput::reviewFailed`). The visual review is read by one function (`readVisualReview`): a reply with no verdict or cut off judged nothing and
is reported `NOT REVIEWED`; the verdict is its first word. The bridge returns a cut-off as `finish_reason: length` with its usage charged.
**Design:** a local fix per judge; the shared rule is the floor's (a review asked for and not had is a deficiency). A single "judgement" type for every
judge was weighed and not built: the judges' outcomes differ (hold, keep, retry, fail), and the remaining gaps are small (section 4).

### K3. The check file's shape is stated by the prompt and read by the drive, separately

**Sweep.** The drive (`runner_node.cpp`) read `project-checks.json` with `try { JSON.parse } catch {}` (an unreadable file was "no checks"), iterated
each list field with `for ... of` (a bare object crashed the drive; a string was read letter by letter), ignored unknown `expect` fields (`mustContain`
passed with nothing checked), ignored a number field given as a string (`"maxErrors":"0"`), and a `type` step on a missing element or into a field that
would not hold the text did nothing. One journey's exception ended the drive. Other formats (plan reply, designer lines, concerns, repair review) have
smaller silent paths; listed in section 4.

**Fixed, one mechanism.** The drive owns the shape: `journeyExpectFields()` (`runner.hpp`) is the one statement of the `expect` fields and their shapes;
it is written into the drive, which reads each journey by it: a list given as one value is a list of one, any other field or shape fails its journey by
name, an unreadable file or one with no `journeys` list fails, a journey that throws fails alone, and a `type` whose field did not take the text fails.
`test_runner_node` holds the prompt partial (`validator/journey-steps.md`) to exactly those fields, so the two cannot drift again.

### K2. One fact, two texts

**Sweep.** Confirmed and live: the web kit's plan brief and the plan check's message still said "when the request asks for a single file, that one item
writes all of index.html with its CSS and script embedded, and it loads no module", the opposite of the brief row 214 corrected, and the drive refuses
such a page: calc-haiku-5's unsatisfiable plan was this text. The per-module card author was told both the harness's `Dev deps` list and, in its system
prompt, to list "every module it imports or calls", while the harness replaces whatever it writes; the module index and the card named the entry's file
differently when the entry has functions. The designer's polish step and the web brief's "runtime invariants" were game- and canvas-specific text given
to every project.

**Fixed, by removing text.** The plan brief and the plan check say the page loads its modules and the harness builds the one-file copy (one statement,
the brief's; `test_kit` refuses the contrary wording in any kit text). The module card prompt no longer states a dependency rule: the lists given are
the design's, and the card says that where another text differs, the harness's ids, files and deps hold. The entry's file is stated once (`fileOf`).
The polish step and the brief's invariants apply to a page that draws.
**Per-path plan brief (built 2026-12-25, [kit-modularity-plan](kit-modularity-plan-2026-12-24.md) phase 3).** The kit plan briefs served two planner
paths. A kit now says apart what a plan must supply (`planBrief`, told to both) and which items it has and what they wait for (`planItems`, told
only to a planner that decides them, by `describeKit`): the per-module path, where the harness derives files and deps, no longer reads a second
statement of them.

### K6. The one who must judge never sees it; the one who sees it cannot act

**Sweep.** `suppliedView` (what each supplied file provides, read from its code) went only to workers (signatures) and the planner (names). The plan
reviewer, plan decide and polish saw supplied files by name only; the test audit, check judge, validator repair and repair reviewer saw nothing of
them. In the per-module planner a plan-check line went to every author whose item or file it named, so "item A does not depend on item B" reached B's
author, who could not change A's deps.

**Fixed, one mechanism each.** Every role that writes, repairs or judges a test that calls the supplied files is shown the same signatures a worker is
(`existingSection` for the plan review, decide and polish; the validator's audit, check judge and repair; the repair reviewer). A plan-check line goes to
the owner of the item it is about (`planCheckSubject`: every check names its subject first), and only when it names none to everyone it names.

### K1. A supplied interface described in prose

**Sweep.** No mismatch left in kit briefs, prompts or C++ literals: every named helper method exists with the stated shape. Hand-written method lists
remain in the web briefs (`openPage`, `createDom`) and the test-audit prompt (`page.tap`, `page.touchDrag`, `page.pixels`). They are now beside the derived
signatures in every role that reads them (K6), and `checkKitTexts` (`test_kit`) already refuses a kit text that calls what the kit's files do not define.
Nothing further built.

### K4. Detectors that guess from raw text

**Sweep.** Still regular expressions over model-written code, with a refusing or routing effect, and outside the corpus replay: the drive's dead-module
check (`findDeadModules` in the drive: a commented import counts as reached, a name used only as `x.draw` makes a module dead), `checkWebScaffoldImports`
and the stub guard (`plan_checks.cpp`), `testImportWaits` and `waitForNamedModules` (waits), `mendPlan` (files from a regex over contract prose),
`importsOf` (`stubs.cpp`), the referee's test locator, and gate-text scanners (`verdict.cpp`, `fork.cpp`).
**Design (recorded, not built; too large for this pass, and partial patches would have to be undone):** one C++ owner of what a source file declares,
imports, exports, uses and loads, from the syntax tree (`code_names.hpp` already gives uses and declarations; add imports, exports and HTML script
sources). Every check above reads it; the drive's reachability is computed in C++ before the drive and the drive reports it, instead of re-parsing in
JavaScript. Replaces: four import regexes in `plan_checks.cpp`, `importsOf`, `testImportWaits`'s regex, and `findDeadModules`. Case against: the drive
then depends on the C++ reader seeing what Node resolves (query strings, origin paths; row 130); the reader must be tested on the corpus first. Each
refusing rule moved to it joins `checkCorpus`.

### K5. Silent drops at boundaries

**Sweep.** Besides the cut-off (K7): `engine.cpp` takes a 200 reply with no `choices`, or a stream that ends without `finish_reason`, as an ordinary
stop with empty text; `encodeImageDataUri` drops an unreadable or large screenshot without a note; the qwen bridge forwards a fixed list of fields and
drops the rest; `squad_adapter.py` drops file blocks for paths not asked for, and failed EDIT hunks, naming only what is missing; many store writes
ignore their result (`(void)putItem`). **Design (recorded):** the resilience study's M3 (one schema per format, a reader that refuses what it cannot
map). The empty-reply case is the one most likely to change a verdict and is listed first in section 4.

## 3. The self-diagnostics prompt, for a small model

The harness check (`registry/prompts/stance/harness-diagnostics.md`) is answered by whatever model is the agent, so it has to work for a Haiku-class
model. The record: calc-haiku-6 gave 28 reports in 28 groups, nearly all about three faults, because each call named its subject in its own words;
calc-haiku-7 gave 7 and missed the worst fault, a review that never happened, which no role was placed to see.

- **Wording.** The subject is now "one name, spelt as this prompt spells it: a file path, an item id or a heading", with one worked line and "the one
  that cost you most first". A small model copies a pattern better than it follows a description, and a name the harness wrote is what
  `harness-diagnostics.md` meets reports by (row 231). Kept short (about 230 tokens); the four categories are unchanged.
- **What no role can see** needs a signal of the harness's own, not a model's report: a job that failed and was taken for a pass (K7), a part dropped
  at a bridge (K5), a reply cut off (now `finish_reason: length` from the Claude bridge too, so `ModelCalls` publishes its `cut-off` report for it), a
  refusal repeated. The first two now leave a deficiency or a `NOT REVIEWED` line in the report; publishing them on the `harness` layer as well is the
  next step, so `harness-diagnostics.md` lists them beside the models' reports.

## 4. The candidates the owner named, checked

- **Several readers parsing the run's on-disk layout:** confirmed by the canvas audit (Python and `enhance.cpp` re-implement `accepted.files` and
  `.bodies/`); its common read interface is the design. Not part of these run faults; not built here.
- **Facts stated twice in prompts and briefs:** K2. Fixed where live, and the plan brief is per path.
- **More than one hand-written scanner of source text:** K4. Recorded design above.
- **Refusing rules each recording their own evidence:** `refusal.hpp` already gives the gate's static rules one record (row 216); the plan checks still
  return strings, and K6's `planCheckSubject` reads their subject from the text. The next step is plan checks returning `Refusal`s with a subject field,
  which would replace that parse.
- **Two compilers' build and verify steps:** not touched by these faults; not examined.

## 5. Left, ranked

1. `engine.cpp`: a 200 reply with no choices, or a stream with no `finish_reason`, is a success with empty text (K5).
2. `domTextContains` with a selector is a substring test (`"10"` passes `"0"`); an exact match for the element form would be stricter, and may fail
   checks written as prefixes. Weigh with the check judge's record.
3. `mustHide` passes when its selector matches nothing (K7 in the drive); the journey's `held` line now says so, and that alone shows no observable.
4. The visual review's `NOT REVIEWED` is reported but does not count as unresolved.
5. The check judge's failed call is logged to stderr only; the referee's failed job leaves no trace.
6. `Plan::read`, the designer's section reader and the repair-review proposal ignore unknown keys (K3).
7. Enhancement's `concernOwner` routes a concern to the first plan file it mentions (K6).
8. Scope `asked`: the plan added styling and messages nobody asked for (calc-haiku-7 F5); a scope fault of the plan, not a harness class.

## 6. calc-haiku-8: three more classes (branch `fix/run-classes-2`)

calc-haiku-8 succeeded end to end and failed the clean-run bar on independent review. Each fault was checked in the run's files (`sandbox/` and the
model calls), classed, and swept by two read-only subagents; every lead used was checked in the code.

| Fault | Evidence | Class | Rows |
|---|---|---|---|
| F1: the page has no CSS, no viewport meta and unlabelled inputs | `design-brief.md` R1 ("HTML, CSS and plain browser JavaScript"); `plan.json` `dev-app-page`: context "markup, styling and the click wiring", contract and acceptance silent on styling; no observable traces R1; `visualRubric` asks visibility only | K8. A brief obligation that is not an observable has no owner and no check | 242 |
| F2: o8 "proved" by a check of the opposite | `project-checks.json` `load-controls` (covers o8) now types 6 and 3 and clicks plus; the judge did it (`j-000019` call 2); `validation-report.md` o8 proved | K9. A status read from a label, while a corrector may change what the labelled check checks | 240 |
| F3: two roles not shown the supplied files | plan reviewer (`j-000002` call 3): `package.json` listed, contents not shown; card author (call 11): not told `tests/helpers/browser.mjs` is supplied | K6, not yet reaching every role | 239 |
| o1 to o7 "not exercised" | the table read the drive only; the node tests passed | K9's reporting side | 241 |

**K8. Obligations without an owner.** The framer numbers the request's obligations (`R1`, ...) and the designer was told to cover them, but nothing read
them: no id list, no module field, no check (the sweep found `DesignModule::covers` parsed and used nowhere). The fix is one owner of the trace,
`obligationsOf` in `design.cpp`, read by four consumers: the designer's root check (each obligation named by a `Covers:` line, asked once), the
projection (a leaf carries its divided ancestors' obligations), the card request (`# Obligations it meets`), and the validator (an Obligations table
and the visual review's input). **Case against:** a `Covers:` line is the model's own claim; it gives an obligation an owner and a place in a card, not
proof that the card's acceptance checks it. **Left:** a coded check that the owner's developer card has an acceptance line for each obligation it
carries would need the card text matched to the obligation, which is judgment; the plan reviewer is the place. The brief's `R` ids and `plan.acceptance`
root clauses (`rootClauseIds`) are two namespaces both written `R<n>`; the per-module path writes no root clauses, so they do not meet today, but a
later merge should rename one. A viewport fault is not visible in a desktop screenshot; a phone-size drive frame would make it so.

**K9. Status from a label.** `observableTable` marks an observable proved from the journey's `covers` and a PASS; the coverage ratchet compares only
`covers` and journey ids, and `checkCount` counts key names, so replacing a journey's steps passed both guards. The fix keeps the label honest instead
of reading the assertion: a journey's actions are fixed once written (`rewrittenJourneys`, in `applyRepairReply`, which the check judge and the repair
share), so a correction can make a check right but not make it check another state. The cause of the first failure, `mustShow` on an empty element,
is fixed in the drive. **Sweep, not fixed:** the acceptance floor credits a passing test whose comment says `covers: <id>` whatever its body asserts
(`verdict.cpp` `addEvidence`, `review.cpp` `floorOf`); an `intent: guard` needs only a free-text reason and is exempt from failing first; `sys-*`
tests the audit writes replace the old ones with no comparison. Each is the same class; the guard on a test that weakens after it earned credit would
be the test's own `checkCount` at acceptance against its count when credited.

**K6, continued.** `suppliedView` is the one owner; the two roles it had not reached now read it. A data file that cannot carry an opening comment
(`package.json`) is shown whole when small, so the view answers what a reader asks of it.

## 7. calc-haiku-full-1: the full levers (branch `fix/run-classes-3`)

`--process full-polish --scope ambitious`, diagnostics on, build e6de2939: "planner failed twice", no items. Checked in `sandbox/` and the planner
job's 68 calls; one read-only sweep of retry loops and of binding judge output.

**Chain.** The vision and the framer added "opens directly from disk with no server" as obligation R9, unmarked. The design polish, which was not shown
the kit, answered it with classic scripts. The first plan review then found the ES-module cards and the classic-script page inconsistent and demanded
"classic scripts, no export"; the plan decision made it binding in the brief. The card parse check requires a stub to export what the tests import, so
every revision was refused twice for that reason, every round, for six modules; the review never saw a changed plan and held it.

**K10. A judge's rule against the harness's fixed facts.** The kit brief states the module format and delivery; four judges that bind others were not
shown it. Fix: shown to the design polish, plan review, decision and polish, each told it is fixed; the web kit says its one-file copy opens from disk,
so "opens from disk" needs no other format; the framer marks unrequested requirements `(proposed)`. Backstop, not by matching words: a finding whose
revision the harness refused twice for one reason, where the cards stood before, is overruled. **Case against:** a finding that is right and badly met
by its author is overruled too; it is recorded in `plan-review.json` with the refusal, and the gates still judge the work. **Swept, not fixed:**
brief errata and binding decisions are appended to the brief unchecked; the architect's arbitrate, revise and answer modes and the node reviewer are not
shown the kit brief.

**K11. A refusal repeated.** One owner, `ModelCalls::refused`, counted across rounds and returned. **Swept, not fixed:** the section workers of the fork
executor and `llm_agent` detect identical replies but write refusals directly and do not stop on a repeat; the validator's repair has no refusal count.

**Scope.** History, keys, storage and recall are relevant to a calculator; sound and vibration are not. The ambitious prompt now asks for relevance.

**Diagnostics.** The per-file split of one fault is merged by name; reports about one fault under different names (a heading, a rule) still need the
cross-group index.

## 8. calc-haiku-9: a clean run, reviewed (same branch)

`--scope asked`, build fe31d2b4: passes the clean-run bar. The independent review and the 12 diagnostics reports, classed:

**K12. A check that judged less than it claims** (as K-classes before). The visual review was given four of fifteen shots by a fixed cap; now all.
The module-test column read "no test ran" beside 74 passing tests: node's TAP names a file only for a failure. One owner fixes every reader: the node
runner's second reporter gives each test point's file and `parseTap` uses it. **Swept:** `testFileReading` was the only reader that grouped by file;
`verdict.cpp`'s own-tests count (`owns`) counted every passing test of any file as the node's own, and its baseline match fell back to names alone: both
now get the file. **Tests that do not use the real writer:** the column's test built results by hand; it now reads TAP as node writes it.
`test_judge`'s `suiteOf` writes a location for passing tests, which the runner now supplies by another route, so its assumption holds; left.

**Diagnostics reports.** 1 (brief names `arith.js`, the harness `src/app-arith.js`; the card followed the harness), 3, 5, 6 (the page module's
files at card time lacked `main.js` and `styles.css`, which the brief named; the polish added them later, so the report read as open: each report now
names its call) and 2 (a check says "the built page" where the harness builds the one-file copy) are the brief naming files and steps the harness owns.
**Not fixed, recorded:** deriving a module's files from the brief's file list before cards are written would remove 3, 5 and 6 at the source.
4 and 7 (cards said tests use `startServer` from `serve.mjs`; the supplied note says tests do not) were caught by the reviewer and the tester;
the card author is told what the kit supplies since `fix/run-classes-2`. 8 (a review cut off at 2500 tokens) stands; 9 (the same review refusal
twice) now stops at the second (K11); 10 (a shot not attached) is K12.

**Minor.** A repair line counted only the validation checks as "total tests"; it names both runs.

## 9. calc-haiku-10 and calc-haiku-full-2 (branch `fix/run-classes-4`)

**Why calc-haiku-10 failed.** The product was sound. The visual review of round 1 failed it with two `major` findings that say in their own words there is
no defect, one because it took `drive.png` (the page after the whole drive) for the first state. The repair engineer had no way to say so. Rounds 2 and 3
and the final review passed, but round 1's count was never cleared. Then the subscription's 5-hour limit ended the calls of the retry.

**K13. A spent limit taken for an engine that is down, and a lost call for a judgement.** Interventions 251. The sweep found a dozen places where a role
goes on without a call it lost; they are not patched one by one, because a role's code cannot be trusted to notice: the job itself is bound. **Case
against:** a job stopped late throws away its own conclusions, but its replies are kept and given again. **Not fixed:** the run waits for `project resume`;
the reset time in the message is not read. A call lost for another reason (a timeout) is still each role's to handle: the visual review then says
`NOT REVIEWED`, the plan decision and polishes are skipped.

**K14. A role that cannot say "nothing to do" or "the finding is wrong".** Interventions 252 to 254. The rule: what was run is a fact; what a model judged
can be disputed once, with a reason, to the judge that said it, whose second verdict stands. **Swept, already able:** workers (`CONCERN: wrong` naming a
review finding goes to the arbitrator), arbitration, the check judge, the design polish, contract requests. **Swept, not fixed:** the rewritten card
(rearchitect) has no form for keeping it; a worker cannot dispute a failed gate by finding; a designer division has no "do not divide".

**K15. Names the harness owns, given by an author.** Intervention 255: a prompt rule had not held, so the names are now set by code.

**The other reports.** 1, 8, 9: K14. 2, 3, 6: K15. 11 (the visual review's prompt named a Design Vision it was not given): the prompt says "where the
project has them". 4 and 10 (errata are appended while the line they correct stays) and 5 (`openPage()`'s signature: a card author is shown the index of
the supplied files, not their signatures) and 7 (a finding about a `src` the contract does not have; a revision can now dispute it) stand.

## 10. calc-haiku-full-3 and calc-haiku-11 (branch `fix/run-classes-5`)

**Why calc-haiku-full-3 failed.** Not the rule, and not the model. The division ran past the reply limit (17,477 and 22,416 tokens against 16,000). The
`claude` command line then continues the reply itself, up to three turns, and its `result` holds the last turn only; the bridge returned that as the whole
reply, `finish_reason: stop`. The designer got a division without its first eight modules, refused it for needing them (rightly), and showed the model the
half it had received with "send all of it again, changing only what the refusal names". The model did that, twice. Checked with the real command line
against a stand-in API on loopback (no model): two turns, `result` the second. `bridge/calls.jsonl` shows 40 continued calls in ten
other runs (`turns` above 1), reviews among them; each lost whatever its earlier turns had written (none of it, where they only reasoned).

| Class | What it is here | Fix | Rows |
|---|---|---|---|
| K5, K7 | Half a reply taken for all of it | The bridge joins every turn. A completion with no finish reason is an error, asked again of a hosted engine (section 5, item 1). A review, vision, brief or division cut at its limit is not taken as whole (`wholeReply`). A repeated request no longer leaves a blank message, which the command line refuses (three lost calls in calc-haiku-11). | 259, 260 |
| **K16** | A reply limit that is a role's guess of its answer's length, while a reasoning model spends the same limit on both | One owner, `replyBudget` (engine.hpp), was the planner's; the reviewer (2,500), visual review (2,048), architect (4,500) and designer (12,000) now use it, and their figure is a least. The two "cut-off: reviewer" reports were 10,000 tokens each, in four turns, for no review. | 261 |
| **K17** | A refusal that names one fault of several, with one retry to answer it | The division, the module cards and the node review name every fault of a kind at once; an unknown module is refused with the list of the modules there are. | 262 |
| K10 | A role that is not told what the kit fixes decides it | `kitBriefSection` is the one text, with the rule that it holds; every design role gets it from one place (`kitFacts`), the plan's judges and the check judge too. Three prompt sentences that restated the rule are gone. Before the brief names a kit it is the one the request suggests, and says so. | 263 |
| K6 | A card author given the supplied files' names, not their signatures | The view the workers have. The fake DOM's `add` says what it returns and how an event is sent. | 264 |
| **K18** | A check no product can pass | `type` sets a value by script; Chrome refuses `1e999` in a number input that way, but a person can type it. The drive now presses the keys before it fails the step. | 265 |
| K14 | A dispute that waits | dev-app-arithmetic's code was right at attempt 1; the test's helper asserted a literal. Its author said so, with the line, at attempt 2, but the ladder's "think first" came before "tests disputed", so attempt 3 said it again. A disputed test now goes to its owner first. Three attempts, not four. | 266 |

**Case against.** K5: the joined text can hold a seam where the model restarted a line; the readers and gates see that, and the alternative lost the reply.
K16: a runaway reply may now fill the window, or 48,000 tokens under a run cap; only the call's timeout stops it sooner. K17: a long refusal
can bury the first cause; each is one clause. K10: the brief costs each design call about a thousand tokens and tells an ideator about test helpers; a
shorter "fixed facts" part would be the kit modularity work's to cut. K18: the page's number is still empty, so such a journey proves what a person sees and not that
the parser met the text; that is the module test's. K14: a wrong dispute costs a tester pass; the tester is told to keep what is right.

**Swept, not fixed.**

- K17: the fork's skeleton check, `Plan::validate`, the architect's readers (`review.cpp`, `division.cpp`) stop at the first fault. They have three or more
  tries, or name the choices.
- K16: a cut plan review keeps the findings that arrived.
- K6, K10: the node reviewer and the architect's arbitrate, answer and revise modes are shown neither the kit brief nor the signatures; the visual review needs neither.
- `projectDesign` ends the designer with no retry when a leaf has no `Check`.

**Does any limit still cut a reply that should be whole?** Measured over every recorded model call of the calculator runs, against the limits before this
branch. The `claude` bridge applies a limit to each turn and joins up to four, so there a limit is in effect four times its figure; every other engine cuts
at the figure.

| Role | Limit then | Longest reply | Past or at the limit | Now |
|---|---|---|---|---|
| Reviewer | 2,500 | 10,000 | 19 past, 3 cut, 19 more failed calls (all for the limit) | the window |
| Designer | run cap (16,000) | 22,416 | 3 past (first part lost) | the window, or a run cap of at least 48,000 |
| Module cards | run cap (16,000) | 19,407 | 2 past (first part lost) | the same |
| Validator: check judge, repair | run cap (8,000) | 8,000 | 4 cut (calc-8): the judge had only reasoned, twice, and counted as "no corrections" | the same; a cut judgement is an error |
| Plan document and reviews | the window | 43,359 | none | the window |
| Architect | 4,500 | 3,849 | none | the window |
| Visual review | 2,048 | 1,427 | none | the window |

What still cuts, on purpose: a worker's `--max-tokens` (local executors: past it the item is divided) and the hosted adapter's 24,000 (qwen) and 32,000
(claude); 48,000 where a run gives a cap and the reply is longer than any recorded; an engine's own stated `reply=`; the window. A turn's timeout is the
other bound: the visual review has 180 s, about 36,000 tokens at the bridge's measured rate, far less on a local model.

**The other reports of calc-haiku-11.** 4, 6: the design's `Check:` line asked an entry module for a test of the page, which another item writes: a check is
not matched to the item that can run it (open; the plan checks are the place). 5: `openPage`'s path, answered by the signatures. 7: the plan's `scaffold` is
empty in the polished plan the reviewer is shown while the stubs are listed under another heading (open). 3, 8, 9: K18.

## 11. calc-haiku-full-4 and calc-haiku-12 (branch `fix/run-classes-6`)

**Why calc-haiku-full-4 failed.** Not the bare `'#...'` alone. The developer said at attempt 3 which two tests were wrong, and the planner had said how to mend
them. The tests went back twice. Each time their author mended both, and the pass was refused for another test: one with no intent comment, which the gate
held to `preserve` because it had passed on the stub once, after the reviewer had asked for it to fail there. The node had no attempt left for a
repair, so the disputed tests were restored, and `dev-app-main` failed on them until its twelfth attempt. The helper that refused a fragment began it; the
gate and the budget made it fatal. Replayed without a model: both refused passes pass the gate of this branch (34 tests, 34 failing on the stub), and the page
of attempt 11 passes all 34 of the tests that failed it, with the new helper.

**Why calc-haiku-12 took three passes for one test node.** Every review accepted the work and added one finding: the harness named no passing test to cite. A
finding traced to the contract is taken now, so each cost a pass, and none could answer it.

| Class | What it is here | Fix | Rows |
|---|---|---|---|
| **K19** | The harness holds an author to a statement it never made | An unstated intent is what the test does; a refusal quotes only what is written | 268 |
| **K20** | A re-opened node inherits a spent budget | One brief, one budget | 269 |
| K6 | The answer goes to the one who cannot act; the accepted draft is not shown to the one who must change it | The dispute carries the planner's answers; the accepted version is shown | 270, 271 |
| **K21** | A role is asked to cite, find or trust what it is shown only as a count or an empty field | The names, in every such text found | 272, 273 |
| **K22** | A limit stated apart from its check, or a refusal without its figures | The check the daemon makes, made where the reply can be corrected; the prompts' limits from the code | 274 |
| K1 | A helper's argument that its signature does not explain, and an error that does not name it | Accepted as a person would write it, or refused in the test's terms | 275 |
| K2 | One fact, two texts | Stated once | 276 |
| **K23** | A concern on an accepted pass reaches nobody | The next one who works to the same contract is asked to weigh it | 277 |
| Scope | "Relevant" had no bound | The request's own words, and one step from what it asks for | 278 |

**Case against.** K19: a test that is broken by its author and no longer passes on the stub is now taken as new; its code must still pass it, and `preserve` can be
written. K20: a re-opened node may spend a full ladder again; the number of disputes is bounded by the attempts of the node that raises them. K21: a review
that cites a test which fails proves that a test exists, not that it is right; that is the reviewer's judgement, as before. K23: a wrong concern is one more
paragraph for the developer. Showing concerns to the node's reviewer was weighed and not done: a review judges without the author's words, and a fault of the
contract is not the test author's to mend. Scope: a rule in words, not proved; a request that is large in itself (Lylat Wars) is not narrowed by it, since what it
asks for is large.

**The other reports.** calc-haiku-full-4: 5 to 9 are gaps between cards written apart (ids, forms, a bound): the plan review's to find, and it did find most. 11
(a check about `index.html` in another item's card) is the open item of section 10. 13 and 14 (a test against the contract; a finding for a file the author may not
edit) were settled by the dispute. 12: a tester's card does not say that the module it is given is a stub. calc-haiku-12: 4, a reviewer of code is not
shown the test file.

**Swept, not fixed.**

- K19: any `word(` in a contract's prose counts as a function it promises (`contractNames`), and a stub is refused for lacking it; a conditional sentence is read as
  unconditional against a worked example (`contradictedExample`). Both are K4's one reader of source text.
- K20: `reviseTests` is offered once a contract, the strategies and the send-back once an item: they bound the run. Adaptive repair is off for a node that once passed.
- K21: the gate's lists stop at twelve findings and six failures and say how many more; `failures.txt` holds all.
- K22: "at most 6" and "at most 20" findings in the plan prompts are advice the reader does not enforce.
- K23: a concern raised by the author of accepted code, and a developer's third request, still only reach the inbox and the register.
- K1: a page value that is not JSON comes back empty; `CHECK_EQ` needs a printable type and says so only by a compiler error.
