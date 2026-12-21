# Inline prompt remnants and registry usage index

Date of review: 2026-12-21. Read-only review: no repo file was edited, nothing was built or run.
Design referenced: `docs/architecture/prompt-sources.md` (rule P1: every authored text a model reads lives in `registry/prompts/`; code passes values and holds no sentences).

## Method

- **Part 1, remnants.** Two passes over string literals in `src/` and `include/`:
  1. literals of 50+ characters with 6+ words and a lower-case word pair (all units);
  2. literals of 20 to 49 characters with 3+ words (all units, reviewed in full for the model-facing units: canvas, architect, fork, llm, planner, validator, designer; the other units were reviewed by their enclosing function and the rows listed below).
  Each literal was mapped to its enclosing function, and the call path was traced where it was not obvious (for example `verdict` into the next `user` message at `src/canvas_agent.cpp:635`, `dispute.txt` written into the node directory, `briefing-<rid>.md` written for the decider). Rows whose line also calls `printf`, `fprintf`, `events::`, `recordVerdictInStore`, `record(` or `logf(` were marked LOG unless they are appended to a model message.
- `scripts/` and `validation/` were swept for model message construction (`"role"`, `messages`, `system`, `chat`, prompt-shaped names) and the files that build model text were read. Files with no model text (tennis, mesh assets, plan bench, most of `validation/tiers/make_t0.py` and `gate_t0.py`) were not read line by line; see section 1.4.
- Lines are `file:line` of the literal start. "Where it goes" names the message or file that reaches a model.

### Class key

- **PROMPT**: authored instruction or context wording that a model reads, held in C++. Should move to `registry/prompts/`.
- **FEEDBACK**: a machine-built message a model reads next turn (gate output, refusal, parse error, read answer, dispute file). A template candidate: the wording moves, the values stay in code.
- **LOG/UI**: printed to stderr or stdout, written to a journal or store record, a report for a person, or CLI usage. No model reads it.
- **UNSURE**: the call path was not traced to a model or to a person.

## Count table (Part 1)

Counts are table rows in section 1.1, one row per entry, counted by the class label in each row (generated from this file). A row is one literal or one block of consecutive literal lines. "Other" is a row whose label is not one of the four classes (for example `none`, `registry`, `not prose`, or `UI (...)`). Units marked LOG-only are summarised in section 1.1, not enumerated, and are not in the counts.

| Unit (`src/` or `include/`) | PROMPT | FEEDBACK | LOG/UI | UNSURE | Other | Rows |
|---|---:|---:|---:|---:|---:|---:|
| `canvas_agent.cpp` | 29 | 13 | 2 | 0 | 3 | 47 |
| `fork.cpp` | 9 | 14 | 7 | 0 | 1 | 31 |
| `architect.cpp` | 6 | 10 | 7 | 0 | 2 | 25 |
| `planner.cpp` | 9 | 13 | 6 | 0 | 1 | 29 |
| `validator.cpp` | 3 | 8 | 8 | 0 | 1 | 20 |
| `llm_agent.cpp` | 5 | 5 | 4 | 0 | 1 | 15 |
| `designer.cpp` | 5 | 7 | 3 | 0 | 1 | 16 |
| `briefing.cpp`, `verdict.cpp`, `overseer.cpp`, `daemon_governance.cpp` | 6 | 9 | 1 | 0 | 1 | 17 |
| `plan_checks.cpp`, `plan_lint.cpp`, `plan.cpp`, `plan_scaffold.cpp`, `node.cpp`, `budget.cpp`, `workflow.cpp`, `division.cpp`, `loop_engine.cpp`, `loop_process.cpp` | 0 | 15 | 4 | 0 | 1 | 20 |
| `kit.cpp`, `triage.cpp`, `moves.cpp` | 2 | 0 | 3 | 2 | 1 | 8 |
| `runner_ctest.cpp`, `runner_unittest.cpp`, `runner_node.cpp`, `runner_mesh.cpp`, `kit_gate.cpp` | 0 | 10 | 1 | 0 | 1 | 12 |
| `daemon_workflow.cpp`, `workflow_jobs.cpp` (dispute text in `daemon_workflow.cpp`) | 0 | 2 | 6 | 0 | 1 | 9 |
| `reviewer.cpp`, `review.cpp` | 3 | 1 | 2 | 1 | 2 | 9 |
| `agent_card.cpp`, `stance.cpp` | 3 | 1 | 0 | 0 | 2 | 6 |
| `wizard.cpp` | 1 | 0 | 5 | 0 | 1 | 7 |
| **Total (section 1.1)** | **81** | **108** | **59** | **3** | **20** | **271** |

Other `src/` and `include/` units are LOG-only (see the last entry of section 1.1). `scripts/` has 4 entries (section 1.2) and `validation/` 23 table rows (section 1.3); those are test tooling and are not in the table.

### Part 1 scope totals

| Area | Model-facing entries | Note |
|---|---:|---|
| `src/`, `include/` | 271 table rows | Section 1.1 (the count table above), plus LOG-only units |
| `scripts/` | 4 | Section 1.2 (test tooling) |
| `validation/` | 23 table rows | Section 1.3 (test tooling; experiment prompts) |

---

## 1.1 `src/` and `include/`

### `src/canvas_agent.cpp` (canvas worker turn loop; 20 PROMPT, 11 FEEDBACK, 12 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 82 | ` includes lines outside the numbered canvas view. Read that range or use a visible range.` | `visibleRangeRefusal`, into `rangeRefusal` (line 973) and the next `verdict`, so the worker's next `user` message | FEEDBACK | `worker/canvas/refusal-visible-range.md` |
| 95 | `For numbered replacements, use an EDIT header ending in LINES first-last, followed by source...` | `useVisibleRangePrompt` (line 89): rewrites the turn `system` text when `SUB0SQUAD_EDIT_ADDRESS=visible-range` (line 259) | PROMPT | `worker/canvas/syntax-visible-range.md` |
| 98-100 | `3. For a local edit use LINES with the visible source numbers (one number or an inclusive range).` | same as 95 (replaces the text from `3. A few lines`) | PROMPT | same |
| 104-107 | `The view shows\n  7|     count += 1;...` (worked example) | same as 95 (replaces the text up to `afterwards you are shown`) | PROMPT | same |
| 169-170 | `Before you answer, think about the problem, not the code: what is wrong or missing and why...` | `kThinkPlanNote`, appended to the thinking turn's user message (line 706; `SUB0SQUAD_THINKPLAN=1`) | PROMPT | `worker/canvas/note-think-plan.md` |
| 173-175 | `Before you answer, think in three short steps and then stop: (1) the root cause...` | `kThinkOptionsNote`, appended to the plan turn (line 700; `SUB0SQUAD_THINKPLAN=options`) | PROMPT | `worker/canvas/note-think-options.md` |
| 178-181 | `Think about the root cause, the next useful edit and the check it should satisfy...` | `kPlanStepNote`, appended to the plan turn (line 704) | PROMPT | `worker/canvas/note-plan-step.md` |
| 274 | `These files are what the workspace starts with (...): change them with edits...` / `These files are your best earlier draft. It failed:` / `These files are an earlier draft from before '...' was divided...` | first `verdict` (line 274), then the first `user` message (line 635) | FEEDBACK (fixed sentences with the gate text clipped in) | `worker/canvas/draft-seed.md`, `draft-best.md`, `draft-divided.md` |
| 314-315 | `, which exists and is not a stub. Improve it with edits instead: SYMBOL for a whole function...` | `scopeRefusalFor` (line 310 onward): refusal for a `FILE` block over an existing file | FEEDBACK | `worker/canvas/refusal-file-replace.md` |
| 331-333 | `RESTRUCTURE ALLOWED: ... so the approach itself may be wrong... You may now replace a file whole` | `widen` (line 327): appended to `verdictOut` | PROMPT | `worker/canvas/restructure-allowed.md` |
| 342 and 346 | ` tested revisions in a row have not reduced the failing tests` / ` replies in a row were stopped for growing into a rewrite` | the `why` argument of `widen` (lines 342, 346) | PROMPT (reason fragments) | `worker/canvas/restructure-reason.md` |
| 473-474 | `Review all of these errors together before you edit: several may come from one root cause...` | `causeNote`, appended to `verdict` when `SUB0SQUAD_FIXSITE=1` (lines 487, 1029) | PROMPT | `worker/canvas/cause-note.md` |
| 486 | `\nThey do not compile as they stand:\n` | `verdict`, line 486 (starting files that fail the precheck) | FEEDBACK | `worker/canvas/seed-compile-failed.md` |
| 498 | `\nThe tests were run on them as they stand and failed:\n` | `verdict`, line 498 | FEEDBACK | `worker/canvas/seed-tests-failed.md` |
| 500 | `the starting implementation fails at least three quarters of the owner tests` | reason for `widen`, line 500 | PROMPT (reason fragment) | `worker/canvas/restructure-reason.md` |
| 542-543 | `FOLDED to \`...(B5@5lines)...\`, meaning five source lines are hidden at marker B5.` / `FOLDED to \`... B5 ...\`, meaning the body is hidden in this view.` | replaces the fold description in `turnSystem` (lines 541-544; `SUB0SQUAD_FOLDS=compact-count` or `compact`) | PROMPT (experiment variant of `worker/canvas/fold-description`) | `worker/canvas/fold-description-counted.md`, `fold-description-compact.md` |
| 546-547 | `To see a hidden body, reply \`READ B5\` on its own line...` / `The read allowance is used up. Work from the source shown...` | replaces the read instruction in `turnSystem` (lines 545-548) | PROMPT (variant of `worker/canvas/read-instruction`) | `worker/canvas/read-instruction-compact.md`, `read-instruction-spent.md` |
| 563 | `\nThe current tested revision still has this failing assertion:\n` | `repairEvidence` (line 562), into the `user` message | FEEDBACK | `worker/canvas/repair-evidence.md` |
| 568 | `No file exists yet. Write every file whole: === FILE: <path> === ... === END FILE ===` | `state` when the canvas is empty (line 567), into the `user` message | PROMPT | `worker/canvas/no-file-yet.md` |
| 610-622 | `The lines you read earlier in this attempt, as they now stand...` / `... does not exist yet: write it whole with === FILE:` / `... inside a block that is never closed. Finish it by appending only what...` | `readCarried` and cut-off file text (lines 605-625), into the `user` message | PROMPT (with path values) | `worker/canvas/read-carried.md`, `worker/canvas/cut-off-file.md` |
| 636-643 | `Reply with the transaction that fixes EVERYTHING listed above (every failing test, every error...)` and the four form bullets | repair-turn closer, `verdict` (lines 636-643) | PROMPT (three variants in the design) | `worker/canvas/turn-closer.md` (sections for each form) |
| 651-654 | `\nYour reasoning in the last turn went round in a loop (` / `\nYour reasoning from the last turn is kept: it ran out before you wrote an edit.` | `carried` (lines 648-655), into the `user` message at line 635 | PROMPT | `worker/canvas/carried-reasoning.md` (sections: loop, not a loop) |
| 661-662 | `\nCarry it out now: reply with the transaction it describes...` / `\nApply the plan using the source already shown.` | `planned` (lines 659-662) | PROMPT | `worker/canvas/carried-plan.md` |
| 671-672 | `\nYour reply so far is above, rolled back to where the loop began; it is kept. Continue it from its end...` | `convo.push_back` after a loop (line 672) | PROMPT | `worker/canvas/loop-continue.md` |
| 682 | `[your reply so far is kept; it was cut off at the token limit]` | assistant placeholder message, when a prefill is not used (line 682) | PROMPT | `worker/canvas/cut-off-placeholder.md` |
| 694-695 | `\nWalk the failing input through the proposed code and check its result against the assertion.` | appended to the `user` message (lines 693-697) when `bestFailing == 1` | PROMPT | `worker/canvas/nudge-walk-input.md` |
| 699 | `\nOn a plan turn, follow the plan-only instruction instead of the transaction format.` | appended to the `system` message (line 700) | PROMPT | `worker/canvas/plan-turn-note.md` |
| 702-703 | `\nFollow the single failing input through the current code. Identify the first incorrect value...` | appended to the plan-turn `user` message (lines 701-705) | PROMPT | `worker/canvas/nudge-single-input.md` |
| 818 | `\nThis is the second loop in a row, so the reply is not kept this time: start it afresh...` | `verdict`, line 818 | PROMPT | `worker/canvas/loop-second.md` |
| 864 | `\nThe plan ran out of room. Use the current evidence and write the smallest applicable transaction now.` | `verdict`, line 864 | PROMPT | `worker/canvas/plan-cut-off.md` |
| 902-903 | `Your reads are used up, so this read was not answered. Reply now with an edit (=== EDIT: ... ===)` | `verdict` when the read allowance is spent (lines 902-903) | PROMPT | `worker/canvas/reads-spent.md` |
| 904 | `The lines you read before:\n` | `verdict`, line 904 | PROMPT | `worker/canvas/read-before.md` |
| 938-939 | `) and they have not changed since: the canvas view keeps them open from now on while it has room.` | `verdict` for an unchanged re-read (lines 938-939) | PROMPT | `worker/canvas/read-unchanged.md` |
| 944 | ` : there is no such issue (` | read of an unknown issue, `verdict` | FEEDBACK (not traced in full) | `worker/canvas/read-no-issue.md` |
| 952-954 | `You have used your reads: your next reply MUST be an edit...` / `Now reply with your edit.` / `The lines you asked to read:\n` | `verdict` (lines 952-954) | PROMPT | `worker/canvas/read-answer.md` |
| 964 | `Your reply was cut off at the token limit before it held an edit. Write less.` / `Your reply held no transaction. Reply with one transaction...` | `verdict` (line 964) | PROMPT | `worker/canvas/no-transaction.md` |
| 985-987 | `These parts of your reply did not apply (the rest did):\n` / `the transaction changes nothing: the files are exactly as before` / `no part of it applied:\n` | `refusal` (lines 978-987), into `verdict` | FEEDBACK | `worker/canvas/refusal-applied.md` |
| 1000 | `Your transaction was REFUSED and nothing changed: ` / `\nThe files are as shown below. Reply with a corrected transaction.` | `verdict` (line 1000) | FEEDBACK (wrapper in code, refusal value) | `worker/canvas/refused.md` |
| 1028-1030 | `Your edits were KEPT (...; nothing was thrown away), but the files do not compile yet:` / `The line numbers are those of the files shown below. Edit; do not rewrite the file.` | `verdict` for a staged revision (lines 1028-1030) | FEEDBACK (with compile output) | `worker/canvas/staged-compile.md` |
| 1048 | `Committed. Still to write (whole, with === FILE: <path> ===): ` | `verdict` (line 1048) | PROMPT | `worker/canvas/committed-missing.md` |
| 1068-1071 | `Your transaction crashed the test program before it reported results` / `Your transaction made it worse (N tests failing, M before)` / `, so the files below are back at the better revision` | `verdict` on revert (lines 1068-1070) | FEEDBACK | `worker/canvas/reverted.md` |
| 1079-1082 | `Your files were checked by running the tests and failed:\n` / `The implementation passes every other test. Preserve that revision...` | `verdict` (lines 1079-1082) | FEEDBACK | `worker/canvas/tests-failed.md` |
| 488, 493, 1056 | `the starting files were checked before the first turn...` / `committed (revision log in canvas.json)...` | `recordVerdictInStore` (store record) | LOG/UI | none |
| 781-908, 999, 1024-1025, 1083, 1095, 1098, 1120, 1141-1143 | `canvas turn %d: ...`, `size verdict: split (...)`, `done after %d call(s)...`, store and stdout lines | `printf`, `events::`, `recordVerdictInStore` | LOG/UI | none |
| 128 | regex `^      \.\.\. \(([0-9]+) lines folded: ...` | `compactFolds` (line 128): matches the fold marker text, so it is coupled to the fold wording | not prose (coupling note) | none |
| 157 | ` is absent from the current canvas view` | read answer (`addFoldReads` region) | FEEDBACK (not traced in full) | `worker/canvas/read-absent.md` |

