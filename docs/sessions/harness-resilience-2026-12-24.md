# Harness resilience: designing out the recurring fault classes (2026-12-24)

Status: design study, open (2026-12-24). Phase 0 (steps 1 to 3 of section 5) is built: the corpus (`tests/data/corpus/`, row 215), refusals
with evidence that put a repeating rule on trial (`refusal.hpp`, row 216) and the golden run (`tests/data/golden-run/`, row 217). One
correction from building step 1: `calc-haiku-3`'s accepted page test does not trip the row 204 guard (it never binds what `openPage()`
returns), so the corpus also holds the correct test the guard refused in `calc-haiku-4` (`test-app-page/pass-9`, `refused.tsv` lists what
must stay refused). Step 2 was built in the gate and `retryLostGate`, not as a `moves.cpp` row: the gate sees every pass's refusals, the loop
only the last. When the study was written nothing was built, run or called. It reads the whole
[interventions catalogue](../proving/interventions.md) (rows 107 to 213 and the open rows), the session reviews under
[`docs/sessions/`](README.md) and [`docs/proving/`](../proving/), and the recorded runs under `out/proving/e2e/` (`calc-1` to `calc-21`,
`calc-haiku-1` to `calc-haiku-4`, read only, with `validation/run_kpis.py`). It builds on the [rule audit](harness-rule-audit-2026-12-23.md)
and on the [session review of 2026-12-22](../proving/session-review-2026-12-22.md) (sections 4 and 5), and does not propose again what they
proposed or what has been built since `0a1db5cf`.

## 1. The finding in one paragraph

Since `calc-3`, nearly every failed run was ended by a fault in something the harness wrote: a gate, a fake, a helper, a brief, a bridge, a
checker or a rule. No model ran out of ability. Yet the loop treats everything the harness wrote as ground truth. Blame goes only to models,
and it goes to whoever's turn it is. `tests-repeat` (`src/moves.cpp`) already says "the same failure twice means the tests are suspect".
Nothing says the same about a gate, a helper or a bridge. The newest example is row 213. Today's supplied-file guard (row 204) read
`app-page.js` in a test's comments as a read of `page.js`. It refused a correct test nine times with the same words, and `calc-haiku-4`
failed. The worker could not dispute the gate, and nothing noticed that the refusal never changed. The previous run's accepted test
(`calc-haiku-3`, `test-app-page/pass-1`) has the same text. Running the new rule over work already accepted would have caught it before any
spend. The rest of this study follows from that: **treat the harness as one more fallible author**. Its refusals carry evidence and can be
disputed, it proves a task can be done before charging for it, and it is rehearsed against an adversary before a paid run.

## 2. Taxonomy

Each of the 107 rows from 107 to 212 has one primary class (two rows are numbered 190). Row 213 is counted separately as the case that
prompted this study. Secondary tags are left out to keep the counts honest.

