# Kit modularity: review and plan (2026-12-24)

Status: phases 0 to 3 built 2026-12-25 on `feat/kit-modularity`; what is left is in the Outcome (section 7). Sections 1 to 3 describe the kits as
they were. It reviewed the built-in kits for where inheritance, extension or plug-in
modularity would remove duplication, and ranks the work by what it does for the current goal: finish the canvas adoption, prove a
greenfield browser calculator (`web/app@1`) on cheap models with no harness faults, then Lylat Wars (`web/3d@1`). It follows the
earlier kit review that added shared parts (commits `08d1d5f2`..`0a1db5cf`, [interventions](../proving/interventions.md) rows 204 and
205) and the kit-caused classes of [run-fault-classes-2026-12-24.md](run-fault-classes-2026-12-24.md) (K1, K2, K6, K10). The kit
evolution backlog item and the requirements layer are another session's; this plan names where it meets them and does not edit them.

## 1. What exists

- A kit is a directory `registry/kits/<family>/<kind>@<n>/`: `kit.json` (schema `kit-1`), long texts as `@file:brief.md`,
  `facts.md`, `plan.md`, `discovery.md`, `files/`, optional `roles.json` ([kit-core.md](../architecture/kit-core.md) section 4.1).
- **Parts** (`registry/parts/<name>/files/`) are the only sharing today, and share **files only**. `kitFromTree` (`src/kit.cpp`) lays
  each named part's files beside the kit's own and refuses a path given twice. The part names are not kept: once read a kit is its
  files, so `toJson`, `contentHash`, the workflow snapshot (`<workflow>/kits/`, written by `writeKitDir`) and `kit show` all see one
  self-contained, resolved kit. `test_kit` refuses two identical files under `registry/kits` or `registry/parts`.
- **`children`** is composition, not inheritance: the kits a node of this kit may contain (`web/app` may contain `web/library` nodes;
  `web/3d` may contain `web/library` and `3d/mesh`), checked by `Plan::validate`. It shares nothing.
- Code defaults already exist for several fields (`JudgeRules` in `kit.hpp`, `divideBySections = false`).
- The judge's rules are rendered once for the governance facts (`describeRules`, `verdict.cpp`), but workers read the briefs.

## 2. Measured duplication

Measured over the seven built-in kits with `@file:` texts resolved (a sentence-pair scan, `difflib` ratio at least 0.75, and exact
field comparison). Files: no duplicate is left since `08d1d5f2` removed 13 copies.

**Manifest fields.** 29.2 KB of resolved manifest; 1,872 bytes are field values repeated verbatim in another kit.

| Field | Identical in | Note |
|---|---|---|
| `judge` | 6 of 7 (all 7 equal the code defaults in `JudgeRules`) | a rule with eight sources: the struct and seven manifests |
| `hostCalls`, `importPattern`, `stubFunction` | the 3 web kits | `hostCalls` carries Three.js names (`lookAt`, `setSize`, `render`) into `web/library`: copied, not chosen |
| `runner`, `testSuffix`, `modulePath` | 4 (3 web, `kit/designer`) | a language/runtime trait, not a kit's |
| `divideBySections: false` | 5 | equals the code default |
| `parts`, `needs`, `planRules`, `sourceGlob` | `web/app`, `web/3d` | |

**Texts a model reads.** 75 near-duplicate sentence pairs across kits. The largest groups:

- **The test-intent rule** ("a tester's tests of new behaviour fail against those stubs ... `intent: guard: <reason>` on the line
  above it") is in the briefs of 6 kits, worded 4 ways (`failed check rather than a crash, a hang or a build error`, `failed assertion
  rather than a hang`, `by assertion (not by crash/timeout)`, Python's `#`), and an eighth time, longer, in `describeRules`. The judge
  enforces one rule; workers are told it in the kit's words.
- **The stub sentence** ("the plan's scaffold supplies a stub of every module a developer writes ... do nothing and never throw") in 5
  kits' briefs, 2 plan briefs and 3 facts.
- **The fake DOM's use** (`createDom`, `add` takes a tag, `getElementById` is null unless `add` made it) in 3 web briefs, worded 3 ways
  (`web/library` destructures `{ document, add }`, the others `{ document, add, window, frame }`).
- **The browser helper's use** (`openPage`, close every page, `waitFor`) in `web/app` and `web/3d`, worded differently.
- **Harness facts in kit facts**: "a worker replies with whole files as `=== FILE: ...`" in 3 kits' facts (an executor fact, false for
  the canvas worker); the integrator sentence in 2.