Also: `kFoldFooter` (line 49, `(folded regions hide their lines:`) is matched by `view.find` at line 581. The footer wording is owned by the view code, not by a registry file.

### `src/llm_agent.cpp` (session worker, llm-agent; 4 PROMPT, 9 FEEDBACK, 7 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 120 | `Your best earlier draft is below. It failed:\n` / `An earlier draft from before '...' was divided is below (it may be incomplete or wrong...` | `feedback` (line 120), the first message of the attempt | FEEDBACK | `worker/feedback-draft.md`, `worker/feedback-draft-divided.md` |
| 121 | `Change only what is needed and keep everything else.` | `feedback` (line 121), with `editSyntax()` | PROMPT | `worker/feedback-draft.md` |
| 122 | `Your previous attempt produced nothing usable. Reply in the required file format.` | `feedback` (line 122) | FEEDBACK | `worker/feedback-nothing-usable.md` |
| 177-178 | `\nBefore writing any code, reply with a short plan only (at most 120 words, no code)...` / `\nNow write the complete files.\n` | plan-first step, `userFinal` (lines 177-178) | PROMPT | `worker/planfirst-ask.md`, `worker/planfirst-follow.md` |
| 200 and 255 | `[your previous reply was cut off at the token limit and is not repeated here]` / `[your previous reply was stopped and is not repeated here]` | continuation text (lines 200, 255) | FEEDBACK | `worker/cut-off-marker.md`, `worker/stopped-marker.md` |
| 289 | `\nContinue the open block and finish it with the original closing marker.` | `continueWith` (line 289), after `continuationPrompt` | PROMPT | `worker/continue-block.md` |
| 311 | `You have used your reads: your next reply MUST be an edit (=== EDIT: ... ===)...` | verdict after reads spent (line 311) | PROMPT | `worker/reads-spent.md` |
| 348 | `Your reply was cut off at the token limit before it finished. Write less...` / `Your reply contained none of the requested files.` | retry feedback (line 348) | FEEDBACK | `worker/cut-off-reply.md`, `worker/no-files-reply.md` |
| 386 | `[your previous reply is not repeated: the files as they now stand are shown below]` / `Your reply was cut off at the token limit, so the file is incomplete.` / `Your files were checked by running the tests and failed:\n` | `continueWith` (line 386) | FEEDBACK | `worker/files-as-they-stand.md` |
| 386 (short pass) | `Fix exactly these failures. ` | repair turn text (line 386) | PROMPT | `worker/repair-fix-failures.md` |
| 49, 129, 153 | `llm-agent: --stance must be baseline or specialist\n` and others | stderr usage errors | LOG/UI | none |
| 148, 415-417 | `size verdict: split (estimate ... tokens ...)` / `reply cut off at the token limit: the item is too big for one attempt` | stderr and store | LOG/UI | none |
| 309, 342, 355-357, 400, 403 | `turn %d: read request answered`, `turn %d, engine %s: %ld prompt tokens...`, `stagnated: the repair turn returned identical files`, `done after %d turn(s)...` | `printf` and `events::` | LOG/UI | none |
| 309 (short pass) | `reads used up, no repair turn used` | store text | LOG/UI | none |

