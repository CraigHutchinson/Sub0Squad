# Follow-up session: design first, freedom for experts, rounds after green

Status: open (written 2026-12-02, design for the owner's review; D1, D2 and L1 are built, the order of the rest is section 8). Backlog: [BACKLOG.md](../BACKLOG.md) "Fidelity beyond tests pass"
(this brief replaces its steps 2 and 3), GW22, GW24, GW25, GW28, GW29 ([unified-workflow.md](unified-workflow.md) section 15). Evidence: the 2026-12-02 two-slot
browser OS run ([RESUME.md](../RESUME.md) section 4; the record is kept locally, outside the repository).

## Goal

Make the squad produce more than one session would, not less: a request is first designed as a tree of modules, divided until each leaf is a job one worker
can do well; each card is reviewed before work starts; experts are free to extend the design and the tests, with a gate that stays honest; and the work goes
round again after it is green. Every step is behind a switch, off by default, proven first with scripted agents, then by A/B on the local engine with the
owner's blind rating. Not in scope here: vision tooling, dogfooding, a knowledge store (recorded in section 9, not designed).

## 1. The owner's words (2026-12-02)

> From thr image I'm surprised the browser os isn't better and higher fidelity. It's possible the test first was restricting what the developer did to satisfy
> tests and was less open to flex and evolve? This should be something the milestone/iterarive/backbone should aid in resolving. The goal is iterative chunks
> but not limiting of work, so delegation and working harder to exceed what a single session should create. So in the case of the game creator it should be
> the planning, split, breakdown the work into it's parts and responsibilities so that before starting a work the node could be reviewed for if it could be
> improved by a plan and delegation etc.

> For example, we should allow pushback on tests so development can add new tests and evolve the existing tests by delegation what should be improved so that
> embelishinf and extending details and design is unhindered. Consider how a freedom could be given to allow for open iterarive refinement and improving on an
> initial design - experts is the current lever yet an expert without clear freedom becomes constrained so make this a core pillar for a milestone work

> The model has vision capabilities and we should include tooling for this also, that can be a later improvement to consider when needed.

> Once we are at a good state we should consider the dogfooding goal for the squad as a means to implement a unit of work on the squads own code. This is
> expected only viable after significant progress as to be able to pickup an existing project and work on a specific feature/aspect/area/function is someaht
> different to ground up yet the harness will need this to be able to iterate on improvement and it's possible there could be a need to some small model
> preprocessing tooling to setup the necessary documentation/knowledge store that a small model can work against larger projects effectively which could
> otherwise be a hindrance if given work blindly. The workflow should be proven on much smaller projects first too and have a sandboxed workflow as to not
> modify the harness that is making the run.

> Accept recommendation, make the module design the first stage so that for example the gta game would likely be subdivided down to much more detailed
> modules etc.

("Accept recommendation" is the review of each card before work starts: write it, divide it, or design it first.)

Later the same day, on section 3.4:

> You understood precisely and explanation is on par with the intention. A core goal of the infrastructure is to allow many agents to work on the same file
> this single file browser os is a stress test for this workflow as it allows for clear modularity within the file but also strong reuse and also coherant
> decision and delegation needs.  It should be a part of the initial architect plan to recognise the core project architecture. From the development
> perspective on the canvas each section could be a tagged area/root-block of a file instead of a file in its own right as the agents never directly access
> files it makes no real difference as it shall be abstracted. And yes, the project prompt should go into a scoping phase where we should consider the axis
> on the prompt, within the canvas layering it should still be possible to connect back to the orignal prompt or an area prompt and that tooling is always
> accessible so if an agent is unclear they can link back to the original but also see that their prompt was modified with a justification tag for the
> scoping etc.
> It shouod be the squad that owns the orchestration of the work. There could be a request for clarification back to the user. But currently we should
> automate using best judgement as if I am not available to assist if the plan needs it.
> Continue with recommendations. Make the system as good as possible with agency

And "yes" to section 11 questions 4 and 5: the delivery rule belongs to the root, and modules are regions of one canvas document; the canvas is the
document, and the squad confirms its own directives by best judgement (sections 3.5 to 3.9).

## 2. What in today's code constrains a worker

Read on 2026-12-02 at the commit this brief was written against. Each line is a fact of the code; together they explain a 37-line "GTA clone".

| # | Constraint | Where |
|---|---|---|
| C1 | **Contracts before design.** The planning lead's prompt asks for the test-first SPLIT, then INTERFACE, CONTRACT and worked EXAMPLES in one reply; there is no design heading. The racer's formulas were fixed here, before anyone designed the game. | `src/planner.cpp:162-166` |
| C2 | **No subdivision below a deliverable.** "ONE tester item and ONE developer item per independent deliverable ... NEVER make items of a file's internal parts". A whole game is one item pair. | `src/planner.cpp:210` |
| C3 | **Examples are the planner's, and they bound the tests.** At least 3 worked examples per item; a tester's `minTests` runs "of 3 up to the number of worked examples". The test count, and so the work, is sized by what the planner wrote. | `src/planner.cpp:208`, `:214` |
| C4 | **The size of the work is the size of its tests.** The pre-attempt estimate is `350 + 30 * tests`; division is tried on the first attempt only and at most two levels deep (two dots in the id). | `src/llm_agent.cpp:131`, `:135` |
| C5 | **The default developer sentence is "implement the contract so that the provided tests pass".** Every non-specialist stance also says keep to the contract and write only the files you are asked to write. | `src/stance.cpp:45`, `:61`, `:80` |
| C6 | **A developer may not write tests; a tester only tests.** No route exists for a developer to add a test it thinks is missing. | `src/plan.cpp:224-225` |
| C7 | **The page cannot render.** The fake DOM has "no window, canvas, layout or localStorage", so modules take what they need as parameters; games moved to pure maths and rendering became "the shell's job". | `src/web_templates.cpp:456` |
| C8 | **Push-back only from a failure.** Requests (developer or tester concern) are raised only when the attempt `failed`; a passing developer who sees a weak test has no channel. Test revision (`reviseTests`) sits on failure paths only. | `src/workflow.cpp:902`, `:929`; `src/policy.cpp:97-104`, `:155-158` |
| C9 | **Green is the end.** An accepted item is skipped for good; the workflow's success is "all items accepted; integration passed"; the plan is not revised once accepted. | `src/workflow.cpp:799`, `:781-786`, `:1071-1072` |
| C10 | **What a person sees is never judged.** `web.drive` is report only and never fails the integration; nothing reads it. | `src/harness_web.cpp:412-413` |
| C11 | **A card is at most 1,500 tokens**, so a whole game's contract must fit one card. | `include/sub0squad/plan.hpp:58` |

Test-first is not the fault by itself (C5 and C8 are; the specialist stance at `src/stance.cpp:49-50` already says "keep the code that is right rather than
satisfy the test"). The faults are that the contract is written before the design (C1), is never divided (C2, C4), is sized by its tests (C3, C4), and that
nothing asks for more once it is green (C9, C10).

## 3. Module design as the first stage

### 3.1 The design document

A new first stage writes `design.md` in the workflow sandbox: one Markdown document, one `## <id>` section per module, using the fact-line grammar of the
plan documents ([unified-workflow.md](unified-workflow.md) 5.2), so the projector code is shared with U3. Ids are dotted paths; the dots are the tree, so depth
is the number of dots and a parent's children are found by prefix.

```markdown
## os.games.racer.vehicle
Car physics: speed, steering, friction and collisions with the city's blocks.
Provides: createCar(spec) -> car; step(car, input, dtSeconds, world) -> car
Needs: os.games.racer.world
Observable: holding Up raises speed; releasing it lets speed fall to 0 within 5 s
Observable: steering turns the car only while it moves
Covers: R2
Check: unit tests on step(); drive: hold Up 1 s then release, the speed readout falls
Size: 1800
Split: write - one file, one check, under the lever
The car is a plain object {x, y, heading, speed}. Friction is proportional to speed...
```

Fact keys added by this brief (closed list): `Provides` (the module's contract: exported names and signatures), `Observable` (what a person or a test can
see; this is what tests check, never an internal formula), `Check` (how this node alone is judged; at an interior node, the composition check of its
children, so integration is planned at every level, as GW28 asks), `Size` (estimated tokens of its implementation), `Split` (`write` or `divide`, with the
reason), and `Directive` (on the root `app` only; section 3.4). `Needs`, `Covers` and the prose body are as in 5.2. A node's prose is its design: data shapes,
risks, the reasoning; it is what the card later quotes.

### 3.2 Recursive subdivision

The designer is called once per node that divides, with that node open and the rest folded (section 6). It writes its children as sections in the form above.
For each child it says `write` or `divide`; a child marked `divide` gets its own call. The root's agreement is the request (and the `clarified` answers).

**When a node stops dividing** (it is a leaf when all three hold):
1. its `Size` is at or under `divideAt`, the share of the developer's visible reply budget (section 6: about 3,500 tokens, some 300 lines of JavaScript);
2. it has a `Check` of its own that a test or a drive step can perform;
3. its `Provides` and `Observable` lines fit a card (about 400 tokens of contract, leaving the card room for design quotes).

A node over `divideAt` is divided whatever the designer said. A division whose children restate the parent (same `Provides` and `Observable` text) is
refused, as in unified-workflow 3.3.

**Bounds** (process-file levers; defaults provisional): `design.maxDepth` 4 (root is depth 0), `design.maxChildren` 8 per node, `design.maxCalls` 24 per run.
Crossing one never refuses silently: the node stays a leaf with a `stopped-by-guard` deficiency naming the lever, and the report shows it. This keeps the
owner's direction that no numeric bound hides detail (BACKLOG "Planning adds detail by dividing the work"); the calls lever is the real guard against loops.

**What the GTA clone would become** (illustrative, depth 3 under the request):
`os` -> `os.shell` (`windows`, `drag`, `taskbar`, `reopen`), `os.wallpaper`, `os.special`, `os.games.racer` (`world` procedural city grid, `vehicle`, `camera`,
`render` canvas or WebGL, `input`, `hud`, `loop`), `os.games.second`. There is no assembly module: one file is a directive on the whole deliverable, and the
page is derived from the canvas (3.4). Rendering is a module with its own check (C7), and
the shell's close-and-reopen is a module with an `Observable` line, which is exactly what the run's gates missed.

### 3.3 From design to plan

The planner then writes one tester and one developer item per **leaf** (not per deliverable: C2 is lifted only when `design.first` is on), each card quoting its
node's `Provides`, `Observable` lines and design prose. Interior nodes with a `Check` become integrator items (the existing coordinator, `src/workflow.cpp:803-828`),
so each subtree is integrated where it is designed (under `design.canvasTarget`, an interior node's `Check` is its fold's check, 3.4). A plan check (on) refuses a
plan that leaves a leaf without an item pair, or an item whose part is not its node's: its files, or under `design.canvasTarget` its region of the canvas
document (3.4), never "all of index.html". Tests are derived from `Observable` lines, so a test fixes behaviour, not a formula (C1, C3); `minTests` follows the count of `Observable`
and `Example` lines of the node, not the planner's example count.

### 3.4 Levels: directives on the whole canvas, requirements down the tree

**The owner (2026-12-02):** "We should consider if the prompt is catered for somewhat towards a different level. The one file is a canvas directive in some
respect that the root plan adopts and the breakdown to sub regions/blocks/folds". **The evidence:** the browser OS request ends "The result must be contained
within a single script, and be able to be opened in Chrome browser"; a designer trial on the local model gave that as its reason to keep a whole GTA game
as one module ("one file").

**The rule.** A request's clauses are sorted by level once, at the root, and never again:
* a **directive** binds the whole deliverable, not a part: the delivery form (one script, one page), the stack, the target browser, the licence. The root
  adopts it as a `Directive:` line on `app`, each quoting its clause (a directive that quotes no clause of the request is refused, so none is invented);
* a **requirement** is behaviour someone can check; it goes down the tree as `Covers` and `Observable` lines and is what divides.

Every later designer call is shown the directives as fixed context ("decided for the whole deliverable; never a reason to divide or not to divide"), and a
`Split: write` whose reason only restates a directive is no reason: the node is divided, with a `directive-cited` note (deterministic: its reason matched
against the directive lines). **Modules map to the canvas, not to files.** Under the one-script directive the canvas holds one document (`index.html`);
each interior node is a **fold** (a named region, nested by id), each leaf a **region of blocks** (the functions of its `Provides`). Workers claim and write
their leaf's blocks; nobody writes "all of index.html". The single script is then **derived** from the canvas, not written by an item: checked per block
(the partial compile at commit), per fold (the interior node's `Check` on the fold's text with the folds it `Needs`), and whole (the existing integration).

**What exists today:**
* The root is the request as prose (`src/designer.cpp:133`), and every call is shown the whole request (`:146`): nothing tells a delivery clause from a
  requirement. A prompt sentence was added after D2 saying delivery is never a reason not to divide (`src/designer.cpp:37-38`, uncommitted when this was
  written): a request to the model, not a rule the harness keeps.
* The web plan check **forces the collapse**: with no item writing `index.html` it says "when the request asks for a single file, one item writes all of
  index.html with its CSS and script embedded" (`src/harness_web.cpp:220-223`).
* Deriving one file already exists, from module files: the integration assembles `standalone.html` (modules as `data:` URLs behind an import map, scripts and
  styles inlined) and fails when it cannot (`src/harness_web.cpp:346-411`). So "one script" never needed one writer.
* The fork executor already writes one document by sections: a skeleton of `@@` stubs becomes revision 1, one session owns one function, the coordinator
  commits against the revision shown after a partial compile check, findings are routed to the owning section, and no committed function may be lost in the
  merge (`src/fork.cpp:1-14`, `:784-821`, `:943-948`). But its canvas is one item's files (`:519`), and its sections are owned in process, not by claims.
* Sub0Canvas carries a multi-file revisioned canvas with transactions (`lib/include/sub0canvas/canvas.hpp:63-83`), path-chosen fold regions
  (`lib/include/sub0canvas/outline.hpp:25-30`), stable block ids (`lib/include/sub0canvas/block_index.hpp:124`, used per turn at `src/canvas_agent.cpp:434-449`) and leases on a
  block, file or item (`lib/include/sub0canvas/claims.hpp:38-39`); claims run only in its mock squad (`consumer/mock_squad/include/mock_squad/loop.hpp:28-46`).

**What is missing (said plainly):** no `Directive` level anywhere; the planner gives each leaf its own items and files (`src/planner.cpp:321-325`) with no
notion of a region of a shared document; Canvas outlines are **flat** (R-BLK-3, `docs/REQUIREMENTS.md:195`), so nested folds by design id do not exist;
explicit region markers (`docs/BLOCK_DISCOVERY.md:214-217`) and an HTML page's script regions found by content (`:226-235`) are design only; Sub0Squad
takes no Canvas claim. Until the library carries nested regions, slice L2 parses its own markers in Sub0Squad and moves to the library's provider when one
lands (the change is made in Sub0Canvas first, per this brief's constraints).

**Provisional:** `Directive` as a root-only fact key; directive kinds (delivery, stack, target, licence); the `directive-cited` override; one document per
delivery directive; `// #region <id>` / `// #endregion` as the fold marker inside the page's script; fold checks as gate steps (no model call).

**L1 as built (2026-12-02):** `llm-designer --directives` (off by default) sorts at the root, refuses a directive that quotes no clause, shows the directives to
later calls and divides a child whose reason not to only restates one (`test_planner`). The `Directive:` lines stay prose to `projectDesign`; nothing else reads
them yet, and the canvas mapping (L2) is not built.

The pipeline these sections add, in order: **scope** (3.5) -> **core first** (3.7) -> design by division (3.2) -> card review (4) -> many writers on one
canvas document (3.8), with every prompt traceable to the original (3.6) and every open question settled by a recorded assumption (3.9). The squad owns the
orchestration end to end; no stage waits for the owner. Line numbers in 3.5 to 3.9 are at commit `8dbec28`.

### 3.5 Scoping before design

One **scoper** call, ahead of the root designer call, reads the request along fixed axes and writes each finding as a canvas item: layer `scope`, key
`scope/<axis>/<n>`, data `{axis, text, quote, justification}`, in the workflow's Store (one per run, persisted as the per-attempt store already is,
`src/canvas_agent.cpp:427-432`). The axes (closed list, provisional):

| Axis | What it records | Who reads it |
|---|---|---|
| `delivery` | a directive: delivery form, stack, target, licence (L1's sort moves here) | every designer call, as fixed context (3.4) |
| `architecture` | the shared kernel and services the request implies (an event bus, a window manager, a frame loop, storage) | the root call, which must design them first (3.7) |
| `area` | a requirement area: clauses that belong together (the shell, the wallpaper, the special features, the games) | the root call: one top child per area |
| `quality` | the bar the request sets or implies (fidelity, responsiveness, look) | `Observable` lines; the round checklist (7) |
| `unknown` | a question the request leaves open, with the assumption taken (3.9) | the modules that rely on it, by link |
| `out` | what the request does not ask for, so rounds do not drift | the round owner (7) |

Checks (deterministic, as L1's quote check, `src/designer.cpp:219-224`): every item but `unknown` and `out` quotes the request's own words; every sentence of
the request is quoted by some item, or the scoper is asked once more and a sentence still unquoted is a `scope-gap` deficiency. The root designer call is then
shown the axes in place of the clause-sorting paragraph (`src/designer.cpp:202`).

### 3.6 Prompt lineage: original -> area prompt -> card

Every prompt a worker acts on is an item in layer `prompt`, linked back to the one it was scoped from (Store links are typed and reverse-indexed,
`lib/include/sub0canvas/store.hpp:31-37`, `:241`, `:249` in Sub0Canvas):

* `prompt/app` is the request, verbatim, source `owner`; never edited (H4: the root request is never healed);
* `prompt/<module id>` is the area prompt: the node's prose, `Provides` and `Observable` lines as its designer wrote them; link `partOf` to its parent's
  prompt, links `covers` to the scope items it answers, and a required `justification` (why this is the parent's ask for this area); empty is refused;
* a modification (the card review's design-first, a round owner's revision, a test change passed up) is a new item `prompt/<id>@<n>` with link `supersedes`
  to the previous one, its own `justification`, and the tag `scoped`;
* `card/<item id>` links `implements` to its leaf's prompt. Every card opens with one line: "Your prompt: `<id>` revision n, scoped from `<parent>`:
  <justification>. `READ PROMPT` shows the chain to the original."

**The read, always available.** It extends the read grammar workers already use, `=== READ: <path> SYMBOL name ===` / `LINES a-b`
(`src/canvas_agent.cpp:39-41`), the compact `READ B5` (`:166`, `:582`) and `=== READ: ISSUE n ===`, which is answered from a Store
(`src/canvas_agent.cpp:409`, `:920-971`; `store.hpp:250`):

```
=== READ: PROMPT ===                 this card's prompt and its chain to prompt/app: ancestors to their first line and justification, the original in full
=== READ: PROMPT <id> ===            one prompt in full (any module id; `app` is the original)
=== READ: PROMPT <id> HISTORY ===    its revisions, each with its justification and who made it
READ PROMPT  /  READ PROMPT <id>     the compact forms
```

It is answered in the canvas loop and in fork sections, which today refuse any read in a section's reply (`src/fork.cpp:767-768`). It does not spend one
of the two read replies (`src/canvas_agent.cpp:41`); one prompt-read reply per attempt (provisional), so it cannot loop. A worker that finds its prompt dropped
something the original asks raises a `CONCERN` of kind `lineage` quoting the clause; it goes to the node's designer, whose answer is a new prompt revision
with its justification, or a decline in the worker's next prompt.

### 3.7 The architect's first plan names the core

The root call, given the `architecture` axis, writes `## app.core` before any feature child: the shared kernel and services as modules whose `Provides` are
the interfaces features use (for the browser OS: `app.core.events`, `app.core.windows`, `app.core.loop`, `app.core.input`, `app.core.storage`,
`app.core.render`). Then it divides by `area`. Rules, each a refusal with its reason sent back (as the slips at `src/designer.cpp:217`):

* no `app.core` section with a `Provides` line, unless it says `Split: write - no shared service` with a reason (the counter page);
* a name in two modules' `Provides`: the shared one moves to the core of their nearest common ancestor (`app.games.core` for a loop both games use), so reuse
  is designed at every level, not found later;
* a core module that `Needs` a feature module.

Core leaves come first in the dependency order the projection already gives, and a feature card shows core's `Provides` as read-only interfaces.

### 3.8 Many agents on one file

**The mapping.** Under a delivery directive the canvas holds one document per directive (`index.html`). Each design node is a tagged region of its script,
`// #region <id>` ... `// #endregion`, nested by id, core regions first; a leaf's region holds its root blocks (one per `Provides` name, stable ids from the
block index, `lib/include/sub0canvas/block_index.hpp:124`), tagged with the module id. Agents never see files: they see regions, folded or open.

**The work.** Each leaf item is one job that takes a write claim on its region (a lease with a ttl, renewed per turn; refusals name the holder and expiry,
`lib/include/sub0canvas/claims.hpp:96-118`) and commits transactions against the revision it was shown; non-intersecting edits rebase, an intersecting one is
refused naming the edit in the way (`lib/include/sub0canvas/canvas.hpp:4`, `:59-60`, `:73`). An edit outside the writer's region is refused; what it wanted becomes
a note on the owner's region (`claims.hpp:136`) or a `PROPOSE` (5.1). Other regions are shown folded to their `Provides`; core is shown as its interfaces.
Inside its region a job may still fork its functions as sections.

**One file, folded (owner, 2026-12-02).** A job does not get a narrow window: it sees the **whole file** with what is out of its scope folded, and it may
unfold anything it needs, such as common code held by another region or block. Reading is never limited by ownership; only writing is. This is why an item names
its part in a separate `region` field and keeps the real path in `files`: every view, and the viewer, still see one coherent file. Today `sectionView`
(Sub0Canvas `outline.hpp`) gives the whole file with function bodies folded and named ones open; folding a whole marker region to its `Provides` is **not built**.

**Volatile regions (owner, 2026-12-02; recorded, not needed yet).** A temporary region that is not written into the text, anchored to a line range, including
one inside a function, would let work be split over existing code more freely than markers or functions allow. Sub0Canvas has no such thing: a claim names an
item, a block, a file or a marker region. It is recorded in Sub0Canvas `docs/BACKLOG.md`.

**What `src/fork.cpp` already does:** a skeleton of `@@` stubs passes the partial compile check and becomes revision 1 (`:1-4`, `:640`); one session per
function, side by side up to the idle slots (`:5-6`, `:696`); commits against the revision shown, rebased, conflicts counted (`:784-789`); a commit is refused
only for errors inside its own function (`:792-795`); no committed function may be lost in the merge (`:229-244`, `:943-948`); compile errors go to the owner
of the function they are in (`:1013-1029`); uncalled functions are removed without a model call (`:975-981`). **What it cannot do:** its canvas is one item's
files, built and dropped inside one job (`:427`, `:519`); ownership is a map under one in-process mutex (`:428`), not a claim; its regions are function bodies
(`:714`), not design folds; so two items cannot share a document.

**What moves into Sub0Canvas** (changed there first, then pinned):
1. **Nested marker regions**: a provider pass that makes `// #region <id>` blocks outline nodes of kind `region`, children nested
   (`lib/include/sub0canvas/blocks.hpp:17-26`; R-BLK-3 is flat today, `docs/REQUIREMENTS.md:195`; the design is `docs/BLOCK_DISCOVERY.md:112`, `:214-217`).
2. **Region claims and the claim-checked commit**: a claim on a region covers its blocks (as a file claim covers its blocks, `claims.hpp:56`), and one call
   applies a transaction only when every span it touches lies in the writer's live claims (claims know blocks, items and files today, `claims.hpp:39`; the
   canvas knows nothing of claims). Claims run only in the mock squad so far (`consumer/mock_squad/include/mock_squad/loop.hpp:28-46`).
3. **The no-lost-commit check** over the transaction log, so every writer of the document has it, not only a fork.

**What stays in Sub0Squad:** the skeleton from the tree, the one process that owns the run's document and Store (as the query layer requires one owner,
`lib/include/sub0canvas/query.hpp:12-13`), routing findings to region owners, and the gates. The lineage walk (3.6) is written over `Store` links here and
moves to the library's query when the live views serve it.

### 3.9 Clarifications by best judgement

No stage waits for the owner. A stage that meets an open question (the scoper, a designer, the card review, a worker's `CONCERN`) records an assumption as
an `unknown` scope item, data `{question, assumed, alternatives, reason, reversible}`, and raises a `clarification` request with `blocking` false naming
that key (requests carry `blocking`, `src/cli_project.cpp:386-397`); work goes on at once. Modules that rely on it link `assumes` to the item. An answer that
differs supersedes the assumption, and the items linked to it reopen in the next round (7), never inside an attempt. The clarify step already settles a topic
without asking when told to take defaults (`src/clarify.cpp:203`, `:216`); unattended is now the default, and the settled source is `assumed` with its
reason. The report lists every assumption first, so the owner can overrule any of them later.

**L2 as built (2026-12-02), the skeleton only:** `scriptSkeleton` (design.hpp) writes the one-page skeleton on Canvas's `nestInMarkerRegions` markers
(`test_design`). Not yet: the `design.canvasTarget` switch, the planner's region items, the plan check's wording, fold checks and core-first order.

**M1 in part (2026-12-02):** `shared_page.hpp` keeps one page, its claim events and a lock in a directory; writers claim a region and replace its body under
Canvas's region claims (`test_design`: three threads, five commits each, nothing lost). **Not yet:** no job or agent uses it (`design.sharedCanvas`, the leaf
jobs, routing a failure to the region's owner), the
commit takes a region body, or lines counted inside the region (`commitRegionLines`), which edits elsewhere cannot move. A commit now renews its writer's claim, `releaseRegion` ends one, and `ownerOfFunction` names
the region and holder a failing function belongs to (`test_design`); nothing calls it from a test failure yet.

**A1 as built (2026-12-02):** `llm-designer --core` (off by default) asks for `app.core` first and sends back a root without it, a function offered by two
sibling modules, and a core that needs a feature (`test_planner`). Two modules in different subtrees offering one name are not seen, and a feature card does
not yet show the core's interfaces.

**Plan items and regions (2026-12-02):** a plan item may name a `region`; with `SUB0SQUAD_CANVAS_TARGET=1` two items may list one file when their regions do
not nest (`test_plan`). Chosen over region names inside `files`, which every reader of paths would have had to learn. Nothing merges the items' outputs yet, so
the switch is not for a real run.

## 4. The card review (before work starts)

Before the first attempt of each item, `leaf.review` decides one of:
* **write**: go as it stands (no call when the triggers below are absent);
* **divide**: the item is too big or mixes responsibilities; its node goes back to the designer as `divide` (3.2), and its children replace it;
* **design first**: the card fixes an internal formula or leaves a person-visible requirement without an `Observable` line; the designer writes the node's
  design section, the card is regenerated from it, and frozen formulas become observable behaviour;
* (any verdict may add `Observable` lines the request implies; they go to the node, not only the card).

**Triggers for a review call** (deterministic, no model): complexity 3 or more; an `Observable` or `Covers` line of a person-visible requirement; an example
line with a numeric internal (a formula); the estimate over `divideAt`. Without a trigger the verdict is `write` with no call. The review sees the card, its
node, its parent and its siblings folded. It writes one `review-1` record to the journal: `{item, verdict, reasons, triggers, nodeRevision}`.

The review runs before the tester too: a tester's card is reviewed on the same node, so tests are never written ahead of the design they test.

## 5. Freedom for experts (the core pillar)

### 5.1 What an expert may do without asking

Every worker's system message states this charter as one rendered paragraph (from one table, as unified-workflow 3.9 requires), in every stance but `closed`:

| An expert may, without asking | How it is recorded |
|---|---|
| decide its module's internal structure, helpers and extra files inside its node's folder (`Parts:` as a folder) | the canvas log; the claim covers the folder |
| **add tests**: a developer owns `tests/<stem>.dev.test.mjs` beside the tester's file; added tests must pass on its code and fail against the stub | counted in the module's suite once the item is accepted; the test owner is told (non-blocking) |
| **extend the design**: behaviour beyond the contract, while every given test passes and `Provides` is kept | an `EXTEND:` block; the node's prose and `Observable` lines are updated by reconcile (unified-workflow 3.7: code is the strong form) |
| **propose new modules**: `PROPOSE: module <id>` with purpose and `Provides` | to the node's designer; accepted, it is a new node and item pair ordered ahead of what would use it |
| **change or replace a test**: by raising it to the test owner (5.3) | a `test-change` record with its answer |
| push back on the card, the contract or the design | the existing `CONCERN` and request routes (GW17c, GW25, GW29) |

**Needs a decision first:** deleting or weakening an accepted test; changing a `Provides` signature another module uses (a `PROPOSE` to the parent's owner,
unified-workflow 3.6); writing another module's files.

The developer sentence (C5) becomes "make the module as good as the request deserves; the tests are the floor, not the ceiling", A/B-compared against today's.

### 5.2 How the gate stays honest

Freedom must not become deleting failing tests. The gate enforces these mechanically (no model), whenever `freedom.charter` is on:

* **H1 the suite is a ratchet.** The gate keeps the set of accepted test names per module. A name missing from an attempt's run fails the gate ("test removed
  without a decision") unless a `test-change` record answered `included` names it.
* **H2 a changed test still bites.** A changed or replacement test is run against the stub (it must fail) and against the last accepted implementation when
  there is one (the result is recorded either way).
* **H3 coverage never drops.** Every `Observable` and `Example` line of the node keeps at least one test that names it (`covers:` in the test name or a
  comment); a change that leaves one uncovered is refused unless the node's line itself was revised by its designer.
* **H4 the requester never judges.** A test change is answered by the test owner (a fresh call in the tester stance), never by the attempt that asked; a
  dispute that repeats goes to the arbitrator (unified-workflow 3.4) with the node as the planning excerpt. The root request is never healed.
* **H5 every change is visible.** The report lists per module the tests added, changed and removed, with the reason and who decided; an item accepted in the
  same attempt as a change to its tests says "accepted after a test change".
* **H6 additions count only if they bite.** A developer's added test that passes against the stub is kept but not counted for coverage.

### 5.3 Push-back on tests as a protocol

A `TESTCHANGE` block, allowed from **any** attempt, passing or failing (lifting C8):

```
=== TESTCHANGE ===
test: tests/racer.test.mjs :: speed follows v = v0 * 0.98^t
kind: frozen-internal          (wrong | contradictory | over-specified | frozen-internal | missing | extend)
evidence: design line "speed falls to 0 within 5 s"; the formula is not in the request
proposal: assert speed decreases monotonically and is 0 within 5 s with no input
blocking: no
=== END TESTCHANGE ===
```

Its life, on the request records GW17c built: **raised** (recorded before the reply is read, like `takeConcerns`) -> **delivered** to the item that owns the
test file (an `answer-tests` job: the tester stance, the node, the test, the evidence; one call) -> **answered** `included` (a new suite version; items graded
by it are re-gated by a gate job, no model call, and redone only if they now fail), `declined` with a reason (in the requester's next prompt), or `passed-up`
to the node's designer when the test is right for its contract and the contract is what is wrong. Blocking is the requester's claim; a non-blocking change
never holds an accepted item. Cost guard: three test changes per item per round (provisional), recorded when it acts.

**H1 as built (2026-12-02):** a gate given `--ratchet 1` keeps an accepted item's passed test names in `items/<id>/suite.txt` and refuses a later pass that
lacks one, unless `suite-removals.txt` names it (`test_planner`). No process passes the argument (the `freedom.charter` switch is not built), the removals file
is written by hand until push-back on tests exists, and H2 to H6 are not built.

## 6. The small-model context budget (one 32,768-token slot)

Two slots run at once and each has its own 32,768 tokens; nothing borrows across slots. Estimates (tokens; calibrate from capture's per-call usage before
the A/B):

| Call | System, stance, charter | Request and node chain | Folded neighbours | Card / own text | Reasoning reserve | Visible reply | Margin | Total | Left for reads |
|---|---|---|---|---|---|---|---|---|---|
| Designer, one node | 1,500 | 500 + 1,600 (4 levels x 400) | 1,200 (8 siblings x 150) | 1,000 | 8,000 | 4,000 (8 children) | 1,000 | 18,800 | 14,000 |
| Card review | 1,200 | 1,500 | 1,200 | 1,500 | 4,000 | 800 | 800 | 11,000 | 21,700 |
| Tester, one leaf | 2,000 (with the harness brief) | 1,000 | 1,000 (stub, read-only) | 1,500 | 6,000 | 3,500 | 1,000 | 16,000 | 16,700 |
| Developer, one leaf | 2,000 | 1,000 | 1,000 (neighbours' `Provides`) | 1,500 + 3,000 tests + 3,500 own file on a repair | 6,000 | 3,500 | 1,000 | 22,500 | 10,200 |
| Round owner | 1,500 | design.md folded to depth 2: 3,600 | evidence pack 4,000 | | 8,000 | 4,000 | 1,000 | 22,100 | 10,600 |

What follows from it: `divideAt` (about 3,500 tokens of code) comes from the developer's row, because its own file must fit the repair turn; `design.md` is
never shown whole past depth 2; a designer's children are capped by its visible reply (8 children at about 400 tokens each), which is where
`design.maxChildren` comes from. These numbers are rendered from the engine profile's record (unified-workflow 7.1), never typed into prompts.

## 7. Rounds after green

With `rounds.afterGreen` N (default 0; provisional 2 when on), after integration passes:
1. **Evidence pack:** the drive report (extended: close and reopen each application, drag a window, canvas change under input compared with the same time
   idle, so self-animation no longer reads as "responds"); a checklist from the request (each clause: met, unmet, not checked by any evidence); open
   deficiencies, declined test changes, accepted `EXTEND`s and module proposals.
2. **Round owner** (the designer stance at the root): revises `design.md` (new nodes, extended `Observable` lines, `TESTCHANGE`s of its own) and writes a
   round brief. Each revised node goes through the card review and becomes new or reopened items; accepted work is kept and re-gated, redone only when its
   tests changed and now fail. Stages are derived from the record (`src/workflow.cpp:661-662`), so the items stage reopens without bookkeeping.
3. **Integrate and drive again.** Stop at N rounds, or when a round met no new checklist clause and fixed no drive failure, or at the round's call budget.
   Each round's page is kept as its own snapshot, so the owner can rate round 0 against round N blind.

A round never removes an accepted test except through H1.

## 8. Ordered slices

Each slice: tests written first and seen failing, scripted or mock agents only, off by default, quick tier passing, then pushed. No real-model run is started
by an agent.

**Built:** D1 (the design document and stage), D2 (the recursive designer), L1 (directives at the root); their notes follow the A/B below.

**To build, in this order.** Each is off by default; the test named is the first one written, and it must be seen failing.

1. **C1, nested marker regions (Sub0Canvas)** (3.8): `// #region <id>` ... `// #endregion` become outline nodes of kind `region`, nested as written, the
   functions inside them their children. Switch: a marker option in the language policy, off. Files: `lib/include/sub0canvas/blocks.hpp`,
   `lib/src/blocks.cpp`, `lib/tests/test_outline.cpp`, `docs/REQUIREMENTS.md` (R-BLK-3), `docs/BLOCK_DISCOVERY.md`. Test: `test_outline`, case
   `region-markers-nest`: a script with `app` holding `app.core` (two functions) and `app.games` holding `app.games.racer` (one function) gives region nodes
   named by id, nested as written, each function a child of its innermost region, every span inside its parent's; an unclosed region marks the outline
   `partial` and closes at the end of the text; with the option off the outline is byte-identical to today's.
2. **L2, modules as regions of the canvas** (3.4, 3.8): the `index.html` skeleton derived from the tree on C1's markers, core regions first, one `@@` stub per
   `Provides` name; leaf items own a region, not a file; the plan check stops asking one item to write all of `index.html`
   (`src/harness_web.cpp:220-223`); `standalone.html` as today. Switch: `design.canvasTarget` (needs `design.directives` and `--fork`). Files:
   `src/design.cpp`, `src/planner.cpp`, `src/harness_web.cpp`, `src/fork.cpp`, `tests/test_design.cpp`, `tests/test_fork.cpp`. Test: `test_design`, case
   `single-script-skeleton-from-tree`: the racer fixture with a one-script directive gives one `index.html` skeleton whose regions parse back (through C1) as
   the tree, each leaf's inside its parent's, in dependency order, with one `@@` stub per `Provides` name; with the switch off the projection and the plan
   check's text equal today's.
3. **C2, region claims and the claim-checked commit (Sub0Canvas)** (3.8): a region claim covers its blocks; one call applies a transaction only when every span
   it touches lies in the writer's live claims. Switch: a policy field, off (today's claims unchanged). Files: `lib/include/sub0canvas/claims.hpp`,
   `lib/src/claims.cpp`, `lib/tests/test_claims.cpp`. Test: `test_claims`, case `commit-outside-claimed-region-refused`: writer A holds `app.core`, B holds
   `app.games.racer`; B's transaction on a line of `app.core` is refused naming A's claim and its expiry; B's edit inside its own region at a stale base
   revision rebases and applies; at A's `at + ttl` B may take `app.core`.
4. **M1, many items writing one document** (3.8): the run owns one canvas document and Store; leaf jobs claim and write their regions side by side; a test
   failure goes to the region that owns the named function; the no-lost-commit check runs over the log. Switch: `design.sharedCanvas` (needs
   `design.canvasTarget`). Files: `src/fork.cpp` (sections inside a region, the canvas passed in), `src/workflow.cpp`, `src/canvas_agent.cpp`,
   `src/harness_web.cpp`, `tests/test_workflow.cpp`. Test: `test_workflow`, scenario `three-leaves-one-page`: scripted agents for `app.core.loop`,
   `app.games.racer.vehicle` and `app.games.racer.hud` write one `index.html` at once; each commit lands inside its writer's region; a scripted edit into
   another region is refused naming the holder and becomes a note on that region; a stale-base commit rebases; `standalone.html` derives and integration
   passes; with the switch off the action stream equals today's fixtures. **This is the earliest end-to-end proof of many agents writing one file.**
5. **S1, scoping and recorded assumptions** (3.5, 3.9): the scoper call, the `scope` layer, the quote checks, an `unknown` raising a non-blocking request,
   clarify's `assumed` source. Switch: `design.scope`. Files: `src/designer.cpp`, `src/clarify.cpp`, `include/sub0squad/design.hpp`,
   `tests/test_planner.cpp`. Test: `test_planner`, case `browser-os-scope-axes`: a recorded scoper reply gives the one-script `delivery` item, an
   `architecture` item, four `area` items, a `quality` item and an `unknown` ("which two games") with its assumption; the Store holds them in layer `scope`;
   each but the unknown quotes the request; one `clarification` request is raised with `blocking` false naming the assumption's key; an item quoting words
   not in the request is refused; the root designer call shows the axes, not the clause-sorting paragraph.
6. **A1, the core first** (3.7): `app.core` required in the root reply, a shared `Provides` name refused and moved to the common ancestor's core, core
   never needing a feature. Switch: `design.core`. Files: `src/designer.cpp`, `src/design.cpp`, `tests/test_planner.cpp`, `tests/test_design.cpp`. Test:
   `test_planner`, case `core-before-features`: a root reply without `app.core` is refused once with the reason; a reply where `app.games.racer` and
   `app.games.second` both provide `startLoop` is refused naming both; the accepted design projects the `app.core` leaves first.
7. **P1, prompt lineage and `READ PROMPT`** (3.6): prompt items with `partOf`, `supersedes` and `justification`, the card's opening line, the read answered in
   the canvas loop and in fork sections. Switch: `prompt.lineage`. Files: `src/designer.cpp`, `src/planner.cpp`, `src/agent_card.cpp`,
   `src/canvas_agent.cpp`, `src/fork.cpp`, `tests/test_canvas_agent.cpp`. Test: `test_canvas_agent`, case `read-prompt-walks-to-original`: on the card of
   `app.games.racer.vehicle` a recorded reply `=== READ: PROMPT ===` is answered with its prompt, the racer's and the games' (each with its justification) and
   the request verbatim; a revised prompt shows revision 2 and its justification; the read spends neither of the two read replies; a second prompt read in
   the attempt is refused.
8. **D3, the card review** (4): switch `leaf.review`; files `src/workflow.cpp`, `src/process.cpp`, a review mode in `src/architect.cpp`,
   `tests/test_workflow.cpp`. Test: `test_workflow`, scenario `review-divides-racer`: a scripted `divide` verdict on `dev-racer` sends its node to the
   designer, its two children's items replace it, and the racer's tester has not started; with the switch off the action stream equals today's fixtures.
   Under P1 a design-first verdict writes a prompt revision with its justification.
9. **D4, the charter and the honest gate** (5.1, 5.2): switch `freedom.charter`; files `src/stance.cpp`, `src/plan.cpp`, `src/harness_common.cpp`,
   `tests/test_project.cpp`, `tests/test_plan.cpp`, `tests/test_stance.cpp`. Test: `test_project`, case `suite-ratchet-refuses-silent-removal`: a developer
   attempt whose run lacks an accepted test name fails with "test removed without a decision"; the same attempt with an `included` test-change record naming
   it passes.
10. **D5, push-back on tests** (5.3): switch `tests.pushback` (needs `leaf.allow.requests`); files `src/stance.cpp`, `src/workflow.cpp`, `src/policy.cpp`,
    `tests/test_workflow.cpp`. Test: `test_workflow`, scenario `testchange-from-passing-attempt`: a passing developer attempt carrying a `frozen-internal`
    change raises a request to the tester, one answer job runs, `included` gives a new suite version, the developer item is re-gated with a gate job (no agent
    job) and stays accepted.
11. **D6, rounds after green** (7), with the drive extensions; an answered assumption (3.9) reopens its linked items here. Switch `rounds.afterGreen`; files
    `src/workflow.cpp`, `src/harness_web.cpp`, `src/process.cpp`, `tests/test_workflow.cpp`. Test: `test_workflow`, scenario `round-after-green-adds-module`:
    with 1 round, a scripted round owner adds `os.shell.drag`; only its items run; earlier items keep their attempt counts; integration runs twice; the note
    ends "round 1 of 1".
12. **M, the rating kit** (report only, any time before the first A/B): no switch (a script); new `validation/rate/`. Test: its self-test: two run folders give
    one pair sheet whose labels do not reveal the arm, and a key file the sheet does not reference.

Why this order: the many-writers path (1 to 4) is the infrastructure's core goal and its largest risk, and it can be proven on the D1 fixture with scripted
agents before any model scopes; 5 to 7 are prompt and record work tested with recorded replies, and each improves what 4 is given rather than whether it works.

**The A/B** (same seeds and engine profile, off against on, per slice; five seeds for a look, twenty to decide; small projects first: the counter page, then
the calculator, then the browser OS, which waits for the long validation late in the backlog):
* **the owner's blind rating**: paired screenshots and the opened pages, labelled at random, scored 1 to 5 overall and met or unmet per checklist clause; the
  key is opened only after scoring;
* the checklist clauses the drive evidence shows met; applications that open, reopen and drag without error; canvases that change under input more than idle;
* shipped lines a test runs; modules and depth reached; tests added, changed and removed, each with a decision (**tests removed without a decision must be 0**);
* calls, tokens and wall time, so "more" is weighed against its cost.

**As built (2026-12-02), D1 in part:** `design.hpp` / `design.cpp` parse `design.md` and project its leaves in dependency order with the three levers
(`test_design`). A module at depth 4 is the one that is not divided. **Not yet at that point:** the `design` stage, `mock-designer`, the planner's `--design`, the plan check
and the `design.first` switch, so nothing in a run reads a design.
Later the same day: the `mock-designer` tool, `llm-planner --design` and its check (`test-<leaf>` and `dev-<leaf>` items, dots written as `-`) were built.
The switch is a process file: a `design` job stage ahead of `plan` and `--design` among the planner's arguments; no built-in process has them, and no model designs
yet (D2), so a real run does not change.

**D2 as built (2026-12-02):** `llm-designer` divides the root module `app` and each child whose `Split` says divide (or whose `Size` is over `divideAt`),
refuses once a child that restates its parent, and stops at `design.maxCalls` with a deficiency (`test_planner`, recorded replies). **Short of section 3 and 6:**
a call shows only the request and the open module (no folded neighbours or ancestor chain), the levers are the defaults (`--max-calls` aside), and no real
model has run it.

**First trials on the local engine (2026-12-02, designer only, the browser OS request).** Trial 1: one call, refused (module ids a level too deep were dropped;
two modules needed each other; the racer was kept whole). The designer now sends those slips back. Trial 2: 3 calls, about 4.5 minutes, 18 leaf modules, both
games divided; the shell still cites the single-file rule (3.4), and the racer has no render or loop module. Two single samples: not evidence of a rate.

## 9. Later (recorded, not designed)

* **Vision tooling.** The engine already loads with vision. A `LOOK` read that returns a drive screenshot to a call that asks for it (the round owner, the
  card review of a visual module); a judge aid only, never a replacement for the owner's blind rating. Considered when the drive report proves too thin.
* **Dogfooding on the squad's own code**, once the browser OS and the calculator have passed rounds: a unit of work is one backlog row with a named failing
  test, run on a **sandboxed copy** of the repository at a pinned commit, with its own build and test directories outside the checkout. The running harness,
  its checkout and its binaries are never the target; the result is a patch for a person to apply.
* **A knowledge store step for larger projects**: a small-model preprocessing pass that folds an existing project into `knowledge/<area>.md` documents (a module
  map from the Sub0Canvas block index, one summary per file, the project's own docs digested into fact lines), read by id like any other document and
  refreshed by content hash. Needed before dogfooding, because a small model given a large project blind spends its context finding its way.
* **Smaller projects first**, for both: a project the squad itself built (the calculator) given a feature request, then a small area of the squad's code.

## 10. Choices made on the owner's behalf (provisional)

The design document as one Markdown file with dotted ids; the bounds 4 / 8 / 24 and that crossing one is a deficiency, not a refusal; the leaf rule
(`divideAt` about 3,500 tokens, own `Check`, card-sized contract); the review triggers; the developer's own `.dev.test` file as the way to add tests; three test
changes per item per round; the test owner as a model call with the arbitrator above it; two rounds when on, and the stop rule; the budget figures of
section 6 until capture calibrates them; the order of section 8; the choices marked provisional in 3.4; the scope axes (3.5), the one prompt read per
attempt (3.6), and `app.core` as the core's id (3.7).

## 11. Questions for the owner

1. **Who approves removing or weakening a test?** Proposed: the test owner (a model call), with the arbitrator on repeat and the owner only by escalation; the
   owner sees every change in the report. Or should a removal always reach you?
2. **How far beyond the request may a round go?** Proposed: extensions are welcome when traced to a request clause or marked `Extra:` and rated by you; or
   should rounds only close unmet clauses?
3. **Depth: a configurable lever or never capped?** Unified-workflow 3.3 says depth is reported, never capped. This brief proposes `design.maxDepth` 4 as a
   lever whose crossing is a recorded deficiency. Which do you want?
4. *(Answered 2026-12-02, section 1: the canvas is the document.)* **Is the one script the canvas itself, or derived from it?** Proposed (3.4, L2): one canvas document whose folds are the design tree, written by region.
   The alternative keeps module files on the canvas and derives the one script by the assembly that exists (`src/harness_web.cpp:346-411`), which needs no
   nested regions in the library. Which do you want?
5. *(Answered 2026-12-02, section 1: the squad, by best judgement, 3.9.)* **Who confirms the directives?** Proposed: the root designer sorts them, held to quoting the request, and the report lists them. Or should they be
   confirmed in the clarify step before any design?

## Done means

The twelve slices of section 8 land with their tests, each off by default; the A/B on the counter page and the calculator reports the owner's blind rating and the measures of
section 8 with zero tests removed without a decision; the browser OS A/B follows in the late validation.

## Environment and constraints

The owner's standing rules ([STATUS.md](../STATUS.md) section 6). Scripted and mock agents only until the A/B; the model server on port 8092 is shared and only
queried; one build at a time; test builds outside the checkout. Nothing leaves the machine (frontier off). A change to the canvas library is made in
[Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) first.
