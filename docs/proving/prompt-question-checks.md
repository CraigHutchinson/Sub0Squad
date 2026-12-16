# Prompt question-list checks and preliminary fixes (2026-12-16)

Craig's method: first list the questions each prompt document should answer for the
agent using it — task/success, inputs and how more context is gathered, exact output,
limits/checks, missing/ambiguous handling, worked examples, failure/retry — derived
from the task and runtime, planner PR #29 as detail exemplar; then check each new
document: **A** answered / **P** partial / **U** unanswered, with evidence. Runtime
user-turn context counts but is named († = answered only there). Clean-context
subagent per role; main `78568cf`, PRs #29–#35 open drafts at check time.

This document is the summary list. The preliminary fixes derivable from code, checks,
parsers and in-repo examples are applied in the same PR that adds this file; what
needs Craig's judgement, new domain detail, or testing (paired model runs,
context-sufficiency) is listed as open follow-ups at the end, not invented.
Census/golden regeneration and paired runs are deferred before merge, as on #29–#35.

## Summary

| PR | Document | Q | A | P | U |
|---|---|---:|---:|---:|---:|
| #29 | planner/system | 26 | 7 | 15 | 4 |
| #29 | planner/prose | 24 | 5 | 13 | 6 |
| #29 | planner/kit-index | 16 | 1 | 11 | 4 |
| #30 | architect/answer-system | 15 | 2 | 7 | 6 |
| #30 | architect/arbitrate-system | 15 | 4 | 4 | 7 |
| #30 | architect/decompose-system | 16 | 4 | 8 | 4 |
| #30 | architect/rearchitect-system | 15 | 1 | 7 | 7 |
| #30 | architect/revise-system | 15 | 2 | 8 | 5 |
| #31 | designer/system | 30 | 8 | 17 | 5 |
| #32 | reviewer/system | 30 | 8 | 20 | 2 |
| #33 | triage/needs-plan | 30 | 9 | 15 | 6 |
| #34 | worker/edit-syntax | 25 | 5 | 14 | 6 |

## Cross-cutting findings

1. **Filename prefix**: only the five staged architect files began with their own
   `registry/prompts/architect/…` path. Not in originals, not in census goldens, not
   in #29 or other staged roles; renderer passes text verbatim
   (`src/prompts.cpp` renderNodes), so the model would be sent the path. Not
   load-bearing anywhere. **Fixed**: removed from all five on #30; rule codified in
   #35 §5. #29 has no filename prefix (comment only, nothing to fix there).
2. **Architect cannot gather context**: `runLlmArchitect` (`src/architect.cpp`) is
   one system+user conversation, no tools/READ channel, ≤3 correction turns.
   Elaboration needing more context requires enriching the user turn or adding a
   channel in code. Answer mode gets card+examples+concerns+latest failure but no
   project request/constraints (revise gets both), so scope/expansion judgement is
   under-supplied. Decompose gets kit text + card (no examples/notes/gate/deps/
   project task/siblings); rearchitect gets card+examples+failure history with key
   preservation rules only in the user turn.
