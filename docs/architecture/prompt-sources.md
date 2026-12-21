# Prompt sources: build design

Status: design by an Opus-class agent *(2026-12-15)*; the first group of prompts has moved and is proven byte-identical by the census (section 8). Proposals marked **(provisional)** are taken under "Automate with
best judgement" ([status.md](../core/status.md#5-standing-rules)). The composer that later fits these prompts to a context window is a separate,
design-only document: [prompt-composer.md](prompt-composer.md).

## 0. Problem

Every word a model reads is authored in C++ string literals spread over about twenty units: `agent_card`, `stance`, `llm_agent`,
`canvas_agent`, `fork`, `planner`, `architect`, `reviewer`, `review`, `designer`, `triage`, `briefing`, `overseer`, `daemon_governance`,
`daemon_workflow`, `kit`, `wizard`, `workflow_jobs`, `cli_backend`. The only text read from files today is the kit side files
(`registry/kits/*/*/{brief,facts,plan,discovery}.md`, `@file:` in `kit.json`).

Consequences, each seen in the index of section 7:

- A prompt change is a C++ diff: reviewers read escaped, concatenated literals, and `git log` on a prompt does not exist.
- Nineteen fragments are repeated across units (section 7.2). Three copies of the plan-3 schema already disagree (`minTests` 5, 3 and 6; one partial pair since the [prompt review](../proving/prompt-review.md)).
- `canvas_agent` rewrites its own system prompt per turn with `find`/`replace` on exact substrings of `kCanvasSyntax`
  (`useVisibleRangePrompt`, the `kFoldDescription` and `kReadInstruction` swaps). A wording change makes `find` return `npos`.
- `registry/mends.json` and `registry/diagnostics.json` are copied byte for byte into `src/mends.cpp` (`kBuiltin`, `kBuiltinDiagnostics`).

## 1. Requirements

| Id | Requirement | Checked by |
|---|---|---|
| P1 | Every authored prompt text of the daemon (system, user, repair nudge, guidance, packet for a model) lives in a file under `registry/prompts/`. Code passes values; it does not hold sentences. | `prompts_census` test; grep check in section 6 |
| P2 | **Byte-identical**: every rendered prompt equals what the code produced before the move, for every case of the census. The `closed` stance is the wording of every run up to 2026-12-01 and must not move by a byte. | `prompts_census` goldens captured before the first file moves |
| P3 | One binary: prompt files are embedded like kits (`EmbedTree`); nothing reads the source tree at run time. | `registry_files` test |
| P4 | A missing variable, an unknown partial, an unused variable passed by code, or an unclosed section is an error at render time, and every prompt file is rendered by at least one census case. | `test_prompts` |
| P5 | Discoverable: `sub0squad prompts list` names every prompt with its variables; `sub0squad prompts show <id> [--set k=v]...` renders one. | `test_cli` case |
| P6 | Identical fragments exist once (partials). Near-identical fragments are **not** merged in this increment: merging changes bytes, which is a prompt experiment ([experiments.md](../proving/experiments.md)). | Section 7.2 table, column "this increment" |

## 2. Layout

```
registry/prompts/
  common/        fragments shared by several roles (one file per fragment)
  stance/        closed, baseline, specialist x shape (files, canvas, section); push-back, role sentence, concern syntax
  worker/        session executor: system block, card, file syntax, edit syntax, repair nudges
  worker/canvas/ canvas executor: syntax, fold and read instructions, think notes, turn closers, verdict nudges
  worker/fork/   fork executor: system block, primer ask, section prompts, round prompts
  planner/       system, prose lead, kit index, user turns, repair turns
  architect/     decompose, rearchitect, answer, revise, arbitrate, rejection retry
  reviewer/      system, user, findings guidance, scope syntax
  designer/      system, sort clauses, core, user
  triage/        needs-plan packet
  briefing/      decider briefing
  guidance/      overseer, owner and planner guidance labels, tests-disputed, integration-failed
  cli/           hosted CLI worker prompt, wizard explainer
```

