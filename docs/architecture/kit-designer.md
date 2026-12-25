# Kit designer: a kit for making kits

Status: design, provisional (2026-12-15). The data kit `kit/designer@1` exists as a skeleton proof of concept (increment F0); the rest is not built. It extends [Kits and parts](kits-and-parts.md) ("a planner
that writes a missing kit" was on its Later list) and uses the [kit core](kit-core.md) as built. **(owner)** marks the owner's decisions;
the rest is proposal ([standing rules](../core/status.md#5-standing-rules)).

## Goal

The squad makes new kits the way it makes anything else: as a project with a kit, a plan, gates and iteration. The first project is
`unity/project@1`, a kit for creating Unity engine projects. The deliverable of a designer project is a kit directory that passes proof,
not a program.

Not in scope: loading C++ in process (ADR 2), a kit carrying a shell command (ADR 8), fetching kits from outside (in-house first,
[tool-box.md](tool-box.md#in-house-first-owner-2026-12-14)).

## 1. Name

The id of a kit is `family/kind@n` and the kind names the deliverable. This kit's deliverable is a kit design, so the family is `kit` and
the kind is `designer` **(owner, 2026-12-15)**. The nickname Kit-Kit stays for conversation.

## 2. The constraint that shapes it

A kit is data over built-in runners. So a designer project ends in one of three ways, and the kit must say which up front:

| Outcome | What the squad produces | Lands how |
|---|---|---|
| **A. Data-only kit** | `kit.json`, `files/`, briefs, fixtures, over an existing runner (`node-test`, `ctest`, `unittest`) | Into the user kits directory, selectable once proven |
| **B. Kit plus runner request** | A kit directory and a written runner spec: command shape, report format, probes, samples of recorded output | The kit is installed **unproven**; the runner is a repository change for a human or a normal `cpp/app` plan node (E2: one source unit, one registration line) |
| **C. Not feasible here** | A report: which host tool, licence or install is missing and why | An inbox request ([GW22](../sessions/unified-workflow.md)), never a silent stub |

The designer never writes or loads a runner itself, never edits `registry/` in the repository, and never installs a host tool. The proposal
is therefore explicit that Unity is outcome B: no existing runner drives the Unity Editor.

## 3. The designer kit, `kit/designer@1`

| Field | Value |
|---|---|
| `runner` | `node-test` today (the skeleton); a built-in `kit-check` runner only if F2 shows it is needed |
| `targets` | `node` (the skeleton checks files in Node; it runs no host tool) |
| `children` | none at first; later `kit/runner@1` (section 9) |
| `needs` | `node`; the kit under construction declares its own |
| `cannot` | reach the internet, run the tool the kit is for, install a host tool, write or load a runner, put a command in a manifest (ADR 8) |
| `tasks`, `themes` | tasks `kit authoring`, `tool integration`; themes `new kit`, `runner request`, `fixtures`, `unity`, `engine project` (catalogue discovery facets) |
| `judge` | `testRule` `intent` and the same judge numbers as the other `node-test` kits; tests are the kit's fixtures |

A candidate names the built-in parts it is made of (`parts`, [kit-core](kit-core.md#41-layout)) and never copies what one gives: `kit-lint.mjs` lists them (`PARTS`,
held to the registry by `test_kit`) and refuses a field given twice.

The skeleton's scaffold (harness-owned files) is `package.json`, `tests/helpers/kit-lint.mjs` and `tests/helpers/net-guard.mjs`; its brief states ADR 8 and the runner-request rule, so a worker cannot invent a shell command. A kit schema reference, a manifest template and one worked example per built-in kit are still to add (F1).

### The checks

The skeleton runs these as Node tests over `tests/helpers/kit-lint.mjs`; a later `kit-check` runner would run the same list in the kit core's `IRunner` shape. Given a candidate kit directory it checks, in order:

1. **Parse and identity.** `parseKit` accepts it; the id matches the directory; the content hash is stable across two builds.
2. **Layout rules.** The directory rules of [kit-core 4.1](kit-core.md#41-layout): no links, no file over 1 MiB, no stray directory.
3. **ADR 8.** No field holds a command or a path to an executable; `runner` names a registered runner, or is the one declared in the
   runner request (outcome B) and the kit is marked `unproven`.
4. **Probe.** `needs` resolves through the host-tool table. A missing tool is class I (infrastructure), reported as "the host cannot prove
   this kit", never as a worker failure.
5. **Fixture proof** (the next section).
6. **Catalogue facts.** `description`, `tasks`, `themes`, `cannot` and `discoveryBrief` are present and render in `kit list` and `kit show`.

## 4. Proof: what makes a new kit trustworthy

A kit is proven by its own fixtures, replayed through the same `judge` the kit core uses. The fixture set is part of the kit:

- **Golden:** a minimal deliverable the kit's gate must **accept**.
- **Mutants:** a small set of deliberately faulty deliverables the gate must **reject with the expected failure kind**: a failing test, a
  compile or load error, a missing required file, an unmet `needs`. At least one mutant per judge rule the kit relies on.
- **Recorded reports:** the raw runner output for each case is stored by content id. The judge replays them with no host tool at all, so
  the proof runs in CI on a machine without Unity, and a change to a judge rule shows which verdicts moved.
- **Live proof:** one run of the real tool on the golden and the mutants, on a host that has it. Its raw output becomes the recorded
  reports. Without a live proof the kit stays `unproven`.

A kit has a status shown in the catalogue: `unproven` (manifest valid, no live proof), `proven` (live proof recorded, replay green),
`stale` (the pinned tool version changed). The planner only chooses `proven` kits by default and reports an `unproven` one as a plan
limitation with `wants` set to it. This matches the 3D kit rule that a catalogue entry becomes selectable when a scripted fixture passes.

## 5. How the squad iterates on a kit

The designer project is a normal plan with normal items; the kit under construction is the deliverable and its fixtures are the tests.

1. **Spike (the iterative-workflow step).** A first item investigates the tool: what the command line and report format are, what the
   licence and install rules are, what a minimal project looks like. Output: `tool-notes.md` plus the first recorded raw output. This is
   where outcome C surfaces early and cheaply.
2. **Contract.** An item states the kit's `brief`, `facts`, `cannot`, `needs`, `targets`, and the runner request if outcome B.
3. **Fixtures.** Golden and mutants first, so the kit's judgement exists before its content. This is test-first as the squad already
   works.
4. **Manifest and scaffold.** Then the manifest, the scaffold files and briefs, until `kit-check` is green.
5. **Live proof.** Run on a host that has the tool; record; replay.
6. **Dogfood.** A scripted plan using the new kit, with zero model calls, must run end to end. This is the same check as kit core's
   `web/app` with a `web/library` node.

Each step is a gate-verified item; the verdict tells the worker what to fix, and `kit-check` findings carry file and line like any
other `Diagnostic`.

## 6. First project: `unity/project@1`

Unity is outcome B, and likely partly C on hosts without an Editor.

| Question | Position |
|---|---|
| Deliverable | A Unity project directory: `Assets/`, `Packages/manifest.json`, `ProjectSettings/`, plus the chosen template |
| Runner | A new `unity-test` runner: Editor in `-batchmode -nographics -runTests` (EditMode first, PlayMode second), results from the NUnit XML file. `test_report` today parses TAP; a second parser for NUnit XML is part of the runner request, not of the kit |
| Probe | Editor installed at a pinned version; an Editor licence that works headless. Neither is the squad's to install or activate: a missing one is class I and an inbox request |
| Network | The package manager resolves packages over the network. A kit that needs it cannot claim "no network"; the design is an offline package cache (pinned `Packages/packages-lock.json`) so the gate itself runs with the outside blocked |
| Time | Editor start is tens of seconds; the kit's gate budget nests under the job wall as in kit core R2, with the import step budgeted apart from tests |
| Workspace | The Library folder is large and rebuildable: the gate keeps it outside the scaffold hash and may reuse it between attempts by pinned version |
| `cannot` | activate a licence, fetch packages at gate time, build players for other platforms, test rendering without a display |
| Children | `unity/package@1` (a UPM package with EditMode tests) later; first the project kit alone |
| Template | The squad pins a template choice in the kit; the Hub's current default for new projects changes between versions, so the kit records which it was proven against |

The proof gap to say plainly: a live run needs a licensed Editor on the host. If this host has none, the first designer project ends in
outcome C with recorded, hand-supplied Editor output only if the owner provides it, and the kit stays `unproven`.

## 7. Where kits land and how they are kept

- Output goes to the user's kits directory (`<state>/kits/`), which kit discovery already searches. Nothing is written into `registry/`.
- Promoting a proven kit into `registry/kits/` (shipped with the product) is a normal repository change by a person, reviewed like code.
- Every designer kit records `origin` (`squad-authored`), the designer run id, the tool version it was proven against, and the licence note.
- A change to a kit makes a new version (`@2`); a plan keeps the version pinned in its snapshot, so existing plans are unaffected.

## 8. Risks

- **The designer can write a kit that lies.** Mitigation: the status rule (only `proven` is chosen by default) and mutants that must be
  rejected; a kit whose gate accepts every mutant fails `kit-check`.
- **Prose fields steer the planner.** A kit's `brief` and `discoveryBrief` are model-facing text from a model. They stay inside the kit
  directory, are shown in `kit show`, and a human reviews them before promotion into `registry/`.
- **Tool facts rot.** Tool versions change; `stale` status and recorded versions make that visible rather than silent.
- **Scope creep into a plugin system.** The designer does not add a way to run arbitrary tools. A new tool needs a runner, which is code
  review. That is deliberate.

## 9. Should there be a `kit/runner@1`?

Yes, as a **child** of `kit/designer@1`, later, and only for outcome B. Reasoning:

- Outcome B ends with a runner request that a person must turn into C++. A `kit/runner@1` lets the squad do that as a plan node,
  so the designer project can close without a human writing the runner.
- It cannot be an installed kit in the user's directory. A runner is compiled in (ADR 2), so its deliverable is a source patch against
  this repository: one `runner_<name>.cpp`, one registration line, a report parser and tests. The result is a branch for review, never
  something the running binary loads.
- Its gate is the repository's own: build, then replay tests that feed the tool's **recorded** raw output through the new parser and the
  judge. It needs the live tool only to record that output once, so most of the work is provable on a host without the tool.
- It is a different artifact from `cpp/app@1` (it targets the repo's `IRunner`, layers and style rules), which is why it is a kit and not
  a prompt. It would carry the `IRunner` header, a runner template and the layering check as scaffold.
- It must not be offered until `kit/designer@1` has produced one real runner request (F3), because the scaffold should be cut from that
  case, not guessed. The skeleton therefore does not declare it as a child; the check "a child is installed" would refuse it today.

Not added now. Decision for the owner below.

## 10. Increments

| # | Increment | Size | Depends on | Done means |
|---|---|---|---|---|
| F0 | Skeleton: data kit `kit/designer@1` on the existing `node-test` runner, with `kit-lint.mjs` as its instrument (kit rules, ADR 8, fixtures, `unproven` status); catalogue tests | S | kit core, discovery | **Built:** the catalogue lists it, `kit show` details it, lint accepts a good candidate and flags the gaps in today's kits |
| F1 | Fixture replay: golden, mutants and recorded reports judged without the host tool; catalogue shows `proven`/`unproven`/`stale` | M | F0 | A mutant the gate accepts fails the kit; replay runs without the host tool |
| F2 | Promote the lint to a built-in `kit-check` runner only if the Node instrument proves too weak (hash stability, `parseKit` itself) | M | F1 | `test_kit_check` on good and bad directories |
| F3 | `unity/project@1` through the designer: spike, contract, runner request | M | F1 | A reviewed `unity-test` runner spec with recorded Editor output, or an outcome C report |
| F4 | `kit/runner@1` cut from the F3 request, then the `unity-test` runner and live proof | L | F3, a licensed Editor | `unity/project@1` becomes `proven` |

F0 to F2 need no Unity. Only F4 needs an Editor.

## Decisions for the owner

1. Name: `kit/designer@1` (nickname Kit-Kit). **(owner, 2026-12-15)**
2. Outcome B as the rule: the designer writes data and a runner request, never a runner. **(owner)**
3. Selectable only when `proven`, and unproven kits appear as plan limitations. **(owner)**
4. `kit/runner@1` as a later child of the designer (proposal above), not before the first real runner request. **(owner)**
5. Does this host have a licensed Unity Editor for F4, or does the first project stop at F3?