### `src/fork.cpp` (fork executor; 11 PROMPT, 9 FEEDBACK, 7 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 103-111 | `You write ONE function of a file that several workers are writing at the same time...` / `Reply with exactly one edit block (a CONCERN block, described below, may co...` / `Rules. The declaration is fixed: the harness keeps the one in the file...` | `forkSystemBlock` (line 103 onward): the fork worker's `system` text | PROMPT | `worker/fork/system.md` |
| 117-126 | `Declare the STRUCTURE of each file only. Other workers write the functions...` / `@@ <the signature of ONE function...` / `Example (C++):\n=== SKELETON: src/shapes.cpp ===` | `forkSystemBlock`, the skeleton variant (lines 117-126) | PROMPT | `worker/fork/skeleton-system.md` (examples as a partial) |
| 233-236 | `\nA page (.html, .htm) is written in this skeleton IN FULL except its script...` / `Example (page):\n=== SKELETON: index.html ===` | `pagePrimerNote` (lines 233-236), into the skeleton request | PROMPT | `worker/fork/page-primer-note.md` |
| 319 | `The failing tests as they are written:\n` | fork round prompt (line 319) | PROMPT | `worker/fork/round-failing-tests.md` |
| 358 | `defined but not used` | assembly diagnostic text (line 358) | FEEDBACK (not traced in full) | none |
| 498-502 | `assembly: back to the best state (N of M tests failing)` / `the attempt ends on a worse state than it had` | stderr and store (lines 497-502) | LOG/UI | none |
| 538 | `the harness added the missing function` | section text (line 538) | FEEDBACK | `worker/fork/mend-added.md` |
| 574 | ` is neither a contract function nor declared in the file, so it has no sig...` | section refusal (line 574) | FEEDBACK | `worker/fork/refusal-no-signature.md` |
| 598-601 | `This function was MISSING from the file: the harness added its declaration.` / `This member function is DECLARED by its class in the file and nothing defines it...` | mend section text (lines 598-601) | FEEDBACK | `worker/fork/mend-missing.md`, `worker/fork/mend-member.md` |
| 630-631 | the same two sentences, in the second mend path | line 630-631 | FEEDBACK | same as 598-601 |
| 636-640 | `You plan the structure of source files for a small software squad...` / `The harness itself declares these contract functions as sections, with ex...` | the skeleton request, `system` (lines 636-640) | PROMPT | `worker/fork/skeleton-ask.md` |
| 640 (short) | `Declare the HELPER functions they need.` | skeleton request (line 640) | PROMPT | `worker/fork/skeleton-ask.md` |
| 650-669 | `the attempt's wall budget (N s) was spent before a skeleton was accepted` / `a skeleton holds declarations and @@ signature lines...` / `the reply held no === SKELETON: <path> === block for the files to write` | skeleton refusals (lines 650-669), feedback to the skeleton call | FEEDBACK | `worker/fork/skeleton-refused.md` |
| 679-681 | `contract: the skeleton of %s left N contract function(s) out; the harness...` / `class members: ...` / ` is declared more than once (overloads)` | `printf` and skeleton check text | LOG/UI (the 681 wording is FEEDBACK) | `worker/fork/skeleton-overloads.md` |
| 687-689 | `the skeleton leaves the contract function ` / `` ` declares the member function `` `` and no section defines it; write `@@ ` | skeleton check text, returned to the skeleton call | FEEDBACK | `worker/fork/skeleton-missing.md` |
| 696-700 | `fork skeleton refused: %s\n` / `[your previous reply is not repeated here]` / `That reply cannot be used:` / `\nReply again with the structure only.` | retry text (lines 696-700) | PROMPT (wrapper) and FEEDBACK | `worker/fork/skeleton-retry.md` |
| 824-838 | `the engine call failed:` / `concern(s) recorded in concerns.md` | store and stderr | LOG/UI | none |
| 847-849 | `the reply held no === EDIT: ... === block, not a file or a search edit` | refusal of a section reply (line 847) | FEEDBACK | `worker/fork/refusal-no-edit.md` |
| 864-867 | ` is held by the worker writing ` / `. Reply with your own function only` / `reply with exactly one block for ` | section refusal (lines 864-867) | FEEDBACK | `worker/fork/refusal-held.md` |
| 900-901 | `your function does not pass the check, so it was not kept:\n` / `Your function as you wrote it, with the line numbers the errors use:\n` | refusal (lines 900-901) | FEEDBACK | `worker/fork/refusal-check.md` |
| 920-935 | `committed as revision` / `kept: the function is already as written` / `after the harness applied the known fix` | store and stderr | LOG/UI | none |
| 959-968 | `(thrash: the identical reply again)` / `(progress: the first error changed)` / `What this error means and how to fix it:` / `Your reply was REFUSED and nothing changed:` / `Reply again with the corrected function:` | retry text (lines 959-968) | FEEDBACK | `worker/fork/retry-thrash.md`, `worker/fork/retry-refused.md` |
| 1009-1011 | `The file as it stands:\n` / `The functions being written, each by one worker:\n` | assembly packet (lines 1009-1011) | PROMPT | `worker/fork/assembly-packet.md` |
| 1029-1033 | `What this error means and how to fix it:` / `Your earlier reply was refused:` / `Reply with:\n=== EDIT: ... ===` | assembly retry (lines 1029-1033) | FEEDBACK | `worker/fork/assembly-retry.md` |
| 1057-1058 | ` s) was spent with sections unwritten:` / `sections never accepted:` | store and feedback (lines 1057-1058) | LOG/UI | none |
| 1085-1104 | `assembly: removed the uncalled function` / `assembly: marked the unused name` | `logf` and mends (lines 1085-1104) | LOG/UI | none |
| 1109-1122 | `the round's edits do not compile` / `GATE FAIL: the assembled file does not compile:\n` / `the assembled file does not compile:` | round verdict (lines 1109-1122) | FEEDBACK | `worker/fork/round-compile.md` |
| 1125-1177 | `The file was assembled from functions written separately. It does not compi...` / `Your function is shown open; the others are folded...` / `the gate failed with a known mechanical error...` / `The functions were written separately and merged...` | assembly round messages (lines 1125-1177) | PROMPT (wrapper) and FEEDBACK | `worker/fork/round-merged.md`, `worker/fork/round-tests.md` |
| 1149-1153 | `a file the tests cannot judge` / `the assembled file compiles but its tests fail` | round verdict (lines 1149-1153) | FEEDBACK | `worker/fork/round-tests.md` |
| 1204, 1214 | `llm-fork: --stance must be baseline or specialist` / `manager strategy: thinking on...` | stderr | LOG/UI | none |

### `src/architect.cpp` (LLM architect; 4 PROMPT, 16 FEEDBACK, 6 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 156 | `the plan has no item '` | plan check, architect revision (line 156) | FEEDBACK | `architect/item-missing.md` |
| 181-183 | `What the author objected to:\n` / `The harness's text for this pass:\n` / `Why earlier passes failed:\n` | pass context headings (lines 181-183) | PROMPT (headings of the architect user message) | `architect/pass-context.md` |
| 221-225 | `(mock parent) the contract is revised` / `(mock parent) do what the contract says` | mock architect (LOG) | LOG/UI | none |
| 258-259 | `Rewritten after failed attempts` / `(mock architect) the card is rewritten` | mock architect (LOG) | LOG/UI | none |
| 323 | `\n[Remaining evidence omitted at the context budget]\n` | `runLlmArchitect` (line 323), user message when the evidence is cut | PROMPT | `architect/evidence-omitted.md` |
| 363-378 | `Gate for selected draft pass` / `Best judged draft pass` / `Latest coherent draft pass` / `Gate test used for selected draft` / `Pinned kit brief and instrument facts` | evidence headings (lines 363-378) | PROMPT | `architect/evidence-headings.md` |
| 405-443 | `\nFailures so far:\n` / `\nParent-wide gate, reserved for integration:\n` / `\nPinned reusable test evidence:\n` / `\nWhy each attempt failed:\n` / `\nThe latest failed check:\n` / `\nThe tester asks:\n` / `\nAdaptive repair review guidance:\n` | evidence sections of the user message (lines 405-443) | PROMPT | `architect/evidence-headings.md` |
| 418-420 | `(The worked examples stay on the card whatever you write: the harness keeps...` / `\nKeep every acceptance line the work still has to meet, as written.` | rearchitect text (lines 418-420) | PROMPT | `architect/rearchitect-keep.md` |
| 436 | `llm-architect: --question must name what is to be decided` | stderr | LOG/UI | none |
| 463-482 | `waiting for the engine` / `llm-architect: engine call failed: %s` / `the reply contained no JSON object` | store and stderr (lines 463-482) | LOG/UI | none |
| 482 | `repair proposal submitted for harness validation` | store (line 482) | LOG/UI | none |
| 494 | `"values" must hold one string for each of the ...` | repair-proposal check, returned to the architect (line 494) | FEEDBACK | `architect/values-shape.md` |
| 502 | `': the test expects ` / `, the blind answer is ` | check text (line 502) | FEEDBACK | `architect/blind-answer.md` |
| 515-519 | `the harness completed the division: it forgot ` / `the proposed division is invalid:` | division check text (lines 515-519) | FEEDBACK | `architect/division-invalid.md` |
| 528-531 | `accepted: a division into ` / `proposed a division of '%s' into %zu items%s\n` | store and stderr (lines 528-531) | LOG/UI | none |
| 547 | `"decision" must be "included" or "declined"` | reply check, back to the architect (line 547) | FEEDBACK | `architect/decision-shape.md` |
| 548-549 | `"answer" is missing: tell the tester what was decided and why` / `to include, the reply needs the whole new "contract"` | reply check (lines 548-549) | FEEDBACK | `architect/answer-missing.md` |
| 550 | `the new card is over the token budget` | reply check (line 550) | FEEDBACK | `architect/card-over-budget.md` |
| 556-558 | `\nThe contract is now:\n` / `accepted: the request is` | user message heading (line 556) and store | PROMPT (heading) / LOG (store) | `architect/contract-now.md` |
| 592-593 | `the rewritten card is not valid` / `the rewritten card is over the token budget` | check (lines 592-593) | FEEDBACK | `architect/card-invalid.md` |
| 601 | `The new card does not keep these acceptance lines as written:\n` | correction message (line 601) | FEEDBACK | `architect/acceptance-kept.md` |
| 604-610 | `the rewritten card of ` / `does not keep every acceptance line as written` / `the card was rewritten after failed attempts` / `rewrote the card of '%s' (about %d tokens)` | store and stderr (lines 604-610) | LOG/UI | none |
| 614-618 | `rejected, and identical to the previous reply:` / `(sent back for a correction)` / `(no corrections left)` | store, and `(sent back...)` into the correction message | FEEDBACK (the correction text) / LOG (store) | `architect/correction-retry.md` |
| 621 | `architect/rejected-retry` (registry id, rendered at line 621) | `convo` | registry | none (already moved) |

