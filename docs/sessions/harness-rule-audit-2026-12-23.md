# Sub0Squad harness rule audit

Read-only audit, 2026-12-23. Nothing was edited, built, run or called. Paths are relative to the repository root, at the
working tree as found (it holds uncommitted work for row 188 in `src/designer.cpp`; line numbers include it).

## How to read this

Each rule: **where**; **fault** (row of `docs/proving/interventions.md`, or a code comment, or "unknown"); **assumes**;
**for**; **against**; **evidence** (from `out/proving/`); **verdict**; **scope**. Verdict words: KEEP, GENERALISE,
NARROW, REPLACE, MERGE, REMOVE.

Evidence base: the 27 run directories under `out/proving/` (e2e calc, combat, flight; some are copies of one run), 749 `gate.txt`, 481 node `review.json`, planner and designer
job logs, journal decision reasons. Most runs are one product family (web), so "never fired" for a C++ or Python rule
means "not exercised", not "useless". Counts of log lines are counts of lines, not of distinct faults.

Total: 145 rules or uniform groups. KEEP 76, NARROW 41, REPLACE 16, GENERALISE 6, MERGE 3, REMOVE 3.

## A. Designer (`src/designer.cpp`, `registry/prompts/designer/`)

### D01 A part that only tests is dropped — NARROW
Where `src/designer.cpp:399`. Fault 166, 188 (uncommitted). Assumes a part named `test`/`tests` is test code.
For: mechanical, keeps the good parts, records a deficiency. Against: exact names only (`testing`, `test-ui`, `specs` pass);
a product that *is* a test tool loses a real module unless a sibling needs it. Evidence: before 188, `app.tests`/`app.test`
modules killed planning at least 9 times (6 "both edit tests/app-tests.test.mjs", 3 cycle). Narrow: drop only when
Provides is empty or names only tests; log it where the owner sees it. Scope: also apply in the architect's division.

### D02 Retry is shown the refused reply — GENERALISE
Where `src/designer.cpp:381`. Fault 188. For: the retry edits rather than re-invents. Against: more tokens; a model may
copy the fault. Evidence: the fault itself (calc-11/12). Scope: **widen** to per-module card retries (V04), validator repair
retries (Q07), and any other "asked again from scratch" path.

### D03 Two attempts per division; a failed non-root division is built whole; a failed root fails the run — NARROW
Where `src/designer.cpp:363`. Assumes a second try fixes it. For: bounded; non-root fallback is good. Against: a root
refusal costs the whole run even when the reply holds usable sections. Evidence: several `no usable division: app` logs.
Narrow: at the root, after two tries, mend what is mechanical (drop unknown needs, D06) and go on with deficiencies.

### D04 A heading two levels deep refuses the reply — REPLACE
Where `src/designer.cpp:57`. For: ids define the tree. Against: one stray heading discards every good sibling. Evidence: none
found. Replace: ignore the deep section (as chatter already is) or fold its text into its parent, and record it.

### D05 A child may not share a leaf name with something its parent already needs — NARROW
Where `src/designer.cpp:63`. For: stops re-creating a sibling. Against: compares leaf names only (`app.ui.input` against
`app.input`). Evidence: none found. Narrow: require matching Provides names too; else rename or warn.

### D06 A Needs that names no module refuses the reply — REPLACE
Where `src/designer.cpp:70`, again in `src/design.cpp:180`. For: a dangling need is a real gap. Against: whole reply lost for
one line. Evidence: 2 root failures (`needs app.renderer` / `app.movement`, "which is no module"). Replace: when the retry
still has it, drop the need, record a deficiency, let plan review see it. Scope: note the two copies should be one.

### D07 Needs may not form a loop — KEEP
Where `src/designer.cpp:80`, `src/design.cpp:195`. For: a loop cannot be scheduled. Against: whole-reply cost. Evidence: none
found for the designer. The message names the members, which is good.

### D08 A Needs line keeps only `app.` ids — KEEP
Where `src/designer.cpp:192`. Mechanical mend of "(none)" and notes; told to the model. Against: silently drops a short name
that meant a real dependency. Improve by resolving an unambiguous short name instead of dropping it.

### D09 A child that restates its parent refuses the reply — NARROW
Where `src/designer.cpp:409`. For: stops infinite division. Against: needs both lines identical, so weak; and at the root it
can fail the run. Evidence: 1 (`app.combat.orchestrator restates its parent`, built whole). Narrow: drop that child or treat
the parent as a leaf; do not ask again.