- One file per prompt, named for what it is, not for the function that builds it (`worker/system.md`, not `systemBlock.md`). The id is the
  path without `.md`: `worker/canvas/syntax`.
- Extension `.md` **(provisional)**: GitHub renders and diffs them, editors highlight them, and most prompts are already markdown-shaped.
- Kits keep their side files where they are (they are a kit's data, versioned with the kit). `discoveryBrief`, today inline in three
  `kit.json` files, moves to `discovery.md` beside them through the existing `@file:` form.
- `registry/mends.json` and `registry/diagnostics.json` join the embedded tree; `kBuiltin` and `kBuiltinDiagnostics` are deleted and
  `mends.cpp` reads the embedded copy (no new behaviour: `test_mends` already asserts the two are equal).
- Prompt text outside the daemon stays where it is: the Sub0Canvas library's own texts (`turn_control.cpp`, `edits.cpp`; fixed there first
  per the Sub0Canvas rule), `validation/` experiment prompts, and `claude_bridge.py`'s two transport labels.
- Not prompts, and not moved: gate verdict sentences (`verdict.cpp`), plan problem sentences (`plan_checks`, `plan_lint`, `plan_scaffold`),
  fork refusal reasons. They are diagnostics the harness computes and a model happens to read; they belong with the rule that produces them.
  **(provisional)** -- revisit if a prompt experiment needs to vary them.

## 3. Template language

A strict subset of Mustache, chosen because it is logic-less (no expressions to test), well known, and its standalone-line rule keeps
conditional blocks readable on their own lines. The renderer is about 200 lines with no dependency.

| Form | Meaning |
|---|---|
| `{{name}}` | The value of `name`, inserted verbatim (no escaping: prompts are not HTML). |
| `{{> common/reply-json-only}}` | The rendered text of another prompt file, with the same values. Cycles are an error. |
| `{{#flag}} ... {{/flag}}` | Rendered when `flag` is true or a non-empty string. |
| `{{^flag}} ... {{/flag}}` | Rendered when `flag` is false, absent from a `bool` slot, or empty. |
| `{{#items}} - {{.}}{{/items}}` | A list value repeats the body once per item; `{{.}}` is the item. Covers the `"- " + x + "\n"` joins. |
| `{{items/join ", "}}` | A list joined inline by the quoted separator (`\n` and `\t` escapes allowed). Covers `", "` joins. |
| `{{! note }}` | An authoring note: never rendered. The place for the *why* of a wording (which run, which failure), kept out of the model's context. |
| `{{{{}}` | A literal `{{` (no prompt needs one today; the census would show one). |

Whitespace rules, which make byte-identity achievable:

1. **Standalone tags**: a line holding only a section open/close, a partial or a comment tag (plus spaces) is removed with its line end.
2. **Final newline**: exactly one trailing LF of each file is dropped, so files end with a newline (repo hygiene) and still render the same as
   a literal that did not. A prompt that must end in a newline ends its file with an empty line.
3. Files are LF only (`.gitattributes`, enforced by `EmbedTree`).

Values: `PromptValues` is a map from name to `std::variant<std::string, bool, std::vector<std::string>>`. Building text in code and passing
it as one value is allowed for genuinely computed content (a folded draft view, a gate clip, a file listing); it is not allowed for prose.

## 4. Code

- New unit `prompts` in `sub0squad_domain` (beside `registry_files`, which it reads): `include/sub0squad/prompts.hpp`.

```cpp
using PromptValue = std::variant<std::string, bool, std::vector<std::string>>;
using PromptValues = std::map<std::string, PromptValue, std::less<>>;

/// Renders prompt `id` (a path under registry/prompts without ".md") with `values`. Throws PromptError on a missing value, an unknown
/// partial, a value no tag reads, or a malformed section.
[[nodiscard]] std::string renderPrompt(std::string_view id, const PromptValues& values);

/// Every embedded prompt id with the names its tags read (partials followed), sorted: what `prompts list` prints.
[[nodiscard]] std::vector<PromptInfo> listPrompts();
```