| Class | What goes wrong | Rows | Count |
|---|---|---|---|
| **A1 Instrument wrong or undescribed** | A supplied fake, helper, runner or detector behaves differently from the real thing, or from what the brief says, so a correct artefact fails | 130, 135, 150, 154, 167, 186, 192, 193, 194, 201, 204 (+213) | 11 (+1) |
| **A2 Unsatisfiable by construction** | The plan or the rules ask a role for something it cannot write: a file nobody owns, a cycle, a module no revision can add, a test file claimed twice | 157, 163, 164, 166, 170, 177, 180, 188, 190b, 191 | 10 |
| **A3 Wrong oracle, subject charged** | An accepted test or check is wrong, and the code under it is failed | 110, 119, 153, 181, 187 | 5 |
| **A4 Blame by turn, not by evidence** | The fault is diagnosed from whose turn it is: infra faults charged to work, a missing method read as a missing export, a tester's bug charged to the developer, a finding only another owner can meet | 139, 140, 179, 182, 189, 196, 209 | 7 |
| **B Silent drop, substitution or fail-open** | Something parsed, produced or asked for is ignored, replaced or read as success: an empty file taken as success, a cut-off review taken as an accept, a skipped step, a ladder field with no effect, `0.0` for "not measured", a stale cache, an inherited environment | 109, 123, 127, 128, 131, 145, 147, 158, 162, 169, 183, 198, 200, 202, 203, 207 | 16 |
| **C Progress lost or evidence weakened** | A better state is thrown away or a weaker one adopted: a near pass divided, an accepted node made to fail by enhancement, the kept plan not used, checks narrowed until validation passed | 116, 122, 161, 172, 184, 185, 208 | 7 |
| **D Whole refusal or fixed cap** | A whole reply or revision is refused for one part, or for a literal size: 13 characters, 1,000 bytes, 64 KiB, 7,000 characters | 114, 141, 143, 148, 174, 175, 195 | 7 |
| **E Cross-component contract drift** | A writer and its reader (C++ and Python, squad and bridge, kit copies) disagree; the reader's tests build the writer's output by hand | 108, 197, 205, 206 | 4 |
| **G The reader who can act never sees it** | Guidance, diagnoses, concerns, refused replies or files do not reach the one who can act on them, or arrive twice | 111, 134, 142, 156, 159, 171, 199, 210 | 8 |
| **H Model-facing text wrong or badly ordered** | A brief advises the wrong thing, contradicts a rule, widens scope, grows without bound or spoils the prompt cache | 152, 165, 178, 211, 212 | 5 |
| **V False accept** | Every check passes and the product is wrong | 118, 121, 155, 168 | 4 |
| **P Plan semantics** | A plan's arithmetic, rules or decomposition are wrong | 107, 117, 173 | 3 |
| **K Mechanical work sent to a model** | The harness knew the fix and asked a model to make it | 160 | 1 |
| **F Infrastructure, lifecycle, performance** | Threads, sockets, quotas, verbs with no way out, large-run projection cost | 112, 113, 115, 120, 124, 125, 126, 129, 132, 133, 136, 137, 138, 144, 146, 149, 151, 190a | 18 |
| **O Operator process** | A plan written without reading what exists | 176 | 1 |

A1 to A4 make up one family of 33 rows (34 with row 213): **the worker is charged for a task nobody could do, or for someone else's
fault**. B, E and the fail-open part of G form a second family of about 24: **something is lost without anyone being told**. C and D (14)
are a third: **the harness throws away or refuses more than it should**. F is the largest single class, but it is mostly closed. Typed
infrastructure faults, voided attempts (row 139) and the footprint monitor (row 149) already cover it, and it hardly appears after row 151.

### What it cost

The figures below are from `validation/run_kpis.py` over the 25 `calc-*` runs.

- **Runs.** 25 runs for one small calculator. Three ended `succeeded`: `calc-19`, `calc-21` and `calc-haiku-3`. The last succeeded partly
  falsely: its checks had been narrowed from seven journeys to two (row 208).
- **Money.** About US$3.4 in all (qwen at list price, Haiku as billed), and US$0.15 to US$0.24 per Haiku run. Money is not what is scarce.
- **Host time.** About 12.5 hours of runs.
- **Attempts.** 361 passes for about 100 accepted items. Rework share was between 0.47 and 0.88 on every failed qwen run.
  In the 13 failed runs, the node that ended the run took about 109 of the passes. Examples: 13 on `calc-3`, 11 on `calc-4`, 12 on `calc-8`,
  10 on `calc-haiku-1` and 8 recorded on `calc-haiku-4`. Single rows record 24 attempts on a correct product (row 181), an accepted test rewritten 11
  times (row 171), and ten plan rounds (row 159).
- **What really costs.** Each row is a stopped run, then a diagnosis, a fix, a commit and a rerun by an operator. That is a frontier-model
  session, which costs more than the run itself by one to two orders of magnitude, and it is not measured in the ledger. At Lylat scale (234
  nodes) or on Sonnet, the same rate of harness faults costs more than the models do.

Which class ended each failed run, by the run each row names:

| Ended by | Runs |
|---|---|
| A1 instrument | `calc-10` (186), `calc-16` (192, 193), `calc-17` (194), `calc-20` (201), `calc-haiku-1` (204), `calc-haiku-4` (213) |
| A2 unsatisfiable | `calc-3` (166), `calc-4` (170), `calc-7` (177), `calc-12` (188), `calc-14` (190b), `calc-15` (191) |
| A3 or A4 wrong oracle or blame | `calc-6` and `calc-11` (187), `calc-8` (180 to 182), `calc-13` (189) |
| C progress lost | `calc-9` (184) |
| E or B drift or silent drop | `calc-haiku-2` (206) |
| G, C, P together | `calc-5` (171 to 173) |

Family A ended 16 of the 19 failed runs whose cause can be read.

## 3. Why patches have not converged

Three things in the record explain why each fix leaves the family open.

1. **Most detectors guess from text.** Rows 135, 187, 204 and 213 are regular expressions over source. Row 213 was a guard written to stop
   class A1, and it caused an A1 fault. Each new static guard adds its own false-positive surface, and nothing tests a refusing rule against
   work that is known to be good before it is enabled. The audit's ranked change 3 asked for this ("run the checks over every recorded
   `plan.json` ... before enabling"). It was not done for 204.
2. **A refusal has no route of appeal.** A worker can raise `CONCERN: wrong` about a test or a contract. Concerns route to the owner of what
   they name (rows 209, 210), but a gate rule has no owner in that sense. The ladder notices a repeated *test* failure (`guardTestsRepeat`).
   It does not notice a repeated *refusal*, so nine identical `GATE FAIL: a test that cannot pass` messages read as nine tester slips.
3. **Rows are closed by special cases.** Rows 201, 187, 196 and 209 each add a rule for who is to blame in one situation. None of them shows
   who is to blame. The [rule audit](harness-rule-audit-2026-12-23.md) counted 145 rules, and there are more now. The owner wants fewer.

## 4. Mechanisms

There are four main mechanisms and two smaller ones. Each is stated as an invariant and the mechanism that enforces it, with the case against,
the cost, and the rules it lets go.

### M1. Every refusal is a claim with evidence that can be disputed. A refusal repeated without change puts the harness on trial.

**Invariant.** A gate or guard refusal names its rule and its evidence: the rule id, the file, the line and the excerpt it matched. When a
refusal repeats with the same rule and the same evidence on an input that has changed, it is never charged to the worker a third time. And
a worker can name a rule in a concern.

**Mechanism.**
- A `Refusal { rule, path, line, excerpt, message }` record replaces free text at the refusal sites: `src/kit_gate.cpp` (around the
  `unsuppliedUses` call at line 480, the HTML-reading refusal and the scaffold checks) and `src/plan_checks.cpp`. The message the worker sees
  quotes the excerpt. This also closes open rows 26 and 63 ("quote the failing assertion"). Row 213's line would have read
  `line 76: // ... does not depend on app-page.js`, and both the model and the operator would have seen the error at once.
- `DecisionContext` gains `repeatedRefusal`: the same `(rule, excerpt)` on two passes whose file hashes differ. A new `gate-repeat` row goes
  first in `kRows` (`src/moves.cpp`), before `tests-repeat`. It ends the node's attempts with `FailureClass::harnessDefect`
  (`src/failure_class.cpp`, which exists already). It voids the attempts with the accounting of row 139, pauses the node with the refusal
  quoted, and writes a candidate interventions row to the run's issues layer.
- A concern that names a rule id (`=== CONCERN: wrong === gate unsupplied-uses: ...`) sends the refusal to the referee
  (`src/architect.cpp`, `referee` mode). The referee runs it against M2's witness where one exists. Otherwise it pauses as above.
- `tests-repeat` becomes one case of the same rule: the *producer* of the text that repeats is the one on trial. That is the test's author
  for an assertion, the harness for a gate rule, and the bridge for a transport error.