### `src/planner.cpp` (LLM planner; 7 PROMPT, 13 FEEDBACK, 9 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 64-68 | `No kit with that exact ID. Read kit-catalogue to list the IDs.\n` / `Use SYMBOL show ID or SYMBOL list with optional filters.\n` | `readKitCatalogue` answer, returned to the planner as a read answer | FEEDBACK | `planner/read-kit-missing.md` |
| 71-74 | the same two sentences for the second answer | same | FEEDBACK | same |
| 88 | `Use task=, theme=, target=, runner=, query= or page= once each, separated b...` | catalogue read answer (line 88) | FEEDBACK | `planner/read-kit-filters.md` |
| 86 | `Use page=N with N starting at 1.\n` | catalogue read answer | FEEDBACK | `planner/read-kit-filters.md` |
| 293-300 | `llm-planner: the supplied plan is refused: %s\n` and others | stderr | LOG/UI | none |
| 328 | `: read exceeds the remaining room. Use a narrower lookup or return the plan` | read answer refusal (line 328) | FEEDBACK | `planner/read-room.md` |
| 343 | `\nThe owner's answers to the planning questions (settled; follow them):\n` | `user` message heading (line 343) | PROMPT | `planner/owner-answers.md` |
| 350-358 | `writing the plan in prose` / `\nWrite the plan in prose.\n` | stderr and `user` text (line 358) | PROMPT (358) / LOG (350) | `planner/prose-ask.md` |
| 360 | `\nThe catalogue read allowance is spent. Return the prose plan now.\n` | `user` message (line 360) | PROMPT | `planner/reads-spent.md` |
| 390-391 | `\nThe planning lead has decided the split, the contracts and the examples, ...` / `\nThe planning lead inspected these kits in the workflow snapshot:\n` | `user` message (lines 390-391) | PROMPT | `planner/lead-decided.md`, `planner/kits-inspected.md` |
| 434-436 | `\nDesign brief (obligations, end-to-end flows, shared conventions and premo...` / `\nThe module design is settled. Write a tester item and a developer item fo...` | `user` message (lines 434-436) | PROMPT | `planner/design-brief.md` |
| 587 | `Entry: include index.html in files and stub it.` | per-module plan text (line 587) | FEEDBACK (plan check) | `planner/entry-stub.md` |
| 629, 666-676 | `malformed items array` / `need >= 3 examples on both items` / `missing FILE block with export declarations for` | plan checks (lines 629, 666-676) | FEEDBACK | `feedback/plan/*.md` (section 2) |
| 719 | `Per-module plan from design.md` | plan label (line 719) | PROMPT (label read by planner) | `planner/module-plan-label.md` |
| 747 | `llm-planner: pre-review static check found %zu issue(s)...` | stderr (line 747) | LOG/UI | none |
| 819 | `\n# Unchanged Plan Items (reviewed in prior round)\n` | `user` message heading (line 819) | PROMPT | `planner/unchanged-items.md` |
| 891-895 | `verified resolved in round ` / `llm-planner: per-module plan-review round %d: %s` | store and stderr | LOG/UI (the 891 text is a store note) | none |
| 1073-1095 | `lines, not shown: no problem names it)` / `\nThe lines you asked to read:\n` / `\nThe results you asked to read:\n` / `\nThe read allowance is spent. Return the plan or requested edits now.\n` | repair turn text (lines 1073-1095) | FEEDBACK (1073, 1093) / PROMPT (1095) | `planner/repair-read-lines.md`, `planner/reads-spent.md` |
| 1085-1088 | `\n\nYou wrote the plan below (as files; ...` / `\nFix exactly these problems with the SMALLEST edits; do not rewrite what i...` / `\nThe planning lead inspected these kits in the workflow snapshot:\n` | repair turn (lines 1085-1088) | PROMPT | `planner/repair-edits.md` |
| 1141 | `the read allowance is spent (` / `free reads): this reply only reads, so it used a turn; return the plan or` | repair text (line 1141) | FEEDBACK | `planner/repair-read-spent.md` |
| 1151 | `your edits were not applied (nothing changed):` | repair text (line 1151) | FEEDBACK | `planner/repair-edits-refused.md` |
| 1160-1161 | `the reply was cut off at the token limit: reply with the complete JSON obje...` / `the reply holds no JSON object: reply with ONE plan-4 JSON object...` | repair text (lines 1160-1161) | FEEDBACK | `planner/repair-json.md` |
| 1169-1172 | `llm-planner: turn %d: the JSON was mended...` / `. Check the JSON: every string on ONE line with no double quote inside it` | stderr (1169) and repair text (1172) | LOG/UI (1169) / FEEDBACK (1172) | `planner/repair-json.md` |
| 1184-1187 | `the plan is refused:` / `the plan is refused: 'given' is for the owner's acceptance tests...` | repair text (lines 1184-1187) | FEEDBACK | `planner/repair-refused.md` |
| 1201-1203 | `the plan is valid but too serial: its expected speedup on %d slots is %.2fx...` / `. Raise it by splitting the work into more INDEPENDENT deliverables...` | `problems` (lines 1201-1203), into the repair text | FEEDBACK (bar text with computed values) | `planner/repair-bar.md` |
| 1225-1234 | `\nAudit this plan before workers start.` / `llm-planner: plan-review round %d failed: %s` | `user` message (1225) and stderr (1234) | PROMPT (1225) / LOG (1234) | `planner/review-audit-ask.md` |
| 1274-1328 | `llm-planner: plan-review round %d: %s` / `planned with the BAR NOT MET...` / `\n\nAn earlier reply was refused for these reasons; write the COMPLETE plan...` | stderr, store, and repair text (line 1305) | LOG/UI (1274, 1328) / FEEDBACK (1305) | `planner/earlier-refused.md` |
| 1332 | `llm-planner: no valid plan in %zu turn(s)` | stderr | LOG/UI | none |

### `src/designer.cpp` (LLM designer; 7 PROMPT, 6 FEEDBACK, 5 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 56 | `: every id is exactly one level below it (` | `slipsIn` problem text (line 56) | FEEDBACK | `feedback/designer/id-level.md` |
| 62 | `duplicates existing module '` ... `already needs: call ... via Needs instead of recreating it as a child` | `slipsIn` problem (line 62) | FEEDBACK | `feedback/designer/duplicate-need.md` |
| 79 | `these modules need each other in a loop: ` ... `. Needs names only what a module calls` | `slipsIn` problem (line 79) | FEEDBACK | `feedback/designer/loop.md` |
| 88 | `the words of the request` | `slipsIn` problem (line 88) | FEEDBACK | `feedback/designer/request-words.md` |
| 150-168 | `there is no ` + "`## app.core` section with a Provides line: name the shared int..." / `is provided by both` / `offer it once, from` / `the core never needs a feature` | `coreSlips` and `slipsIn` problems (lines 150-168) | FEEDBACK | `feedback/designer/core.md` |
| 240 | `\nCheck: every clause of the request is met in the assembled project\n` | `user` message (line 240) | PROMPT | `designer/user-check.md` |
| 261-289 | `ideating feature axes (round 1)` / `expanding ideation gaps & depth (round {})` / `Feature-axis ideation (round {})` | stderr, store, and progress labels | LOG/UI | none |
| 298-352 | `synthesizing design vision` / `Curated feature vision (rev 1)` / `framing design brief` / `Design brief (rev 1)` | progress labels and the brief heading read by the next call (line 352) | PROMPT (352 heading) / LOG (others) | `designer/brief-heading.md` |
| 332 | `\nProduce the design brief (including ## Kit Selection).` | `user` message (line 332) | PROMPT | `designer/user-brief.md` |
| 367-409 | `\nDesign brief (every obligation, flow, shared convention and risk must be ...` / `\nAlready owned by other modules in this design (call them via Needs; NEVER...` / `\nDecided for the whole deliverable; never a reason to divide...` / `` ` needs one kind: delivery, stack, target or licence... `` / `` ` quotes no clause of the request... `` | `user` messages (lines 367-409) | PROMPT | `designer/user-module.md` |
| 368 | `\nDivide this module into its children:\n` | `user` message (line 368) | PROMPT | `designer/user-divide.md` |
| 380 | `\nYour last reply was refused: ` | retry text (line 380) | FEEDBACK (wrapper in code) | `designer/refused-retry.md` |
| 426-445 | `stopped-by-guard design.maxCalls {}` / `no usable division: %s` / `the design does not project: %s` | stderr and store | LOG/UI | none |
| 437 | `directive-cited: its reason not to divide only restated a directive` | division check (line 437) | FEEDBACK | `feedback/designer/directive-cited.md` |
| 451-510 | `Module design ({} leaves)` / `polishing design (round {})` / `Design polish review (round {})` / `Design brief (rev {}, polished)` | labels and store | LOG/UI (labels) / PROMPT (`Design polish review` heading read by polish) | `designer/polish-heading.md` |

### `src/validator.cpp` (validation and repair; 6 PROMPT, 10 FEEDBACK, 5 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| 184 | `hunk {} did not match target file (first line: '{}')` | `applyPatchHunks` (line 184): error returned to the repair turn | FEEDBACK | `feedback/validator/hunk.md` |
| 356-380 | `{} runtime browser error(s)` / `WARNING: canvas obscured` / `WARNING: canvas blank/monochrome` / `WARNING: unreachable/dead modules:` / `project check failed:` / `visible <canvas> rendered at low backing-buffer resolution...` / `interactive page remained completely static...` | `checkDriveDefects` (lines 356-380): defect text that reaches the repair prompt | FEEDBACK | `feedback/validator/drive-defect-*.md` |
| 450-456 | `llm-validate: cannot load plan.json: %s` / `llm-validate: no runner registered for '%s'` | stderr | LOG/UI | none |
| 500-501 | `- Protected L1 unit test files:` / `- Validation rounds configured:` | brief lines (lines 500-501) | PROMPT | `validator/brief-protected.md` |
| 557 | `llm-validate: visual review (%s) skipped: %s` | stderr | LOG/UI | none |
| 589-598 | `Visual review failure (` / `visual review found blocking/major defects` / `integration/system test audit (round {})` | verdict and store text (lines 589-598) | FEEDBACK (589, 592) | `feedback/validator/visual-failure.md` |
| 637 | `=== FILE EXPORTS (body omitted,` | audit text (line 637) | PROMPT | `validator/audit-exports.md` |
| 658-665 | `llm-validate: audit round %d: %s` / `Integration/system test audit (round {})` | stderr and heading (665) | LOG/UI (658) / PROMPT (665) | `validator/audit-heading.md` |
| 705-713 | `- Status: **CONVERGED** (tests, scriptable UI checks, and visual review a...` / `- Status: No new sys-* tests...` / `- Updated project-checks.json` | the report file (`validation-report.md`) | LOG/UI (a report for a person) | none |
| 738-747 | `\nVisual review findings:\n` / `Integration/system validation failure (round {})` / `integration/system/visual validation failure` | repair feedback (lines 738-747) | FEEDBACK | `feedback/validator/repair-findings.md` |
| 761 | `repairing integration/visual defects (round {}, attempt {})` | stderr (line 761) | LOG/UI | none |
| 798-833 | `# Zoomed-In Source Lines (from your READ requests)` / `Your requested source lines are shown above under 'Zoomed-In Source Lines'.` | repair `user` message (lines 798-833) | PROMPT | `validator/repair-zoom.md` |
| 805 | `validator repair r{} a{}` | store label (line 805) | LOG/UI | none |
| 837 | `Reply contained no === EDIT: ... === or === FILE: ... === blocks (requested` | repair feedback (line 837) | FEEDBACK | `feedback/validator/no-blocks.md` |
| 850-879 | `: target file does not exist for === EDIT ===` / `Patch failed to apply:` / `No valid file edits provided.` / `Scriptable UI journey checks` | repair feedback (lines 850-879) | FEEDBACK (850, 866-867) / PROMPT (879 heading) | `feedback/validator/edit-refused.md` |
| 867 | `Refused: edits only modified protected L1 unit tests.` | repair feedback (line 867) | FEEDBACK | `feedback/validator/protected.md` |
| 894-930 | `Rolled back: edit regressed protected L1 unit tests:` / `Rolled back: edit regressed full L1 unit suite:` / `Visual review findings:` | repair feedback (lines 894-930) | FEEDBACK | `feedback/validator/rollback.md` |
| 941-960 | `- Repaired on attempt ` / `repair attempt(s) (best score:` / `re-delivering validated product` | report and store (lines 941-960) | LOG/UI | none |
| 999-1016 | `Post-build integration, drive & visual validation report` / `VALIDATION FAIL: ...` / `VALIDATION PASS: ...` | report (line 999) and stderr (1013-1016) | LOG/UI | none |