3. Form questions are generally answered (the #29 transfer worked); unanswered
   questions concentrate in judgement criteria, missing/ambiguous handling,
   failure/retry, and cross-document seams.

## Per-document questions and verdicts

### #29 planner/system (7/15/4)
A: role/success/consumer; reply envelope; splitting; contract exactness; examples;
priorities; parallelism. P: inputs/authority (owner answers in user turn†); kit
choice; catalogue inspection order (kit-index after form); top-level field meanings;
item/card field definitions (context one-line vs 1–2 sentences); deps wiring
(unknown/cyclic/self unstated); file ownership/test suffix; acceptance (checkPlan
refusals unstated); scaffold (no-scaffold-array, compile/link bar); limitations
field meanings (`kit`/`proposal`); no-kit-fits; size limits; checklist completeness;
worked example coverage; specialist contest consequence. U: ambiguity rule;
JSON hygiene/`given` ban; repair-turn contract; child-kit per-item `kit`.

### #29 planner/prose (5/13/6)
A: role/consumer; section contents; contract exactness; acceptance; parallelism.
P: kit choice; kit inspection; output nothing-else; item line format (bulleted
ITEM lines may be copied); split granularity; interface/stubs; examples edge cases;
kit constraints non-discovery; deps wiring; limits; priorities order; formatter
fields (context/complexity/include invented downstream); files/suffix.
U: inputs/authority; **limitations channel (headline)**; ambiguity; worked
example; failure/retry; self-check checklist.

### #29 planner/kit-index (1/11/4)
A: show-detail syntax. P: purpose/final output; when to read; READ-only form
(**backticked/bulleted examples vs bare fixtures — regression risk**); list/
paginate (filter+page example lost); filters; partial detail ranges; results
next turn; batching; choice criteria; example shape guard; stop condition.
U: read allowance; error replies; detail field meanings; malformed/mixed reply.

### #30 architect/answer-system (2/7/6) — the "answer system"
A: role/consumer; exact output forms. P: trigger/success; field semantics
(`"notes":[]` wipes notes, omitted context wipes context — `writeCardRevision`);
numeric limits (card limit, no number/template value; answer clipped 1200);
preservation (notes/context/examples); rule quality bar; checklist vs validator;
scope boundaries. U: inputs explained; gathering more (no channel);
**include-vs-decline criteria (core judgement)**; contract-wrong/expansion
handling, no escalation form; worked example; failure/retry.
Follow-up: elaboration + open expansion tasks + testing whether supplied context
suffices (and whether user turn should gain project request/constraints, as
revise has) before merge. Not resolved here, per Craig.

### #30 architect/arbitrate-system (4/4/7)
A: role; question enum; output form; evidence boundary. P: inputs/root case;
field semantics (`intent` effect, findings completeness); reasons quality;
checklist. U: gathering; **question→decision mapping/criteria (headline)** —
derivable from `src/loop_engine.cpp:671-701`, incl. `ask-parent` silently
behaving as uphold (conflict) / fail (others), dispute top-level decision
ignored; numeric limits (reasons ≤20×1000); thin/contradictory evidence;
worked example; retry; downstream effects per decision. Documenting current
`ask-parent` behaviour vs fixing it is Craig's call — flagged, not documented.

### #30 architect/decompose-system (4/8/4)
A: role/consumer; output form; field rules (shared partials); file coverage.
P: trigger/success; inputs (examples/notes/gate/deps/project/siblings absent);
division criteria/granularity/priorities, "2 to 4 parts" vs 4–8 items ambiguity
(code: ≥2 items, no max; tester item indivisible, unstated); limits (reply cap);
quality/grandeur bar vs planner; checklist (deps-local, unique ids, acyclicity);
scope. U: gathering; impossible division/no decline or limitations channel,
scaffold tension; worked division example; retry; downstream mechanics
(coordinator retention, id prefixing, deps inheritance, dependent rewiring).

### #30 architect/rearchitect-system (1/7/7)
A: output form. P: role/consumer; trigger/success; shorter-vs-complete priority,
diagnostic method; replacement semantics (context/notes wipe, examples kept†);
limits (no number); quality bar/pitfall format/example placement; checklist.
U: inputs explained; gathering; preservation in doc (acceptance-as-written and
don't-forbid-example only in user turn†; contract preservation unstated);
decline/keep-as-is; before/after worked example; retry; downstream effects.

### #30 architect/revise-system (2/8/5)
A: role; output form. P: trigger/success; revise-vs-decline criteria, too-big
remedy; per-field semantics/ranges (example under-uses nine fields);
preservation vs wrong/contradictory trigger, examples consistency; quality bar;
worked example; checklist. U: inputs explained; gathering; limits (answer
≤2000, acceptance ≤16×400, whole-plan/snapshot revalidation); escalation/
owner-intent; retry; downstream validation.

### #31 designer/system (8/17/5)
A: role; module-not-file; reply shape; section lines/order; design lines;
Check; Split forms; needs real/acyclic. P: coverage/no-invention; write-vs-divide
(size >3500 forces division, unstated); inputs/governing text; id sources;
**runtime `--directives`/`--core` modes conflict with checklist "only child
sections" (headline)**; heading charset; Provides shape/separators; Needs
self/`app.` prefix; Observable minimum (checklist omitted it — **fixed**);
Size calibration/consequence; child min/max; parent-restatement both-vs-either;
coverage checklist; checklist completeness (**fixed**: Observable/Needs/line-start);
shared services placement; worked example coverage (no Needs/divide/siblings);
field line-start exactness (**fixed** in checklist). U: refusal feedback;
leaf/too-small escape; ambiguous request channel; retry whole-reply;
truncation budget.

### #32 reviewer/system (8/20/2)
A: role/fresh-context; ids as shown; only-lines order; verdict rule; statement
lines; finding eight parts; scope form; line prefixes; verdict consistency;
duplicates/unknown ids. P: inputs named (request/clauses/constraints/examples/
covered-by/scope unnamed); precedence contract vs request; evidence
(`met`+empty ambiguity; covered-by source); >20 prioritisation; taxonomy
tie-breaks; trace choice (`contract`/`extra` load-bearing downstream);
value/cost/proposed anchors; anchor line counting in unnumbered files;
finding text bars/duplicates; scope assumptions/exclusions; checklist item 1
wording (**fixed**); within-form order; degenerate cases; ambiguity channel;
untested/failing evidence; severity bar; worked example coverage.
U: clipped/not-shown input handling; retry/truncation (retry fragment separate).

### #33 triage/needs-plan (9/15/6)
A: role/outcome; full scope; task verbatim; deliverable/command; item form;
examples/minTests; card budget; limitations; checklist exists. P: priorities/
slots not supplied; triage JSON use/precedence; kit list paging; exploration
filter semantics; kit detail attention (cannot/children/instruments);
submission mechanics; root fields; card exactness; splitting incl. per-item
`kit`/special items; scaffold limits/instruments/kit-specific checklist;
ids/files/deps edges; gate intent bar (fail-on-stub/guard); **"Rules the
daemon enforces" overstates this route (checkPlan not run) — heading fixed to
"Rules the plan is held to", enforcement question flagged**; limitation `kit`
field/copyable example; kit CLI failures; checklist completeness.
U: other context existence; `given`/root acceptance/constraints;
no-kit/impossible path + owner consequence; ambiguity/assumptions;
worked whole-plan example; rejection/resubmission loop.

### #34 worker/edit-syntax (5/14/6)
A: why edits†; draft format; read folded lines; LINES forms/delete;
fix-scope†. P: writable files (checklist too narrow); line-number version/
renumbering; AFTER 0/append; SEARCH exactness/size edge; whole-FILE/new file;
multi-edit overlap/atomicity; **mixture rule contradicted by runtime
(CONCERN/FILE+EDIT/planner reads) — checklist fixed**; framing; choosing form;
validity checks; push-back; not-shown files; examples per form; self-check.
U: whole-file/project reads; read limits/stop; SYMBOL edit; failure/retry;
gate-fails renumbering/turns; truncation.

## Fixed in this pass (unambiguous, evidence-backed)
- #30: filename-path prefix removed from all five architect prompts.
- #31: checklist now requires ≥1 Observable, Needs position, field lines at
  line start exact case no bullets/bold.
- #32: checklist item 1 reworded to only-forms-in-order (was literally
  "VERDICT line, and nothing else").
- #33: heading "Rules the daemon enforces" → "Rules the plan is held to".
- #34: checklist mixture rule corrected (CONCERN/new-file FILE exceptions).
- #35: §5 gains question-list-first method + no-filename-prefix rule.
All still need census/golden regeneration + paired runs as already deferred.

## Flagged, not resolved
Everything P/U above is listed as pre-merge follow-ups on each PR body
(#30–#35) and consolidated comment on #29. Elaboration/judgement/testing
items (architect criteria and grandeur, answer expansion/context supply,
arbitrate mapping/`ask-parent`, designer directives/core + coverage,
reviewer anchors, triage enforcement route, worker three-context wording)
need Craig's direction and paired model runs, per experiments discipline.

## Preliminary fixes applied in this PR

Architect (all five): a WHAT YOU ARE GIVEN section naming inputs, clips and the
no-read/no-ask-back channel, plus the correction-turn contract (at most two
corrections; an unchanged repeat ends the job).

- answer: asker is a worker, not always a tester; include-vs-decline criteria from
  what the form can and cannot change; whole-field semantics incl. unseen-notes
  wipe; acceptance/answer limits; decline rather than invent a project decision.
- arbitrate: question→decision mapping from `loop_engine.cpp`, incl. findings read
  only for `dispute` (correcting the staged form), `intent` as the non-blocking
  owner channel, reasons limits. **Confirm before merge:** the text documents
  current `ask-parent` behaviour (no parent job is started; outside `conflict` it
  ends the node as fail) and steers to `intent:true` — document-vs-fix is Craig's
  call; deleting those sentences leaves the per-question decision lists standing.
- decompose: parts-vs-items resolved (2–4 parts = 4–8 items), tester indivisible,
  division criteria and exact-interface rules at planner detail, downstream wiring
  mechanics, and a worked two-part division example. No limitations/scaffold form.
- rearchitect: preservation rules promoted from the user turn, diagnostic method,
  whole-field replacement, completeness-before-brevity priority, limits.
- revise: sibling requests, blind fields, per-field limits (incl. the 1000-byte
  whole-contract ceiling), non-revisable set, examples consistency, revalidation.
- designer: `--directives`/`--core` runtime modes reconciled with the checklist,
  Provides/Needs parser shapes (`name(arguments)` separated by `; `, full `app.`
  ids only), size over 3500 and directive-cited writes force division.
- reviewer: inputs named in order incl. clipping; `met` with empty evidence is
  unverified and does not count; trace consequences, value/cost anchors, anchor
  counting in unnumbered files, duplicate merging, over-20 prioritisation.
  Example lines byte-identical; asserted wording preserved.
- triage: kit list is page one, filter semantics and `No matching kits.` stated;
  what supply checks vs what is only found in the run; unknown-kit and
  limitations-only plans refused; no-kit path via closest kit + limitations.
- worker edit-syntax: SYMBOL edit form documented; writable-file refusal,
  FILE+EDIT atomicity, CONCERN/SCOPE precedence, loose-indent SEARCH; bare-path
  reads, batched reads, and the draft-repair read limit stated qualified.

Template tags and test-asserted wording preserved throughout; no filename prefix.

## Open follow-ups (not resolved here)

- Answer expansion threshold (clarification vs new feature); whether the answer
  user turn should gain project request/constraints as revise has; testing whether
  supplied context suffices for a good answer (paired runs). Code options: show
  notes in the user turn or preserve notes/context when omitted; supply a
  `cardBudget` template value so the card limit can be stated as a number.
- Arbitrate `ask-parent`: fix the code to start a parent job, or keep the
  documented behaviour above. `ceiling`/`child-failed` have no generator in
  `loop_engine.cpp` at `78568cf`; criteria are generic-effect only until raised.
- Decompose: no decline/limitations channel when division is impossible or a
  scaffold header is needed; whether 2–4 parts is the right bound (code enforces
  only at least 2 items, no maximum); enriching the user turn with examples, gate,
  deps and siblings; worked-example effect needs paired runs.
- Rearchitect: no decline/keep-as-is form; before/after worked example needs a
  domain example Craig approves.
- Revise: enrich the user turn with notes/gate/complexity/title, or restrict the
  revisable list; escalation when a contract exceeds 1000 bytes or a node needs
  dividing (no channel from revise to decompose); no owner-intent field.
- Designer: worked example with Needs/divide/core and leaf/too-small escape want
  paired runs; whether the model should be told the refusal count.
- Reviewer: whether `met` should require evidence outright; whether to disclose
  exact guard thresholds (withheld here to avoid gaming value/cost).
- Triage: closest-kit-with-blocking-limitations vs stop-and-ask is Craig's
  judgement; whether supply should run `checkPlan`/`mendPlan` is a code change;
  worked whole-plan example wants a paired run.
- Worker: one read-limit wording for both contexts (parameterise, split, or unify
  the runtime allowance); verify `AFTER 0` against the Sub0Canvas parser before
  documenting; SYMBOL preference priority wants a paired run.
- Planner (#29, comment only, not modified here): prose limitations channel,
  ambiguity rule, backticked READ examples, pagination filter+page, heading
  collisions, repair-turn contract.
- Every elaboration still needs census/golden regeneration and paired model runs
  before merge, per `experiments.md` discipline.
