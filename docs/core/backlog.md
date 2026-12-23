# Backlog

Open work only. **Done work is in `git log`; direction is in [project.md](project.md); open owner decisions are in [status.md](status.md#4-open-owner-decisions).**

## Now (Immediate Blockers & Active Milestone)

0. **Loop and acceptance core: done (increment A, steps 1 to 9; owner, 2026-12-15).** One node loop at every depth (`process-2`) is the only engine; the old
   engine, `process-1`, personas, the fixed ladder, the tester rules and `card-override.json` are deleted ([build design](../architecture/loop-core.md)).
   It absorbed U4, U7's stale marking and GW28 of [unified-workflow.md](../sessions/unified-workflow.md); D3, D5 and D6 of
   [design-first.md](../sessions/design-first.md); decision 16 (now superseded); and canvas-reasoning items 4 and 6. **Leftovers, still open:** increment B
   (critique rubric and scope guard as data, lenses, the `ideas` register, hand-up reports, node views in the front door); increment C (defaults from
   measurement, making `iterative` the default process); a second pass of the root (re-planning the whole item set from below); the slot model's rungs L2
   and L3 and their ladder tests; real-model runs of `iterative`; the Windows run of the flip ([windows-verification.md](../sessions/windows-verification.md)).
1. **Backbone remainder:**
   - Backbone adoption remainder (job journal onto Sub0Fabric log, GW22 planner push-back: harness gaps are declared and held in the inbox; still open: re-planning from the owner's answer; real-model S0–S4/T0 runs; Front Door F1–F5 / SQ0–SQ7 landed): [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md).
2. **Many writers on one file (open follow-ons):** real-model T0 regression cases for R1/M1 and D3–D6 (`K0`–`K4`, `R1`, `L2-rest`, `M1` `three-leaves-one-page` fixture, daemon `run_document`, and `shared_page` refactor landed): [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md).
3. **Folding structured rows & folded API docs:** move compact fold-line parsing and `path:line` issue-focus round trips onto Sub0Canvas structured rows; refresh live IDE MCP UI to `a65ed8c` and run quota-scoped (`smoke` default; `full` gate) live `canvas_batch`/`script` A/B, Codex CLI vs MCP guardian-review comparison, VSIX, and native port-8092 local-model follow-ups ([../proving/shootout/README.md](../proving/shootout/README.md), [../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md)); add `canvas_patch`/`append_continue` and `S3`/`S4` OSS dogfooding ([../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)).
   - **Context vs. visibility trade-off (`isolated` flip-side):** `isolated: true` + `returnFold: false` achieves single-file/multi-file token parity, but hiding sibling blocks, shared imports/types/constants, invariants, callers, or concurrent sibling edits can blind workers in coupled modules. Follow up with configurable visibility modes (`isolated` / `signatures` / `deps` / `neighbors` / `full`), pinned file-level imports/shared declarations, or sibling-change/drift notices, and evaluate both sides on `S3`/`S4` ([../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)).

- **First hosted calculator run (2026-12-16) failed; rerun not yet made.** `web/app@1`, 8 nodes: one test node accepted, three refused by the intent rule, no
  code node started (27 calls, 103,936 tokens in, 41,082 out, $0.018). The rule is now relaxed ([loop-core.md](../architecture/loop-core.md) 5.7); rerun the same
  request. Found on the way, and fixed: the portal drew no work graph, because the viewer draws extension views only inside a document and the daemon listed none with a
  turn (it now serves `squad-overview`, the store's items as layers). Still open: the live transcripts take the top half of the portal; a hosted run's ledger says "notional, nothing was sent anywhere"; a refused node can report "frontier stub has no reference for this item".
- **Interactive work mode: first cut built (owner, 2026-12-16).** [scripts/human_engine.py](../../scripts/human_engine.py) stands in for the model: each engine
  request waits in an inbox page (port 8790) until a person submits the reply, which is parsed and gated like a model's. Next, as used: fold the inbox into the
  portal (it is docked in the portal as a frame; next, a view of its own), link a request to its work node, a reply form per expected shape (plan, files, edits), a way to hand one request to a model, and
  requests from hosted or CLI engines beside it.
- **Reply handling, from the first hand-answered run (owner, 2026-12-16; 46 exchanges, another model's replies pasted by hand).**
  - **A missing end marker could be implicit.** A reply whose last `=== EDIT` lacks `=== END EDIT ===`, or whose block ends where the next header starts, is
    refused whole (turns 21 and 33). Take the next header or the end of the reply as the end, and record that it was implied.
  - **The read limit's wording is too hard.** "You have used your reads: your next reply MUST be an edit ... not another read" leaves a model that never got what
    it needed from its first read to guess. Allow a different read, refuse only a repeated one, or give more context in the first answer.
  - **The run stuck on one repeated proposal** (turns 27, 40 and 43 are byte for byte the same reply; so are 38 and 42). Detect a repeat and change something:
    say so to the worker, give other context, or stop the node.
  - **HTML tags were missing from replies** from about turn 22, though the requests held them (a fixture became a list of empty strings, and edits replaced
    lines with nothing). The inbox sends the box's text unchanged, so the loss is likely where the reply was copied from (a chat page rendering HTML);
    unconfirmed. Ask for replies inside a code block and accept the fence, and warn on submit when an HTML file's edit holds no tag.
- **A retry cannot see how it got here (owner, 2026-12-16).** Each request is a fresh context with no earlier turns: a retry holds the failure and the current
  draft, not what earlier passes changed or how their results moved, so a regression (turn 22 of the hand-answered run) goes unseen. Fresh context stays; add a
  short pass history (per pass: what was edited, the gate's counts, the best so far) and a way back to the best draft.
- **Second hosted calculator run (2026-12-16, after the test rule change): further, still failed.** 7 of 14 items accepted (two of them code), 35 bridge calls,
  117,196 tokens in, 33,679 out, $0.016. Two faults:
  - **A module that only a division introduces gets no stub.** `dev-eval` was divided and its new `src/scan.js` existed nowhere, so the new test node's file
    could not load on any of its passes, and that failed the run. Fixed: a division carries its new files' stubs and is held to the plan's scaffold check.
  - **A near pass was thrown away.** `dev-eval` stood at 84 of 88 tests passing, then had its tests sent back and was divided into new modules. Prefer
    repairing the best draft to dividing when so few tests fail.
- **Third hosted calculator run (2026-12-16, after the stub fix): 9 of 12 items accepted, still failed.** Tokenizer, evaluator and controller were written and
  accepted; 37 calls, 136,933 tokens in, 42,199 out, $0.020. The page was divided and the architect, which sees only the failing item's card, wrote a part's
  contract that imports `createController` as a default export while the accepted module exports it by name; seven passes followed the contract. Give a division
  (and a rewritten card) the real exports of the accepted modules it builds on, and refuse a contract that names an import they do not provide. Built (JavaScript).
- **Fourth hosted calculator run (2026-12-16, after the import check): 11 of 14 items accepted, still failed.** 32 calls, 127,499 tokens in, 44,116 out, $0.020.
  The calculator module imports the evaluator, but the planner gave its item no dependency on it, so all seven passes were gated against the evaluator's stub and
  every result was `Error`. A node whose code imports a module another node writes must wait for that node: add the dependency from the reply's imports (or
  refuse the plan when a card says it uses a module it does not depend on) instead of failing the worker. Built: the dependency is added from the contract.
- **Fifth hosted calculator run (2026-12-16, after the dependency mend): 7 of 10 items accepted, still failed.** 35 calls, 129,287 tokens in, 38,045 out, $0.017.
  Two causes. (1) The parser's tests import the tokenizer; its item did not depend on the tokenizer's and its contract did not name it, so all five passes ran
  against the stub (`empty token array`). The wait must also be added from what an accepted test file imports, when it is accepted. (2) The evaluator passed 33
  of 34: the tester expected `(1 + (2 * (3 + 4)))` to be 17, the code gave 15, which is right. One dispute did not remove it. A test that alone blocks a near
  pass needs an independent second derivation of its expected value.
- **Proposed (owner, 2026-12-16): consult the planner as a triage step when a node keeps failing.** The harness can only mend what it reads mechanically (an import
  with no wait); every ladder rung sees the failing node alone. Give the planner the graph: each module's state and waits, what it imports and exports, and the
  failing node's gate output across its passes. It answers with one typed action (add a wait, revise a contract, dispute a named test value after deriving it
  itself, divide, or leave the worker to repair its code), which the harness validates before applying. Runs 2 to 5 of the hosted calculator each had a fault
  visible at that level and not from the failing node.
- **Sixth hosted calculator run (2026-12-16, after the test-import wait): 8 of 14 items accepted, still failed.** 37 calls, 155,406 tokens in, 41,514 out, $0.020.
  No missing wait or stub this time. A parser passing 19 of 20 failed on a test expecting `-(3 + 2)` to be -1. Two runs in a row ended on a wrong expected value
  that `reviseTests` did not remove, since the tester sees its own value again. The first part of the triage step to build: ask for the value blind (the contract
  and the input, neither the test's answer nor the code's), and set the test aside when that agrees with the code. Built (`src/referee.cpp`): asked once per node after a second failing attempt, for at most two failures.
- **Hosted calculator runs 7 and 8 (2026-12-16).** 7 reached the bridge's 60-call cap (20 items accepted) after near-passing modules were divided into parts
  that did not fit: a node failing at most 15 % is no longer divided, and the blind check is asked again for other tests. 8 (29 calls, $0.019) lost a scanner at
  1 failing test of 32 after `rearchitect` rewrote its contract into one that contradicts itself: such a node's card is no longer rewritten either. Run 9 (21 calls, $0.012) gave up after six passes of ten on an evaluator at 2 of 68: a near pass is now repaired while passes remain, and the blind check asks about the failures that have values even when another has none (the unasked test expected 1+2*3-4/2+5 to be 8).
- **Near misses (2026-12-16, hosted runs 7 to 10).** Dividing or rewriting code that nearly passes hurt each time it happened. The opt-in ladder move
  `repair-near-pass` repairs it whole while passes remain; a test differing from the code by rounding alone is set aside without a model. The default ladder is
  unchanged: decide from measured runs whether `planned` should list the move.
- **Hosted calculator run 13 passed (2026-12-16, commit 6050e0f):** 6 calls, 11,528 tokens in, 10,920 out, $0.0043, no test set aside. Checked by hand in a
  browser: the request's features work. Three defects no test caught: `0.1+0.2` shows 0.30000000000000004, the `=` key does not evaluate (Enter does), and a
  digit after "Error" is appended to it.
- **Hosted browser OS run (2026-12-16, commit 3eae77e):** failed. 27 items accepted, 2 failed, 7 pending; 123 calls, $0.125. Three tests set aside as known
  gaps. `dev-os-core` stayed one file of 290 to 690 lines and never passed: its last pass did not compile. `dev-gta.dev-gta.dev-state` kept failing 3 of 6.
- **Proposed: a `design-develop` process (owner, 2026-12-16).** Design, then develop in iterations; tests are the planner's choice per node. Needs: acceptance
  for a code node that ran no tests (for a web page: it loads in real Chrome without errors), a planner form that is not test-first, and then review on a hosted
  engine to give the critique iteration. Test-first processes stay, so both can run the same request.
- **Model smoke tests on the hosted Qwen ([qwen-element-tests.md](../proving/qwen-element-tests.md)):** E1 ran once before its fixes and needs a rerun; E2 to E7
  have not run (E6 needs an image sent to the model). Each run needs the owner's request.
- **Prompt caching & token-overhead P2 optimisations (2026-12-19):** QwenCloud implicit caching achieves ~48–52% hits (`$0.003/1M` cached vs `$0.06/1M` uncached input, `$0.36/1M` output); P0/P1 telemetry (`cached_tokens` parsing), static-first prompt ordering, targeted `=== EDIT ===` diff replies on worker `pass >= 2` (`squad_adapter.py`), and diff-only `plan-reviewer` rounds `r >= 2` (`src/planner.cpp`) are landed. Remaining P2 reductions: (1) fold/excerpt large `card.include` test files on retries; (2) keep `canvas_agent.cpp` `turnSystem` immutable across turns (move read-exhaustion / `planStep` directives to the latest user message); (3) optional explicit `cache_control: {"type":"ephemeral"}` breakpoints for high-fanout prefixes (>1,024 tokens) and single-call warmup before parallel `--per-module` fanout.
- **Agent-driven decisions, on-demand kit creation & reusable asset library (2026-12-19):** Root kit selection is now Designer-driven (`Kit:` in `design-brief.md` via `kitPlanningIndex`). Follow-ons from the wider audit: (1) per-item multi-kit plans (`web/3d@1` + `3d/mesh@1` GLBs) and on-demand `kit/designer@1` inbox proposals (`KitProposal:`) when no installed kit fits; (2) cross-run **Reusable Asset & Prop Library** (`<state>/assets/` + `asset-1` index, e.g. promoting verified `3d/mesh@1` props like a tennis racket or starfighter hull for reuse in later workflows); (3) agent-requested repair file reads (replacing `prioritizedSources` filename keyword bonuses in `validator.cpp`); (4) relaxing the hard `3500`-token forced module split in `designer.cpp` into a soft agent-reviewed heuristic; (5) agent-recommended process tier selection.
- **Shift-left per-node integration, visual/audio gates & node-level polish (2026-12-19, from `lylat-wars-3d` preview gap log):** All 7 manual preview fixes on `lylat-wars-3d` (ES module `THREE` vs `globalThis.THREE`, `app-renderer` vs `app-game` update-hook contract, `'menu-action'` event wiring, `#starfield` pointer-events, `app-collision` vs `app-state` array/object mismatch, duplicate `shipGroup`/`corridorGroup`, and chase-camera Z sign) occurred because integration, visual/audio checks, and polish are currently deferred to the final `validate` stage while `test-*` nodes run against invented mocks. Plan: (1) **Real-dependency node tests** — for consumer/orchestrator modules with upstream `dev-*` deps, run integration tests against the *real accepted upstream modules* instead of synthetic mocks (`createAllStubs`/`makeMockState`), catching contract mismatches immediately at the authoring node; (2) **Per-node visual, audio & interaction gates** — visual/UI/camera modules run a lightweight Chrome render + `elementFromPoint` + optional multimodal visual check at their own node gate, and audio modules run `page.audible()` in Chrome; (3) **Per-node gap/polish/enhancement micro-loop** (controlled by the polish lever) using Sub0Canvas folded views + canonical `=== EDIT ===` patches (~$0.002/node) before downstream nodes build on top; (4) thin final `validate` into a fast full-system acceptance gate.
- **Sub0Canvas backbone full adoption (2026-12-19):** `validator.cpp` now uses `sub0canvas::draftView` tree-sitter folding, cache-friendly stable-prefix ordering, canonical Sub0Canvas `=== EDIT ===` (`<<<<<<< SEARCH` / `=======` / `>>>>>>> REPLACE` + `=== END EDIT ===`) patches, `=== READ:` zoom-in, single-source syntax partials (`registry/prompts/worker/canvas/*.md`), and Canvas `RunStore` recording for `code`, `planning` (`project-checks.json`, `validation-report.md`), and `issues`. Remaining backbone adoption & speed/Portal gaps: (1) unify transactional Canvas editing (`--canvas 1` / `edits.hpp`) as the default across `build`, `validate`, and `plan` repair; (2) extract a shared **Project Canvas View** helper (multi-file folded view with selective zoom-in and deterministic prefix ordering) used by `designer`, `planner`, `build`, and `validator`; (3) wire `RunDocument` virtual named blocks and `TargetKind::region` claims (`src/run_document.cpp`) for delegated multi-module areas so sibling agents share live folded contracts without file-copy silos; (4) register visual evidence (`drive*.png`) and repair diffs as typed Canvas items for uniform Portal Inspector and `project bundle` views; (5) **Validator 2× speed-up:** after the L1 ratchet passes (`runSuite(l1List)`), run only L2/L3 tests (`roundNewTests`) instead of re-running all 22 L1 test files a second time per repair attempt; (6) **Sub0Canvas Portal shell (`Sub0Canvas` repo, `src/styles.css` per `AGENTS.md` §6):** theme `.problems` banner for dark mode, make `.nav` collapsible on mobile (`<= 1000px`) so the Work Graph stays above the fold, add 40–44px touch targets on coarse pointers, and tuck local file-picker buttons (`Open folder`/`Open files`/`Demo`) when connected to a live Squad daemon.
- **Prompt composer (design only, awaiting the owner's go-ahead):** fitting prompts to a context window, [prompt-composer.md](../architecture/prompt-composer.md). Build nothing until the owner agrees.
- **Prompt review follow-ups (2026-12-16).** Every prompt and kit text was reviewed and fixed before the Qwen smoke tests ([prompt-review.md](../proving/prompt-review.md)).
  The baseline before that change is the git commit `c0d0f4f`: a smoke run compares prompts before and after with `sub0squad prompts show` at both commits or
  `git diff c0d0f4f -- registry/prompts registry/kits tests/data/prompts/census`. Still open:
  - **Prose still in code** (`tests/data/prompts/p1-allowlist.txt`), not reworded in the review because none of it is cheap and safe to move: the turn closers,
    nudges and verdict texts of `canvas_agent`, `llm_agent` and `fork`; the architect's user turns (`cardText`, the rearchitect and answer asks); the designer's
    sort and core clauses; `scopeSyntax` in `review.cpp`, whose `(what this statement asks ...)` placeholders are parentheticals a model may copy; the decider
    briefing and `findingsGuidance`; daemon guidance and the overseer texts; the kit frames (`describeKit`, `kitPlanningDetail`); the wizard and the CLI worker
    prompt; and the plan-check sentences (`plan_checks.cpp` still gives "2 + 3 * 4 = 14" as its example of a worked example).
  - **The planner never writes the plan-level `acceptance` and `constraints`**, so a reviewer's `R1` trace has no source in a planned run: decide whether root
    clauses come from the planner (a field in the shared plan form) or from the clarify brief.
  - **`completeDivision` adds a tester with `minTests` 4 and no worked examples**, which `checkPlan` would refuse (at most `max(3, examples)`); the decompose
    prompt now asks for examples, the harness's completion does not.
  - **`ownScaffoldBrief` is used by no built-in kit** since the C++ and Python briefs became one text each; retire the field with the next kit format, or keep
    it for user kits on the owner's word.
  - **"item" in the planner, architect and triage texts** follows the plan field `items`; rename to "node" with plan-5 (C3).

**Queue after step 9, in order (owner, 2026-12-15):**
1. **Opus review of the concept model** below, with `discipline` as the settled name for the domain way of authoring or reviewing a node type (the review
   checks for clashes, it does not reopen the choice). It writes a review document and changes no code.
2. **Concepts document and the node-types increment.** Decided 2026-12-16 ([decision 18](decisions.md#active-adrs)); [concepts.md](../architecture/concepts.md) is written and the on-disk renames (C0 to C2) are built; next C3 to C6 of the [review](../architecture/concept-review.md#7-the-smallest-foundational-increment-question-6), then increment B, and the rename backlog in concepts.md section 5. The original wording follows. `docs/architecture/concepts.md`: the top-down tree (installation, project, workflow, node, pass, job)
   and three axes: **kit** (what: artefact kinds, node types, instruments, its own processes), **process** (how: stages and moves, domain-free),
   **executor with a discipline** (who). Node types are kit data (`author: <discipline>`, `review: <discipline>`), tests are a node type, review is a
   role in every node's loop and becomes a node with a subject when large; kits ship their own processes and triage picks the kit's default. Use the
   project word for the long-lived owner-level thing and `product` for the built output (`<workflow>/product/`). Renames: `stanceText` to `disciplineText`,
   `registry/prompts/stance/` to `registry/prompts/disciplines/`. The term table (node and item, job and run, stage, step and move, role and work kind,
   runner and executor and engine) is settled against this tree first.
3. **Model smoke tests on the Qwen 35B cloud endpoint** (owner, 2026-12-15; hosted-bridge permission granted for this session's work only: each later
   session asks again). Web calculator scale only, one element at a time: the planner writing plan-4 and the architect revising a contract; the test-intent
   rule on model-written tests (unmeasured with real models); retry after a gate failure and the moves ladder; reviewer critique (real gaps found, budget
   kept); visual inspection (screenshot and reading it); budget and termination records. One record per element in `docs/proving/`, real-model failures
   filed here. Browser OS reruns stay parked.
   Recipe, harness and element definitions are written ([qwen-element-tests.md](../proving/qwen-element-tests.md), `scripts/element_run.py`, proved on the mock engine by
   `test_element_run`); what remains is the real runs, E1 to E7 one at a time, each asking the owner again for its session. Findings of the preparation:
   - **E6 is blocked:** no job keeps a screenshot as evidence and no request form, adapter or bridge path carries an image to a model (see the interaction and image capture item below).
   - **A hosted reviewer is refused** by `reviewJob` ("a review by a CLI or hosted engine is not built"), so E5 reads one `llm-reviewer` tool job, not a review under `iterative`; a hosted review
     needs per-request accounting of completion calls.
   - **Hosted completion calls are not metered against `--approve-calls`** (the planner's already were not; the architect now shares its engine): the bridge's `--cap` and `--max-calls` are the only limit.
   - **A planner repair turn re-sends everything** (E1: about 8.3k tokens in on each of four turns, none cached): the system prompt (about 5k tokens) and the whole draft. Measure sending only the
     lines a finding names, and whether the hosted endpoint caches the prefix.
   - **E3 and E4 spend on items they do not measure:** the blueprint starts every ready item, and the harness can stop only between polls. A run over the measured item alone would need its own plan.
   - **Two readers of reply blocks:** the planner takes FILE blocks out itself (`extractFileBlocks`) before Sub0Canvas reads the edits; one reader would remove a source of disagreement.
   - **Hosted spend in the ledger is notional units,** not the provider's price; the element record's `cost_usd` is the harness's estimate.
4. **The final consistency and structure pass** below.

**Left over from retiring legacy behaviour (done 2026-12-15; [legacy-audit.md](../architecture/legacy-audit.md) has the status of every item).** Held for the owner, Windows or hosted CI:
- **Engine recovery probes:** typed outages are now voided in task accounting and share cooldown/half-open admission, with grouped incident and retry counts. The Qwen bridge has a no-call local readiness probe. An owner recheck arms one half-open trial for a latched quota/authentication failure. Extend explicit, bounded access probes to other backends. A local readiness response alone cannot establish hosted access.
- **`optimize-job`** and `llm-agent --treatment index|planfirst` (no test; a campaign tool): retire both together on the owner's word.
- **Experiment switches** forwarded by `shim.cpp` (`SUB0SQUAD_FIXSITE` and the rest): each closes when its experiment record does.
- **Retired-form refusals** (plan-2/3, process-N, `testerRule`, old route keys): drop with the next minor release.
- **Windows:** the Windows names in `shim.cpp` and the `_putenv_s` branches of the tests; check on the [Windows run](../sessions/windows-verification.md). The e2e heal tests build real C++ and run only in the `full` tier.
- **Gap, not a retirement:** known-diagnostic hints and edits (`registry/diagnostics.json`) reach only the `fork` executor; `session` and `canvas` never see them.
- **Leftover wording:** `kit.cpp` "legacy kits" comment (a facet-less user kit, not legacy). The audit's H8 resume proof is at advance level (`test_ladder_failover`: the class comes from the journaled author result with no `failure.json`); a daemon-kill proof in `test_loop_cases` was not added.

**Reimagine the fixtures for the new engine (owner, 2026-12-16).** The fixtures under `registry/fixtures/` (calculator-cpp, calculator-py, calculator-web,
hello-cpp, os-mini-web and the rest) are early pre-planning work: they bake a fixed plan, stub names and wording into the registry, and they do not apply
to normal project runs. Rethink them for the loop core and the concept model: what a fixture is for (a proving scenario with an oracle, not a project
template), where it lives (a proving area, not the kit's registry path), how its plan is made (written as plan-5 with node types, or produced by the
planner and only checked), and which ones still earn their place. The calculator stubs are now described by the default fixtures' own `brief.md`, not by the kit briefs ([prompt review](../proving/prompt-review.md)).

**Final task, after the work above (owner, 2026-12-15): a consistency and structure pass over the docs.** One Opus review, then a Sonnet agent
applies it, with the full tier green after:
- check and update this backlog (tick what landed, drop what is stale, merge duplicates, keep the order honest);
- check every doc against `main`: counts, command names, file paths, status lines, links (the checkers in `test_cli_docs` and `test_topic` help,
  they do not replace reading);
- naming consistency: one word per concept across docs, code, CLI, registry files and tests (kit, part, node, work kind, role, process,
  stage, move), no retired term left (persona, process-1, `share-70`, `testerRule`; step 9 removed them from the code), en-GB throughout;
- consolidate and simplify: one home per fact, merge overlapping docs, remove history that no longer helps a reader, and organise detailed briefs into navigable sections;
- structural documents for new and extended features: each built feature (kit core, loop core, prompts as files, kit designer, iterative workflow)
  has its design doc, a reference entry (CLI card and reference), a place in the components map and a line in the docs index; list each gap found
  and fill it.

## Harness review follow-ups (2026-12-22)

- **A plan review can require a module that revision cannot add** (calc-11). Weigh letting a revision add a module against refusing such a finding at the review.

Reasoning and evidence: [session-review](../proving/session-review-2026-12-22.md) and [harness-gap-review](../proving/harness-gap-review-2026-12-22.md).

- **Carry what a slice learned into the next one** (registered findings, decisions, concerns, limitations, owner requirements with expiry); `--base` carries files only.
- **Verification shape:** [brief](../sessions/verification-shape.md); test-first is not a hard requirement.
- **Canvas views and budgets across the harness:** [adoption brief](../sessions/canvas-view-adoption.md); the harness predates layers and multi-file folding.
- **On-demand context:** [brief](../sessions/on-demand-context.md). Includes one labelled context composer in place of the fixed cuts (12000, 7000, 3000 characters).
- **Language adapter per kit:** signatures, imports, path and module-id mapping and stubs are JavaScript only, in the planner, the plan checks, `--base` and the
  test gate. Until then `--base` should refuse a kit without one.
- **Checks as data, measured:** each check records what it raised, what changed for it and its cost, and is retired when it does not earn it.
- **Benchmark:** a clean plan, a second project type and library plan, precision and routing as well as recall; cases for the node reviewer, test audit and visual review.
- **Fixed phrase** `no item edits src/<file>` ties the reviewer prompt to a regex: make it a finding category.
- **Signature kept by appending to the contract:** let a request or an approved finding change or remove one.
- **Concerns on a passing attempt** are recorded and read by nobody.
- **Unwired-module check** assumes an application root; a library, CLI or plugin kit needs its own roots.
- **Design brief carries the design review raw** (13,000 to 73,000 characters, with open questions): condense into decisions and measure.
- **Skips are silent:** a check that does not apply should say so.
- **Scope lever:** built (`--scope`, default `relevant`); its three levels are unmeasured. Set it from the portal's project settings too.
- **The framed brief and the harness disagree on file names** (the brief said `arithmetic.js`, the cards write `src/app-arithmetic.js`): tell the framer the naming.

## Next (Unified Workflow, CLI Tooling & Design-First)

- **Unified workflow phases U0–U8:** plan as canvas docs, kept work, generic sizing/parallelism ceiling, telemetry, micro-delegation: [../sessions/unified-workflow.md](../sessions/unified-workflow.md). U4 (one cycle) and U7's stale marking are absorbed by the loop core (Now, item 0).
  - Open groundwork items GW5–GW29 are tabled in [../sessions/unified-workflow.md](../sessions/unified-workflow.md#5-open-groundwork-items); that table is the list, not this one.
- **Agent tooling on the command line (owner, 2026-12-02):** `sub0squad metrics`, `--json` on `project wait`, a workflow resume verb, agents raising inbox requests, and `project watch` reading a canvas subscription (Sub0Canvas backlog #23). *(Note: `preflight` and `process mends` are built.)*
- **Design-first & fidelity past green:** build S1 (scoping), A1-rest, P1 (prompt lineage), D4 (expert charter + H2–H6), rating kit, contradicting-suites check (`designed` built-in process landed; D3, D5 and D6 are absorbed by the loop core): [../sessions/design-first.md](../sessions/design-first.md).
- **Built-page gates:** web workspaces now ship a real-browser helper (`tests/helpers/browser.mjs`: installed Chrome over its DevTools protocol, no dependencies), so worker tests can check layout, WebGL/WebGPU, motion, sound and input. Still open: gates that drive the delivered page against the request (close and reopen windows, tie the page to tested modules), comparing screenshots, judging play, Firefox and Safari (WebDriver BiDi), and running the browser inside an OS sandbox.
- **Sandbox-compatible browser and on-demand Squad distribution (owner, 2026-12-18):** compare the installed browser, a version-pinned integrated Chromium distribution, and a browser broker exposed by the host/extension. Provide one discovered browser capability for the web and 3D Kit gates, with explicit version, GPU/software rendering, process and network isolation, and a clear infrastructure verdict when a host cannot launch it. Prove the package in an ordinary restricted sandbox with no system Chrome by running a JS interaction fixture and the accepted GLB WebGL2 preview, retaining screenshots and checking cleanup on timeout. Evaluate distributing a complete, demand-started Squad runtime through an IDE or agent-host extension, building on the Sub0Canvas viewer extension and existing CLI/MCP surface. Include the executable, proven Kit catalogue, browser runtime or broker, capability probes, versioned updates, isolated ephemeral state and optional retained work. Compare installation size, startup latency, offline operation and platform coverage before selecting the distribution. Keep the same scheduler, gates and run store across standalone and extension hosts.
- **Dynamic context by default (owner, 2026-11-16):** soft target `squadCtx` vs unified KV (`llama_n_ctx_seq`, `--kv-unified-per-slot N`), compact/split on `finish_reason: "length"`.
- **Slot model (L2/L3 statement/expression grain):** [../sessions/slot-model.md](../sessions/slot-model.md).
- **Proving ladder & reasoned workflow decisions:** hello world end-to-end on local model; replace the `--min-speedup 2.0` bar with reasoned sizing (it is now waived for small work, `barWaived`; a planner that states why serial is right is still open); test plan before tests; app-only C++ coverage: [../sessions/tier-work-resume.md](../sessions/tier-work-resume.md).
- **Scientific calculator clean-slate receiving case:** Issue #7 ([../proving/experiments.md](../proving/experiments.md#4-clean-slate-scientific-calculator-receiving-case-issue-7)); single scope clarification through inbox.
- **Engine integration:** `Sub0LlmEngine` / `Sub0LlmModelRegistry` ([../sessions/engine-registry-integration.md](../sessions/engine-registry-integration.md)) and async/canonical `/slots` capacity discovery (folded into U1).
- **Multi-engine ladder** — owner-approved hosted launch is built; each live run still needs the owner's request. Open: count planning calls, bind adapter content. M6 needs independent owner confirmation, revocation and provider request limits ([design](../architecture/multi-engine-backbone.md), [brief](../sessions/multi-engine-backbone.md)).

## Kits (owner, 2026-12-14)

The kit core is the only path: kits are data over built-in runners, a plan names one per node
([kit-core.md](../architecture/kit-core.md), [kits and parts](../architecture/kits-and-parts.md)). Open, in order:

1. **Planning with kits and parts** (increment 2): the planner chooses a kit per node and reuses earlier work; cross-kit checks.
2. **Terminal app kit:** drive a program through a pseudo-terminal; check screen contents, keys and exit (increment 3, with the OS
   sandbox and `cpp/library`).
3. **More web app kits:** bundled or framework apps, services with a front end, multiplayer and offline apps, other browser engines.
4. **Windowed app kit:** drive a native desktop app; check windows, input and pixels.
5. **Kit versions side by side:** installable packages, a plan naming the one it was made for; split the web kit's fake DOM and real
   browser into two versions to compare them.

**3D production and tennis:** stage the mesh and character proofs, configurable role routing and WebGL2 prototype in [the workstream brief](../sessions/3d-production-tennis.md). Next, follow the [adaptive production roadmap](../sessions/3d-production/production-roadmap.md), starting with review-led repair and then the hero character and racket.

**Visual specialisations:** prove standalone SVG and local image generation. Promote the character proof to a Kit gate and verify cross-kit artefact import in the prototype runtime. Prove image-diffusion texturing for a pinned UV/material contract, measure texture fidelity against a procedural baseline, validate PBR maps and native/GLB previews, then prove scoped material revision and agent-owned texture delivery. See
[Kit discovery and visual specialisations](../architecture/kit-discovery.md) and [3D modelling kits and interchange](../architecture/3d-modelling-kits.md).

**In house first** (owner): external kits and parts need an explicit flag and user-defined trust, and are otherwise never searched, fetched or loaded ([rules](../architecture/tool-box.md#in-house-first-owner-2026-12-14)). This comes before any external source is built.

**Windows (owner, 2026-12-14):** development here is Linux only; the kit core is set up and verified on a native Windows machine in its own session: [brief](../sessions/windows-verification.md).

**Teardown gaps (kit core step 3):** a child that starts its own session and outlives a normally exiting program is only caught by the job shim, and Ctrl+C no longer reaches the programs a run started. Both need support in Sub0Platform.

**Interaction and image capture (owner, 2026-12-14; after the kit core):** the browser helper can already click, type and take screenshots from inside a test. Still to design:
- A worker or reviewer drives the running app and looks at it, not only through tests written beforehand.
- Screenshots and short frame sequences are kept as evidence with each verdict, and shown in the portal and the report.
- A model that reads images judges layout, appearance and play; comparisons against accepted images catch regressions.
- The same for terminal screens and native windows, through their kits.
- Review and testing through capture and control: scripted control of a running app, and a dry run that exercises it before anything is judged.

**Per-test limit on Node 22 (2026-12-15):** Node 22 and older limit whole test files, so the web runner asks for no limit there and the run's deadline is the only one.

**Test hygiene (2026-12-15):** `test_idle` failed once in a full run (daemon CPU over its one-tick limit) and passed three times alone and in the next full run. Tests also leave their directories under the build tree's `test-tmp`, gigabytes over a long session.

## Left over from the merged drafts (owner, 2026-12-15)

- **Update the CI toolchain (owner, 2026-12-15):** hosted runners lag this host (GCC 14 against 15, Node 22 against 26, no GPU render node), and
  that gap hid a red build for five pushes. Review the compilers, Node and runner images in `.github/workflows/`, move to newer versions where
  they are available, and keep one older GCC leg so the `-Werror` warnings stay caught. A newer Node also gives the per-test limit (Node 24 and up).
  Decide with the compiler-floor item below; the docs state tested versions only.
- **Prompts as files (merged from #28):** the worker, stance, canvas, planner, architect, reviewer, designer and triage prompts, the two kit discovery
  briefs, and the mends and diagnostics tables render from `registry/prompts/` and `registry/`, proven byte-identical to the code they replaced by the census
  ([prompt-sources.md](../architecture/prompt-sources.md#8-the-census-and-how-to-record-it-again)). Still prose in code (inline nudges in the agents, canvas and
  fork, architect user turns, designer clauses, daemon guidance, kit frames, wizard, CLI worker) is listed in `tests/data/prompts/p1-allowlist.txt`. The prompt
  composer that fits prompts to a context window is design only: [prompt-composer.md](../architecture/prompt-composer.md). Loop core step 9 changed wording on
  purpose (plan-4 syntax, no personas, the test-intent rule); the census was recorded again once and reviewed.
- **Kit designer ([kit-designer.md](../architecture/kit-designer.md), merged from #27):** the skeleton `kit/designer@1` is data only and its instrument was
  checked by a Node run alone. Still to do: a fixture that runs it through the gate, the owner decisions at the end of its design, a check that its
  request words ("new kit", "create a kit") do not capture triage, a `kit/runner@1` child that turns a runner request into a reviewed patch, and
  `unity/project@1` as the first project.
- **Compiler floor (merged from #21):** no compiler or version floor is enforced; the docs say the tested versions only. Decide whether to enforce one in
  `CMakeLists.txt`. Clang 19 is claimed by the shared workflow and not verified on this host.
- **Documentation review remainder ([issue #19](https://github.com/CraigHutchinson/Sub0Squad/issues/19), closed):** merged drafts settled D1, D6, D7,
  D10, D11, D13, D16, C1 to C10, C19 and C21. Open: D2 (`decisions.md` shows unbuilt designs as active), D3 (the CLI parity checker cannot see flags),
  D4 (broken anchor and checker slug), D5 (MCP version story), D8 (README build), D9 (uncited issues), D12 (size-budget claims), D14 (stale brief
  status lines), D15 (effectiveness framing), the gaps G1 to G15 (portal HTTP surface, worker verbs, environment variables, process-file and
  versioned-format references, directory and header maps, adding an executor, troubleshooting, glossary, changelog) and the compaction items the drafts
  did not take. Several are outdated by the loop-core steps: re-check each against `main` before doing it.

## Vision: the tool box

- **A growing library the squad builds from (owner, 2026-12-14):** earlier squad modules, off-the-shelf code, and plugged-in sources (registries, marketplaces, GitHub search) answer a plan's subsystem needs, then get refined. Needs its own design step; first prerequisite is a module name, contract and origin in `plan.json`. Concept and prerequisites: [../architecture/tool-box.md](../architecture/tool-box.md).

## Experiments & Measurement Queue

- **Core queue E1–E10:** [../proving/experiments.md](../proving/experiments.md#5-experiment-queue-e1e10) owns the queue.
- **T0 reasoning & workflow seams:** structured alternatives, compact repair context, scratch checks ([../sessions/canvas-reasoning-workflow.md](../sessions/canvas-reasoning-workflow.md)); GitHub Issues #3 (workflow extension seams), #4 (prompt restatement diagnostic), #6 (staged unary-minus proving grounds). Issue #2 and progress-gated turns are absorbed by the loop core.
- **Issues layer A/B:** off vs adaptive (`SUB0SQUAD_ISSUE_LAYER=0|2`) and inline (`SUB0SQUAD_ISSUE_INLINE=0|3`) on clipped cases (`bugs-10`+, n=10).
- **Metrics & reconciliation:** per-session ledger rows with `purpose`, 2% engine reconciliation, engine ticks, `sub0squad metrics`, Craft Score ([../proving/metrics.md](../proving/metrics.md)).
- **T0 DAG Step 5:** switch `GATE` to tops + `RELEASE` to all 30 nodes, wire `REQUIRES` in `gate_t0.py` ([../proving/block-proving-grounds.md](../proving/block-proving-grounds.md)).
- **Tool surface:** production canonical 5-op table, `--encoding native` arm, multi-address & blind adoption cases ([../tooling/tool-surface.md](../tooling/tool-surface.md)).

## Later, Platform & Quality

- **Intermittent test flakes under load:** `test_planner` and `test_e2e` each failed once under load and passed on rerun—capture full output if either recurs.
- **Portal:** work overview slices 3–4 and the provisional [responsive workflow workspace](../architecture/portal-work-overview.md#responsive-workflow-workspace-provisional-design-2026-12-19), including lifecycle/recovery actions and gate evidence at phone, tablet and desktop widths; remote summary viewer rebased onto front door ([../sessions/portal-access.md](../sessions/portal-access.md)). Measure status and refresh overhead on the large `lylat-wars-3d/run-2` ledger (796 MB of orchestration events at failure). Continue the Canvas backbone's incremental journal/source adoption and shell layout with a real large-run fixture.
- **Single remote Squad portal (owner, 2026-12-20):** the compact live native provider, loopback gateway and approved outbound publisher now feed an owner-private Android Site verified by hosted readback, including active jobs and advancing tokens. Continue the mobile receiving check, host-reboot recovery, evidence coverage and optional installability. See [remote portal access](../sessions/portal-access.md) for the receiving sequence and field boundary.
- **Hosted pause and recovery (observed in `lylat-wars-3d/run-2`):** jobs queued before pause were subsequently refused at the hosted launch guard, consuming attempt history. After recovery the CLI retry reset the then-failed nodes, but another 17 nodes exhausted attempts left from the outage. Preserve queued work on pause, avoid charging retries when the engine is unavailable or the workflow is paused, and prove pause/drain/resume with a saturated scripted engine and retained accepted nodes. Live status also timed out while the daemon continued accepting nodes; the journal remained readable. Include a large-plan fixture and measure portal/CLI status latency during progress.
- **Shift-left failure review:** [targeted evidence and recovery increments](../proving/shift-left-failure-review.md) cover eleven terminal failures, subject provenance, browser and dependency observability, test-owner routing and measured 64K hosted worker context. Prove these on scripted faults before a wider hosted recovery.
- **Test lifecycle (observed in `lylat-wars-3d/run-2`):** `test-app-rendering-renderercore` and `test-app-menus-overlay` both exhausted their gates on timeout. Their tests repeatedly overwrite `page = await openPage(...)` and only close the last page in an `after` hook, without awaiting close. The helper shares Chrome but each live page retains a browser context and HTTP server. Provide a test-scoped page helper that registers awaited cleanup on allocation, update both web kit briefs, detect incomplete cleanup in test review, and reproduce the timeout with multiple failing browser tests against stubs. `test-app-flightcontroller-barrelroll` also imports `beforeEach` but never registers it; tests reuse the implementation's singleton across cases, so cooldown and roll state leak between tests. Prove independent case setup for stateful modules and dependency-aware test coverage using actual imported implementations, beyond recording dependency edges.
- **Design responsibility overlap (observed in `lylat-wars-3d/run-2`):** compare the declared ownership and contracts for `app-flightphysics` / `app-flightcontroller-physics`, `app-flightauthority` / `app-flightcontroller-authority`, `app-hudreticle` / `app-hud-reticle`, `app-huddegradation` / `app-hud-degradation`, and `app-audiospatial` / `app-audio-spatial`. Card goals overlap in momentum integration, authority blend, reticle modes, damage effects and spatial audio. The 117 implementation leaves and entry's 116 upstream implementations make redundant branches expensive to discover at final wiring. During design and plan review require a single implementation owner per behaviour, explicit wrapper/delegation contracts when responsibilities are layered, and a trace from requested behaviour through the entry to its owner. Judge structural coherence and reachability instead of imposing a module count ceiling.
- **Cancelled workflows have no supported restart: fixed in G1a (2026-12-21)** — `down` now pauses, `resume` re-opens cancelled, `retry` takes `root.STEP`. Still open from G1a's review: a job cancelled by `down` is not a failed attempt for the budget but still moves its item to the next attempt number and leaves a cancelled failure record (lost jobs rerun in place; cancelled ones do not); `project wait` exits 0 for `paused`, so a `down` interruption reads as success to a script.
- **Observable-to-evidence matrix (observed in `lylat-wars-3d/run-2`):** `design-vision.md` listed 36 `Observable:` behaviours; the project checks held 4 generic rubric lines and 3 journeys, so enemies, weapons, boss, touch, pause and demo were never exercised, and the report said "all 234 items accepted; 1764 tests pass" after validation ended unresolved. Derive one journey or check per observable, publish a `proved | failed | not exercised` matrix, and make the final report and `deliverables.json` summary quote it. Add a corridor-mesh contract test (chunk covers its declared Z range, finite, floor and ceiling have width, ends join) against the real consumer. Evidence and playtest: [../proving/lylat-iteration-target.md](../proving/lylat-iteration-target.md).
- **Reachability satisfied by imports, not use (observed in `lylat-wars-3d/run-2`):** `app-gameloop-main.js` imports 85 modules and 273 names but references about 30; the strict drive's "unreachable module" diagnostic was met by importing `app-audiospatial.js` and calling it with the wrong object, which throws every frame in a real browser and freezes the loop. The headless drive had no `AudioContext`, so that path never ran. Gate on consumed bindings (an imported name referenced and its result used), run the drive with a stubbed audio context, and fail on any uncaught frame-loop exception. Repair rounds also stagnated (score 9 to 9, 8 to 8) because the audit gave a likely cause but no structure; supply a scene-graph group census, registered versus declared frame-director steps and the live input state to the repairer.
- **Testable construction contracts (observed in `lylat-wars-3d/run-2`):** the enemy health card specifies an internal entity map and three query/damage exports, but omits the callable registration path. Its accepted test uses the real state-machine factory then tries five possible registration method names. A test can only prove a concrete public interface when the card names setup/reset as well as behaviour. Route missing setup observables back to the architect and verify the revised card and tests without speculative alternate API names; fixture a stateful consumer whose upstream entity really exists.
- **Codebase & CI hygiene:** migrate remaining `printf` calls to `std::format`/`std::print` layer-by-layer (kernel upward until `git grep printf` is empty); migrate HTTP to Boost.Beast + Asio behind `IHttpFront`/`IHttpClient`; split `test_workflow.cpp` (795 lines; `client.cpp` is 70 and the portal already split into `portal_*.cpp`); MSVC domain build & ASan/UBSan/TSan/clang-tidy CI; seeded-fault campaign (`registry/faults/*.json`, `--inject`); fix `scripts/campaign.py` `mem_available_mib()` 1 TiB Windows fallback once `Sub0Platform` Python host module lands.
- **Unbuilt process features:** `Plan::extended`, timeboxes, `--capacity-classes`, auto-scaling in harness, larger sandbox project (knowledge store).
- **Sibling repositories:** `Sub0Canvas` gaps CG1–CG11 ([../sessions/unified-workflow.md](../sessions/unified-workflow.md)) and FD1–FD13 ([../sessions/canvas-front-door.md](../sessions/canvas-front-door.md)); `Sub0Platform#1` owns cross-repo platform moves (and unmerged branch `docs/platform-agent-summary`); `Sub0LlmEngine` CI failing on every leg at "C++ fixtures match the reference" (since 2026-11-24) + Qwen3.8-27B CUDA fault brief; `Sub0Pub` CI failing on `main` (instruction budgets + collapse-evidence); `Sub0Llm` FetchContent→CPM & issues #100/#101.
- **`test_loop_cases` fails at `main` (found 2026-12-21 during G1a):** the 12.11 'lost twice' case, `tests/test_loop_cases.cpp:115`, `held.node("test-engine")->pass == 1` is false; it fails identically with the G1a changes stashed, so it predates them. Needs its own look (the pass counter after two lost authors).
- **A harness-fault pause of a root step has no bare route (G1a review, 2026-12-21):** a root-step job with a harness failure class pauses the workflow (`src/workflow_jobs.cpp:833`); `project resume` resets nothing so it pauses again, and bare `project retry` skips the voided attempt. `project retry ID root.STEP` works but is not what the message says. Predates G1a. Also: `doneByState` matches the predicate text, so a combined predicate such as `plan.present and job(x).succeeded` is refused while the plan exists.
- **`plan-review.json` does not mark plan-polish rounds (G1d review, 2026-12-21):** polish rounds share the `rounds` array and record verdict `accept` by default (`src/planner.cpp` ~968), so neither acceptance nor the open findings at acceptance can be read from the file; the plan benchmark cannot judge 'went on with open majors' offline. Mark each round with a `kind` (`review`/`polish`) and the final acceptance state.
- **One source for the canvas edit syntax: blocks done, the rest open (2026-12-21):** SEARCH/REPLACE, SYMBOL and FILE come from Sub0Canvas `reply_forms.hpp`. Still to move: LINES and AFTER, READ, CONCERN and the antigravity adapter's copy (`validation/antigravity_sandbox/squad_adapter.py`).
- **Census goldens went stale unnoticed (2026-12-21):** four census tests failed on `main` for days (prompts changed by a0b60080 and later without a re-record) and nothing tied the failure to a change. The census doc now says a re-record with its diff is part of a prompt change; consider running `-R census` in the quick tier.
- **Tests mapped to the files and areas they cover (2026-12-21):** tests carry a tier and an area label (`cmake/TestTiers.cmake`) but no record of which source files, prompt files or registry areas each one exercises, so a change cannot select or gate its related tests, and a stale golden (the census) goes unseen until a full run. Add a covers-map (test to path globs, checked by a structure test that every source and prompt file has at least one test) and a `changed-files to tests` selector for the quick tier and for review packets (`validation/g1_review.py`). Prerequisite thinking: the prompt composer and context construction ([prompt-composer.md](../architecture/prompt-composer.md), design only) decide how prompt sections are organised into a module; organise the prompt files and their census cases by that module boundary first, so the covers-map follows sections, not today's file layout. The canvas edit-syntax single source (section 9 of prompt-sources.md) is the first section to move.
- **Prompt text still in code (2026-12-21):** the sweep ([prompt-remnants](../proving/prompt-remnants-2026-12-21.md)) lists 81 rows of prompt text and 108 of machine-built feedback in `src/` (unverified beyond the sweep's own tracing; canvas turn loop, fork, planner and architect repair turns, designer messages, decider briefing hold the most; `useVisibleRangePrompt` still rewrites a rendered prompt by substring). Extract by unit, one reviewed census diff each, after the composer module boundary is decided. Each new file gets a row in `registry/prompt-index.md`.
- **Prompt changes proposed from the e2e failures (2026-12-21):** [prompt-review-e2e](../proving/prompt-review-e2e-2026-12-21.md), ranks A to C, none applied yet. Start with rank A (plan-review routing and severity, composition category, entry-module call list, Kit-neutral shared text); apply in review rounds and mark those that need a live run.
- **Journeys past the runner limit are dropped silently (2026-12-21):** `project-checks.json` keeps the first 8 journeys and 25 steps (`src/runner_node.cpp`); the audit prompt now says so, but the drive should report the rest as not exercised (fail closed). G2 replaces the slicing.
- **Reply syntax and tool calling (2026-12-21, owner: canvas syntax may change to suit the squad):** observed reply-shape failures are a missing end marker refusing a whole reply (turns 21 and 33, above), a fenced file without its outer footer (intervention 114), and a prompt that glued two markers together (fixed, section 9 of prompt-sources). Candidates, to be measured on a live run before any change: treat a following header or end of reply as an implied end (in the parser), accept a fenced block, or offer the edit forms as tool calls with structured arguments on engines that support them, keeping the text forms for those that do not. No engine call in `src/` sends tool definitions today.
- **No line-count limits (2026-12-21, owner):** line counts punish short lists and reward cramming; express each limit as a size or token budget or a structural rule. Still line-based: Sub0Canvas `turn_control.hpp` `maxSearchLines` 40 and `maxEditLines` 100 (runaway guards), `outline.hpp` read answers `maxLines` 160, `review_commands.hpp` `maxSummaryLines`; Squad `src/test_report.cpp` `kMaxLines` 12, the 16-line excerpt in `src/fork.cpp`, `skeletonMaxLines` in `fork.hpp`. Removed from prompts: the 30-line stub, 80-line small-file and 15-line SEARCH wording.
- **Regression fixture for a refused runner thread (intervention 146):** needs an injectable thread factory in the daemon, or a test under a tight `ulimit -u`, to prove a job fails instead of the daemon ending. Also cap hosted concurrency by the threads the host has free.
- **The default real-model process reviews no plan (2026-12-21):** `do` with `--agent llm` selects `planned@2`, whose planner step passes no `--plan-review`; the flight-slice proving planned it in 2 turns with hollow acceptance and contract contradictions that review catches. Make plan review part of the default (or the default `full-polish`), after measuring its cost on a small request.
- **A gate that could not start its browser is judged as a failed test (2026-12-21):** `spawn /usr/bin/google-chrome EAGAIN` was recorded as `format_error` / `test_failure` and spent the pass, although the run report marks the test `infra:true`. An infrastructure failure must not burn a pass or send tests back to their author.
- **A dispute loop can spend a tester's whole budget (2026-12-21):** `test-app-core`, `-camera`, `-corridor` and `-ship` reached 10 to 11 passes because each failing developer attempt disputed the tests; cap disputes by evidence (the same contract clause disputed twice goes to the parent).
- **`project retry` leaves a node's blocker requests open (2026-12-21):** the retried node shows `held` with 0 passes until each request is answered by hand. Retrying a node should close its own blockers (recording the retry as the answer).
- **A plan can name a behaviour nothing performs (2026-12-21):** the flight slice's corridor contract recycled ribs past a threshold while nothing moved them, and plan review passed it. Candidate: the reviewer traces each "when X passes Y" clause to the clause that changes X.
- **A worker can spend a whole reply reasoning and write no file (2026-12-21):** `reply lacked: <file>` repeated seven times with the same prompt. A retry after a reply with no file should say so and ask for the file first, or the engine's reasoning be capped apart from the reply.
- **`intent: preserve` on a module with only a stub (2026-12-21):** a tester marked a test of a new module as preserving behaviour; the gate then fails it on the stub and the pass is spent. A node whose files are all scaffold stubs has nothing to preserve: treat `preserve` as `new` there, or refuse the word before the gate runs.
- **The fake DOM is still more lenient than a browser (2026-12-21):** `getElementById` creates a missing element instead of returning null, so code that looks up an id nothing creates passes its tests. Return null and let a test add what it needs.
- **Journeys assert change, not magnitude (2026-12-22):** a 70 degree bank and a touch drag moving the ship 0.1 units passed every test and journey. The audit prompt should ask for a measured bound (how far, how much) per movement obligation, and the visual rubric should name it.
- **Owner guidance that contradicts a card loses silently (2026-12-22):** guidance on a node asked for a different touch scale than its contract wrote; tester and developer followed the contract and passed. Guidance that changes behaviour should amend the card (as a plan-review finding now does), or be refused as contradicting it.
- **Visual evidence (2026-12-22, owner direction):** replace the colour-count gate; see [sessions/visual-evidence.md](../sessions/visual-evidence.md).
- **The report says no agent built anything and no prompt left the machine on hosted runs (2026-12-22, audit):** `src/gate_records.cpp` counts neither the cli-adapter jobs nor the off-machine engine.
- **No enhancement phase after build (2026-12-22, checked on run-4):** node review ran 107 times (40 `revise`; 151 findings acted on as `now`), but its 68 `register` findings are consumed by nothing and do not appear in `report.md`; integration has audit and repair only. Design has no independent reviewer (design polish is the designer revising itself). Add: registered findings listed in the report, then an `enhance` root stage after validation that turns registered findings, measurement findings and unbuilt vision expansions into reviewed work items, stopping when nothing new is found; and an independent design review before polish.
- **Gate minimum test counts lowered 1,472 times in one planning run (2026-12-22):** the mend is doing the planner's work; fix the prompt or the minimum.