- The renderer works over a `std::span<const EmbeddedFile>` so tests can render a hand-made tree; `renderPrompt` binds it to
  `embeddedRegistryFiles()`. Parsed templates are cached per id (immutable data, built once; no mutable global state beyond that cache).
- `CMakeLists.txt`: add `registry/prompts/*` to the `EmbedTree` glob and `registry/mends.json`, `registry/diagnostics.json` to the file list.
- CLI: `sub0squad prompts list` and `sub0squad prompts show <id> [--set name=value]... [--set-list name=a,b] [--flag name]`.

## 5. Moving a builder

Each builder keeps its signature; its body becomes value gathering plus one `renderPrompt`. Conditional assembly becomes sections:

- `stanceText(stance, work, shape)`: one file per stance x shape is clearer than one file with nested sections **(provisional)**; the
  shared sentences become partials only where byte-identical.
- `canvasSystemBlock` plus `useVisibleRangePrompt` plus the per-turn swaps at the top of the canvas turn loop: one template with
  `visibleRanges`, `compactFolds`, `countedFolds`, `readsAvailable` sections. This removes the `find`/`replace` coupling. The per-turn
  system text stays per-turn (moving it to the user message is a behaviour change, see [prompt-composer.md](prompt-composer.md) section 5).
- The canvas turn closer ("Reply with the transaction that fixes EVERYTHING ...") with its three variants: one template, three sections.
- Kit text (`describeKit`, `kitPlanningIndex`, `kitPlanningDetail`): the sentence frames move; the kit's own text stays a value.

## 6. Order of work and proof

1. **Census first, no text moved.** A test-only harness (`tests/test_prompts_census.cpp`) calls every builder of section 7.1 over a matrix
   of inputs (each stance x shape x work, each planner slot count and discovery flag, each canvas flag combination, each repair-turn
   branch) and writes `tests/data/prompts/census/<id>--<case>.txt`. Existing goldens (`tests/data/planner/golden/`) are reused, not
   duplicated. Commit the census alone: it is the baseline of P2.
2. Renderer, embedding, CLI, `test_prompts` (P3-P5), with no caller.
3. Move builders unit by unit; after each, the census and the whole suite pass unchanged. A census diff is a bug in the move, never a
   golden to regenerate.
4. Mends and diagnostics de-duplication; `discovery.md`.
5. Check P1: `tests/test_prompts_census.cpp` also greps `src/` for sentence-shaped string literals over 60 characters in the moved units
   (an allowlist names the computed ones that stay), so prose cannot creep back into code.
6. Docs: this file's status, [components.md](components.md) unit list, [docs/README.md](../README.md), [cli-card.md](../tooling/cli-card.md)
   for `prompts`.

## 7. Index (2026-12-15, before the move)

### 7.1 Prompt sites

