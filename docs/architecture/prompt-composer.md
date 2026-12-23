# Prompt composer: design only

Status: **the composer and the canvas executor on it are built** (2026-12-23, `composer.hpp`; [canvas view adoption](../sessions/canvas-view-adoption.md) step 2); the other executors and the held-back experiments are not. Designed *(2026-12-15)*. Design by an Opus-class agent; needs the owner's go-ahead before any build. It builds
on [prompt-sources.md](prompt-sources.md) (prompt text in `registry/prompts/`), which is a precondition. Proposals marked **(provisional)**
are open to review.

## 0. Verdict

Worth building, after prompt sources and as one increment with the canvas executor as its first and proving client. Today each executor fits
its turn to the context window by hand, with its own arithmetic and its own fallback order, and nothing records what was cut. A composer
makes that one tested, pure function with a record per turn. The win is less code in the executors and more readable experiment logs. It
does not need to make the model better on its first day: at the default policy it must reproduce today's turns byte for byte.

## 1. Evidence

- **Three budget calculations, three ratios.** `canvas_agent` fits the view with `availTokens * 3.2` characters, minus fixed reserves
  (300 tokens, 1500 chars, 800 per file, a verdict cap of 2400, a read carry of 4000), and judges streamed reasoning with
  `kCharsPerToken = 3.5`. `llm_agent` repeats `contextTokens - maxTokens - 300`. `planner` has its own `promptEstimate` and
  `margin = max(kLeastMargin, ctx / 32)`. The engine can already count exactly (`engine.cpp`, `POST /tokenize`), and no fit uses it.
- **Fit by re-render.** The canvas turn renders the folded view, measures, and when carried reads do not fit, renders the whole view again
  with less room (`viewWith(availChars - readCarried.size())`). The order in which things give way (plan view to a quarter, verdict to
  2400, per-file view clamped 800-9000, carried reads clipped at 4000, footer dropped) exists only as the order of statements.
- **Per-turn system rewrites.** The canvas system message is edited each turn (fold marker wording, read allowance). The system message is
  the prefix the model server caches; a per-turn change there costs a re-read of the whole prefix on every turn where it differs.
- **History by hand.** Each executor builds `convo` itself: `llm_agent` resizes to two and appends one exchange; `canvas_agent` rebuilds the
  turn from the card, the verdict and a folded view, and appends a partial reply with a continuation; `fork`, `architect` and `reviewer`
  append a rejection and retry. The placeholders for a dropped reply ("[your previous reply was cut off ... and is not repeated here]")
  are three different sentences.
- **No record of what the model did not see.** `prompt.txt` holds the final text; which section was clipped, folded or dropped, and by how
  much, is not written anywhere. Experiment reviews ([experiments.md](../proving/experiments.md)) reconstruct it by reading.

## 2. Model

A **turn** is an ordered list of **sections**. A section is:

| Field | Meaning |
|---|---|
| `id` | Stable name (`card`, `verdict`, `view:src/calc.cpp`, `carried-reads`, `plan`, `closer`). |
| `message` | `system`, `user`, or a history slot. |
| `stability` | `static` (same for every turn of every run), `run` (same within one attempt), `turn`. The composer orders messages so a stable prefix is never interrupted by a less stable section, and reports a violation instead of silently reordering. |
| `ladder` | The forms the section can take, richest first, each a function of the room given: `full`, `folded` (draft view at a budget), `compact` (B-marker folds), `clipped(n)`, `summary` (one line: what was dropped and how to get it), `omitted` (a fixed note, or nothing). |
| `floor` | The poorest rung allowed (the card's floor is `full`; the closer's is `full`; a verdict's floor is `clipped(2400)`). |
| `priority` | Which section gives way first when the turn does not fit. |
| `pins` | Regions another section needs open (a READ answer pins lines of a view): the composer either keeps them open in the view or emits them in `carried-reads`, never neither. |

Text for every rung comes from `registry/prompts/` (prompt sources); computed bodies (a folded view, a gate clip) are values.

## 3. Fit

`compose(turn, budget, counter) -> ComposedTurn` is pure:

1. The budget is `contextTokens - maxTokens - margin`, with the margin rule defined once **(provisional: the planner's `max(least, ctx/32)`)**.
2. Render every section at its richest rung; count.
3. While over budget: step the lowest-priority section that is above its floor down one rung; recount only that section. A section whose
   rung takes a size (`folded`, `clipped`) is given the room left, so it shrinks to fit rather than in fixed steps.
4. If every section is at its floor and the turn is still over: the turn is refused with the record (an infrastructure fault, not a worker
   failure), never sent truncated.
5. Satisfy pins: a pinned region folded by step 3 is added to `carried-reads` (itself a section with a ladder).

`counter` is an interface: an exact counter backed by the engine's `/tokenize` with a per-text cache, and an estimating counter (one
calibrated ratio per engine, written to the engine profile from measurements, replacing 3.2 and 3.5). Tests use a deterministic counter.

`ComposedTurn` carries the messages and a **manifest**: per section the rung taken, bytes, tokens, and what was dropped. The manifest is
written beside `prompt.txt` in each attempt's log (`compose.json`), so a run log says "verdict clipped 9,800 to 2,400; view folded 3 of
5 bodies; read B4 carried", and replay and census can compare manifests as well as text.

## 4. Folded output and history

- **Folded views are sections.** The Sub0Canvas fold model stays where it is; the composer calls the view renderer with a room in
  characters and gets back the text and the fold markers it chose. The fold marker wording (counted, compact, full) is a property of the
  view section, chosen by policy, and the matching instruction is the same section's companion text in the system or user message
  (no `find`/`replace`).
- **History is a policy, not code per executor.** Three policies cover today's executors:
  - `rebuild` (canvas): each turn is composed fresh from state; nothing is appended.
  - `exchange` (session, architect, reviewer, fork retries): the first turn plus the last exchange; earlier exchanges are dropped.
  - `continue` (a cut-off or looping reply): the partial reply kept as an assistant prefix plus one continuation section.
  A fourth, `compact`, is the context-management gain: older exchanges are not dropped but stepped down their own ladder (`full` ->
  `summary`, written by the harness from the turn's record: "turn 3: edited src/calc.cpp LINES 40-52; gate: 2 of 9 failing") before they
  are dropped. No model call writes a summary **(provisional)**: a model summary costs a call and can be wrong, and the harness already
  knows what each turn did.
- **Simplification by de-duplication.** The composer sees all sections of a turn, so it can refuse (in tests) a turn that carries the same
  text twice, for example a READ answer that is also open in the view. Today the canvas loop does this check by string search.

## 5. Behaviour changes held back for experiments

Each is a prompt experiment (three paired iterations, rendered messages reviewed), never part of the build:

1. Move the per-turn system switches (fold wording, read allowance) into the user message, so the system prefix is cached across the attempt.
2. Use the exact counter for every fit instead of a ratio (more room on small windows; the T0 runs at `ctx 6144` are the test).
3. Turn on `compact` history for the session executor.
4. Replace the fixed reserves with ladders and floors measured from runs.

## 6. Where it lives

- Unit `composer` in `sub0squad_domain` (pure: sections, ladders, fit, manifest); the token counter interface there, the `/tokenize`
  counter beside the engine client where it is today.
- Executors (`canvas_agent`, `llm_agent`, `fork`, `planner`, `architect`, `reviewer`) declare sections and a history policy; they stop doing
  arithmetic on characters.
- Not in Sub0Canvas: the composer is about one squad turn and its budget; Sub0Canvas keeps the fold model and the edit grammar.

## 7. Build order, if approved

1. `composer` unit with a fixed counter; census of today's canvas turns through it at the default policy, byte-identical (the census of
   prompt sources extended with manifests).
2. Canvas executor moved onto it; magic constants become floors and priorities in one table.
3. Session, fork, planner, architect, reviewer moved; one placeholder sentence for a dropped reply.
4. Experiments of section 5, each with its own record.

## 8. Open questions

- Should the floors be per engine profile (a 6k window and a 128k window want different verdict floors) or per kit? Proposal: per engine,
  with a kit able to raise a floor.
- Does the hosted CLI worker (`cli-agent`) take part? It manages its own context; the composer would only build its first prompt.