**Case against.** A weak model that really repeats one mistake is now paused, not retried. That is the right outcome: a third identical
attempt has never helped in the record (rows 148, 201, 204 and 213 each ran six to ten). A clever worker could dispute every gate. Disputes
cost a referee call, are counted, and a rule with no upheld dispute is unaffected.
**Cost.** Small: one struct, one guard and a message format. No tokens unless a dispute is raised.
**Replaces.** Per-row escape rules such as 174's "advice that cannot be used pauses only a run that asks its owner", the blame overrides of
196 and 201 in cases the witness can settle, and the separate `tests-repeat` reasoning. It also gives the
[checks registry](../proving/session-review-2026-12-22.md#45-how-to-tell-a-check-is-earning-its-cost) the *overturned* signal its precision
measure needs, which nothing yet produces.

### M2. A task is shown to be possible before anyone is charged for failing it (the witness)

**Invariant.** An accepted test, check or acceptance line has been passed by *some* implementation, in the real runner. Until it has, a
failure against it is not the developer's.

**Mechanism.** It is lazy, so the common path pays nothing.
- When a developer node would take its third attempt against unchanged accepted tests, or when `interface-gap` or `tests-repeat` would fire,
  the harness asks for a **witness**: the smallest implementation that passes the failing tests. The tester writes it, given its own tests
  and the contract (a `=== WITNESS: path ===` block, never shown to the developer). A cheap stand-in model of the ladder's lowest rung can
  write it instead.
- The witness runs through the same gate (`src/kit_gate.cpp`, in a scratch copy of the workspace).
  - The witness passes and the developer fails: the developer is at fault. The witness's observed values, against the developer's, are the
    evidence in the retry prompt. This is a behavioural diff, not "the test failed".
  - The witness also fails: the test or the instrument is at fault. The node goes to `reviseTests` with the witness's failure as evidence. If
    the failure is in a supplied file or a gate rule, it goes to M1's harness defect.
- For system checks (`validator.cpp`) the witness is already there: the product that passed its gate. A check that the validated product
  fails is put to the check judge (row 182) *with the product's observed value*. That is what the judge lacked in `calc-8`.

**Case against.** The witness may share the tester's misreading of the contract. Then test and witness agree and the developer is still
charged. That is a semantic fault (class P or V), which this mechanism does not claim to settle; the plan review and the worked examples
remain the defence. A witness for a large module can cost as much as the module. Because it is lazy, the cost falls only on disputed nodes.
In the record those are the nodes that took 6 to 13 passes.
**Cost.** One extra call per disputed node. On Haiku that is about US$0.003 to US$0.01 against six to ten developer passes saved. Moderate
code: a witness job kind, a scratch gate run and a decision input.
**Replaces.** The judge heuristics for "what kind of gap this is" (row 196) and "who wrote the misuse" (row 201) wherever a witness can run.
It moves the static scanner of rows 204 and 213 (`unsuppliedUses`) from a refusal to a *hint* in the retry prompt, removing the
false-positive surface that caused row 213. It also lets the HTML-reading refusal (187) and parts of the near-pass rules (G06) become hints.

### M3. Anything parsed is used or refused; every cross-component contract has one source, read by the real writer's output

**Invariant.** Each of the about 50 versioned formats (`agent-task-1`, `agent-outcome-1`, `ladder-1`, `ledger-1`, `run-manifest-1`, the
bridges' OpenAI message shape and others) has one definition. Every reader refuses unknown fields and unhandled parts. Every field has a
consumer that a test shows changes behaviour, or the field is marked as only reported. A reader in another language is tested on output that
the real writer produced, never on folders built by hand.

**Mechanism.**
- `registry/schemas/<id>.json` for each format. C++ readers check against it at the parse seam (the JSON helpers behind `job_spec`, `ladder`,
  `agent_outcome`). Python readers do the same through one small loader in `validation/engines/bridge_core.py`, which `squad_adapter.py`,
  `claude_bridge.py`, `context_report.py` and `run_kpis.py` already import or can import.
- **Field liveness test** (`tests/test_schema_liveness.cpp`): for each schema field not marked `report`, change it in a golden input and show
  the observable result changes. Row 203's ladder field and engine model names would have failed it.
- **Golden run from the real writer:** a ctest runs the mock README path (`test_readme` already drives a real daemon with mock workers) and
  writes its sandbox to `tests/data/golden-run/`. `test_qwen_smoke.py`, `test_claude_bridge.py` and the report tools read only that. A
  regenerated golden that differs structurally fails the build. Row 197's "the test built the folder itself" becomes impossible.
- The bridges map each request through one total function over the message schema. A part it has no mapping for is a 400 that names it (row
  206 did this for images; this makes it the rule, not a case).

**Case against.** Schemas take upkeep, and goldens churn. Compare them by structure and regenerate with one command. Refusing unknown fields
can break an old run directory; the no-legacy rule accepts that.
**Cost.** Moderate, mostly mechanical, with no tokens.
**Replaces.** The special "unknown fields refused" code in the ladder (203), the bridge's own image refusal (206), the shape fixes of 198 and
207, and the hand-built fixtures in the Python tests.

### M4. Rehearsal: an adversarial stand-in drives the whole pipeline before any paid run

**Invariant.** No paid run starts on a build that has not passed a rehearsal. In the rehearsal, a stand-in engine plays every role with
realistic artefacts and injects the catalogue's faults. Every injected fault must end with its expected disposition (who is charged, within
how many passes, which outcome). Every benign oddity must be accepted.

**What exists.** Mock workers say `ok`, `bug` or `same` (`--loop-script`, `loop-script-1`). The Claude bridge has a stand-in `claude`
(`validation/engines/test_claude_bridge.py`). Element runs have a dry-run mode (`scripts/element_run.py`). Paid replies are kept per request
(`replies/`). None of these sends realistic, faulty artefacts through the real prompts, kits, gates and bridges.

**Mechanism.**
- A **replay-and-mutate engine** (`validation/engines/gremlin_bridge.py`, on `bridge_core.py`, OpenAI-shaped like the other bridges) answers
  each call from the recorded replies of `out/proving/e2e/*/sandbox/replies/`, matched by role and item, and applies one mutation from a
  catalogue. The catalogue is a data file, `registry/gremlins.json`, with one entry per interventions row that can be expressed as one:
  - *worker faults*, which must be charged to the worker and converge: `add('input-a')` (201), an import of `serveStatic` (204), an unclosed
    fence (148), a missing footer (114), a `{selector, text}` check (207), a concern on an accepted item (210);
  - *benign oddities*, which must be accepted: `app-page.js` in a comment (213), a 1,001-byte revision (195), an image part (206), a
    13-character overrun (174).
- **Corpus replay of refusing rules:** every static refusal (`unsuppliedUses`, the HTML-reading refusal, the plan checks) runs over every
  accepted artefact in a checked-in corpus. That corpus is `tests/data/corpus/`, the accepted tests and modules of `calc-19`, `calc-21` and
  `calc-haiku-1` to `calc-haiku-3`. It must refuse none. This alone would have stopped row 213.
- `out/proving/e2e/run.sh` refuses a paid start unless the build's identity (`docs/proving/element-runs/identity.json`) has a passing
  rehearsal record.

**Case against.** Recorded replies age as prompts change, and a mutation catalogue can only replay faults already seen. That is why the
benign cases matter: they test the harness's *tolerance*, which is where new guards break. The catalogue can also grow into its own
rulebook. Keep one entry per row and retire an entry with its row.
**Cost.** Moderate to build, with no tokens. Minutes of host time per rehearsal, against about 30 minutes and a fix session per stopped run.
**Replaces.** The manual paid run as the detector of harness faults, which is the role most of the 25 calc runs played. It adds no rule the
squad obeys.

### M5. Smaller: the obligation register only grows (class C)

Most of class C was fixed today: row 208 (`droppedCoverage`, `keepCoverage`), row 185 (restore a gate-passing pass), rows 184 and 161, and
rows 209 and 210 (findings and concerns registered). What remains is to make it one mechanism rather than five. Journeys, observables,
acceptance lines, findings and concerns become entries of one register in the run store (the obligation model of
[development-evidence.md](../architecture/development-evidence.md)). An entry is added, satisfied or waived by a named authority with a
reason, and never removed. New artefact kinds then get the ratchet without their own rule. **Cost:** moderate, mostly moving code that
exists. **Replaces:** the five separate ratchets.

### M6. Smaller: no literal cap in a refusal path (class D)

**Invariant.** A size limit that refuses comes from the reader's room (`fitText`, the views). A literal is allowed only as a declared runaway
ceiling. **Mechanism:** a ctest (`tests/test_no_literal_caps.cpp`) lists every numeric literal compared against a size in a refusal or a
clip in `src/`, and fails on any not in an allow-list of declared ceilings, each with the reason it exists. **Cost:** small. **Replaces:**
nothing directly. It stops rows 174 and 195 coming back, and it puts the owner's standing rule on structural guards into a test.

### Not proposed

- **More prompt guidance for each slip** (class H). The census already pins what is sent. M2's behavioural diff is what a slipping model
  actually lacks.
- **False accepts (class V)** need more seeing instruments. `measure.mjs` and the visual review are on their way ([visual-evidence.md](visual-evidence.md)).
  None of the mechanisms above claims to fix class V. M4 can inject a known false accept to show the validator catches it.
- **Infrastructure (F)**: its typed faults, void accounting and footprint already follow the invariants here. It is the model for the rest.

## 5. Plan

| Phase | Step | Size | Seams |
|---|---|---|---|
| 0 | **1. Corpus replay of refusing rules.** Check in `tests/data/corpus/` (accepted tests and modules from `calc-19`, `calc-21`, `calc-haiku-1` to `-3`). A `test_kit` case runs `unsuppliedUses` and the gate's static refusals over it and expects none. The same case gains each new refusing rule as it lands. | About a day | `src/supplied.cpp`, `src/kit_gate.cpp`, `tests/test_kit.cpp` |
| 0 | **2. Refusals carry a rule and evidence; a repeat goes to the harness.** Add the `Refusal` record at the gate's refusal sites, quote the excerpt, add `repeatedRefusal` and a `gate-repeat` row ending in `harnessDefect` with voided attempts. Fixture: replay `calc-haiku-4`'s `test-app-page` passes 1 to 3 through `test_loop_engine` and expect a pause at pass 3 that names the rule. | About two days | `src/kit_gate.cpp`, `src/moves.cpp`, `src/failure_class.cpp`, `tests/test_loop_engine.cpp` |
| 0 | **3. Golden run from the real writer.** A ctest writes the mock README run to `tests/data/golden-run/`. `test_qwen_smoke.py` and the report tools read it, and drift fails. | About a day | `tests/test_readme.cpp`, `validation/antigravity_sandbox/test_qwen_smoke.py`, `validation/context_report.py` |
| 1 | Lazy witness for web-kit testers. Then the static scanner becomes a hint, and the gap and blame heuristics move behind the witness. | A week | `src/kit_gate.cpp`, `src/judge*`, `src/moves.cpp`, tester prompt |
| 1 | Disputes naming a rule go to the referee, and upheld disputes are recorded per rule. | Days | `src/architect.cpp`, `src/stance.cpp` |
| 2 | Gremlin bridge and catalogue. `run.sh` requires a passing rehearsal for the build identity. | One to two weeks | `validation/engines/`, `registry/gremlins.json`, `out/proving/e2e/run.sh` |
| 3 | Schema registry and field liveness. The obligation register replaces the five ratchets. The checks registry of the 2026-12-22 review is fed by M1's dispute outcomes. | Weeks | `registry/schemas/`, parse seams, run store |

| 0 | **Harness diagnostics (built, a developer option).** `do --harness-diagnostics` (kept in the spec, off by default) asks every model call, at the call seam (`ModelCalls::ask`, the fork's sections, the hosted command-line worker), to report harness faults as `=== CONCERN: harness ===` lines (`missing|contradictory|refused|wasted: <named thing> - <evidence>`; `registry/prompts/stance/harness-diagnostics.md`, about 180 tokens a call, nothing written when there is nothing). The block is taken out before any reader parses the reply, so strict-JSON roles need nothing of their own; it is never routed, never shown to a model and never changes a verdict. Two cheap signals of the harness's own go with it: a reply cut off at its limit, and the same refusal given to the next reply. Published on the run store's `harness` layer (the one record, one item per report by the calling actor's writer), from which `harness-diagnostics.md`, `project status`, the portal, `project bundle` and `run_kpis.py` (across runs) are derived. It feeds M1 (a candidate rule on trial) and M4 (a rehearsal's reports) with evidence nothing else collects. Left out: the session agent's plan-first turn (`--treatment planfirst`, a short prose plan with no reader of concerns) and the wizard; a supplied helper called but missing is already the gate's refusal with evidence (M1). Next: run it on the next paid calc run and turn each recurring group into an interventions row or a dismissed one. | Done | `src/harness_diagnostics.cpp`, `src/model_calls.cpp`, `src/fork.cpp`, `src/cli_backend.cpp`, `tests/test_harness_diagnostics.cpp` |

Each step lands with an interventions-style regression fixture, as the self-mending rule requires. Each Phase 1 and 2 step also lands with
a list of the special rules it lets go, and removes them in the same change.

### Independent harness reviewer (owner, 2026-12-28; provisional)

The product squad remains responsible for its own files and fixes. The harness reviewer investigates common rules, projections, prompts,
protocols and inefficient work from the evidence of one or more runs. The worker diagnostics above describe what each worker can see.
An independent reviewer (small Qwen for isolated cases, optionally Codex Terra or Sol for cross-call diagnosis) can trace failures across
roles, compare what one role wrote with what another received and suggest a general regression fixture. Its findings are advisory harness
items and cannot settle a product finding or change an acceptance.

Reuse the recorded `control`, `bench`, `harness`, `planning` and `issues` items and their bodies via `project items` and `project show`.
The selection starts with a named stage, node, call or recurring fault, and opens adjacent evidence on demand. The submission records the
source revisions and links, model, effort, tokens and wall time. An off-machine packet must use an explicitly authorised engine and data class,
exclude private items and contain only the selected approved evidence. `validation/run_record.py` currently requests private items by default,
so it cannot be reused as an off-machine packet builder without an explicit public projection.

The Codex path has a [Terra CLI shootout](../proving/shootout/runners/codex-cli.md), a supervised process primitive and
`parseCodexJsonl` in `cli_backend.cpp`. The parser accounts usage and failures but does not extract the final agent message and complete turn.
The ordinary CLI worker path is for product file edits; completion roles require a chat engine. A separate read-only observer should use the
existing engine consent, limits and ledger, and the Codex JSON event reader and supervision. Require a complete successful response and a
validated evidence reference for each finding. Invoke an explicitly selected installed model with its reasoning effort, without inferring a
provider model id from a display name. Publish through `publishHarnessReports` on the existing layer, with source call/revision links.

Prove the increment offline on recorded paired original/corrected projections: private evidence never appears in a public packet, malformed
or interrupted replies cannot publish a finding, repeated audits deduplicate, and product records and verdicts are untouched. Then compare
bounded Qwen and an owner-approved Terra or Sol audit on a few distinct synthetic/recorded harness faults. Record findings verified by replay,
missed faults, false attributions, tokens, calls and time. A useful finding gets an interventions regression and a general fix, reviewed and
proved in isolation before the next full product run.

**Read-only pilot (2026-12-28):** a separate `gpt-6.2-sol` Codex session received the Lylat run's plan review traces, findings, brief and design
revisions and harness diagnostics. It independently identified the mangled nullable-signature override and the reordered finding columns,
and additionally traced two omitted-severity findings whose amendments had been dropped. It correctly attributed the underlying movement,
camera and weapon wiring contradictions to product planning. No product files were edited. This validates the usefulness of scoped diagnostic
evidence for this case. CLI launch, automated packet selection, event accounting and comparative model performance remain open.

### How to tell the harness has become more resilient

Measure on every run with `run_kpis.py`, adding the first two figures to it.

- **Harness-charged attempt share.** Attempts later voided or re-attributed (M1 pauses, upheld disputes, witness failures), over all
  attempts. Today this is not measured. Reading the record, it is about 30 % (the 109 passes above). The target is under 5 %, with each case
  caught at its second repeat.
- **Longest identical-refusal streak** in a run. Today it is 9 (row 213). With M1 it can be at most 2.
- **Interventions rows per paid run.** Today it is about one or more for every calc run. The target is that most new rows come from a
  rehearsal, not from a paid run.
- **Runs to green** for the calculator on each new rung of the ladder (qwen, Haiku, Sonnet). Today Haiku took four runs and is not yet clean.
  The target is one paid run after a passing rehearsal.
- **Rules count.** The audit's 145 rules should go down, or at least stop going up, as Phases 1 and 3 land.