| Role | Where (unit: function or constant) | Shape |
|---|---|---|
| Worker, session | `agent_card`: `kFileSyntax`, `systemBlock`, `kEditSyntax`, `buildCard`, `answerProjectRead`; `llm_agent`: draft feedback, review findings, plan-first step, repair nudges (cut off, stopped, continue, reads used up, could not be applied, no requested files, checks failed) | static, conditional assembly |
| Stance | `stance`: `concernSyntax`, `pushBack`, `roleSentence`, `stanceText` (3 stances x 3 shapes), `concernAcknowledgement` | conditional |
| Worker, canvas | `canvas_agent`: `kFoldDescription`, `kReadInstruction`, `kCanvasSyntax`, `useVisibleRangePrompt`, `canvasSystemBlock`, `kThinkPlanNote`, `kThinkOptionsNote`, `kPlanStepNote`, restructure and cause notes, per-turn system swaps, turn closer (3 variants), carried reasoning, verdict nudges | static, in-place rewrite, conditional |
| Worker, fork | `fork`: `forkSystemBlock`, `kPrimerAsk`, page primer note, primer system, contract note, section briefs, `writePrefix`, `writePrompt`, compile and tests round prompts, identical-reply lead | static, template |
| Planner | `planner`: `plannerKitIndex`, `prosePlannerPrompt`, `plannerSystemPrompt`, user turns, repair turns, catalogue read answers | conditional |
| Architect | `architect`: decompose, rearchitect, answer, revise, arbitrate, `cardText`, `examplesText`, rejection retry | template |
| Reviewer | `reviewer`: `kSystem`, `reviewPrompt`, rejection retry; `review`: `scopeSyntax`; `briefing`: `findingsGuidance` | static, conditional |
| Designer | `designer`: `kSystem`, `kSortClauses`, `kCore`, root section and user | static, conditional |
| Guidance | `daemon_governance`: `applyGuidance` labels; `daemon_workflow`: tests disputed, integration failed; `overseer`: guidance texts | template |
| Packets | `briefing`: `buildBriefing`; `triage`: `needsPlanPacket` | conditional |
| Kit frames | `kit`: `describeKit`, `kitPlanningDetail`, `kitIndex`, `kitIndexPage`, `kitDetail`, `kitPlanningIndex` | conditional (kit text is a value) |
| CLI worker | `workflow_jobs`: cli-agent prompt; `cli_backend`: project-type suffix; `wizard`: notes explainer | template |
| Already files | `registry/kits/*/*/*.md`; `discoveryBrief` inline in `kit.json` | data |

### 7.2 Repeated fragments

| # | Fragment | Copies | This increment |
|---|---|---|---|
| 1 | plan-3 JSON schema | planner, architect decompose, triage (`minTests` 5 / 3 / 6) | three files; merged since into `common/plan-item-form` and `common/plan-item-rules` by the [prompt review](../proving/prompt-review.md) |
| 2 | testers under `tests/`, id prefixes, card budget sentence | planner, architect, triage | partial where identical |
| 3 | "Reply with ONE JSON object and nothing else" | architect x4, planner x2 | `common/reply-json-only` |
| 4 | "You are the <role> of/on a small software squad" | planner, architect x4, reviewer, stance | partial per exact form |
| 5 | "(no explanations, no markdown fences)" | worker system, fork system, canvas syntax, primer ask | partial where identical |
| 6 | CONCERN-may-come-first clause | worker, fork, canvas system | partial where identical |
| 7 | worked edit example (`src/labels.cpp`) | `kEditSyntax` (LINES), `kCanvasSyntax` (SEARCH) | two files (different forms) |
| 8 | SYMBOL edit form; fork EDIT reply tail | canvas syntax, fork system; fork x4 | `worker/fork/reply-tail` |
| 9 | "Reply with the complete content of every file" | worker system, overseer | partial where identical |
| 10 | "You have used your reads" | session, canvas | partial where identical |
| 11 | "Your reply was cut off at the token limit" | session x2, canvas; Sub0Canvas `continuationPrompt` | Squad copies only |
| 12 | "Your reply was rejected: ... Reply again" | reviewer, architect | `common/rejected-retry` |
| 13 | "keep what already works" | governance, workflow | partial where identical |
| 14 | "Worked examples ... worked out CAREFULLY" | planner x2, card, reviewer, architect | partial where identical |
| 15 | "FILE in steps, then SYMBOL edits" | canvas x3 | partial where identical |
| 16 | single-failing-input nudges | canvas x2 | two files; merge is an experiment |
| 17 | "exact interfaces ... so the other pieces fit" | stance baseline, specialist | partial where identical |
| 18 | kit brief sent to workers and to the planner | `ItemChecks::brief`, `describeKit` | unchanged (two consumers of one file already) |
| 19 | mends and diagnostics JSON | `registry/`, `mends.cpp` | embedded copy only |

### 7.3 Tests that pin wording

