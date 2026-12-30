# Prompt index

One row per file under `registry/prompts/`: what it is for, where its remit ends, what renders it and what it is given. Use it to judge a wording change against the job the text has
(criteria: [docs/proving/prompt-review.md](../docs/proving/prompt-review.md) section 1). `test_prompts_census` fails when a prompt has no row here, so add or edit the row with the file.
Call sites are by file, not line. This index is not embedded in the binary. The `forms/*` partials are not files: they are the reply forms in Sub0Canvas `reply_forms.hpp`, beside the parser.

| Prompt | Purpose | Remit | Rendered by | Included by | Variables |
|---|---|---|---|---|---|
| `architect/accepted-modules` | List the modules already written so a card imports them exactly | states facts; sets no rules | `architect.cpp` | - | `imports` |
| `architect/answer-system` | Answer a worker's request for something its card lacks | settles one card; does not redesign | `architect.cpp`; census | - | `statementBytes` |
| `architect/arbitrate-system` | Settle a dispute a reviewer, author or loop rule cannot | decides from the evidence given; does not write code | `architect.cpp`; census | - | none |
| `architect/card-room` | Tell a role that rewrites a card how big the card is and what it may be | the numbers only | `architect.cpp` | - | `tokens`, `examples`, `limit` |
| `architect/decompose-system` | Divide a failing node into 2 to 4 test-first parts | parts, files, deps and cards; not the parent contract | `architect.cpp`; census | - | `kit`, `kitText`, `testSuffix`, `cardBudget` (via `common/plan-item-rules`) |
| `architect/division-no-stub` | Repair turn: the division lacks stubs for new source files | names the problems only | `architect.cpp` | - | `problems` |
| `architect/flexible-decompose-system` | Divide a node at responsibility boundaries with a free part count | as decompose-system, without the test-first pairing | `architect.cpp`; census | - | `kit`, `kitText`, `testSuffix`, `cardBudget` (via partials) |
| `architect/include-no-field` | Repair turn: an answer that includes a rule but gives no card field that can be read | format only | `architect.cpp` | - | none |
| `architect/invalid-card` | Repair turn: a rewritten card that cannot be read, and the shape it must have | format only | `architect.cpp` | - | none |
| `architect/rearchitect-system` | Rewrite a work card a small model keeps failing | the card and its examples; not the obligations | `architect.cpp`; census | - | `statementBytes` |
| `architect/referee-contradiction` | Rule between a card and passing tests that the author and the reviewer both say exclude each other | follows `architect/referee-system` in the same message; says what its rulings mean then | `architect.cpp`; census | - | none |
| `architect/referee-system` | Rule on a failing test no draft has passed: product, test or card line at fault | quotes the words that settle it; corrects the test and the card line, drops nothing asked for | `architect.cpp`; census | - | none |
| `architect/rejected-retry` | Re-prompt after an unreadable reply | quotes the error; changes nothing else | `architect.cpp`; census | - | `error` |
| `architect/repair-review-system` | Choose one action for repeated failed passes | proposes among offered actions only | `architect.cpp`; census | - | none |
| `architect/revise-system` | Rule on a node's request to change its contract | the parent contract; accept, reject or amend | `architect.cpp`; census | - | `fields` (list, joined with `, `), `statementBytes`, `cardBudget` |
| `architect/wrong-import` | Repair turn: cards import names the modules do not export | names the problems only | `architect.cpp` | - | `problems` |
| `common/ask-context` | Tell a role that is given no view of the project how to read more of the run, and what there is | how to ask only; what the role must answer is its own prompt's | `ask_context.cpp`, for the plan's reviewer and card authors, the architect's family and forked sections under `context.ask=all`; no live run yet | - | `index`, `route` |
| `common/flexible-plan-item-form` | JSON shape of one plan item (flexible division) | format only; rules live in the matching rules file | - | `architect/flexible-decompose-system` | none (partial) |
| `common/flexible-plan-item-rules` | Field rules for that shape | ids, files, deps, gate | - | `architect/flexible-decompose-system` | `cardBudget` (partial) |
| `common/gap-polish-framework` | Shared quality checklist: gaps, observable verification, polish | shared by reviewer, polish and specialist workers; must stay Kit-neutral | - | `reviewer/system`, `reviewer/plan-polish-system`, `stance/specialist-piece` | none (partial) |
| `reviewer/stub-left-out` | Stands for a stub's text in the plan a reviewer is shown | says what is left out | `planner_review.cpp` | - | none |
| `reviewer/plan-slice` | Says that a plan too large to read at once is reviewed in parts, and lists the items not shown | frames a part; adds no check of its own | `planner_slices.cpp` | `what`, `index` | none |
| `reviewer/plan-changed` | Tell a plan reviewer that it reads what changed since the last review | the changed cards, their neighbours and the open findings; the rest is listed, and read whole before the plan is accepted | `planner_slices.cpp` | - | `index` |
| `reviewer/plan-slice-wiring` | What the wiring part holds and is judged for | how items work together, not their examples | `planner_slices.cpp` | - | none |
| `reviewer/plan-slice-cards` | What a part with full cards holds | the cards shown, not the whole program's wiring | `planner_slices.cpp` | - | none |
| `common/plan-item-form` | JSON shape of one plan item (test-first) | format only | - | `architect/decompose-system`, `planner/system`, `triage/needs-plan` | none (partial) |
| `common/plan-item-rules` | Field rules for that shape | ids, files, deps, gate, card size | - | `architect/decompose-system`, `planner/system`, `triage/needs-plan` | `cardBudget` (partial) |
| `designer/frame-system` | Think through subsystems and conventions before any module tree | design facts; writes no cards or code | `designer.cpp` | - | none |
| `designer/covers` | Ask the root division to name, for each module, the design brief's obligations it meets | the obligation-to-module trace; the code refuses an obligation no module names | `designer.cpp`; census | - | none |
| `designer/ideate-converge-system` | Distil brainstorm rounds into a product vision | selects; does not widen | `designer.cpp` | - | none |
| `designer/ideate-deepen-system` | Expansion brainstorm round over an earlier one | widens and fills gaps; does not converge | `designer.cpp` | - | none |
| `designer/ideate-diverge-system` | First divergent brainstorm | widens ambition; no requirements yet | `designer.cpp` | - | none |
| `reviewer/plan-decide-system` | Settle disagreements between cards that keep coming back | one rule each; not a review | `planner.cpp` | - | none |
| `reviewer/plan-ask-alone-system` | Answer the findings two plan reviews left out | `PRIOR` lines only; raises nothing | `planner_review.cpp` | - | none |
| `reviewer/plan-fixed-names` | Tell a per-module plan's reviewer which names the harness fixes | ids and file paths only; follows `reviewer/plan-review-system` | `planner_review.cpp` | - | none |
| `scope/asked` | How far a run may go: only what was asked | one paragraph; part of design and polish prompts | `prompts.cpp` | - | none |
| `scope/relevant` | How far a run may go: what this kind of product is expected to have (default) | one paragraph; part of design and polish prompts | `prompts.cpp` | - | none |
| `scope/ambitious` | How far a run may go: beyond the expected | one paragraph; part of design and polish prompts | `prompts.cpp` | - | none |
| `designer/polish-system` | Polish pass over a converged design | gaps and depth, and what the design says against the brief; not a redesign | `designer.cpp` | - | none |
| `designer/system` | Divide ONE module into its parts | module boundaries; writes no code | `designer.cpp`; census | - | none |
| `enhancer/critique-system` | Fresh-context expert craft critique over rendered screenshots, measurements, and module ownership | structured craft score, targeted tweak/rebuild findings, and honest remaining weaknesses | `enhancer.cpp`; census | - | `rubric` |
| `enhancer/rubric-web-3d` | 3D WebGL / Three.js craft rubric for active polish critique | geometry, materials, scatter, lighting, motion | `enhancer.cpp`; census | - | none |
| `enhancer/rubric-web-app` | Web UI craft rubric for active polish critique | hierarchy, affordances, responsiveness | `enhancer.cpp`; census | - | none |
| `enhancer/rubric-cpp-qt-app` | Native Qt desktop craft rubric for active polish critique | native layout, focus, contrast, resize | `enhancer.cpp`; census | - | none |
| `enhancer/rubric-default` | Default cross-discipline craft rubric for active polish critique | general polish and fidelity | `enhancer.cpp`; census | - | none |
| `finding/failing-test` | One finding of type `failing-test` as whoever is asked sees it: the test and what it saw, and the answers given so far | states the record; asks for nothing | `findings.cpp` (`shownAs` of `registry/findings/failing-test.json`); no live run yet | - | `id`, `raised`, `text`, `answers` (list) |
| `finding/plan` | One finding of type `plan` as whoever is asked sees it: what is said of the plan, and the answers given so far | states the record; asks for nothing | `findings.cpp` (`shownAs` of `registry/findings/plan.json`); no live run yet | - | `id`, `raised`, `text`, `answers` (list) |
| `finding/plan-check` | One finding of type `plan-check` as whoever is asked sees it: what a check of the harness found in the plan, and the answers given so far | states the record; asks for nothing | `findings.cpp` (`shownAs` of `registry/findings/plan-check.json`); no live run yet | - | `id`, `raised`, `text`, `answers` (list) |
| `finding/review` | One finding of type `review` as whoever is asked sees it: what is said of the work, and the answers given so far | states the record; asks for nothing | `findings.cpp` (`shownAs` of `registry/findings/review.json`); no live run yet | - | `id`, `raised`, `text`, `answers` (list) |
| `planner/kit-index` | Kit list and catalogue rules for the planner | which Kit, and inspect before planning | `planner.cpp` | - | `index` |
| `planner/module-card-system` | Write the test and dev cards for one leaf module | that leaf only; the design is fixed | `planner.cpp` | - | none (includes `planner/module-card-form`) |
| `planner/module-card-form` | JSON shape of a module's two items | format only, without what the harness sets (`deps`) | - | `planner/module-card-system` | none (partial) |
| `planner/prose` | Plan in plain prose before formatting | what to build and how to split; no JSON | `planner.cpp` | - | `discovery`, `kitIndex`, `oneSlot`, `projects`, `slots` |
| `planner/system` | Turn a request into an executable plan-4 | the whole plan and its limitations | `planner.cpp` | - | `specialist`, `discovery`, `kits`, `kitIndex`, `slots`, `oneSlot` (+ partial tags). Note: `planner/prose.md` writes `{{!}}`, which the renderer reads as an empty authoring note, so it has no visible effect |
| `reviewer/plan-polish-system` | Improvement pass on an already accepted plan | finish quality and blind spots; not correctness gating | `planner.cpp` | - | none (includes `common/gap-polish-framework`) |
| `reviewer/plan-review-system` | Independent audit of a candidate plan before work starts | judges the plan, never writes it; amends the design brief and the module design by quoted edits | `planner.cpp` | - | none |
| `reviewer/rejected-retry` | Re-prompt after an unreadable review reply | corrected lines only | `reviewer.cpp`; census | - | `error` |
| `reviewer/system` | Review one node's files against its contract and evidence | findings only; does not edit | `reviewer.cpp`; test `tests/test_reviewer.cpp` | - | none (includes `common/gap-polish-framework`) |
| `stance/concern-syntax` | CONCERN block form | format only | partial of `stance/push-back` | `stance/push-back` | none |
| `stance/harness-diagnostics` | Developer option only (`--harness-diagnostics`): ask any call to report faults in the harness itself as `CONCERN: harness` lines | reports only, with evidence; changes nothing in the task and is never parsed as the reply | `harness_diagnostics.cpp` (appended to the system message at the call: `model_calls.cpp`, `fork.cpp`, `cli_backend.cpp`); census | - | none |
| `stance/plain-piece` | Minimal standing: developer of one piece (baseline stance) | identity and push-back | `stance.cpp` (dynamic `stance/plain-` + `piece`) | - | `closed`, `verb`, `who` (+ partials `push-back`, `role-sentence`) |
| `stance/plain-section` | Minimal standing for one function of a file | identity and push-back | `stance.cpp` (dynamic) | - | `who` (+ partial `push-back`) |
| `stance/push-back` | How to object to what one was given | CONCERN duty, incl. the tester duty; absent in the closed stance | - | `stance/plain-piece`, `stance/plain-section`, `stance/specialist-piece`, `stance/specialist-section` | `closed`, `tester` (+ partial `concern-syntax`) |
| `stance/role-sentence` | Developer or tester duty in one or two sentences | role boundary (tests vs code) | - | `stance/plain-piece`, `stance/specialist-piece` | `specialist`, `tester` |
| `stance/specialist-piece` | Standing for a specialist worker on one piece | identity, claims-not-orders, quality framework, push-back | `stance.cpp` (dynamic `stance/specialist-` + `piece`) | - | `verb`, `who` (+ partials `common/gap-polish-framework`, `push-back`, `role-sentence`) |
| `stance/specialist-section` | Standing for a specialist on one function | as specialist-piece, one function | `stance.cpp` (dynamic) | - | `who` (+ partial `push-back`) |
| `triage/needs-plan` | Packet asking a person or frontier model for a plan | whole plan authoring instructions | `triage.cpp` | - | `workflowId`, `task`, `triage`, `kitIndex` (+ partials `plan-item-form`, `plan-item-rules` with `cardBudget`) |
| `validator/check-system` | Judge failing validation checks against the brief | sys tests and journeys only | `validator.cpp` | - | `window` (a window is driven, not a page: `surfaceValues()`) (includes `search-replace-syntax`) |
| `validator/journey-steps` | The journey step and expectation shapes the drive runs | format only | partial | `validator/test-audit-system`, `validator/check-system`, `validator/repair-system` | `window` (a window is driven, not a page: `surfaceValues()`) |
| `validator/repair-system` | Repair integration defects in the merged product | product code; never the L1 tests | `validator.cpp` | - | `window` (a window is driven, not a page: `surfaceValues()`) (includes `worker/canvas/fold-description`, `search-replace-syntax`, `worker/file-syntax`) |
| `validator/repair-facts-stand` | Answer to a repair that changed nothing while tests or drive checks fail | the next repair turn's note | `validator.cpp` | - | none |
| `validator/repair-findings-stand` | Answer to a repair that changed nothing when the visual review, asked again, keeps its findings | the next repair turn's note | `validator.cpp` | - | none |
| `validator/test-audit-system` | Author integration and system tests for the merged product | tests and journeys; fixes nothing but an observable the brief contradicts, by quoted edits | `validator.cpp` | - | `window` (a window is driven, not a page: `surfaceValues()`) |
| `validator/visual-review-system` | Judge screenshots of the driven product | visual and UX findings only | `validator.cpp` | - | `window` (a window is driven, not a page: `surfaceValues()`) |
| `worker/after-read` | What follows the lines a read asked for: edit now, or that the read showed nothing new | - | `canvas_agent.cpp`, `llm_agent.cpp` | - | `fresh`, `costs`, `repeat` |
| `worker/superseded-verdict` | Heads a gate's text whose tests have changed since it was written | says it is history and what changed; judges nothing | `last_verdict.cpp`, `agent_card.cpp` | - | `pass`, `changed` |
| `worker/accepted-draft` | Introduces the accepted version of a node that is sent back | which draft it is; the reason is the dispute's or the review's | `llm_agent.cpp`, `canvas_agent.cpp` | - | none |
| `worker/canvas/fold-description` | Explains folded views | format only | `canvas_agent.cpp` (`foldDescription()`) | `validator/repair-system` | none |
| `worker/canvas/read-instruction` | How to read folded or project files | format only | `canvas_agent.cpp` (`readInstruction()`) | - | none |
| `worker/canvas/resumed` | Says the files are what the stopped job had committed | the first turn of a resumed attempt only | `canvas_agent.cpp` | - | none |
| `worker/canvas/syntax` | Canvas edit-or-file protocol and which form to pick | all edit forms and the choice rule | - | `worker/canvas/system` | `foldDescription`, `readInstruction` (partial values) |
| `worker/canvas/system` | System prompt of the canvas worker | protocol, brief, standing | `canvas_agent.cpp` | - | `brief`, `closed`, `stance`, `tester`, `foldDescription`, `readInstruction` |
| `worker/edit-syntax` | Editing instructions for an earlier draft (LINES, SEARCH, SYMBOL) | used by repair turns and validator-style editing | `agent_card.cpp` (`editSyntax()`) | - | none (partials `search-replace-syntax`, `symbol-syntax`) |
| `worker/dispute-hints` | Two hints added to a tester's dispute when the quoted failures show a known JavaScript slip | the dispute send-back only | `daemon_workflow.cpp` | `deepEqual`, `floats` | none |
| `worker/file-syntax` | FILE block form | the single copy of that form | `agent_card.cpp` (`fileSyntax`) | `worker/system`, `worker/canvas/syntax`, `validator/repair-system` | none |
| `worker/tester-raised` | Give a developer the questions its tests' author left open | questions, never rules | `agent_card.cpp` | - | `tester`, `concerns` |
| `worker/laid-files` | Tell a command-line worker what of the run is laid in its workspace to open | how to read more only; its work is its card's | `cli_backend.cpp`, under `context.ask=all`; no live run yet | - | `index`, `route` |
| `worker/carried-findings` | Give a module's developer and tester the plan findings the plan was accepted with | what the plan review left open against this module alone; the contract holds in everything else | `agent_card.cpp` | - | `findings`, `tests` |
| `worker/system` | System prompt of the whole-file worker | reply format, brief, standing | `agent_card.cpp` | - | `brief`, `closed`, `stance` (+ partial `file-syntax`) |
| `common/kit-brief` | Show a role what the kit fixes, and that it holds | the one statement of the kit's authority over a design, a plan or a review | the kit's own text (`brief.md`) | `kitBriefSection` (`triage.cpp`): every designer role, the plan's reviewers, the check judge; census | `brief`, `kit`, `suggested` |
| `common/standing-dispute` | Tell whoever reviews or changes work that was sent back why it was | the note as it was given, and that its fix stands; no new finding | `agent_card.cpp` (`standingDispute`), for `reviewer.cpp` and the worker's prompt | - | `pass`, `text` |
| `common/stub-rule` | What a stub file must be | one rule, shared wherever a stub is described | - | `planner/module-card-system`, `planner/system`, `architect/decompose-system`, `architect/flexible-decompose-system`, `triage/needs-plan` | none |
| `planner/existing-module` | What a module author is given when the module already exists (`--base`) | the file's source; the contract keeps what it has and states the change; not the design | `planner.cpp` |
| `planner/asked-of-module` | The finding the owner of a value is given when another module's author says it was not stated | one finding line; the revision's own words are `planner/revision` | `planner_modules.cpp` | - | `reader`, `what` |
| `planner/alongside` | A minor finding on cards that are written again for another reason | optional: no card is written again for it, and nothing waits for it | `planner_review.cpp`, `planner_document.cpp` | - | `finding` | none |
| `planner/beside` | A finding that names a module too but is another's to put right | information, not a task: the finding has one holder | `planner_modules.cpp` | - | `holder`, `finding` | none |
| `planner/divided-module` | What the author of a divided module that has code of its own is told | its parts are written already; it is only what puts them together | `planner_modules.cpp` | - | `parts` |
| `planner/page-later` | What a module author and its test card are told when the page is written by an item that waits for the module | the page is a stub until then; the tests load their own document; assembled-page checks are the page tester's | `planner_modules.cpp` | - | `page` |
| `planner/page-checks` | What the author of the page's module and its test card are told when other modules come before the page | what those do on the assembled page is checked here | `planner_modules.cpp` | - | none |
| `planner/card-rejected` | Re-prompt a module author whose cards were refused, after its own reply | quotes the refusal; changes nothing else | `planner.cpp` | - | `error`, `edits` |
| `planner/revision` | What a module author is given when a plan review sends its cards back | the previous items and stubs whole, and the findings; a card field, a stub or a file left out is unchanged, and one is taken away only by a `REMOVE FILE` line; findings outrank the design of the module, and the brief is already amended | `planner_modules.cpp` | - | `previous`, `findings`, `edits` |
| `planner/hollow-acceptance` | Why a module card whose acceptance names nothing observable is sent back | one rejection line | `planner.cpp` | - | none |
| `planner/unloaded-script` | Why a page card that keeps the page from loading its own script is sent back | one rejection line | `planner_modules.cpp` | - | none |
| `planner/tests-contract` | The developer card's contract as a test card carries it, said to be the developer item's | whose contract it is and the one file the test author writes; the contract itself unchanged | `division.cpp` | - | `dev`, `files`, `test`, `contract` |