### `src/reviewer.cpp` and `src/review.cpp` (reviewer; 2 PROMPT, 4 FEEDBACK, 6 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| reviewer.cpp:77 | `Passing tests (the only evidence that a statement is met):\n` | `reviewPrompt` (line 77): reviewer `user` message | PROMPT | `reviewer/user-passing.md` |
| reviewer.cpp:92 | `Answer one SCOPE line per statement above: does the author read it the way...` | `reviewPrompt` (line 92) | PROMPT | `reviewer/user-scope.md` |
| reviewer.cpp:134-170 | `a STATEMENT line is \`STATEMENT \| a1 \| met \| evidence\` (or unmet)` / `a SCOPE line is \`SCOPE \| a1 \| same\` (or different)` / `a FINDING line has eight parts...` / `' is not one of gap, depth, more, constraint, wrong, evidence` / `an accept verdict cannot have a finding proposed now...` | `readReply` (lines 134-170): parse errors returned to the reviewer through `reviewer/rejected-retry` (line 258) | FEEDBACK | `reviewer/format-errors.md` |
| review.cpp:144-151 | `' names nothing: a statement id (a1), a root clause (R1), contract or extra` | `readFinding`: parse error for the reviewer reply | FEEDBACK | `reviewer/format-errors.md` |
| review.cpp:164, 213, 240 | `is not written in a script: the node and pass name the review` / `needs an independence (other-engine, fresh-context, mechanical)` | job-argument errors (CLI, `readReview`, `readArbitration`) | LOG/UI | none |
| review.cpp:349 | `needs an answer: tell the node what was decided and why` | `readContractChange`: job-argument error | UNSURE (the job reply may reach the architect) | none |
| review.cpp:651-658 | `Before you write any file, say in your own words what you understand each s...` / `: (what this statement asks of your files, in your words)` / `assume: (anything you take for granted...)` / `exclude: (...)` / `ask: (...)` / `Then do the work. The block is checked against the statements...` | `scopeSyntax`: the worker's scope block syntax, put in the worker's card | PROMPT | `reviewer/scope-syntax.md` (the design lists it as `reviewer/` scope syntax; no file exists yet) |
| reviewer.cpp:198-207 | `llm-reviewer: --workflow-dir, --item, --attempt and --engine are required` | stderr | LOG/UI | none |

### `src/agent_card.cpp` and `src/stance.cpp` (worker card and stance; 3 PROMPT, 1 FEEDBACK, 1 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| agent_card.cpp:118 | `\nWorked examples (facts the contract commits to: the tests and the code must both agree with them; if a test...` | `buildCard` (line 118): the worker card (`user` text) | PROMPT | `worker/card-examples.md` |
| agent_card.cpp:134 | ` are named as follows (the file itself is not shown; implement the contract so tests with these names pass):\n` | `buildCard` (line 134) | PROMPT | `worker/card-names.md` |
| agent_card.cpp:163 | `: no such file in the project ===` / `The project's files:` | `answerProjectRead` (line 163): read answer for a missing file | FEEDBACK | `worker/read-no-file.md` |
| stance.cpp:115-121 | ` recorded with this attempt; no one can answer during the attempt. Now do y...` / `the required form. Where you questioned an expectation, follow the contract...` | `concernAcknowledgement` (line 115): the text sent after a concern (`llm_agent.cpp:272`, `canvas_agent.cpp:888`, `fork.cpp:847`) | PROMPT (fixed sentences with a concern count) | `stance/concern-acknowledgement.md` |
| stance.cpp:27 | `renderPrompt("stance/concern-syntax")` | already moved (`stance/concern-syntax.md`) | registry | none |

### `src/daemon_workflow.cpp` and `src/workflow_jobs.cpp` (dispute file for the tester; 2 PROMPT, 6 FEEDBACK, 3 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| daemon_workflow.cpp:177-190 | `(no attempt of '...' reached the tests: there are no failing tests to quote)` / `Hint: assert.notDeepEqual/notDeepStrictEqual compares values...` / `Hint: Float32Array stores 32-bit floats (~7 decimal digits)...` / `' is graded by your tests and failed them even after several attempts. Some of your tests may contradict the contract.` / `Check each failing test against the contract and fix the tests that are wrong...` | written to `dispute.txt` in the node directory, read by the tester model | FEEDBACK (dispute text); the two hints are PROMPT | `feedback/dispute/test-failure.md`, `feedback/dispute/hint-deep-equal.md`, `feedback/dispute/hint-float32.md` |
| daemon_workflow.cpp:251-252 | `' (its tests over all the parts together) failed. Failures reported:\n` / `Fix your part so the combined result passes; keep what already works.\n` | written to `dispute.txt` for the part (lines 251-252) | FEEDBACK | `feedback/dispute/integration-failure.md` |
| daemon_workflow.cpp:146, 160 | `workflow %s: '%s' now waits for %s, which its tests import` / `workflow %s: test '%s' of '%s' set aside for '%s' (%s)` | `logf` | LOG/UI | none |
| daemon_workflow.cpp:257, 285 | `integration of '%s' failed: sent down to '%s'` | `logf` | LOG/UI | none |
| daemon_workflow.cpp:546-645 | `paused by request (resume with ...)` / `retry guidance must name an explicitly retried or failed node:` / `retry guidance must contain 1 to 4000 characters:` | CLI and daemon replies to the owner | LOG/UI | none |
| workflow_jobs.cpp:774-777 | `: the gate left no verdict (it was killed, or could not start)` / `could not be judged twice... Repair the cause, then answer retry; no attempt is spent.` | owner-facing text (the reason for a blocking request) | LOG/UI | none |
| workflow_jobs.cpp:873-913 | `Answer with --resolution retry to build the plan as it stands, or stop to r...` / `send the failure down to the part it points at, redo that part...` | owner-facing text | LOG/UI | none |
| workflow_jobs.cpp:1090-1312 | `asked for something it needs: the planner answers it; no rung of the ladde...` / `targeted test revision guided by adaptive repair review` / `the ladder is spent: the manager applies strategy` | `reasons` of decisions (journal), and the owner text | LOG/UI (decision reasons) | none |

### `src/briefing.cpp`, `src/verdict.cpp`, `src/overseer.cpp`, `src/daemon_governance.cpp`

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| briefing.cpp:14 | `` `. Everything needed is below; nothing else is assumed.\n\n `` | `buildBriefing` (line 14): `briefing-<rid>.md`, read by the decider | PROMPT | `briefing/decider-intro.md` |
| briefing.cpp:21-25 | `\n## Evidence (recent gate outputs, oldest first)\n\n` / `\n## What the worker last saw and answered (tail of its conversation)\n\n` | the briefing headings | PROMPT | `briefing/decider-headings.md` |
| briefing.cpp:32 | `- Give guidance in your own words: it becomes the feedback of the node's ne...` | the briefing instructions (line 32) | PROMPT | `briefing/decider-guidance.md` |
| briefing.cpp:44 | ` to fix in this one, the most valuable first. Fix these and change nothing ...` | `findingsGuidance` (line 36): appended to the worker card (`agent_card.cpp:352`) | PROMPT | `worker/findings-guidance.md` |
| verdict.cpp:100-109 | `a \`guard\` says why the test rightly passes before the change...` / `` `covers: {}` is not a statement id (a1, a2, ... or R1, ...) `` | `intentOfNotes` (lines 100-109): parse errors for the tester's test file | FEEDBACK | `feedback/gate/intent-note.md` |
| verdict.cpp:241-253 | `The tests need these names from the module (provide exactly these, with the...` / `provide exactly the names the tests import...` / `fix the first error above; the later ones may follow from it.` | `refuseGap` and `refuseCompile` (lines 237-253): gate verdicts fed to the next worker turn (`gate.txt`) | FEEDBACK | `feedback/gate/gap.md`, `feedback/gate/compile.md` |
| verdict.cpp:262-263 | `the gate could not run, and this is not the worker's fault: {}` / `provide the tool or repair the harness...` | `refuseInfra` | FEEDBACK | `feedback/gate/infra.md` |
| verdict.cpp:273-286 | `the test run ended before it reported a result; it printed:\n{}` / `a file failed while loading, so its tests did not run...` | `refuseLoad` | FEEDBACK | `feedback/gate/load.md` |
| verdict.cpp:366-388 | `write the intent as \`intent: new\`, \`preserve\`, \`fix\` or \`guard: <reason>\`...` / `\`intent: {}\` but it did not run on {}...` / `a \`new\` test must fail before the change...` / `a \`preserve\` test passes before the change...` | `intentMismatches` (lines 366-388): gate verdict | FEEDBACK | `feedback/gate/intent-*.md` |
| verdict.cpp:423-424 | `make each test do what its intent says...` | `refuseIntent` | FEEDBACK | `feedback/gate/intent-refuse.md` |
| verdict.cpp:459-490 | `write {} separate tests, one \`test()\` call...` / `if the code is right, raise a CONCERN that says which test is wrong and why` / `change the code the first failure above runs: the last repair changed nothing` / `repair only what these failures name; the rest passes.` | `judgeRun` (lines 459-490): gate verdict | FEEDBACK (the last two are PROMPT-like guidance) | `feedback/gate/run-*.md` |
| verdict.cpp:571-578 | `each says what it is for in a comment above it: \`intent: new\`...` / `Tester gate: the tests must load, number at least...` / `Developer gate: every test of the item's test files must pass...` | `describeRules` (line 568): the kit rules text, `briefing` harness facts (`daemon_governance.cpp:72`) | PROMPT (sent to the decider) | `briefing/harness-rules.md` |
| verdict.cpp:637-691 | `change only the item's own files, and write every one of them.` / `GATE PASS: {} attempt {}...` / `FIRST CAUSE: never accepted: {}...` | `judgeObserved` (lines 616-691) | FEEDBACK (637-640 is a prompt sentence in a verdict) | `feedback/gate/observed.md` |
| verdict.cpp:762 | `the verdict is not valid JSON of the expected shape: {}` | `verdictFromJson` (line 762) | LOG/UI | none |
| overseer.cpp:42-80 | `No worker can fix this: start or repair it, then answer retry.` / `The file fails while loading, before any test runs` / `Your file fails while loading, so no test ran at all` / `Most of the tests pass against the stub, so they do not exercise the contra...` / `Too many of your tests pass against the stub, so they test nothing real.` / `You wrote a file outside the files you were given.` / `The reply did not contain the required files in the required format.` / `The same tests failed with the same messages across attempts...` / `No mechanical cause was found in the failure evidence (...); the manager chooses a strategy.` | `analyseEscalation` (line 34): `triage` and `analysis` strings, written into the decider's briefing (`b.analysis`, `daemon_governance.cpp:70`), and the journal | FEEDBACK (read by the decider through the briefing; the `Your file ...` sentences are addressed to the worker) | `feedback/overseer/*.md` |
| daemon_governance.cpp:52-80 | `(no kit facts: ...)` | briefing harness facts (line 72) | PROMPT (fallback sentence) | `briefing/harness-rules.md` |

### `src/plan_checks.cpp`, `src/plan_lint.cpp`, `src/plan.cpp`, `src/plan_scaffold.cpp`, `src/node.cpp`, `src/budget.cpp`, `src/workflow.cpp`, `src/division.cpp`, `src/loop_engine.cpp`, `src/loop_process.cpp`