**Drift: the copies have already diverged** (the K2 class, "one fact, two texts", which cost calc-haiku-5 and calc-haiku-6 their
plans):

- `web/3d`'s plan brief asks for stubs "exporting every symbol with `undefined`/empty bodies"; its own brief and every other kit say
  a stub's test fails "by assertion (not by crash)". An export that is `undefined` fails by `TypeError` when called: the plan brief
  contradicts the brief beside it.
- `web/3d`'s facts are 558 bytes against `web/app`'s 1,579; `web/3d` does not say what `web/app` learned in the calculator runs:
  `index.html` loads its modules and the harness builds the one-file copy (row 214, K2), a test waits for a fact and never a fixed
  time, it asserts `page.errors` is empty, one `test()` per behaviour, a fraction compared with a tolerance, what the workspace starts
  from and how the integrator checks the page. Lylat Wars would meet each again.
- The two web plan briefs state the entry item's dependencies in different words ("depends on the items whose modules it loads"
  against "depending on all sibling `dev-*` modules").

The duplication that matters for the goal is not bytes: it is that a fix made in `web/app`'s texts during the calculator proving does
not reach `web/3d`, and that a harness rule is restated, slightly differently, in each kit.

## 3. Shapes weighed

Constraints, from the brief and the standing rules: the resolved manifest stays inspectable and pinned per workflow; what a model is
shown must not grow; a rule has one source; no legacy; structural guards.

| Shape | For | Against |
|---|---|---|
| **A. Parts only, as now (files)** | Proven, simple, resolution keeps hashes and snapshots unchanged | Shares none of the duplication left: it is all manifest fields and text |
| **B. Single inheritance** (`"extends": "web/app@1"`) | One line per kit; natural for `web/3d` over `web/app` | The kits are not a chain: `web/library` cannot be `web/app`'s base (its `cannot` says "show or check a page", its brief "no page, touch no global at import"); `web/3d` would inherit `requestWords` (triage counts them: inherited "web", "page", "canvas" change which kit a request picks) and `cannot` ("use third-party packages", while it ships Three.js). Every field needs an override rule anyway, so it becomes mixins with a privileged parent; a base edit silently changes every descendant; a reader of `web/3d` must walk the chain |
| **C. Mixins / plug-in parts** (parts also give manifest fields and text paragraphs) | Matches the real axes: a language (`es-module`), a test helper (`dom-stub`, `browser`), a page (`web-page`). Same resolver, same conflict rule (given twice is refused), same "names not kept", so snapshots, hashes and `kit show` stay resolved. The usage paragraph lives beside the helper it describes | Indirection: a kit's brief is assembled from several files; paragraph order must be defined; one part edit changes several kits' prompts at once (intended, but a Lylat-motivated edit can regress the calculator). Mitigations: `kit show --sources`, the prompt census diff names every kit affected, the calculator corpus replay |
| **D. Generation from judge rules** (and from code, as K1 did for helper signatures) | A rule has exactly one source: the judge that enforces it. Already done for `facts` (`describeRules`) and helper signatures (`suppliedView`) | Generated prose loses per-language wording ("a build error" for C++): the language part must supply that clause. A prompt change, so the prompt-review rule applies |
| **Code plug-ins** (runners loaded at run time) | Kit creation could add a tool without a build | Runners are C++ by design (`kit/designer` "cannot write or load a runner"); trust and sandboxing; nothing in the goal needs it |

**Recommendation: D for rules the harness enforces, C for everything else; not B; not code plug-ins.** Resolution stays at load time,
so a model is never shown "see base kit": it is shown the resolved text, as now. Pinning is unchanged because the snapshot is already
the resolved `toJson` with texts inline and files laid; reuse keys already use the resolved `contentHash`.

## 4. Phases, ranked by the goal

### Phase 0: one source for defaults (now; no model-visible change; under an hour)