Byte-exact: `test_planner` goldens (`tests/data/planner/golden/*`, regenerated only with `SUB0SQUAD_WRITE_GOLDEN=1`), `test_stance` (the
`closed` texts). Substring or branch-on-text (fake engines): `test_agent`, `test_canvas_agent`, `test_fork`, `calculator_fake.hpp`,
`test_executors`, `test_single_file`, `test_reviewer`, `test_heal`, `test_ladder`, `test_judge`, `test_mends`, `test_nearpass`,
`test_project`, `test_plan`, `test_kit`; `validation/tiers/t0_sandbox.py`. A byte-identical move leaves all of them green; none is edited.

## 8. The census and how to record it again

`tests/data/prompts/census/` holds what the prompts were: the direct builders over a matrix of inputs (`test_prompts_census`) and every distinct message the fake
engines of `test_agent`, `test_canvas_agent`, `test_fork`, `test_planner` and `test_reviewer` received (`prompts_census_*`, `requests--<test>.txt`, scratch paths
replaced by `<scratch>`, numbered source views by `<view>`; for `test_fork` the system messages only, because its user turns depend on thread timing). The files were recorded from the code of `main` before any prompt moved; the architect, designer and correction-turn prompts, which no fake
engine reaches, were recorded from the text those builders held in code. The census began as the migration proof (P2: byte-identical to the code that came before). Since the move it is a **change ledger**: a prompt may change, but never unseen.
A difference fails the test until someone has read it: re-record (below), read `git diff tests/data/prompts/census`, and commit the new files with the change that caused them, so the
diff of a prompt change is part of its review. A difference nobody meant (a lost line break, a dropped paragraph) is a defect in the change, not a file to regenerate. Two
cheaper guarantees ride on the census and do not depend on the goldens being current: every prompt file is rendered by some case (P4), and `markerGlued` in
`test_prompts_census` fails any rendered prompt in which a control marker (`=== END EDIT ===`, `=== FILE: ... ===`) runs into the text after it. The element-run identity pin
([qwen-element-tests](../proving/qwen-element-tests.md)) hashes the census, so a prompt change also forces a re-pin: that is the comparability value, kept deliberately.
A stream guard is asked after every event of the engine's stream, not after every read of the client (`streamChat`): how many events one read holds depends on the host's
timing, and a loop's count in a re-prompt ("11 times") and the partial reply kept in the history would move with it (the hosted Clang job saw this on 2026-12-15).

To record the census again after such a change, build, then run this one command and read `git diff tests/data/prompts/census` before committing it:

```
SUB0SQUAD_WRITE_CENSUS=1 ctest --test-dir out/build/dev -R census
```

A case that no longer exists needs its file deleted by hand (`test_prompts_census` fails on a stale file). Without the variable the same tests compare:
`ctest --test-dir out/build/dev -R census`.

## 9. Line breaks around partials

A prompt file loses its final newline when it is read, so a partial can sit inside a line. A tag alone on its line (`{{> x}}`) takes the whole line with it, and since 2026-12-21 the
renderer puts the line break back after the partial when the partial does not end in one (`ownline` in `src/prompts.cpp`); a partial that already ends in a blank line is unchanged.
Several partials meant to be separate lines are written each on a line of its own, never `{{> a}}{{> b}}text` (that glued `=== END EDIT ====== EDIT:` into the worker prompts and ran the
quality framework into the push-back paragraph, found by re-recording the census). `markerGlued` guards the marker case.

**Open (backlog): one source for the edit syntax.** The reply grammar the models are taught (EDIT with LINES, SEARCH/REPLACE or SYMBOL, FILE with UNTIL, READ, CONCERN) is spelled out in
`registry/prompts/worker/*`, `worker/canvas/*`, the reviewer and validator prompts and the planner's FILE blocks, while the parser that accepts it lives in Sub0Canvas
(`reply_framing.hpp`, `canvas.cpp`; described in Sub0Canvas `docs/CANVAS.md` and Sub0Canvas `docs/FOLDING.md`) with no prompt text beside it. The syntax will change, so the forms should be one set of
partials generated from, or at least tested against, the parser: a Sub0Canvas-owned description of each form (a test feeds every example to `applyEdits`), included by Squad's prompts as one
partial tree, with a test that no other prompt spells a marker out.