These are plan and node problem sentences. The design (section 2) keeps them where they are, marked provisional. They are read by a model when a plan or a revision is refused and the refusal is returned to the planner, the architect or the designer. All listed entries are FEEDBACK unless stated.

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| plan_checks.cpp:106 | `' writes can make it pass. Import the module into a page of the test's own` | `unpassablePageTest` (line 97): kit gate refusal | FEEDBACK | `feedback/plan/unpassable-page.md` |
| plan_checks.cpp:209-216 | `' (the program links the library it builds on, so the library is built firs...` / `' stub parameters the body does not read were left unnamed` | `mendPlan`: mend notes (line 127) | FEEDBACK (mend text in the plan, read by the planner) | `feedback/plan/mend-*.md` |
| plan_checks.cpp:240-312 | `' is filler, not a check or an example; state something observable or leave` / `the plan has no tester item: the work is test-first, so a tester item (one...` / `' has no acceptance: list the observable checks that say it is done` / `' has an empty contract: state the interface exactly...` / `worked examples in card.examples (one per line, input and exact result...` / `' depends on no tester item...` / `' has no gate.tests...` / `' in card.include so the developer reads the tests...` / `' is longer than 30 lines: a stub only defines each declared function...` / `\", \"content\": \"...\"} defining every declared function...` (312, LOG-flagged) | `checkPlan` (line 226): plan problems returned to the planner repair turn (`planner.cpp:1188`) | FEEDBACK | `feedback/plan/*.md` |
| plan_checks.cpp:326-334 | `'): add a scaffold file block for it that exports every name the tests impo...` / `no developer item writes index.html...` / `all of index.html with its CSS and script embedded...` | `checkWebModules` (line 326 onward) | FEEDBACK | `feedback/plan/web-modules.md` |
| plan_checks.cpp:418-445 | `' has no export declarations: export every contract symbol as a thin neutra...` / `keep stubs non-functional...` / `keep stub function bodies trivial...` | `checkWebScaffoldImports` (line 418 onward) | FEEDBACK | `feedback/plan/web-scaffold.md` |
| plan_lint.cpp:111-116 | ` % of the work): nothing runs beside it. Can part of it start earlier, for...` / `: widen the early stages (small independent work packages first)` / `: concurrency can speed this plan up by at most` | `lintPlan`/`toText`: the bar text (`lintText`, `bestLintText`) read by the planner | FEEDBACK | `feedback/plan/lint-*.md` |
| plan_lint.cpp:149 | ` files: a smaller package per file runs in parallel and fits one attempt` | `lintPlan` advice | FEEDBACK | `feedback/plan/lint-*.md` |
| plan_lint.cpp:143, 171, 180-193 | `on %d slots this plan is expected to keep them %.0f %% busy...` / `serial because the work is small...` / `levels %zu, widest %d, critical path...` | `toText` (report) | LOG/UI | none |
| plan.cpp:309-451 | `is retired: write plan-4 (a node's work is derived from its files...` / `: budget passes must be 0 to 100 and no limit may be negative` / `plan document mode must be 'exclusive' or 'shared', not '` / `' belongs to the kit or to a tester, not to the plan's scaffold...` / `': a node with no files composes other nodes' work and needs children...` / `' is not a test file...` / `' is a tester's item and cannot be divided...` | `Plan::fromJson`, `validateContracts`, `Plan::validate`, `Plan::amended` | FEEDBACK | `feedback/plan/validate-*.md` |
| plan_scaffold.cpp:44-50 | `' does not compile (a stub ignores its parameters: leave them unnamed, for...` / `the scaffold stubs do not link together...` | `checkCppInterface` | FEEDBACK | `feedback/plan/scaffold-*.md` |
| node.cpp:216-243 | `: a revision changes the contract, not the files (dividing the item does th...` / `: a revision may add constraints, never remove one` / `: a revision may narrow the budget, never widen it` / `does not let a node narrow its budget (child.mayNarrow lacks 'budget')` | `narrowingProblem`, `planNarrowingProblem` (lines 211-243): returned to the architect or the planner as a revision refusal (`daemon_workflow.cpp:278`) | FEEDBACK | `feedback/node/narrowing-*.md` |
| budget.cpp:80 | `item '{}': its {} budget of {} is over its share of {:.0f} (a node may narr...` | `budgetProblem`: returned as a revision refusal | FEEDBACK | `feedback/node/budget-share.md` |
| workflow.cpp:188-190 | `'developer' is retired: a node that writes code is routed as 'author'` / `'tester' is retired...` / `'integrator' is retired...` | `retiredRoleProblem`: plan check text | FEEDBACK | `feedback/plan/retired-role.md` |
| division.cpp:40-244 | `passes: the tests define its exports, signatures and behaviour.` / `flexible division requires an existing leaf parent so its original gate can...` / `flexible division evidence is missing or belongs to a stale parent contract` / `kit instruments are not part-owned acceptance tests` / `test path has no current pinned acceptance or given evidence` / `the test owner is no longer accepted by the workflow` | `completeDivision` and `amendFlexibleDivision`: division refusals | FEEDBACK (the division text goes back to the architect) | `feedback/division/*.md` |
| loop_engine.cpp:584-593 | `\n\nSettle these together: your answer is given to each of them...` / `' was lost twice. Repair the cause, then answer retry; nothing is spent.` | `askParentFlow`: the `--request` text of a revise job (read by the parent planner model), and the owner-facing text | FEEDBACK (584) / UI (593) | `feedback/loop/settle-together.md` |
| loop_engine.cpp:617 | `'{}': its card is estimated at {:.0f} tokens, and the work takes about {} t...` | `estimateProblem` | FEEDBACK | `feedback/loop/estimate.md` |
| loop_engine.cpp:667-1140 | `the arbitrator allows the node to go on past its pass budget` / `the arbitrator accepts the node with its deficiencies` / `accepted with deficiencies: game (unevidenced:a4), ...` / `could not be judged again twice. Repair the cause, then answer retry` | `critiqueAndDecide`, `acceptedWith`, `delegate`: decision reasons (journal) | LOG/UI (UNSURE whether the decider reads them through the briefing history; the briefing reads only the action names, `daemon_governance.cpp:76`) | none |
| loop_process.cpp:369-492 | `job.args: an argument is longer than 1024 characters` / `' must be 1 to 40 characters of a-z, 0-9 and '-'...` / `critique.reviewer 'independent' needs critique.fallback...` | `validateJob`, `LoopProcess::validate`: process-file errors | LOG/UI (config errors for the author) | none |
| loop_process.cpp:381-389 | `check the module design in --design-file and write it to <sandbox>/design.m...` / `a model divides the request into modules, one call per module that divides...` / `a model plans from the request alone: plan-4 JSON written to <sandbox>/plan...` / `the planning questions: what the request leaves open (platform, executor)...` | `stageTools`: help text for the tools a model is run with | LOG/UI (help text) | none |

### `src/kit.cpp`, `src/triage.cpp`, `src/moves.cpp` (kit and triage text; UNSURE where noted)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| kit.cpp:217 | `- \"{}\" (test files end in \"{}\"; runs in: {}): {}\n` | `describeKit` (line 210): the kit text in the planner `system` (`planner.cpp:230`) and the architect prompt (`architect.cpp:404`) | PROMPT (a sentence frame in code, the kit's own text is a value) | `planner/kit-description.md` (partial) |
| kit.cpp:607-611 | `Kits in this workflow (choose the exact ID that fits; follow any explicitly...` / `\nPossible fits for this request (inspect their constraints before choosing` | `kitPlanningIndex` (line 605): the index sent to the planner (`planner.cpp:57`), the triage packet (`triage.cpp:119`) and the designer (`designer.cpp:330`) | PROMPT | `common/kit-choice.md` (or `planner/kit-index.md` header) |
| kit.cpp:283-314 | `testerRule is retired: write "testRule": "intent"...` / `kit.json is not valid JSON of the expected shape (at {}): {}` / `unsupported kit schema '{}'...` / `kit {}: unknown test rule '{}'` | `parseKit`: kit authoring errors, LOG for the author | LOG/UI | none |
| kit.cpp:155, 394 | `'{}' is not a kit id (family/kind@version, for example web/app@1)` | `KitId::parse` (line 155) | LOG/UI | none |
| triage.cpp:91-112 | `mentions Python: the kit py/app@1 (standard library, unittest, a TAP runner...` / `a calculator with no web wording: header-only C++ sandbox project` / `') covers this task: no architect, no project manager, no frontier` / `blueprint is a single item: splitting would cost more than it saves` / `no blueprint: an architect must write the plan; DEFERRED as a file handoff` | `triage` (line 91 onward): triage reasons | UNSURE (reasons are written to `triage` JSON and the needs-plan packet; not traced to a model read in full) | `triage/reasons-*.md` (if model-read) |
| moves.cpp:55-177 | `stuck near pass: this attempt ended on the same files as the one before it...` / `first cause: a section of the file was never accepted...` / `tests of which nearly all pass are probably right: the manager applies strategy` / `interface mismatch (a name the tests need is not provided)...` / `plan phase: the item is estimated too big for one reply; this platform divi...` / `first rung: this platform divides by sections of a file...` / `near pass (at most 15 % of the tests fail): repair the best code so far ins...` | `guard*` functions: `Decision.reasons` (journal) | UNSURE (the manager is a model; the text may reach it through the decision record, not traced) | `feedback/moves/*.md` if read by a model |
| moves.cpp:220, 270 | `the table of moves must be in the order of the enum` / `the frontier stub has no reference for this item...` | static_assert and `chooseMove` | LOG/UI | none |

### `src/runner_ctest.cpp`, `src/runner_unittest.cpp`, `src/runner_node.cpp`, `src/runner_mesh.cpp`, `src/kit_gate.cpp` (gate and integration text; 9 FEEDBACK, 4 LOG/UI)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| runner_ctest.cpp:292 | `the test program {} crashed (exit code {}) before it reported a result` | `testRun`: gate text in `gate.txt`, read by the next worker turn | FEEDBACK | `feedback/gate/crash.md` |
| runner_ctest.cpp:314 | `The code does not compile, so no test could run. Fix the errors first.` | `CtestRunner` gate text | FEEDBACK | `feedback/gate/compile.md` |
| runner_ctest.cpp:442-461 | `the program crashed or tripped a sanitizer when started with no arguments` / `built WITHOUT sanitizers (this compiler has no AddressSanitizer or UBSan ru...` / `cmake -S . -B build -G Ninja && cmake --build build` | gate text (a command line the worker is told to run) | FEEDBACK | `feedback/gate/sanitizer.md` |
| runner_unittest.cpp:63 | `the file failed while loading or crashed (exit code {})` | `loadFailure` | FEEDBACK | `feedback/gate/load.md` |
| runner_unittest.cpp:109 | `The code does not parse, so no test could run. Fix the syntax first.` | gate text | FEEDBACK | `feedback/gate/compile.md` |
| runner_unittest.cpp:176 | ` tests passed over the merged project in Python development mode with warni...` | gate text | FEEDBACK | `feedback/gate/merged.md` |
| runner_node.cpp:572 | `The code does not parse, so no test could run. Fix the syntax first.` | gate text | FEEDBACK | `feedback/gate/compile.md` |
| runner_node.cpp:664-747 | `could not write the browser module resolver in runner scratch` / `This page reads local files from script, so it cannot open from disk as one...` / `node --test tests/*.test.mjs` / `node serve.mjs 8080   # then open http://12...` | gate text and delivery instructions shown to the owner | LOG/UI for the owner text; FEEDBACK for the resolver error | none |
| runner_mesh.cpp:42-137 | `The mesh kit is missing a protected driver instrument or its contents chang...` / `The selected Python could not import NumPy and Pillow.` / `The mesh proof did not produce an acceptance manifest.` / `The Blender export or one of its consumers rejected the delivered mesh.` / `Blender reopened its editable source...` | mesh gate text | FEEDBACK | `feedback/gate/mesh-*.md` |
| kit_gate.cpp:830-850 | `visible <canvas> rendered at low backing-buffer resolution relative to CSS...` / `visible <canvas> remains obscured by an interactive overlay after clicking` / `visible <canvas> rendered blank/monochrome` / `interactive page remained completely static (no post-start canvas pixel cha...` | `runIntegrate`: integration defects, which the validator reads (`validator.cpp:360-380` has the same text) | FEEDBACK | `feedback/validator/drive-defect-*.md` (a single home for both copies) |
| kit_gate.cpp:204, 281, 508, 684, 724, 751, 862 | `Next: restore the test, or record the decision in suite-removals.txt.` / `tests/a.test.mjs imports { x, y } from ../src/f.js` / `{} runtime browser error(s) on live index.html load` / `## What was built` / `INTEGRATION PASS:` / `delivery evidence must name a manifest in a product subdirectory` | gate text (204, 281, 508), report (684), stdout and store (862), delivery refusal (724, 751) | FEEDBACK (204, 281, 508) / LOG-UI (684, 724, 751, 862) | `feedback/gate/*.md` (204, 281, 508) |