- Delete the `judge` block from all 7 manifests and `divideBySections: false` from 5: each equals the code default. `toJson` writes
  both fields always, so every `contentHash`, snapshot and census is byte-identical: record the 7 hashes before and after in the commit
  (a one-off proof, not a permanent golden). Do not touch `modulePath` here: `toJson` writes it only when non-empty, so removing it
  changes the hash.
- **Guard (`test_kit`):** a manifest field equal to the value it would get without it (the code default; after phase 2, a part) is
  refused, naming the field and its source. A rule then cannot gain a second home in data.
- For the goal: small, but it is the proof of the method every later phase relies on (resolution changes data layout, never the
  resolved kit), and it removes the judge thresholds' seven extra copies.

### Phase 1: the test-intent rule stated once (before the next calculator runs; small; model-visible)

- `workerBrief` (`kit_gate.cpp`) adds one sentence rendered from `JudgeRules` (`describeTestRule`, beside `describeRules`), with
  the comment marker and the failure clause supplied by the kit's language (`//` and "a failed assertion rather than a hang" for
  ES modules; `#` for Python; "a failed check rather than a crash, a hang or a build error" for C++). Until phase 2 these two values
  are manifest fields; there they move into the language part.
- Delete the sentence from the 6 briefs. Reproduce `web/app`'s current wording, so the calculator's census diff is the sentence's
  position only; review the rendered messages per the prompt-review rule and replay the calculator corpus.