### D10 Markup and styling are never modules (name list `markup, styles, style, css, html, template`) — NARROW
Where `src/designer.cpp:412`. Fault 173, 177. Assumes a web page. For: the split is untestable; two real failures.
Against: applies to every kit, so a Python report generator or a C++ CLI may not have an `html` or `template` module;
refused at the root only once, so it can still get through there; the prompt names only "markup and styling". Evidence: calc-5,
calc-7. Narrow: only for kits with `planRules: web-modules` (needs the kit known before design, or the rule moved to the
kit's facts); replace the refusal by merging the part's text into the page-owning module.

### D11 New modules that no existing module calls — KEEP
Where `src/designer.cpp:422`, `src/design.cpp:203`. Fault: dead work on an existing product. For: asked once, then recorded.
Against: none much after the change from refuse-twice. Evidence: an older run failed the root on it; the current code does not.

### D12 `## app.core` first, each exported name offered once (`--core`) — REMOVE (or enable and measure)
Where `src/designer.cpp:144`. For: sensible. Against: no shipped process passes `--core`, so it is dead in every run, yet
`designer/system.md` still describes it. The "one name, one owner" half is in the prompt and checked nowhere. Scope: if
wanted, keep only the duplicate-export check and run it always, mechanically.

### D13 Directive sorting and "a reason not to divide that restates a directive means divide" — REMOVE (or enable)
Where `src/designer.cpp:124`, `:444` (`--directives`). Same: no process passes it; the prompt still spends words on it.
The phrase list (`single file`, `one script`...) is delivery-specific. Evidence: none found.

### D14 A module over 3500 estimated tokens divides whatever it says — KEEP
Where `src/designer.cpp:478`, `include/sub0squad/design.hpp:26`. Told to the model. Against: a fixed number while the owner's
rule prefers limits derived from the engine. Consider deriving it from the reply budget.

### D15 "Do not fragment orchestration into `loop`, `wiring`... modules" against "a game is ... a loop, each its own module" — MERGE
Where `registry/prompts/designer/system.md` (dividing rules). The two bullets contradict each other on `loop`. Against:
the model cannot obey both. Verdict: one rule: "one entry module owns wiring and the frame loop".

### D16 Design polish: add only unsaid points; stop on NONE/CONVERGED, 16 characters, or nothing new — NARROW
Where `src/designer.cpp:531`-`:533`, `src/design.cpp:221`. Fault 165. For: stops exact repeats. Against: word-overlap dedup
does not stop paraphrase, and the brief only grows. Evidence: brief sizes of 56k (a tiny calculator, calc-1), 34k (calc-11),
up to 167k characters (combat run-4), after 165. The whole brief goes into every card author. Narrow: have the round return
a revised brief within a budget derived from the context, or cap rounds at 1-2 and measure.

### D17 Ideation and frame counts by scope level (asked 0/1/1/0, relevant 2/3/2/1) — KEEP
Where `src/prompts.cpp:276`, `registry/prompts/scope/`. Owner-controlled. Ambitious has no cap beyond the process's.

## B. Plan mends and checks (`src/plan_checks.cpp`)

### M01 `gate.minTests` raised to 3 / lowered to the number of examples — REPLACE
Where `src/plan_checks.cpp:164`. Fault: a gate asking more tests than a small model writes. For: mechanical. Against: the model
is asked for a number the harness then overwrites; the check in `checkPlan` and the prompt text repeat it. Evidence: by far
the most frequent mend (about 1,100 log entries; inflated because every per-module reassembly logs it again). Replace: remove
`minTests` from the model's form, derive it. Also the per-module log should hold each mend once.

### M02 A scaffold file the kit supplies is dropped — KEEP
Where `:143`. Fault 164. Evidence: 11. Good model of a mend. The per-module path later still refused one plan for replacing a
kit instrument (1 log, possibly an older build).

### M03 A `.css`/`.html` named in a contract and owned by nobody joins the developer's files — NARROW
Where `:149`. Fault 180. Against: a regex over prose: "do not create style.css" adds it; example URLs count; web only.
Evidence: 5. Narrow: skip negated sentences or require a verb such as link/load; record it as a deficiency.

### M04 A test file is renamed to `tests/NAME<suffix>` — KEEP
Where `:180`. Mechanical, safe. Already kit-generic.

### M05 A developer depends on the single tester that owns its gate tests — KEEP
Where `:186`. Mechanical, unambiguous.

### M06 A `card.include` naming no file is dropped; project headers added to every card — KEEP
Where `:208`. Against: every header to every card costs tokens on large C++ plans. Widen the header idea to JS public
signatures (already partly done by `baseSignatures`).

### M07 The C++ program item depends on every library item — KEEP
Where `:237`. Project-specific to `cpp-interface`, correctly gated. Serialises the last item by construction.

### M08 Unused stub parameters are left unnamed; an empty `main.cpp` added — KEEP
Where `:20`, `:248`. C++ only, gated. The hand parser is fragile on templates and default arguments.

### M09 An item waits for a module its contract "uses/calls/imports/via" — NARROW
Where `:73`. For: an author cannot import what does not exist. Against: prose regex: "uses state" adds a dependency on
`state.js`; each false edge removes parallelism and can contribute to cycles. JS only. Evidence: none found either way.
Narrow: require the file name, an import form, or a `name(` that the other contract declares (M16 already does that).

### M10 A plan with no tester item is refused — KEEP
Where `:371`. Test-first is owner direction. Not run on the per-module path (V01) but that path builds pairs itself.

### M11 Acceptance present, contract present, three examples, tests in files, developer depends on tester and includes its tests — KEEP (MERGE with per-module)
Where `:353` onwards. For: structural. Against: several are mechanically mendable (include the test file; depend on the
tester) but are sent to the model; the per-module path mends them and the single path refuses. Merge: one mend, both paths.

### M12 "handled correctly" / "Other special" is filler — REPLACE
Where `:366`. Two literal strings from one reply; any other filler passes. Refuses a whole plan turn. Evidence: none found.
Replace with the plan reviewer's testability finding, or drop the line mechanically.

### M13 A contract may only use `NAME::` that a scaffold header declares — NARROW
Where `:420` area. Fault: undefined reference from card/header disagreement. Against: refuses standard or nested names not in
its allow list (`std`, `app`, `check`). C++ gated. Evidence: none found.

### M14 A C++ stub over 30 lines is refused; every developer `.cpp` needs a stub and a header exists — NARROW
Same block. The 30-line cap is the fixed line limit the owner ruled out (it was removed for JS). Use the JS structural
markers or the intent rule, which already proves a stub does not work.

### M15 A JS stub may not contain `for (`, `while (`, `switch (`, `new Map(`, `new Set(`, `addEventListener(`, `requestAnimationFrame(`, or an exported function with more than 2 semicolons — NARROW
Where `:553`, `:576`. Fault: stubs that pass tests. For: catches real logic. Against: substring match also hits comments and
strings; the model is never told the tokens; the intent rule at the gate already refuses a `new` test that passes on the
stub, so this is a second, cruder detector. Evidence: fired often in per-module static checks (15+ log lines), each causing
a card re-author. Narrow: strip comments/strings, name the tokens in `common/stub-rule.md`, or replace with running the
tests against the stub.

### M16 Calls no dependency exports go back to the author; a single clear owner becomes a dependency — GENERALISE
Where `:296`, `:336`, `src/planner.cpp:1421`, `:1215`. Fault: cross-card drift. For: mechanical where unambiguous; asked once
on the single path, warned at the end. Against: the `common` method list is web/Three.js specific (`lookAt`, `setSize`,
`dispose`); module names come from splitting ids on `-`. Evidence: warnings at the end of runs (`ship.setInvulnerable`,
`camera.triggerShake`), so some are never fixed. Generalise: keep the lists as kit data.

### M17 Existing signatures the authors would not keep are written into the contract — NARROW
Where `src/planner.cpp:1245`. For: protects existing callers. Against: appends text that may contradict the rest of the card
("whatever is said above"), silently overriding a change the request asked for. Narrow: only when the request does not name
the function; else raise it to the reviewer.

### M18 Stubs export what siblings import and the contract states; the importer waits — KEEP
Where `:731`. Fault 160. Good mechanical mend. Widen to Python.

### M19 `checkWebScaffoldImports`: stubs have exports; relative imports exist, are depended on, and export the names — KEEP
Where `:495`. For: cheap, pre-build. Against: web only; overlaps M18; Python and C++ only get compile checks, which the
per-module path skips (V01).

### M20 `checkWebModules`: a stub per JS file, one item writes `index.html`, wiring deps — NARROW
Where `:445`, `:460`. Against: its message says "the tests read index.html as text", which contradicts fault 178/187 and the
worker rule "never test the wording of source". Fix the sentence (also in `registry/kits/web/app@1/plan.md`). Evidence of the
conflict: calc-6, calc-7, calc-11 testers building their own document.

### M21 The plan must hold `test-` and `dev-` items for every design leaf — KEEP
Where `:643`. Structural.

### M22 A finding that says "no item edits src/X" creates an owner — GENERALISE
Where `:657`, `src/planner.cpp:1110`. Fault: unfixable findings. For: only route by which review can add a module. Against:
magic phrase; only `src/`, only existing files, only per-module. This is the open half of 188. Generalise: let an `unowned:`
blocking finding add a module (new or existing), mechanically.

### M23 A finding asking a tester to depend on its developer is dropped; tester deps ignored — KEEP
Where `:771`, `src/planner.cpp:966`, `:742`. Fault 163. Told to the reviewer too. Good.

### M24 A page test is refused if it installs its own document over the page's HTML, or opens a page that is written later — KEEP (NARROW the first)
Where `:98`, `src/kit_gate.cpp:440`. Fault 187, 186. For: says exactly what to do instead. Against: detection is textual
(bypassable through `globalThis['document']`; a module that generates HTML could be caught); testers only, not the validator's
`sys-` tests or mixed nodes. Evidence: calc-6, calc-11. Scope: widen to mixed nodes and `sys-` tests.

### M25 Before a first attempt, wait for modules the accepted tests import — KEEP
Where `:118`, `src/workflow_jobs.cpp:1003`. Mechanical and factual (imports, not prose). It makes M09 less necessary.

## C. Planner paths (`src/planner.cpp`)

### V01 The per-module path does not run `checkPlan`, `checkPlanScaffold` or `checkWebModules` — MERGE
Where: checks are at `:1418`-`:1426` (single) and `:384`-`:393` (supplied); the per-module path (`:560`-`:1275`) runs only
mends, `checkWebScaffoldImports`, `validate`, kit validation. The highest-effort process (`full-polish@2`) therefore never
compile-checks or parse-checks stubs at plan time. Verdict: one `acceptPlan()` for all three paths. (Verified by grep of
call sites; not by a run.)

### V02 Per-module card is refused for fields the harness then overwrites — REPLACE
Where `:700`-`:760`. `Plan::fromJson` validates the model's ids, files and dependencies *before* the harness replaces ids and
test files and adds its own deps. Evidence: `invalid item id 'dev-the product that already exists'` x6 (id it would have
overwritten; design now refuses ids with spaces), `plan dependencies contain a cycle` x8 (deps are computed by the harness;
the model's are kept and unioned), `both edit tests/...` x6. Replace: parse leniently, set ids/files/deps/gate from the
design, then validate. The cycle's exact cause was not traced to a reply.

### V03 A module card that fails twice with the same error (or six times) fails the whole planning job — REPLACE
Where `:700`, `:832`. For: no half plan. Against: every good card is thrown away and the stage retry pays for all again.
This is today's example at a larger scale. Replace: keep authored cards on disk; retry only the failed module; then hold the
plan with the good cards, or build the card mechanically from the design section.

### V04 The card retry says only "Fix error: X" — REPLACE
Where `:700`-`:705`. The model does not see its reply. Same fault as 188. Show the reply (or repair it as a document, as the
single path does). No refusal is recorded in the store either (no `recordRefusalInStore` on this path), so the audit trail
has no per-module refusals; add it.

### V05 Card needs 3 examples, non-empty contract, an exporting stub per JS file — NARROW
Where `:779`, `:793`. For: structural. Against: "stub has no export declarations" killed planning 4+ times for `layout`/`page`
modules that have nothing to export (CSS-like modules). Narrow: allow a module whose only file is `index.html` or styles;
synthesise the stub from the contract's names otherwise.

### V06 A test-only acceptance is asked once, then taken from the examples — KEEP
Where `:307`, `:782`. The best-shaped rule in the file: one ask, then mechanical. Use it as the template. The `" and "` escape
hatch is arbitrary. Single path lacks it: widen.

### V07 Page-only module writes no script; the last design module is the entry and depends on all others — NARROW
Where `:612`, `:641`, `:761`. Fault 170. Against: "entry = last in the design" is an ordering assumption; `needsMe` checks
only direct needs, so a module that needs the entry transitively makes a cycle. Narrow: choose the entry by who owns
`index.html`/wires, and exclude the transitive closure.

### V08 Plan-review findings are routed by name, with substring matching — NARROW
Where `:347` (`wanted.find(leaf)`), `:320`. A finding on `dev-app-ui-theme` also goes to `app.ui`. Use exact slug matching.
(Read in code, not reproduced.)

### V09 Review rounds: stop on accept, same signature, or four rounds without fewer blocking findings — NARROW
Where `:928`-`:1048`. For: bounded. Against: once blocking reaches 0, `fewest` cannot improve, so it still runs up to 4 more
rounds revising cards for `major` findings. Evidence: 14 of 18 runs had a round with no blocking finding by round 4; they
then ran 2 to 10 more rounds (usually 6, including 2 polish); in 6 of them a later round had blocking findings again. Three of the 14 are copies of one run. `accept` is rare (11 of
126 rounds in logs). Narrow: after the first zero-blocking round, one revision for majors, keep whichever plan is better.

### V10 Strict mode carries minor findings forward but never sends them to an author — REPLACE
Where `:1035` (kept if strict) against `:1125` (only `needsWork` routed). The reviewer is asked to "emit it again if it
remains" for findings nobody was told of, and they enter the stagnation signature. Either send them in the polish pass or do
not carry them.

### V11 A disagreement recurring 3 rounds is settled by one call; still back at 6 holds the plan — KEEP
Where `:1066`. Fault 159. Evidence: settled 5 times; held once. Topic matching by two shared backticked names is rough.

### V12 A plan with nothing blocking that later rounds spoiled is taken back — KEEP
Where `:1150`. Fault 172.

### V13 A round that judged nothing is retried once without thinking, then held — KEEP
Where `:956`, `:986`. Fault 158.

### V14 The verdict is computed from findings; a malformed FINDING line is dropped silently — NARROW
Where `src/plan_checks.cpp:671`, `:699`. Computing the verdict is right (fault 158). But a line without exactly five parts
vanishes, possibly a blocking defect, and shifted columns are accepted (categories `minor`, `blocking`, item ids seen about
16 times). Narrow: validate category and severity, log or ask once for dropped lines.

### V15 `brief-errata` findings are appended to the brief every round — NARROW
Where `:1022`. No dedup (D16's is not used). Evidence: 8 errata sections in calc-10, 7 in calc-2. Use `unsaidPoints` or
apply the correction in place.

### V16 Polish rewrites accepted cards and is not re-reviewed — REPLACE
Where `:1157`. After the gate of V09/V12, up to 2 (or 6) rounds re-author cards; only unmet-call and signature checks follow.
The polish reviewer always returned its cap of 6 in observed final rounds. Replace: run one review after polish and keep the
pre-polish plan if it gains blocking findings; or default polish to 1 round.

### V17 Plan review / polish output caps: 20 findings, 6 polish findings — NARROW
Prompts only; the plan parser does not enforce 20 (the node reviewer does, R04). Fixed counts; say "most severe first" and
truncate mechanically.

### V18 Minor findings reach the planner when a reply has 3 or fewer findings — REMOVE
Where `:1485` (single path). An arbitrary condition: the same minor finding blocks or not according to its neighbours.

### V19 The parallelism bar (min-speedup 2.0, capped at 0.75 x slots), waived when the work is small — NARROW
Where `:531`, `:1436`, `src/plan_lint.cpp` `serialByNature`. For: honest waiver exists. Against: pushes splitting against the
"never pad" rule; the per-module path ignores it; many calc runs ended at speedup 1.0 with bar 2.0. Narrow: make it advice
after one ask, not a refusal; apply one way on both paths.

### V20 Repair-by-edit document, free reads, cut-off and no-JSON messages, JSON repair, extraction of FILE blocks — KEEP
Where `:100`, `:136`, `:1313`-`:1545`. Mechanical repair and a visible document: the right pattern. `repairJson` is heuristic
but falls back to the parse error.

### V21 Prose step under 200 characters fails; unmet calls shown once; `given` refused from a planner; 300 s wall floor — KEEP
Where `:482`, `:1421`, `:1418`, `:1313`. `--prose` and `--kit-discovery` are off in every shipped process (allowed by
"off by default"; remove if not being measured).

### V22 Reply budget from the window; review cap at least 48,000 — KEEP
Where `:248`, `:271`. Derived, as the owner's rule asks. 3 characters a token is used here, 3.5 in canvas (T03): merge.

### V23 A plan supplied by the owner is mended and checked but check problems are only printed — KEEP
Where `:384`. The owner's plan is respected. Worth surfacing the problems in `project status`.

## D. Plan schema and division

### S01 Work card at most 1500 tokens — NARROW
Where `include/sub0squad/plan.hpp:95`, `src/plan.cpp:382`, `src/architect.cpp` (two literal `1500`). Told to the model.
Against: fixed cap; one card over it refuses the whole plan (or per-module card, V03). Derive from context; on overflow send
just that card back. Merge the literals into the constant.

### S02 Schema rules: ids, unique ownership of files, scaffold paths, size 1..262144, plan-4 only, acyclic — KEEP
Where `src/plan.cpp:30`-`:440`. Structural safety. An empty scaffold file refused a whole finished per-module plan once: drop
empty files mechanically.

### S03 A division: at least 2 parts, covers the parent's files, parts have own tests, testers are not divided — KEEP
Where `src/plan.cpp:443`-`:514`, `src/division.cpp:176`-`:247`. Fault: rows 44, 45. Told to the architect with 2 retries that
show the reply. The harness also completes a forgotten tester or test file (`division.cpp:46`-`:62`): good. Known gap in
backlog: the completed tester has `minTests` 4 and no examples.

### S04 Architect 3 turns; an unchanged correction ends it; wrong imports and missing stubs refused — KEEP
Where `src/architect.cpp:458`, `:520`-`:526`, `:610`. The retry carries the reply. This is what D02/V04 should look like.

### S05 A rewritten card may drop acceptance lines; the drop is only logged — NARROW
Where `src/architect.cpp:590`. The prompt says keep every line. Against: a rewrite can lower the bar to pass. Narrow:
mechanically restore dropped lines (the answer path already keeps them when empty).

### S06 Rearchitect contract contradicting a worked example goes undetected (row 92) — GENERALISE
Prompt-only. Add the blind-value check (referee) on card rewrite.

## E. Node gate and verdict

### G01 Any file outside the item's files fails the attempt — NARROW
Where `src/kit_gate.cpp:416`. For: ownership. Against: the good files of the pass are never tested. Evidence: `format_error`
5 verdicts overall (not split by cause). Narrow: drop the stray file, record it, judge the rest; refuse only if an owned file
is missing. Same for the worker prompt's "refuses the whole reply" (W01).

### G02 A missing or empty expected file fails the attempt — KEEP
Where `:419`. Fault 109.

### G03 Test-intent rule (new/preserve/fix/guard), with vacuous tests tolerated when enough fail — KEEP
Where `src/verdict.cpp:336`-`:425`. Owner decision 17. Says what to do. Evidence: 28 refusals (7 "new but passes", 3 crash).
A sensible two-sided tolerance.

### G04 At least `minTests` tests run — KEEP (with M01 derived)
Where `src/verdict.cpp:450`.

### G05 Names a test needs that are missing are an interface gap — KEEP
Where `:460`, `:477`, and `importLines` in `kit_gate.cpp:281`. Useful facts to the worker. Evidence: 7. Widen to C++ compile
errors already covered.

### G06 Near pass: at least 10 tests and at most 15 % failing; same failures: 5 tests, at most 40 % — NARROW
Where `src/verdict.cpp:479`-`:491`, kit `judge` blocks, and hard-coded again in `src/referee.cpp:399`
(`tests >= 10 && failed*100 <= tests*15`). Against: a node with 6 tests and 1 failure is never "near pass" and gets divided or
rewritten; small products are the common case. Narrow: ratio with a low floor (failed <= 1 or <= 15 %); one source of truth.

### G07 Stuck near pass when the files are byte-identical — KEEP
Where `:491`. Evidence: 22. Mechanical fact.

### G08 A stub for names the contract states, before a test-first change to an existing module — KEEP
Where `src/kit_gate.cpp:306`. Fault 157. JS only; widen to Python.

### G09 Entry-node Chrome drive: browser errors or unreachable modules fail an otherwise green node — NARROW
Where `src/kit_gate.cpp:522`-`:545`. For: catches unwired pages early. Against: the findings go into `precheck`, which
`src/verdict.cpp:671` renders as a compile failure, so the worker is told **"does not compile: index.html"** for a runtime
error or a dead module. Evidence: 5 entry-drive failures and 5 `does not compile: index.html` headlines. A dead module may
belong to another node. An env var disables it. Narrow: own failure class and headline; dead modules only when owned here.

### G10 Infrastructure faults are not the worker's fault — KEEP
Where `src/verdict.cpp:257`-`:265`. Fault 139. Good.

### G11 "FIRST CAUSE" for never-accepted sections — KEEP
Where `src/verdict.cpp:694`.

### G12 Failure text clipped: 6 failures, 1300 bytes, message 300, value 120, 12 findings — NARROW
Where `src/verdict.cpp:17`, `:184`, `src/test_report.cpp:17`. Against: fault 175 ("documents arrive whole") and 186 ("message
is whole") are only partly true: test messages are still cut at 300 bytes and intent detail at the first line. Narrow:
`fitText` with a room derived from the reply context.

### G13 Unused-name and undefined-symbol mends (`registry/mends.json`) and the iterator hint (`diagnostics.json`) — GENERALISE
Where `src/mends.cpp`. C++ and Python patterns only. Evidence: zero `mend.json` in 749 gates (all web). Generalise: add the JS
forms ("does not provide an export named", "is not defined"), move the `Float32Array`/`deepEqual` hints (T09) here as data.
Limits (name 40, hint 600, `maxPerItem` 1..5) are harmless.

### G14 An enhancement that does not integrate is taken back; a redone test redoes its consumers — KEEP
Where `src/kit_gate.cpp:841`. Fault 184.

## F. Node reviewer (`src/reviewer.cpp`, `src/review.cpp`)

### R01 `accept` with a `now` finding, or `revise` without one, refuses the review — REPLACE
Where `src/reviewer.cpp:163`-`:164`. Evidence: **64 refusals** "an accept verdict cannot have a finding proposed now", each a
repeat call; after two the review is declined. The plan reviewer already derives the verdict (V14). Replace: derive it here
too. Cheapest high-value change.

### R02 A missing STATEMENT or SCOPE line refuses the review — NARROW
Where `:169`. Narrow: treat a missing statement as unverified (the floor already handles that).

### R03 Bad value/cost/trace/question on one finding refuses the whole review — NARROW
Where `:135`-`:155`. Drop or default that line and record it.

### R04 More than 20 findings refuses the reply — REPLACE
Where `:156`. The prompt already says which to keep; do it mechanically.

### R05 Two turns, the retry carries the reply — KEEP
Where `:212`. Right shape.

### R06 Files shown whole while they fit half the window; gate 12,000 characters; 60 passing names — KEEP
Where `:33`, `:56`. Fault 171. The 60-name cap can hide the evidence a statement needs: statements cite names. Widen the
whole-files rule to worker cards (T02).

### R07 A finding needs a trace; `extra` is taken now only if small, value 3, budget above 50 %, one per pass — KEEP
Where `src/review.cpp:424`-`:432`. Stops scope creep. Against: "trace honestly" lets a reviewer force work by tracing to
`contract`, which no leaf role can always satisfy (goes to the parent: acceptable).

### R08 Record limits: 64 statements, 1000 characters, 20 list entries — KEEP
Where `src/review.cpp:18`. Format safety.

## G. Ladder, loop, stop (`src/moves.cpp`, `src/workflow_jobs.cpp`, `src/loop_engine.cpp`, `src/termination.cpp`, processes)

### L01 pause-harness, failover-provider (3 hops), budget-spent first — KEEP
`src/moves.cpp:19`-`:47`. Order enforced by the loader. Fault 115, 139.

### L02 think-if-stuck — KEEP
`moves.cpp:49`. Evidence: 14. Owner decision 8 pending (status.md).

### L03 resume-section, then think — KEEP
`moves.cpp:61`. Only for forked sections; no evidence here.

### L04 tests-disputed (a worker's concern names a test file) — KEEP
`moves.cpp:70`. Good use of the worker's view. Note processes with `requests:false` never set it: **widen** (row 89/90).

### L05 tests-repeat: same failures, or same first failure three attempts — KEEP
`moves.cpp:76`, `workflow_jobs.cpp:1176`. Evidence: 28. The first-line comparison reads `gate.txt` text: brittle but cheap.

### L06 interface-gap goes to rearchitect before another attempt — NARROW
`moves.cpp:82`. Against: a plain missing export on attempt 1 is the worker's slip; rewriting the card moves the target (the
comment on `repairNearPass` says so). Narrow: one plain retry with the names first. Evidence: 3.

### L07 oversize: sections or divide before writing; estimate 350+30/test, floor 1200/file — KEEP
`moves.cpp:89`-`:101`, `src/llm_agent.cpp:134`. Calibrated on one small model: keep as data per engine.

### L08 2 local attempts, 2 extra for near pass, 10 per leaf, repair-near-pass — KEEP
`moves.cpp:103`-`:165`. Evidence: local exhausted 116, near-pass repair 38, budget 10.

### L09 sections / divide as first rung; divide skipped on repeated failure; max depth 2 — KEEP
`moves.cpp:121`-`:133`. Explains skips. Good.

### L10 revise-tests once, not if tests never failed; rearchitect once — KEEP
`moves.cpp:141`-`:155`. Good guard.

### L11 escalate to frontier stub only with a reference — KEEP
`moves.cpp:176`. Exists for mocks; consider removing from real processes (it can only replay a fixture).

### L12 Adaptive repair reviewer proposes; harness validates; unusable advice ignored unless `--ask` — KEEP
`workflow_jobs.cpp:1180`-`:1290`. Fault 122, 140, 142, 147, 174. Evidence: 22 used, 2 out of set. It is the "visibility to an
agent" answer; candidate to replace several fixed rungs after measurement.

### L13 accept-near-pass sets failing tests aside and accepts — NARROW
`workflow_jobs.cpp:1320`. Evidence: 12 `accepted-with-gaps`. For: a product rather than a lost run; gaps are shown (128).
Against: 15 % of a large suite can be a core behaviour. Narrow: never set aside a test covering a contract statement with no
other passing test.

### L14 Referee: blind check of disputed values (at most 2 failures, 5 tests, 3 times) — GENERALISE
`src/referee.cpp:14`, `:308`-`:429`, `workflow_jobs.cpp:956`. Excellent idea (evidence-based). Against: JS `test(`/`it(`
syntax only; literal last-argument match. Generalise per runner.

### L15 Restore the last gate-passing pass when spent or oscillating after 4 attempts — KEEP
`workflow_jobs.cpp:1307`. Fault 161, 185. Evidence: 3.

### L16 Manager strategies (think, engine), send back to parent once, defer under `--ask` — KEEP
`workflow_jobs.cpp:1308`-`:1315`, `loop_engine.cpp:611`. Fault 169.

### L17 Tester and developer requests answered at most twice; concerns raise an inbox proposal — KEEP
`workflow_jobs.cpp:1088`-`:1150`. Off in the default processes (`requests:false`), so a worker's CONCERN is prompted ("you
can push back") yet changes nothing there. Widen or stop asking for it in those processes.

### L18 Integration: a failed round is sent down at most 3 times — KEEP
`workflow_jobs.cpp:906`.

### L19 Stage retries, stage lost/harness fault pauses; blocking limitations ask the owner — KEEP
`workflow_jobs.cpp:845`-`:900`. Note a stage retry of the planner re-pays all planning (V03).

### L20 Stop rules: done, budget, unchanged files, no resolved finding, oscillation, diminishing (with one "continue") — KEEP
`src/termination.cpp:355`. Fault 179. Only `iterative`/`full-polish` use them. Evidence: unchanged 4, no-resolve 2,
oscillation 1.

### L21 Overseer: fatal signs, canned guidance for load errors/stub-passing/wrong files, max 2 automatic answers — NARROW
`src/overseer.cpp:36`-`:84`, `daemon_governance.cpp:90`. Guidance text is JS-flavoured; "No such file... node" is web. Only
under `--ask`. Move guidance to kit data.

### L22 `advanceLimitations`, state x verb table, retry guidance 1..4000, request text 300/4000 — KEEP
Fault 144. Good table-driven rule.

## H. Validator (`src/validator.cpp`)

### Q01 A repair may not reduce a check file's assertion count — NARROW
`:355`. Fault 181. Against: counts substrings, so two asserts merged into one `deepEqual` is refused and a gutted assertion
kept as `assert.ok(true)` passes. Evidence: none found. Narrow: count `test(` and expectations separately; or let the check
judge see the diff.

### Q02 L1 tests are never overwritten; a repair that breaks them is rolled back; best sources kept — KEEP
`:693` and the ratchet. Fault 181.

### Q03 Only `sys-` files with the kit suffix, and `project-checks.json`, are accepted from the audit — KEEP
Silent drop: log what was dropped.

### Q04 Separate check judge with reasoning, before repair — KEEP
Prompt `validator/check-system.md`. Fault 182.

### Q05 Stop after two rounds with no gain; 2 free read rounds; prompt budgets 120/80/50k and 90/60/36k; 8 journeys x 25 steps — NARROW
`:972`, `:861`, `:638`, `:801`. Fixed characters ignore the engine's window; derive them. "Only the first 8 journeys" is told.

### Q06 Visual review failure to run counts as a pass — REPLACE
`:318` (`passed = true`), `:511`. Evidence: **18 "visual review skipped"** log lines (engine refused the request), with the run
going on as if nothing were wrong. Replace: record "not reviewed" as a deficiency in the report and deliverables.

### Q07 Repair retry is given a note but not its previous reply — NARROW
`:861` area. Same family as D02: show which edits applied and which did not (it shows problems; add the reply's text for a
reply with no edit blocks).

### Q08 Audit rules in the prompt (sleep, not `waitFor`; bounds not exact values; new page per test) — MERGE
`validator/test-audit-system.md` includes the kit brief, which says "a test waits for a fact, never a fixed time" and "open
once with `before`". One prompt, two instructions. Make the brief and the audit say the same (wait for a fact; fresh state).
Fault 153.

### Q09 Drive telemetry defects (errors, low-res, obscured, blank, never changed, dead modules, failed checks, measured major) — NARROW
`:259`-`:300`. Canvas-only heuristics, matched by substring of a report string. "never changed" assumes animation: verify it is
skipped for a static app (partly guarded by DOM-change). Return structured data rather than parsing text.

## I. Worker attempt and executors

### T01 Session edit rules: an edit to another path, or one edit that cannot apply, refuses the whole reply — REPLACE
`registry/prompts/worker/edit-syntax.md` (the default `session` executor). The canvas rule keeps the good edits and names the
bad one. Make session do the same. (From the prompt text; the session apply code was not traced.)

### T02 Included files clipped at 7000 characters, dispute text at 1500 — REPLACE
`src/agent_card.cpp:135`, `:361`. Fault class 171/175: a tester or developer sees part of the test or header it is graded by.
Give the window-derived room the reviewer gets.

### T03 Runaway detection, 2 free aborts, thinking stopped at 60 % and carried, widen to whole-file after 2 non-improving revisions — KEEP
`src/canvas_agent.cpp:166`, `:286`, `:299`, `:752`-`:845`. Each was measured (comments cite A/B runs); off unless `--canvas`.
`llm_agent` has a second, smaller copy: merge.

### T04 Two free reads per attempt; same files again hands the item back; cut-off and failing means divide — KEEP
`src/llm_agent.cpp:306`, `:353`, `:414`. The "cut-off means too big" inference can be wrong for a looping reply; the runaway
check runs first.

### T05 Best earlier draft is the starting point; a worse commit is undone — KEEP
`src/llm_agent.cpp:80`-`:110`, `canvas_agent.cpp:371`.

### T06 Stance and push-back wording, tester must owe a test or a concern, "test behaviour, never source wording" — NARROW
`registry/prompts/stance/`. The source-wording line is omitted for `closed` stance and contradicts M20's sentence. CONCERN
goes nowhere when `requests:false` (L17).

### T07 Forked sections: clips (400..1500 characters), per-function refusal and repair — NARROW
`src/fork.cpp`. Group: each clip can hide the cause; not audited line by line.

### T08 Briefing and arbitration text clips (2500/900/400/1200) — NARROW
`src/briefing.cpp`, `src/architect.cpp`. Same theme as G12.

### T09 Dispute hints for `deepEqual` and `Float32Array` — REPLACE
`src/daemon_workflow.cpp:183`-`:190`. Run-specific, JS-specific, in C++ code. Move to `diagnostics.json`.

## J. Kits, triage, clarify

### K01 Triage: platform by word lists; calculator-only blueprint; complexity by spaces and keywords — NARROW
`src/triage.cpp:23`-`:100`. The calculator list is a mock-era special case. Kit words are matched by substring
(`lowercase.contains`), so `pip` matches "pipeline" (py kit), `web` matches "cobweb", `page` matches "homepage". Narrow: match
whole words; move the calculator blueprint to the mock path. (Read in code.)

### K02 The designer's `Kit:` line chooses the kit, else triage, else `web/app@1` — KEEP
`src/planner.cpp:560` area. The silent web default should be recorded.

### K03 Canonical source path per module by kit-id prefix (`src/<slug>.js|.py|.cpp`) — REPLACE
`src/planner.cpp:600` area, also `req.kit->sourceGlob.contains("js")`. Language decisions by string prefix in the planner; a
new kit needs code. Replace with a kit field.

### K04 Kit briefs: web runtime rules (`setSize(..., false)`, size from window, hide overlay, DoubleSide, static imports, real browser for pages, `serve.mjs` location) — NARROW
`registry/kits/web/*`. Faults 150-154, 178, 186. Mostly good facts. Narrow: style demands (PBR, shadows) are preferences, not
facts; `web/app` still says "draw geometry with the shared camera" for non-3D pages; `plan.md` still says tests read
`index.html` as text (M20).

### K05 Kit briefs for cpp, py, library, designer, mesh — KEEP
Uniform group of toolchain facts and limits. Exercised little here.

### K06 Fake DOM read-only `activeElement`; key codes only for letters and digits; touch helpers; net guard — KEEP
Kit helpers. Faults 150, 154, 167. Mechanical.

### K07 Clarify: platform and executor questions, `go` takes defaults — KEEP
`src/clarify.cpp:168`-`:380`. Calculator-specific platform list.

### K08 Kit manifest validation (no command field, unproven without recorded output) — KEEP
`src/kit.cpp`, `kit_replay.cpp`, `kit-lint.mjs`. Safety. Not audited rule by rule.

## K. Infrastructure limits (grouped)

### I01 Daemon: memory shed, process-tree watch, thread floor, orphan reaping, structural slot reserve (2), lease slot reuse — KEEP
Faults 146, 149, 151. `src/footprint.cpp`, `daemon_jobs.cpp`, `policy.cpp`.

### I02 Hosted and frontier consent, reservation counts, ledger spend caps, data class, endpoint binding — KEEP
Safety. Faults 137, 138. Not to be loosened.

### I03 Provider health cooldown, half-open trial, void infra attempts, lost job rerun twice — KEEP
Fault 139.

### I04 Format caps: shim log 64 MiB and line 64 KiB, portal 2 MiB/1000 rows/16 homes, progress tail 256 KiB, plan `given` 8 files — KEEP
Uniform runaway failsafes.

## Interventions rows against the code

Checked by reading or grep and found present: 144, 148, 150, 154, 157-160, 162-165, 167, 170, 171 (reviewer only), 172,
179-185, 187, 188 (uncommitted).

Partly true or superseded:
- **166** "a `tests` module is sent back once": superseded by 188; before it, such modules still killed planning.
- **171** fixed the reviewer only; worker cards still clip files (T02).
- **175** fixed-character cuts remain (G12, T02, T07, T08).
- **178** the brief says test pages in the browser; `web/app` `plan.md` and `checkWebModules` still say read the HTML as text.
- **186** gate messages are not whole: 300-byte message clip.
- **Built data** (`mends.json`, `diagnostics.json`): never fired in these web runs (G13).
- Open rows 14, 26 (contract line not quoted), 77/92 (worked examples not machine-checked) still hold by reading.

Not re-verified: rows 108-143 (hosted adapter, portal, ledger), 145-147, 149, 151-153, 155, 156, 161, 168, 173-174, 176-177
beyond what the rules above say. No regression test named by any row was run.

## Themes

1. **One bad part costs the whole reply.** D04, D06, D09, G01, R01-R04, T01, V02, V03, M11-M14, S01. The good shape exists:
   V06 (ask once, then mend), D01 (drop and record), S04 (retry with the reply).
2. **Retries that cannot see what they are fixing.** V04, Q07; D02 just fixed.
3. **The model is asked for what the harness already knows** and is then refused or overwritten: ids, files, deps, `minTests`,
   verdict lines (V02, M01, R01).
4. **Rules that only know the web, or only one kit,** applied everywhere or missing elsewhere: D10, M03, M09, M16, G13, L14,
   L21, T09, K03; C++ and Python have no plan-time stub checks on the per-module path.
5. **Rules the model is never told:** M15 tokens, D10's extra names, V07's entry ordering, M22's magic phrase (told only to
   the reviewer), M09's trigger verbs.
6. **Rules that fight:** M20 vs M24 vs T06 (read HTML as text); D15 (`loop`); Q08 (wait vs sleep); V19 vs "never pad";
   V10 (keep minors vs never send them); V09 vs V12/V16.
7. **A reviewer can demand what no role can do:** a new unowned module (M22, row 188), a finding nobody is sent (V10),
   a "contract" trace a leaf cannot satisfy (R07).
8. **Fail-open and silent:** Q06, V14 dropped lines, Q03 dropped files, dead options D12/D13 still described in the prompt.
9. **Fixed counts against the owner's structural-guard rule:** S01, M14, G06, G12, T02, V17, Q05.
10. **Evidence is thin where it matters most:** per-module refusals are not recorded (V04), and `planner.json` `problems` is
    empty on that path.

## Ranked changes

| # | What | Why | Risk | Proof without a paid run |
|---|---|---|---|---|
| 1 | Per-module cards: set ids/files/deps/gate from the design before validating (V02) | 20 logged card failures on fields the harness owns | A real dependency the model knew is lost: log dropped deps | Replay recorded replies from the run stores; unit test in `test_planner` |
| 2 | One failed card never discards the others; retry sees its reply; refusals recorded (V03, V04) | Whole planning lost; audit blind | A weak card reaches review | Scripted engine: one module bad twice |
| 3 | One `acceptPlan()` for all planner paths (V01, M11) | The strongest process skips stub and plan checks | New refusals on the per-module path: prefer mends | Run the checks over every recorded `plan.json` and count what would now fail, before enabling |
| 4 | Derive the node review verdict; truncate and default instead of refusing (R01-R04) | 64 recorded repeat calls | Masks a confused reviewer: keep a note | Re-parse the 481 reviews and recorded refusals |
| 5 | Visual review that did not run is a recorded deficiency (Q06) | Passes unseen products | None material | Scripted 400 from the engine |
| 6 | Entry-drive failures get their own headline and class (G09) | Worker told "does not compile" for a runtime fault | Ladder keys on class: pick a task class | `test_kit_gate` on the headline |
| 7 | Converge plan review: one major-only revision after zero blocking; review after polish; do not carry unsent minors (V09, V10, V16) | Up to 6 extra rounds, blockers return | Fewer majors fixed | Replay recorded review rounds through the stop logic and compare the plan chosen |
| 8 | Remove the contradictions (M20/plan.md, D15, Q08) | Models get two instructions; known page-test failures | Prompt changes need the paired experiment rule | Census tests; render the prompts and grep |
| 9 | Keep the brief bounded: dedup errata, revise rather than append (D16, V15) | 34k-167k character briefs sent to every author | A lost obligation: keep obligations section fixed | Apply the new merge to recorded polish replies and diff |
| 10 | Mend rather than refuse in designer and gate: unknown needs, deep headings, stray files (D04, D06, G01, T01) | Same class as today's fault | A needed module goes unnoticed: deficiency must be visible to review | Recorded designer replies and gate workspaces |
| 11 | Window-derived room instead of fixed clips (T02, G12, Q05) | Workers blind to their own tests | Longer prompts | Count clipped inputs in recorded prompts |
| 12 | Kit-gate the web rules and move language facts into kit data (D10, K03, M16, L21, T09, G13) | Wrong on other kits; new kits need C++ | Refactor size; coordinate with the ongoing refactor | Existing kit fixtures |
| 13 | Whole-word kit matching; exact slug routing (K01, V08) | Silent wrong kit or wrong card | None material | Unit tests |
| 14 | Let an `unowned:` blocking finding add a module (M22) | Closes the open half of 188 | Scope growth: require a clause trace | Scripted review reply |
| 15 | Delete or enable `--core`/`--directives` and their prompt text (D12, D13) | No-legacy rule; prompt tokens | None | Build and prompt census |

## Not verified

- Nothing was built or run; behaviour claims come from reading code and recorded files.
- Not read line by line: `fork.cpp`, `canvas_agent.cpp` beyond its thresholds, `contract.cpp`, `worker_contract.cpp`,
  `kit.cpp`, `kit_replay.cpp`, `predicate.cpp`, `runner_*` beyond heuristics, portal code, the hosted adapter. Rules there
  may be missing from this report.
- Evidence counts come from mixed harness builds: some logged faults may already be fixed.
- Fault origins marked by row number were taken from the catalogue, not from the original runs.