### `src/wizard.cpp` (1 PROMPT, 0 FEEDBACK, 5 LOG/UI, 1 UNSURE)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| wizard.cpp:205 | `You explain the notes of a setup checklist to its owner in at most four sho...` | the wizard's model call (system text for the explainer), which the model reads | PROMPT | `cli/wizard-explainer.md` (the design lists `cli/` wizard explainer) |
| wizard.cpp:199 | `Ask the model to explain the notes of the checklist? It only explains: noth...` | question to the owner (UI) | LOG/UI | none |
| wizard.cpp:186-195 | `is NOT this machine: prompts and code would be sent to it. Use it anyway?` / `the mock agent: reference deliverables, no model, nothing leaves the machin...` / `not used: nothing is sent off this machine.` | owner questions and notes | LOG/UI | none |
| wizard.cpp:142-178 | `from here to a first finished project. Nothing is started...` / `A model server that is ALREADY running, as NAME=http://127.0.0.1:PORT/v1, o...` | help and wizard text to the owner | LOG/UI | none |
| wizard.cpp:206-207 | `the model says (advice only; the wizard runs nothing from it):` / `the model did not answer (%s); carrying on without its explanation.` | stdout | LOG/UI | none |
| wizard.cpp:92 | `no answer is left%s: the wizard stops here and changes nothing further.` | stdout | LOG/UI | none |

### `src/clarify.cpp`, `src/cli_backend.cpp`, `src/sandbox.cpp` and LOG-only units

