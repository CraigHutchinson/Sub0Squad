# Design review: kits and parts

Status: review, provisional (2026-12-14, Opus-class review asked for by the owner). Nothing here is built or decided. Design note:
[../architecture/tool-box.md](../architecture/tool-box.md). Backlog: "Pluggable harnesses" and "Vision: the tool box" in
[../core/backlog.md](../core/backlog.md). Decisions marked **(owner)** are the owner's; everything else is a provisional proposal under
"Automate with best judgement" ([../core/status.md](../core/status.md#5-standing-rules)).

## Goal

Turn the kits-and-parts vision into an ordered set of work packages that fit the existing harness, plan, process and safety design, and
say whether it should be the next major increment. Not in scope: building any of it, external sources, or a new scheduler.

## 1. Review

### What the code is today

- A harness is a constant `Harness` struct of function pointers and data ([../../include/sub0squad/harness.hpp](../../include/sub0squad/harness.hpp)),
  three of them listed in [../../src/harness_registry.cpp](../../src/harness_registry.cpp) and registered by `registerBuiltinHarnesses()` at start-up.
- The harness is chosen **once per plan** (`Plan::harness`, [../../include/sub0squad/plan.hpp](../../include/sub0squad/plan.hpp)); there are 43
  references to the plan's harness across 13 source files (workflow, agents, fork, architect, plan checks, sandbox, cards).
- The gate is already **out of process**: a CLI sub-command of the one binary (`harness-gate`, `cpp-gate`, `py-gate`) run as a job with
  `--workflow-dir --item --attempt` ([../../src/workflow.cpp](../../src/workflow.cpp)). The precheck and the agent's self-check call the same code in process.
- The shared gate flow is `runGateFlow` over `GateHooks` (scaffold, precheck, build-and-run, tester judgement), in `harness_common`.
- A workflow's **way of working is already data and versioned**: processes `registry/processes/<name>@1.json`, resolved into the workflow
  spec at submit so a later file edit changes nothing running ([../../include/sub0squad/process.hpp](../../include/sub0squad/process.hpp)).
- Nesting already exists in one form: `Plan::amended` replaces an item by a fragment plan (ids prefixed, files must cover the parent's,
  depth capped at 2), and a divided parent stays as a coordinator that runs its own tests over its parts.
- Harness gaps are declared as `PlanLimitation`s and always (no switch) go to the owner's inbox before any item runs.

### Where the note or backlog is wrong or overstated

1. **"a new harness is one new entry"** (harness.hpp) and the backlog's "each one entry": not true. `plan.harness == "cpp-cmake"` is compared
   by string in `plan_checks.cpp` (5 places) and `harness_common.cpp` (2); `triage.cpp` hard-codes `web-static` and still calls it "the only
   one today"; `first_use.cpp` keeps its own table of tools per harness. The entries live in `harness_registry.cpp`, not in `harness.hpp`.
2. **"Keep the current web harness runnable beside its successor (fake DOM and real browser)"**: there is no successor. `web-static` ships
   both helpers in one scaffold (`tests/helpers/dom-stub.mjs` and `tests/helpers/browser.mjs`), and its facts tell workers to use both. The
   fake-DOM-only harness was changed in place and is gone except in git. Comparing them needs a version split that does not exist.
3. **"Source plugin: the same shape as `engine-adapter-1`"**: that protocol is `probe` and `run --task --out`. A source needs `search` and
   `fetch`: a sibling protocol in the same style, not the same shape.
4. **Prerequisite "a module name, contract and origin in plan.json: missing"**: half right. Every item already carries `card.contract`,
   worked `examples` and, for compiled kits, stubs that are machine-read as the contract (`contract.hpp`). Missing are a module *name*
   that outlives the item id, and an *origin*.
5. **The kit table has no Python kit**, though `py-unittest` is one of the three built-ins. `cpp-cmake` builds an application around a
   library (`calc_cli`), so it is not `cpp/library` either.
6. **"A child node gets the lightest workflow"**: a workflow runs one process with one `items` stage and one set of `LeafParams`. A node
   cannot have its own process inside one workflow today; only harness fields such as `divideBySections` vary the leaf now.

### Contradictions with standing rules and architecture

- **No legacy** ([status.md](../core/status.md#5-standing-rules)) against "old and new harness versions coexist". Proposal: a superseded kit
  version may stay installed only while (a) a kept or resumable run pins it, or (b) it is an arm of an open A/B, and is deleted when the A/B
  is decided, as U8 deletes losing arms ([unified-workflow.md](../sessions/unified-workflow.md)). **(owner)**
- **ADR 2, one binary, and static layers** ([decisions.md](../core/decisions.md), [Layers.cmake](../../cmake/Layers.cmake)) rule out loading
  C++ kits in process (`dlopen`): layers are static libraries linked in order, OS code lives only in `Sub0Platform`, a Windows DLL ABI is
  fragile, and untrusted code would share the daemon's address space.
- **ADR 8, registered tool manifests only**: a kit must not carry shell commands. It names a registered *runner*, as a plan names a gate
  `kind` today and never a command.
- **"Nothing leaves the machine"**: an external search sends words out. It needs a per-run owner grant scoped like the hosted launch
  ([multi-engine-backbone.md](../architecture/multi-engine-backbone.md#owner-approved-hosted-launch-owner-2026-12-14)), and the trust store
  needs the owner-identity work that M6 has not done yet: today a flag states consent but cannot prove who typed it.
- **Generic harness, no reference answers** ([project.md](../core/project.md)): kits must not carry project blueprints. The calculator
  blueprints in the web and C++ harnesses are fixtures and should move to test data when the harnesses become kits.
- **Proving ladder**: hello world has not run on a local model. A large platform increment ahead of that rung goes against "smallest
  case first"; the first slice below is sized so the ladder is not starved.

### What run 8 says

Run 8 (`web-static`, 14 items: 5 accepted, 6 failed, 3 never started) failed on **tests and gates, not on missing kits**: three testers
wrote one `test()` where the gate asks for three; a "non-blank canvas" check was written inverted (`colours === 0`), so developers failed a
correct page; game items carried a whole game per item. The three that never started waited on failed testers. Kits would not have
saved this run. Two things they would change: pure logic (city generation, game rules) could be a `web/library` node gated in Node in
seconds instead of in Chrome, and the page-level checks would sit in one parent node that owns `index.html`.

### Cut or defer

- **Defer** external sources, source plug-ins, marketplace and GitHub search, publishing back, and the whole trust machinery beyond its
  data model: nothing external may be searched until the in-house path works, and the M6 owner-identity gap is shared.
- **Defer** a separate squad planner per node; first reuse the architect's division (`Plan::amended`) with a kit argument. Fold the
  rest into GW28 (layered planning) rather than building a second planning hierarchy.
- **Defer** `desktop/app`: it needs a display server or virtual desktop on Linux and Windows, likely installs (**stop and ask**).
- **Cut** "the planner writes a new kit itself" from this increment; a missing kit is a blocking limitation in the inbox, which exists.

## 2. Proposed answers to the open questions (provisional)

### Trust

- **What it names:** two separate grants. `search` names a *source* and lets words go to it. `use` names an exact *package version by
  content hash*. A *publisher* grant ("any version by X") is an owner convenience that still requires each new hash to pass this project's
  gates and be recorded. A source grant never implies `use`. **(owner: whether publisher grants exist at all)**
- **Where it lives:** an owner file outside every workspace, state dir and agent write scope (for example the user's config directory),
  read only by the daemon. Agents' tool manifests never include a verb that writes it. Its hash is journaled with each run that consulted
  it. When M6's independent owner confirmation lands, changes to it go through the same challenge. **(owner: location)**
- **Withdrawal:** removing or revoking an entry takes effect at the next check; the daemon re-checks before every fetch, load, gate and
  resume (as M6 re-checks before spawn). Running items that use a withdrawn package are held with an inbox request. Accepted work is kept
  and marked as a deficiency "built with a withdrawn part", never deleted.
- **Dependencies:** trust is not transitive. A package carries a lock of its whole closure by hash; every member must be in house or
  trusted on its own. The owner may grant a listed closure in one step, after seeing the list.
- **The flag:** per run and per source (`--external <source>`), like the hosted launch, never a daemon-wide setting. The flag without
  trust, or trust without the flag, loads nothing (as the note says).
- **What counts as in house:** kits compiled into the binary, and kits and parts made by this squad on this machine with an origin record.
  In house is not the same as good: those parts still pass the consuming project's gates.

### Kit manifest and plug-in mechanism

| Mechanism | For | Against | Verdict |
|---|---|---|---|
| In-process C++ (`dlopen`) | Fast; same API as today | Breaks ADR 2 and static layering; untrusted code in the daemon; DLL ABI on Windows | Reject |
| Out-of-process protocol (`kit-runner-1`: `probe`, `scaffold`, `precheck`, `gate`, `integrate`; JSON in and out; under `shim` and `supervisor`) | Same style as `engine-adapter-1`; any language; the gate is already a subprocess | A subprocess per precheck on every canvas edit; a protocol to version | Later, for external or experimental runners only |
| Data-only kit (manifest plus files, naming a built-in runner) | No new code in the daemon; versioned and hashed like processes; covers most web variants and all library kits | Cannot add a new kind of check | **First** |

Proposal: a kit is a `kit-1` JSON manifest with its files, under `registry/kits/<family>/<kind>@<n>/` for built-ins (a test holds them
equal to code, as for processes) and the user's kits directory for local in-house ones. Fields: name and version; description and brief;
facts for workers; `runner` (a built-in id: `node-test`, `node-browser`, `ctest`, `unittest`; later `pty`); scaffold and helper files;
test suffix; deliverable style; `divideBySections`; host tools needed (replaces the `first_use` table); detection hints (replaces
`claimsTask`); `targets` it runs in (for example `web/library`: `node`, `browser`); the child kits it may contain; leaf overrides it
asks for (later). Identity is the hash of manifest and files; a plan names `family/kind@n` and the workflow spec pins the hash at submit.
New kinds of check (a pseudo-terminal, a window) are new **built-in runners** in C++, OS parts in `Sub0Platform`; a runner protocol is
added only when an external kit needs one. Helper files are code that runs in the gate, so a data-only kit is still code for trust.

### Nesting, and checking a child in the parent's target

- Each item gets `kit` (default: the plan's root kit) and, for reuse, `module` (a name that outlives the id) and `origin`
  (`built` or `part:<name>@<version>#<hash>`).
- **Plan-time checks** (`plan_checks`): a child kit must list the parent's target among its `targets` (a `cpp/library` under `web/app` is
  refused until a wasm kit exists); one file belongs to one kit; for every dependency edge that crosses kits, some item in the *consumer's*
  kit must have a test that loads the child's module in the consumer's target. That test is the parent's check of the child.
- **Gate time:** unchanged mechanism: the consumer's workspace holds its dependencies' accepted outputs, and it runs under its own kit.
  The coordinator of a divided node already runs its own tests over its parts and sends failures down.
- **A child planner's contract:** the parent states the node's contract (card contract, worked examples, stubs). A child plan is a
  fragment for `Plan::amended`, and is refused unless its stubs define the parent's contract (the stub-as-contract reading in
  `contract.hpp`, extended to JavaScript exports) and its files cover the parent's.

## 3. Work packages (ordered)

| # | Package | Goal and scope | Touches | Depends on | Done means | Size | Parallel |
|---|---|---|---|---|---|---|---|
| K0 | Harness entry clean-up | Move every harness-name comparison into `Harness` fields or hooks; fix stale `triage` text; tools table into the entry | `plan_checks`, `harness_common`, `triage`, `first_use`, `harness.hpp` | none | A guard test finds no harness name literal outside the registry and fixtures; full tier passes | S | Yes, with anything |
| K1 | Kit names | Rename the three harnesses to kit names with versions; plan field `kit`; plan schema bump; fixtures and goldens moved (no legacy) | `plan`, registry, fixtures, docs, CLI | K0, owner names | Full tier passes; `plan-2` refused with a clear message | S | With K2 design |
| K2 | Kit manifest as data | `kit-1` manifests for the three kits over built-in runners; resolved and hashed into the workflow spec at submit | new `kit` (L2) beside `process`, `harness_registry`, `registry/kits/` | K1 | A test holds manifests equal to code; a run record names the kit hash; a data-only `web/library@1` (Node only, no page) passes the mock path | M | With K4 groundwork |
| K3 | Kit per node | `WorkItem::kit`; workspace, scaffold, gate, precheck, card and test suffix chosen per item; integration under the root kit | the 13 files that read the plan's harness, `workflow`, `harness_common` | K2 | A scripted fixture `web/app` with a `web/library` child runs end to end with zero model calls under `test_workflow` and `test_e2e` | L | No (touches the core) |
| K4 | Cross-kit checks | Target compatibility, one kit per file, a consumer-kit test for each cross-kit edge; JavaScript export contract | `plan_checks`, `contract` | K3 | Refusal fixtures for each rule; the K3 fixture passes | M | With K5 |
| K5 | Planner names kits | Planner prompt lists kits; per-node kit; unknown kit becomes a blocking limitation in the inbox | `planner`, `plan_lint` | K3 | `test_planner` recorded replies; then one paired real-model look (5 seeds) on the browser OS request | S-M | With K4 |
| K6 | Two versions side by side | Install `web/app@1` (fake DOM) beside `@2` (browser); plan pins one; an A/B arm switch; the loser deleted after the decision | kits, `scenario`, proving docs | K2, owner rule on versions | Paired seeds recorded; a decision record; one version deleted | M | With K7 |
| K7 | `terminal/app` kit | A `pty` runner: start a program in a pseudo-terminal, send keys, read the screen, check exit; Linux and Windows | `Sub0Platform` (pty, ConPTY), new runner, kit | K2 (K3 for nesting) | Runner tests on both platforms; a scripted hello-world terminal app passes its gate | L | Yes, after K2 |
| K8 | Parts in house | A part record (name, contract, files, tests, kit, hash, origin, licence); cut a part from an accepted node; reuse by hash in a new plan | new `part` store, planner, `plan` | K3, K4, tester gate decision, kept work (GW6) | A part cut from one scripted run is reused in a second and passes that run's gates | L | No |
| K9 | Child planner per node | Hand a node to a planning job under its kit and contract; fragment checked by K4 | `architect`, `planner`, process | K4, K5, GW28 | Scripted nested plan two levels deep; refusal when the child breaks the contract | L | Fold into GW28 |
| K10 | Trust and external sources | Trust store, per-run flag, `source-1` protocol (`probe`, `search`, `fetch`), sandboxed acceptance, licence check | governance, new adapter, `Sub0Platform` sandbox | K8, M6 owner identity, OS sandbox | Mock source only; denial without flag or trust; withdrawal mid-run | L | Design only now |
| K11 | `desktop/app` kit | A window runner (input, windows, pixels) | `Sub0Platform`, runner | K7 | Deferred: needs a display server decision **(owner, stop and ask on installs)** | L | Deferred |

## 4. Alignment

- **Do first, regardless:** K0 (it fixes wrong statements and a hidden coupling now); the **tester gate** decision
  ([tester-gate.md](../sessions/tester-gate.md)), since run 8 failed there and every kit inherits the gate; rerun the browser OS with the fixed
  instructions before judging any kit by it (run 9 was stopped part way and reruns are parked by the owner).
- **Tester gate:** the fixed 70 % fail-on-stub share and `minTests` belong per kit (a page test and a maths test are not judged alike).
  K2 gives them a home; the rule itself is the tester-gate brief's.
- **Built-page gates** (backlog): they are `web/app` kit content; K6 is where a browser-driving gate is compared with the fake-DOM one.
- **Unified workflow:** U3 moves plans onto canvas documents; `kit` and `module` must be typed fact lines that project into `Plan`, not
  only JSON fields. U8 already deletes losing arms, which settles K6's clean-up. K9 is GW28 work. GW6 (salvage, consolidate) and kept work
  are prerequisites for K8.
- **Design first:** the `designed` process writes `design.md` leaf modules; those are where a node's kit and module name come from.
  A1-rest (core first) maps onto a `library` child built before the app node.
- **Many writers:** region claims are per file; K4's "one file, one kit" keeps claims and kits apart. No conflict.
- **Multi-engine backbone:** `engine-adapter-1` is the pattern for a later `kit-runner-1` and `source-1`; the hosted-launch grant is the
  pattern for the external flag; M6 owner identity is a hard prerequisite of K10.
- **Proving ladder and T0:** K1 to K3 change fixtures and goldens. Land them between real runs, never during one, and keep T0 fixtures green.
- **Conflicts:** K3 touches the same core files as the many-writers and design-first slices; serialize K3 with them. "Old and new coexist"
  conflicts with "no legacy" until the owner rules (section 1).

## 5. Recommendation

**Yes, as the next major increment, in a narrowed form: "kits in house, per node" (K0 to K5), after the tester-gate decision is
recorded (the browser-OS rerun is parked by the owner, so it is not a condition).** Reasons: the plan-level harness is the main structural limit on larger requests (the browser OS
mixes page work and pure logic in one harness); most of the machinery already exists (data processes, out-of-process gates, fragments,
coordinators, limitations to the inbox), so the cost is mostly refactoring; and it is the base that terminal, desktop and part reuse all
need. Trust, external sources, parts and child planners stay design-only: none is needed to get value, and K10 is blocked on M6.

**Smallest first slice with value:** K0, then K1 to K3 with exactly two kits, `web/app@1` and a data-only `web/library@1` (Node gate,
no browser, no page), and the scripted fixture of a page with a pure-logic child. Value: logic nodes gate in seconds without Chrome,
page checks gather in the node that owns the page, and the kit names land before plans start recording them.

## Decisions for the owner

1. Next increment: kits K0 to K5 after the tester gate, or keep the current order. **(owner)**
2. Coexisting versions against "no legacy": the A/B-or-pinned rule above. **(owner)**
3. Names of the three existing kits (proposal: `web/app@1`, `cpp/app@1`, `py/library@1`) and whether a Python family exists. **(owner)**
4. Trust shape: separate `search` and `use` grants; publisher grants or not; where the trust file lives. **(owner)**
5. `desktop/app` display server and any install it needs (**stop and ask**). **(owner)**

## Done means

The owner has answered the decisions above; the chosen packages are in [../core/backlog.md](../core/backlog.md) with this brief linked,
and [../architecture/tool-box.md](../architecture/tool-box.md) corrected for the points in section 1.