- **Guard:** no kit or part text contains `intent:` (the rule's one source is the judge); `test_prompts_census` shows the sentence in
  every worker brief exactly once.
- For the goal: it is the rule the judge fails cheap models on most often, and the K2 class; four wordings of one rule is the pattern
  the fault-class sweep fixed elsewhere.

### Phase 2: text and field parts for the web family (before Lylat Wars; the main increment)

- A part may give, beside `files/`, a `part.json` of manifest fields (`runner`, `testSuffix`, `modulePath`, `importPattern`,
  `stubFunction`, `hostCalls`, `moduleFiles`, the phase 1 language clause, and `needs` and `cannot`, which are unioned) and
  `brief.md`, `facts.md`, `plan.md` paragraphs. Resolution: parts in the order named, then the kit's own text; a scalar given by two
  sources is refused (as a file is today); `requestWords`, `tasks`, `themes`, `description`, `id` and `children` may come only from the
  kit. A part with no files is allowed.
- New part `es-module` (language: the fields the 3 web kits repeat, the stub paragraph, the tolerance rule). Existing parts gain the
  paragraph that says how to use their own files: `dom-stub` (one `createDom` sentence), `browser` (opening, closing, waiting, errors),
  `web-page` (the page loads its modules; the harness builds the one-file copy; what the integrator serves and fetches).
- Migration and acceptance, one kit at a time:
  1. `web/app`: its resolved brief, facts and plan brief byte-identical to today, so its `contentHash` and the census are unchanged:
     the calculator does not notice.
  2. `web/library`: takes `es-module` and `dom-stub` text; its own text keeps only "no page, no browser global at import".
  3. `web/3d`: takes all four; keeps only Three.js and the 3D rendering invariants. The `undefined`-stub contradiction and the
     differently worded dependency rule are deleted with its copies. It gains the facts it lacks (section 2): measure the resolved
     size; where it grows, trim 3D text in the same change so the brief's budget in `checkKitTexts` holds rather than raising it.
- **Deleted:** the copied sentences from the 3 web `brief.md`, `facts.md` and `plan.md`; `runner`, `testSuffix`, `modulePath`,
  `importPattern`, `stubFunction`, `hostCalls` from the 3 web manifests; the executor's `=== FILE:` sentence from kit facts (it is the
  executor's to state, and false for the canvas worker).
- **Inspectable:** `kit show ID --sources` prints each field and paragraph with the part it came from; the snapshot stays resolved.
- **Guard (`test_kit`):** no normalised clause (split at `.`, `;`, `:` and new lines; case, spacing and punctuation folded) appears in
  the source texts of two kits, or of a kit and a part. Exact matching, so no similarity threshold; `` `add` takes a tag `` is caught
  as surely as a paragraph. With the phase 0 guard (no field restates its source) and the existing identical-file guard, every kind of
  copy has a test.

### Phase 3: later, not now

- Language parts for `py/app` and `cpp/app` (`stubFunction`, `importPattern`, `moduleFiles`, their clauses), and the shared stub
  sentence for `kit/designer`. They receive phase 1 for free; the rest saves bytes in kits the goal does not use.
- The per-planner-path plan brief recorded under K2 (the per-module path should not be told dependency facts the harness derives):
  parts make it a field per path rather than a rewrite of every `plan.md`.
- User kits naming text parts; `kit/designer` proposing a part instead of copying text (this meets the kit-evolution backlog item).

## 5. Not relevant to the goal now

- `3d/mesh@1`: no text shared with any kit; its `judge` goes in phase 0 only.
- `cpp/app`, `py/app`, `kit/designer` text unification beyond phase 1.
- Single inheritance, versioned bases (`extends web/app@1` against `@2`) and code plug-ins (section 3).
- Renaming `children` (composition) to avoid confusion with inheritance: a word, not a fault.
- Processes (`registry/processes/`) and fixtures were not reviewed for duplication.

Adjacent, logged rather than planned: the planner's non-discovery system prompt (`plannerSystemPrompt`, `src/planner.cpp`) describes
every installed kit with its whole brief, about 10 KB of briefs (plan briefs besides) for a calculator that uses two kits. Showing only the triaged kit and
its `children` would shrink it more than any of the above; it is prompt scope, not modularity, and belongs with the prompt-composer
design.

## 6. Risks

- **One edit, several prompts.** A part paragraph changed for Lylat Wars changes the calculator's prompts. The census diff lists every
  kit it changes; the calculator corpus replay is the gate.
- **Stitched prose.** Paragraphs from several parts can read as stitched. Each part's paragraph is written to stand alone, and the
  resolved brief is what is reviewed.
- **Wrong axis.** If a fourth web kit needs half of `browser`'s paragraph, the part is split, not overridden: no override mechanism is
  added, so a conflict is always a refusal that names both sources.

## 7. Outcome (2026-12-25)

Built as recommended: D for the rule the harness enforces (`describeTestRule`), C for the rest (`KitPart`, [kit-core.md](../architecture/kit-core.md)
section 4.1). Seven parts: `node-test`, `es-module`, `web-page`, `browser`, `dom-stub`, and the languages `python` and `cpp-cmake`. Interventions
rows 256 to 258.

Where the build differs from the plan, and why:

- **The kit's own words come first**, then the parts' paragraphs: every reader (a worker, a planner's list of kits) meets what the kit is before how its
  helpers are used. `web/app`'s paragraphs were put in that order in a commit of their own, reviewed as a prompt change; the move to parts then left
  `kit show web/app@1 --json`, content hash included, byte for byte the same.
- **`net-guard` became `node-test`**: the guard is what the runner refuses to run without, so the runner's fields lie beside it, and `kit/designer` shares them.
- **The per-path plan brief** is a field (`planItems`, `items.md`), told only to a planner that decides the items.
- **"The files are there, do not recreate them" and the allowlist** were in five kits' words; the harness says both once.
- **The kit designer names parts** and its lint knows what each gives; `test_kit` holds that list to the registry's.

What a model is shown, in bytes of the census (only `web/3d@1`, which gained the lessons it lacked, grew):

| Kit | Worker's brief before | after | Planner's description before | after |
|---|---|---|---|---|
| `web/app@1` | 6,351 | 6,246 | 3,397 | 3,105 |
| `web/3d@1` | 7,567 | 8,306 | 3,940 | 4,710 |
| `web/library@1` | 2,207 | 2,186 | 1,448 | 1,303 |
| `cpp/app@1` | 3,187 | 3,037 | 2,227 | 1,803 |
| `py/app@1` | 1,743 | 1,667 | 1,304 | 1,049 |
| `kit/designer@1` | 2,121 | 2,116 | 2,026 | 1,789 |
| `3d/mesh@1` | 3,517 | 3,516 | 2,080 | 2,080 |

Left, and what blocks it:

- *A kit project proposing a new part, versioned parts, and a user's own parts directory*: they are the kit-evolution backlog item, whose shape
  (contention and proof of a kit's rules) another session is settling. A user's kit can already name a built-in part.
- *`hostCalls` holds Three.js names for every web kit* (`lookAt`, `setSize`): moving them to `web/3d` alters what `web/app` resolves to, so it needs a
  replay of the calculator corpus's plans of its own, not this migration, whose proof is that `web/app` did not change.