- `clarify.cpp:139-229` (planning questions, `requestDetail`, option labels): the questions are shown to the owner (`project answers`, `request list`), so LOG/UI. One line, `clarify.cpp:214-229` ("an executor is a way of driving a model..."), is help text for the owner: LOG/UI.
- `cli_backend.cpp:648-681`: usage errors for the CLI backend: LOG/UI.
- `sandbox.cpp:63-340`: mock agents, mock reviewer and arbitrator, mend application: LOG/UI (the mock texts are the mock's own output).
- `cli.cpp`, `cli_jobs.cpp`, `cli_project.cpp`, `cli_tools.cpp`, `cmd_process.cpp`, `cmd_archive.cpp`, `first_use.cpp`, `portal.cpp`, `portal_provider.cpp`, `host_guard.cpp`, `daemon.cpp`, `daemon_jobs.cpp`, `daemon_mock_controls.cpp`, `engine*.cpp`, `blocks.cpp`, `gate_records.cpp`, `replay.cpp`, `kit_replay.cpp`, `kit_process.cpp`, `job_spec.cpp`, `worker_contract.cpp`, `fixtures.cpp`, `journal.cpp`, `paths.cpp`, `mends.cpp`, `scenario*.cpp`, `runner.cpp`, `runner_*.cpp` (usage and environment text), `qa.cpp` (`qaScan` strings 106, 140 are a model-readable suggestion only if the QA output is piped to a model; UNSURE): LOG/UI.
- `portal_provider.cpp:942`, `:1752`: the portal RPC replies to the browser: LOG/UI.
- `worker_contract.cpp:147`, `:282`: JSON shape errors for the worker's outcome: LOG/UI.
- `mends.cpp:125-203`: mend-table parse errors for the author: LOG/UI.

### `src/prompts.cpp`, `src/sub0squad.cpp`

- `prompts.cpp` is the renderer; it holds no prompt sentences. Its error messages are LOG/UI.
- `sub0squad.cpp:170-212`: the `prompts` CLI usage: LOG/UI.

### `include/sub0squad/*.hpp`

- `stance.hpp`, `review.hpp`, `recall.hpp`: flagged by the literal pass only because of comments or identifiers; no model text was found in headers.
- `prompts.hpp:3`, `:45-49`: documentation comments only.

---

## 1.2 `scripts/` (test tooling; 4 entries)

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| scripts/element_run.py:6, 184-185, 578, 697 | `refuses to start unless the identity checks pass...` / `the prompt census differs from the pin` / `a change to a prompt, kit or process needs the run...` | refusal messages to the person running the element pin check | LOG/UI | none |
| scripts/human_engine.py:90-296 | `who is asked (the system prompt's first line) and about what (the last message's first line)` / reply JSON with `"role": "assistant"` | a fake engine that lets a person answer a model call; the text is shown to a person | UI (human answers the model call) | none |
| scripts/campaign.py, start-campaign.sh, new-request.sh, new-request.ps1, squad-env.sh/.ps1, dev-env.sh, start-daemon.sh/.ps1 | `prompt '$PromptFile' was not found`, `no prompt in ...`, campaign usage | command-line and usage text | LOG/UI | none |

No file under `scripts/` builds a model message. The "prompt" words there are file names (the request text) and census names.

## 1.3 `validation/` (test tooling; 23 rows)

Test and experiment code. The design (section 2) keeps `validation/` experiment prompts outside the daemon move. The entries are listed because they are copies or siblings of daemon prompts; the proposed homes are for a decision, not a move.

| Loc | First ~80 characters | Where it goes | Class | Proposed home |
|---|---|---|---|---|
| validation/antigravity_sandbox/squad_adapter.py:23-30 | `You are one worker in a software team. Write exactly the files you are asked for, complete and working...` (`SYSTEM`; `SPECIALIST_SYSTEM` line 30 replaces one sentence) | system message for the squad-adapter worker, sent to a model | PROMPT (a copy of `worker/system.md` wording, which has drifted) | `validation/` stays; compare with `worker/system.md` |
| validation/antigravity_sandbox/squad_adapter.py:178 | `registry/prompts/worker/canvas/search-replace-syntax.md` | reads the registry file | (consumer of the registry: usage index) | none |
| validation/antigravity_sandbox/canvas_prompts.py:206-239, 365 (whole file) | `Use only the canvas MCP tools to read and edit task files.` and the clause functions | the canvas worker prompt for the Codex and Claude experiments | PROMPT (experiment) | validation-only |
| validation/antigravity_sandbox/qwen_ledger.py:78 | `Implement only {target} in {file} according to design.md. Return only the complete...` | user message to a model | PROMPT (experiment) | validation-only |
| validation/antigravity_sandbox/matrix_tools.py:175 | `prompt + " Workspace and actor are bound automatically...` | user message | PROMPT (experiment) | validation-only |
| validation/antigravity_sandbox/collection_064.py:41-85 | `Compose Codex instructions using the actual stage file and specification.` (docstring) and the `messages` user entry (line 83) | user message | PROMPT (experiment, uses `canvas_prompts`) | validation-only |
| validation/antigravity_sandbox/claude_shootout.py, codex_ledger_shootout.py | `render_prompt` callers of `canvas_prompts` | prompt files written to logs | PROMPT (via module) | validation-only |
| validation/tiers/t0_tools.py:397 | `You work on files in a shared canvas. Reply with transactions in these forms and nothing else...` (`SYSTEM_HEAD`) | system message for the tool-format tier | PROMPT | validation-only |
| validation/tiers/t0_tools.py:446-524 | `KNOW_QUESTIONS`, `SELF_PROMPT` ("Write the system prompt you would give a model that must edit files in a shared canvas..."), `ADOPT_ASK` | user messages for the tier measurement | PROMPT | validation-only |
| validation/tiers/t0_tools.py:496, 542 | `You are a helpful assistant.` | system message | PROMPT | validation-only |
| validation/tiers/t0_self_format.py:10-12 | `Revise your system prompt to include the following required operations...` (`INTEGRATE`) and `CHECK` | user messages | PROMPT | validation-only |
| validation/tiers/t0_contract.py:13-21 | `Demonstrate a literal content search for counter in src/a.cpp.` and similar task texts | task texts for the contract tier | PROMPT | validation-only |
| validation/tiers/t0_contract.py:8 | `squad_system_candidate.txt` (a file, read at import) | the system prompt under test | (a file, not inline) | none |
| validation/tiers/t0_sandbox.py:179-196, 263-266, 446-448 | `"Your reply was cut off at the token limit."` (line 448, compared to a message the canvas wrote) | the sandbox checks the canvas's own wording | coupling (a copy of the FEEDBACK text) | none |
| validation/tiers/t0_diagnostics.py:149 | `On a plan turn, follow the plan-only instruction` | checks the canvas's own wording in a diagnostic | coupling (a copy of `canvas_agent.cpp:700`) | none |
| validation/tiers/edit_address_ab.py:174-203 | `Make one minimal contiguous edit. Return exactly one edit block with no commentary.` and the feedback line (203) | system and feedback messages | PROMPT / FEEDBACK (experiment) | validation-only |
| validation/tiers/edit_address_full.py:63 | `def system_prompt(stage, arm)` | three system-prompt rounds | PROMPT (experiment) | validation-only |
| validation/tiers/run_t0_contract.py:37 | `messages = [{"role": "system", "content": system}, ...]` | reads `SYSTEM` from `t0_contract` | consumer | none |
| validation/engines/claude_bridge.py:4, 35-37 | `EVERY PROMPT IT SERVES LEAVES THE MACHINE...` (comment) and the system and turn split | transport; the design keeps the two transport labels here | LOG/UI (transport) | none |
| validation/g1_review.py:72-85 | `REVIEWER = """## Your role ...` | the reviewer prompt for one G1 phase review, sent to a model | PROMPT (validation tooling) | validation-only |
| validation/tiers/make_t0.py, gate_t0.py, product_tiers.py | task texts for plans and gate checks | plan fixtures; not read in full | UNSURE | none |
| validation/tennis/*, validation/mesh_asset/*, validation/plan_bench/*, validation/grade_*.py | no model message construction found (grep for `role`, `messages`, `chat`) | none | not prompts | none |

---

## Part 2: usage index for `registry/prompts/`

Every id below is the path without `.md`. "Rendered by" lists `renderPrompt` call sites in `src/` (and in `tests/` for the census). "Via partial" lists the `{{> }}` includes that pull the file into another prompt. Tags are the names the template reads (`{{name}}`, `{{#name}}`, `{{^name}}`, `{{name/join}}`). Partial-only files take the values of the file that includes them.

**Files nothing renders:** none. All 51 files are rendered, either directly by a call site or by a partial chain that ends at a directly rendered file. Directory layout against the design (section 2): `common/` has 5 files, `stance/`, `worker/`, `worker/canvas/`, `architect/`, `planner/`, `reviewer/`, `designer/`, `triage/`, `validator/` have files. The design's `guidance/`, `cli/`, `briefing/` and `worker/fork/` directories do not exist, and the remnants listed in Part 1 for those areas are not in the registry.

| Id | Rendered by (src) | Via partial (from) | Role that reads it | Variables (tags read) |
|---|---|---|---|---|
| `architect/accepted-modules` | `architect.cpp:303` | - | architect user text (lists the accepted modules) | `imports` |
| `architect/answer-system` | `architect.cpp:422`; census `tests/test_prompts_census.cpp:258` | - | architect (answer) system | none |
| `architect/arbitrate-system` | `architect.cpp:437`; census `:262` | - | architect (arbitrate) system | none |
| `architect/decompose-system` | `architect.cpp:404`; census `:255` | - | architect (decompose) system | `kit`, `kitText`, `testSuffix`, `cardBudget` (via `common/plan-item-rules`) |
| `architect/division-no-stub` | `architect.cpp:524` | - | architect (repair turn after a divided stub) | `problems` |
| `architect/flexible-decompose-system` | `architect.cpp:404`; census `:256` | - | architect (flexible decompose) system | `kit`, `kitText`, `testSuffix`, `cardBudget` (via partials) |
| `architect/rearchitect-system` | `architect.cpp:416`; census `:257` | - | architect (rearchitect) system | none |
| `architect/referee-system` | `architect.cpp:401` | - | architect (referee) system | none |
| `architect/rejected-retry` | `architect.cpp:621`; census `:263` | - | architect user turn (retry after a rejected reply) | `error` |
| `architect/repair-review-system` | `architect.cpp:313`; census `:259` | - | architect (repair review) system | none |
| `architect/revise-system` | `architect.cpp:428`; census `:260`, `:261` | - | architect (revise) system | `fields` (list, joined with `, `) |
| `architect/wrong-import` | `architect.cpp:526`, `:594` | - | architect repair turn (wrong import) | `problems` |
| `common/flexible-plan-item-form` | - | `architect/flexible-decompose-system:12` | architect | none (partial) |
| `common/flexible-plan-item-rules` | - | `architect/flexible-decompose-system:16` | architect | `cardBudget` (partial) |
| `common/gap-polish-framework` | - | `reviewer/system:38`, `reviewer/plan-polish-system:5`, `stance/specialist-piece:7` | reviewer; specialist worker | none (partial) |
| `common/plan-item-form` | - | `architect/decompose-system:12`, `planner/system:15`, `planner/module-card-system:8`, `triage/needs-plan:38` | architect; planner; triage | none (partial) |
| `common/plan-item-rules` | - | `architect/decompose-system:16`, `planner/system:29`, `triage/needs-plan:61` | architect; planner; triage | `cardBudget` (partial) |
| `designer/frame-system` | `designer.cpp:334` | - | designer (frame) system | none |
| `designer/ideate-converge-system` | `designer.cpp:301` | - | designer (converge) system | none |
| `designer/ideate-deepen-system` | `designer.cpp:268` | - | designer (deepen) system | none |
| `designer/ideate-diverge-system` | `designer.cpp:265` | - | designer (diverge) system | none |
| `designer/polish-system` | `designer.cpp:468` | - | designer (polish) system | none |
| `designer/system` | `designer.cpp:382`; census `:265` | - | designer system | none |
| `planner/kit-index` | `planner.cpp:57` | - | planner (kit index message) | `index` |
| `planner/module-card-system` | `planner.cpp:532` | - | planner (module card) system | none (includes `common/plan-item-form`) |
| `planner/prose` | `planner.cpp:221` | - | planner prose step (user) | `discovery`, `kitIndex`, `oneSlot`, `projects`, `slots` |
| `planner/system` | `planner.cpp:231` | - | planner system | `specialist`, `discovery`, `kits`, `kitIndex`, `slots`, `oneSlot` (+ partial tags). Note: `planner/prose.md:15` writes `{{!}}`, which the renderer reads as an empty authoring note, so it has no visible effect |
| `reviewer/plan-polish-system` | `planner.cpp:957` | - | reviewer (plan polish) system | none (includes `common/gap-polish-framework`) |
| `reviewer/plan-review-system` | `planner.cpp:829`, `:1226` | - | reviewer (plan review) system | none |
| `reviewer/rejected-retry` | `reviewer.cpp:258`; census `:264` | - | reviewer user turn (retry) | `error` |
| `reviewer/system` | `reviewer.cpp:217`; test `tests/test_reviewer.cpp:290` | - | reviewer system | none (includes `common/gap-polish-framework`) |
| `stance/concern-syntax` | `stance.cpp:27` | `stance/push-back:3` | worker (stance text) | none |
| `stance/plain-piece` | `stance.cpp:39` (dynamic `stance/plain-` + `piece`) | - | worker (baseline, piece shape) | `closed`, `verb`, `who` (+ partials `push-back`, `role-sentence`) |
| `stance/plain-section` | `stance.cpp:39` (dynamic) | - | worker (baseline, section shape) | `who` (+ partial `push-back`) |
| `stance/push-back` | - | `stance/plain-piece:2`, `stance/plain-section:2`, `stance/specialist-piece:8`, `stance/specialist-section:3` | worker | `closed`, `tester` (+ partial `concern-syntax`) |
| `stance/role-sentence` | - | `stance/plain-piece:2`, `stance/specialist-piece:8` | worker | `specialist`, `tester` |
| `stance/specialist-piece` | `stance.cpp:39` (dynamic `stance/specialist-` + `piece`) | - | worker (specialist, piece shape) | `verb`, `who` (+ partials `common/gap-polish-framework`, `push-back`, `role-sentence`) |
| `stance/specialist-section` | `stance.cpp:39` (dynamic) | - | worker (specialist, section shape) | `who` (+ partial `push-back`) |
| `triage/needs-plan` | `triage.cpp:119` | - | triage (needs-plan packet, read by a model through `needs-plan.md`) | `workflowId`, `task`, `triage`, `kitIndex` (+ partials `plan-item-form`, `plan-item-rules` with `cardBudget`) |
| `validator/repair-system` | `validator.cpp:803` | - | validator repair turn | none (includes `worker/canvas/fold-description`, `read-instruction`, `search-replace-syntax`, `worker/file-syntax`) |
| `validator/test-audit-system` | `validator.cpp:643` | - | validator (test audit) system | none |
| `validator/visual-review-system` | `validator.cpp:549` | - | validator (visual review) system | none |
| `worker/canvas/fold-description` | `canvas_agent.cpp:41` (`foldDescription()`) | `validator/repair-system:11` | worker (canvas) | none |
| `worker/canvas/read-instruction` | `canvas_agent.cpp:46` (`readInstruction()`) | `validator/repair-system:12` | worker (canvas) | none |
| `worker/canvas/search-replace-syntax` | - | `validator/repair-system:17`, `worker/canvas/syntax:3`, `worker/edit-syntax:25` | worker (canvas, edit forms) | none (partial); also read by `validation/antigravity_sandbox/squad_adapter.py:178` |
| `worker/canvas/symbol-syntax` | - | `worker/canvas/syntax:2`, `worker/edit-syntax:27` | worker (canvas, edit forms) | none (partial) |
| `worker/canvas/syntax` | - | `worker/canvas/system:1` | worker (canvas system) | `foldDescription`, `readInstruction` (partial values) |
| `worker/canvas/system` | `canvas_agent.cpp:112` | - | canvas worker system, every attempt | `brief`, `closed`, `stance`, `tester`, `foldDescription`, `readInstruction` |
| `worker/edit-syntax` | `agent_card.cpp:104` (`editSyntax()`) | - | session worker (edit block form in the card and feedback) | none (partials `search-replace-syntax`, `symbol-syntax`) |
| `worker/file-syntax` | `agent_card.cpp:72` (`fileSyntax`) | `worker/system:3`, `worker/canvas/syntax:4`, `validator/repair-system:20` | session worker; canvas worker; validator | none |
| `worker/system` | `agent_card.cpp:79` | - | session worker system | `brief`, `closed`, `stance` (+ partial `file-syntax`) |

Also in the census: `tests/test_prompts_census.cpp` renders `architect/*`, `designer/system`, `reviewer/rejected-retry`, and the stance files through its own calls (census lines 255-265 in the file). `tests/test_reviewer.cpp:290` renders `reviewer/system`.

Note on `src/designer.cpp:282`: `"designer/ideation-r{}.md"` is a file name for a saved round, not a prompt id.

---

## Notes and limits

- Not traced to a model read (UNSURE): `src/triage.cpp:91-112` reasons; `src/moves.cpp` guard reasons (they reach the journal; whether the decider model reads them was not traced); `src/workflow_jobs.cpp` decision reasons; `src/qa.cpp:106, 140`; `src/review.cpp:349`; `validation/tiers/make_t0.py`, `gate_t0.py`, `product_tiers.py`.
- Outside this repository: `continuationPrompt` and `detectRunaway` (`src/canvas_agent.cpp:683`, `:737`, `:755`; `src/llm_agent.cpp:231`, `:288`) are not defined in `src/` or `include/`. Their texts come from the Sub0Canvas library. The design (section 2) keeps those texts where they are.
- The canvas view coupling: `compactFolds` (`canvas_agent.cpp:128`) matches the fold marker text by regex, and `kFoldFooter` (line 49) is matched by string. A wording change in `worker/canvas/fold-description.md` needs a matching change in these two places.
- `src/canvas_agent.cpp:91-107` (`useVisibleRangePrompt`) still rewrites the rendered system prompt by substring (`find`/`replace`). The design (section 5) names this coupling; it is still there, behind `SUB0SQUAD_EDIT_ADDRESS=visible-range`.
- `src/canvas_agent.cpp:169-181` (the three thinking and plan notes) are `constexpr` strings, not registry files; `src/canvas_agent.cpp:636-643` (the turn closer) is a string in the code.
- `src/stance.cpp:115-121` (`concernAcknowledgement`) is a function with fixed sentences, not a registry file.
- The `validation/tiers/t0_sandbox.py:448` and `validation/tiers/t0_diagnostics.py:149` checks copy canvas wording. A change to the canvas text breaks these checks silently.
- Not checked: `tests/` (except the census call sites above), `docs/`, the generated `out/` directory.
