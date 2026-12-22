> An independent, read-only review of the fixes of 2026-12-20 to 22 by an Opus agent, asked for by the owner. It is the reviewer's text, unedited.
> Checked afterwards in the code and confirmed: a review cut off after its findings but before its verdict counts as an accept; an engine failure on the first
> round leaves the plan unheld; a send-back reopens only the first test item; enhancement removes `accepted.json` from accepted nodes. The rest is not yet
> re-checked. Run-9 was stopped after round 10 of plan review without converging.

# Independent review of the harness fixes, 2026-12-20 to 2026-12-22

Reviewer: Opus, read-only. Nothing was built, run or changed. "Verified" below means I read the code path at the cited line. "Inferred" means it follows from the code but I did not execute it. Line numbers are for HEAD `80f20fc3`.

Evidence read: `git log --since=2026-12-20` (103 commits) and the diffs of the behaviour-changing ones; `src/planner.cpp`, `src/designer.cpp`, `src/design.cpp`, `src/base_product.cpp`, `src/plan_checks.cpp`, `src/kit_gate.cpp`, `src/loop_engine.cpp`, `src/termination.cpp`, `src/enhance.cpp`, `src/daemon_workflow.cpp`, `src/daemon_governance.cpp`, `src/cli_backend.cpp`, `src/agent_card.cpp`; `registry/prompts/{reviewer,planner,stance,designer}`; `registry/processes/full-polish@2.json`; `validation/plan_bench/review_bench.py` and `review/`; the three proving docs; run-7, run-8 and run-9 (live) under `out/proving/combat/`.

---

## 0. The headline, from the live run

Run-9 is the first run with all of today's fixes. Its plan review has done 9 rounds. Blocking findings per round: **12, 5, 2, 4, 6, 3, 4, 2, ...** (from `sandbox/plan-review.json`). Run-7 went 6, 6, 6, 5, 4, 3, 4. Neither converges.

Reading the findings shows why. The reviewer is now finding real faults: the axis sign (`SPAWN_Z` and fire direction disagreeing across cards), health with two owners (`shipState.health` against `gameState.health`), `initCombat` called with 5, then 7 arguments against a different declaration, `resetCombat` existing with two arities. **The same contradictions come back round after round.** The axis-sign fault is blocking in rounds 1, 4, 5, 6, 7 and 8. The two-owners-of-health fault is in rounds 1, 2, 5 and 6.

So the reviewer works better than before. The fault is now in how findings are fixed, and none of today's fixes touches that:

- A finding goes only to the author of the one item it names (`leavesForFinding(f.item, ...)`, `src/planner.cpp:1037`). A contradiction between cards needs both sides to change, and the other side never hears of it. Verified.
- That author cannot see the other side anyway. The module-card prompt shows the request, the brief, a list of module ids and files, the author's own module, and on revision the author's own earlier cards plus the findings (`src/planner.cpp:647-670`). It does not show the contracts of the modules it calls or of the modules that call it. Verified.
- But today's prompt line says: "You own the agreement between your cards and the rest of the program" (`registry/prompts/planner/module-card-system.md`, added in `310391dc`). **The author has been given a responsibility without the information it needs to carry it out.** This is the most important single finding of this review.
- Brief errata are sent to every module (`planner.cpp:1038`), and strict mode revises minor findings too. Run-9's progress events show all 14 modules re-authored in several rounds. Re-authoring a card that was correct adds new contradictions, so the count jumps (2 to 4 to 6).
- The stop rules cannot see this pattern. "Stagnated" needs exactly the same `category|item|severity` set two rounds running (`planner.cpp:1004`). "minorOnly" needs two rounds with no blocking or major finding. A loop that keeps raising the same topics, on shifting items and at shifting severities, stops only at `--max-plan-reviews 12`. Then the planner returns 1 (`planner.cpp:1160-1163`). The step has `retries: 1`, so the whole planner runs again from scratch. No best plan is kept, and no one is asked to decide the contradiction.

Most of what follows is detail around this pattern: **a defect is found, but the harness routes it to someone who cannot fix it, and the loop has no way to notice.**

---

## 1. Fix-by-fix critique, ranked by severity

### Critical / high

**H1. A plan review cut off after some FINDING lines but before its VERDICT counts as an accept, blocking findings included.** Verified: `planner.cpp:922` starts each round with `.verdict = "accept"`. The new rule `if (!judged && rr.findings.empty()) rr.verdict = "none"` (`:944`, from `310391dc`) covers only a reply with no findings. With one or more findings and no verdict, the verdict stays `accept`. Then `if (rr.verdict != "revise" || r == maxPlanReviews) break;` (`:1004`) ends the loop, and `unresolvedBlocking = (rr.verdict == "revise" && hasBlocking)` (`:1003`) is false.
*Scenario:* the reviewer writes four trace passes and 18 findings with thinking on, and runs out of tokens before the last line. This is the very cut-off the fix was meant to handle, and it is more likely now that the reply is longer. The plan goes to build carrying unfixed blocking faults, and the log says `revise`-free.
*General fix:* the harness works out the verdict from the findings' severities: any blocking or major finding means revise. The model's VERDICT line is kept as a consistency check (and a mismatch is logged). No verdict and no findings means `none`. Move the parser into a function and give it unit tests: findings without a verdict, a verdict that disagrees with its findings, a verdict only.

**H2. A plan with no verdict in any round, or with an engine error, goes on as reviewed.** Verified: on `none` the loop does `continue` (`:950-953`), which uses up a round. If every remaining round is `none`, the loop ends with `unresolvedBlocking == false` and the plan is accepted with no review at all. `if (!revReply) break;` (`:913`) does the same when the engine fails. The retry is sent unchanged (same input, same budget), so it is likely to be cut off the same way.
*Fix:* "not reviewed" is a separate result that holds the plan. On a cut-off, retry once with a larger reply budget or without thinking, then hold with a clear reason.

**H3. The routing of findings cannot fix a contradiction between cards.** See section 0. Verified in code and in the run-9 data. This is the cause of the non-convergence, and the cost is large: about 12 rounds of whole-plan review with 48k-token thinking replies, plus up to 14 re-authorings each round, and then probably a failed planner and a full retry.

**H4. Authors are told they own agreement between cards, but are not shown the other cards.** See section 0. Verified. The same pattern appears for hosted workers: `push-back.md` now says "Check before you write: each value you read has a source". A worker sees only its own card, so it can check only against what is on that card.

**H5. The enhancement stage throws away accepted work, and the result is not protected.** Verified: `applyEnhancement` calls `doWorkflowRetry(..., harness=true)` (`daemon_workflow.cpp`), which removes `accepted.json` and archives the passes of every node it reopens (`:713-725`), skipping the normal verb-state refusal. full-polish takes every registered finding (`--min-value 1`, `--rounds 3`).
*Scenario:* a validated product reopens a node to make "polish" improvements. The rebuilt node fails, or passes its own tests while breaking an integration path, so the workflow that had passed validation now fails or regresses. I found no rollback to the accepted pass. The 12-20 review warned of this ("check downstream consumers ... before reconsidering accepted work").
*Fix:* an enhancement is a candidate set against a kept baseline. Rebuild in a branch workspace and accept the change only if the node's gate, its dependents' gates, integration and validation are all no worse. Otherwise restore the accepted pass and record the enhancement as declined. Default `min-value` to 2 or 3 so that value-1 polish does not reopen accepted work.

**H6. Send-back reopens only the first test dependency and none of the dependents.** Verified: in `sendBack` (`loop_engine.cpp`, `f233be10`), the loop over `item.deps` does `return` after disputing the first test item and sets `sendBackTests` once, so a second test item still checks the old contract. Nodes that depend on the revised leaf (its consumers, which may already be accepted against the old contract) are not reopened or told. The revised contract is never re-checked against its callers by any of the plan checks or the reviewer.
*Scenario:* `dev-x` changes `update(dt)` to `update(dt, state)`. `dev-loop` was accepted calling `update(dt)`. Integration fails later, far from its cause.
*Fix:* a contract revision is a plan change. Re-run the static plan checks (unmet calls, signatures) over the revised plan. Dispute every test item of the node. Raise a dispute or a scoped review on every reverse dependency whose contract names the changed symbol.

### Medium

**M1. `unownedExistingFiles` depends on matching a phrase, assumes a `src/` layout, and fails silently.** Verified: `plan_checks.cpp:632` matches only `no (plan )?(item|card) (edits|owns|...) src/<name>`, and `[\w.-]*\w` excludes `/`. For `src/game/loop.js` it captures `src/game`, which is not a base file, so nothing happens. The id comes from the file stem with only the first `-` turned into `.` (`planner.cpp:1020`). A file whose `canonicalSrc` does not round-trip, such as `src/ui/hud.js`, `lib/`, `app/`, `pkg/` or a Python package, is skipped by `continue` with no log line. The prompt and the regex are tied together only by the sentence "say `no item edits src/<file>` in those words". `tests/test_plan.cpp:38` tests the regex, but nothing tests that the prompt still contains the phrase. Rewording the prompt breaks it silently.
*Fix:* make it a structured field, not a phrase. Add a finding category `unowned-file | <path> | <severity> | text`, parsed like the other categories, with a census test that the prompt names the category. Use the kit's path-to-module mapping (see section 4) in both directions, and log every path that cannot be mapped.

**M2. The `uncalledNewModules` check is right for an application and wrong for libraries, plugins, CLIs, routes and migrations.** Verified: `designer.cpp:399-416` runs only when `parent.id == "app"`, which is a hard-coded root id. It treats a new module as dead unless an existing module's `Needs:` reaches it. A library's new public API, a new CLI subcommand found by a registry or glob, a file-routed web page, a migration picked up by a runner, a new test suite, or a plugin loaded by convention all have no static caller. "Asked once" (`5d3ebd8f`) limits the harm to one wasted call and a deficiency. But if attempt 0 was refused for another reason first, the check never asks at all, and attempt 1 only records it (`if (attempt == 0) ... else deficiencies.push_back`). That is a small logic gap.
*Fix:* reachability should start from roots the kit declares: the application entry for an app, exported API for a library, a registration manifest for plugins and CLIs. It should be a kit hook, not a designer rule.

**M3. `--base` and everything built on it is JavaScript-only, and the planner's core is full of JavaScript assumptions.** Verified:
- `stageBase` (`base_product.cpp`) requires `src/`, copies `index.html` and `tests/*.test.mjs` only, and writes a brief saying "src/<id>.js". The listing it writes is lines starting `export `, clipped at `{`, so it shows `const CORRIDOR_BOUNDS = ` with no value (visible in the run-9 request).
- `publicSignatures` reads `function name(` and `return {`. `changedSignatures` compares parameter **names** (`given == params`), so renaming `dt` to `deltaSeconds` is flagged as a change. A default value containing a comma (`opts = {a:1, b:2}`), destructured parameters, TypeScript types, `export default`, classes and arrow functions are mis-read or missed.
- `unmetCalls` has a hard-coded list of names never checked ("lookAt", "setSize", "render", "dispose", "update", ...) (`plan_checks.cpp:271`). It is Three.js-specific, and it means `physics.update(dt)`, the most common call between modules, is never checked.
- `stubPromisedNames` in the generic gate (`kit_gate.cpp:306`) parses ES `import {}`. It can turn a file that loads into one that does not: if the base has `export default function name` and the test imports `{ name }`, the appended `export function name() {}` declares `name` twice, which is a SyntaxError (inferred).
- `canonicalSrc` branches on kit-id prefixes inside the planner (`planner.cpp:588-593`). For `py/` it gives `src/app-loop.py`, and a file with `-` in its name cannot be imported as a Python module. The py kit's own plan brief describes a package layout. The per-module path that full-polish uses has probably never run on py or cpp (inferred; I found no run).
- `isWebApp`, `Entry: include index.html`, and `fixStaticScaffolds` returning early unless `kitId.starts_with("web/")` all sit in the core.
- `Plan::validate` refuses any base file over 262144 bytes (`plan.cpp`, `611550b1`). A brownfield repository with a large source file fails planning outright. That is a fixed limit, which the standing rules forbid.
*Fix:* see section 4: a per-kit "language adapter" for signatures, imports and exports, path and id mapping, and stub generation. Until it exists, `--base` should refuse non-web kits with a clear message rather than misbehave.

**M4. The signature guard writes into the contract after review, with no review.** Verified: after the send-back rounds, `planner.cpp:1155-1158` appends "Kept unchanged, whatever is said above: f(a, b)." to the contract and only logs it to stderr. It is not in `mendsMade` and no reviewer sees it. It contradicts the contract text in front of it. It also makes a request that legitimately changes or removes a signature (a refactor, a rename, a deprecation) impossible, because the harness always puts the old one back.
*Fix:* record it as a mend. Let the request or a reviewer-approved finding mark a signature as intentionally changed or removed. Re-run the call checks after the mend.

**M5. Fixed-size silent truncation in new code.** Verified: `existing.substr(0, 12000)` for the source a module author sees (`planner.cpp:651`), the same in `changedSources` (`:276`), `gate.substr(0, 3000)` in send-back, `clip(content, 7000)` on cards. When a large changed module is cut, its later functions disappear from the author's view and from the reviewer's PASS 4 "existing code" trace, and nothing says so. This breaks the standing rule against fixed limits and the shift-left review's own rule to "make omission visible".
*Fix:* one context composer that labels every cut ("[cut: 412 of 1630 lines shown; signatures of the rest: ...]") and gives the signature list for the part it leaves out.

**M6. Mechanical faults go back to a language model.** Verified in the run-9 log: "imports 'src/app-bolt-system.js' ... without depending on it: add 'dev-app-bolt-system' to deps", five times in one round. `waitForCalledModules` already adds dependencies mechanically for calls; the import check does not. Every such fault costs one or more author re-runs, and each re-run risks new contradictions.
*Fix:* when the fix is fully determined (add a dependency, add an export to a stub), the harness applies it as a recorded mend.

**M7. Process description out of date.** `full-polish@2.json` says "2 polish rounds", but its arguments say `--plan-polish-rounds 6`, `--max-plan-reviews 12`, `--ideation-rounds 4` and `--design-polish-rounds 6`. Anyone reading the description to pick a process is misled. A check that the description agrees with the arguments, or a description generated from them, would stop this.

**M8. The review benchmark measures recall on the plan it was tuned on, and nothing else.** Verified (`review_bench.py`, one case):
- Scoring is recall only. A reply with 20 findings naming every symbol scores well. There is no count of false positives, and no clean plan to check that a sound plan is accepted.
- The patterns are loose. `ship\.update` matches any finding that mentions it, and `lowercase` matches unrelated text.
- It does not score what now matters: whether the finding names the right item(s), whether a verdict line exists, whether the reply fits its budget.
- The input is a stored text, not built by `planner.cpp`'s composer. When the composer changes (as it did today, adding `changedSources` and `existingSection`), the bench drifts from what production sends.
- I could not find the trial replies behind "3.5 of 5 on average" committed anywhere, so I could not check the claim.
*Fix:* see section 4, the learning loop. Generate the input with the production composer. Score recall, precision, routing, verdict presence and token cost. Keep at least one clean case and cases from other kits.

### Low

- **L1.** `waitForCalledModules` and `unmetCalls` find module names by splitting item ids on `-` (`plan_checks.cpp:276-282`, `:315`). A module named `player-damage` becomes the two modules `player` and `damage`. Substring matching in `leavesForFinding` (`wanted.find(leaf)`, `planner.cpp:322`) sends a finding on `dev-app-loop` to a leaf whose id is `app` as well.
- **L2.** Hollow-acceptance mend (`f9af6fee`): it turns worked examples into lines starting "Observable:". These are unit-level examples, now labelled as observable checks. The fix is fine as a last resort, but record it as a deficiency.
- **L3.** `owner-requirements.txt` (`c5d181f0`) only ever grows and is never retired. After a send-back revises the contract, an old owner requirement may contradict the new one, and both are presented "over the contract above". Whether text counts as the owner's is decided by matching the end of the label (`source.ends_with("the owner")`, `daemon_governance.cpp`). That works, but it depends on the exact wording of a display label.
- **L4.** The `converged` stop rule (`termination.cpp:72`) ignores the configured count. One unchanged artefact is enough, whatever `stop.converged` says. It leads to `acceptWithDeficiency`, which is reasonable after a green gate. But on a test node the reviewer's open `now` findings (for example "this expectation is not supported by the contract") become `registered` and wait for the enhancement stage, by which time the dev node has already been built to those tests.
- **L5.** `reviewCap = max(runCap, 48000)` (`planner.cpp:270`) is another fixed number. It is acceptable as a failsafe, but it should come from the engine profile.
- **L6.** Hosted workers always get the `baseline` stance (`cli_backend.cpp:699`), whatever stance the process chose.

### What is good and should stay

- Trace before judging, verdict last, thinking on, and the existing source shown to the plan reviewer (`310391dc`). Run-9 shows real faults being found that a person had to find in run-6.
- "No verdict is not an accept", once it is completed (H1).
- Guidance and review findings now reach hosted workers (`c5d181f0`). This closed a real gap: the byte-identical file from pass 2 to pass 9.
- Kit files counted as present (`93e7c471`), and a refused sub-module division kept whole instead of ending the run (`0fe8e115`). Both end failures caused by the harness itself.
- G1a and G1b: report status and the state-by-verb table. That table is the right kind of fix: one table, tested for "every state has a way out". More checks should be built that way.
- Footprint monitoring, orphan reaping and the refused-thread handling: sound, general infrastructure.

---

## 2. Themes (root causes), their instances, and where else they probably live

### T1. A responsibility given without the information or authority to carry it out
*Instances:* module authors "own agreement" without seeing sibling contracts (H4). Workers told to "check each value has a source" while seeing only their own card. The plan reviewer used to judge without the source (fixed today). Testers of a changed module could not see it (fixed today). Repair reviewers without the gate test (row 140).
*Probably also in:*
- `registry/prompts/validator/repair-system.md`: the repairer is told to fix the product; check whether it sees the journey that failed, the console log and the scene measurement.
- `architect/revise-system.md` (the send-back answerer) is asked whether "the contract is the cause". It is shown the failure and the gate text, but probably not the contracts of the callers and callees, so it cannot judge "names or shapes something differently from what it depends on".
- `architect/arbitrate-system.md`.
- `reviewer/system.md` (node reviewer): does it see the contracts of its dependencies?

*General rule:* every sentence in a prompt that gives an agent a duty should name the input section that lets it be done. A census check can enforce this: for each "you own", "check", "verify" or "ensure" line in a prompt, the composer must supply the matching section, or the line is left out.

### T2. A signal is produced, but its consumer cannot act on it, or nothing consumes it
*Instances:* cross-card findings routed to one side (H3). Concerns on passing attempts recorded in `concerns.md` and read only on failure paths (`architect.cpp:170`, `:181`, `:424`). The process had `decide.requests` off (fixed today). Registered findings dropped until today's enhancement stage. Unmet calls "only warned" (`planner.cpp:1159`). Design deficiencies recorded by the designer, with no stage that reads them (verify: grep for readers of design deficiencies). `footprint.json` warnings that nothing acts on beyond admission control.
*Probably also in:* `planner.cpp:1159` (the unmet-call warning after the last round goes only to stderr), `design-review.md` (who reads its open questions; the gap review says they are carried raw), the visual review's `minor` findings, `deliverables.json` limitations.

*General rule:* every artefact a stage writes declares its consumer, and a run-end audit lists each signal with no consumer ("written, never read"). The run store already records items and links, so this audit is a query over it.

### T3. A failure, or an unknown, that reads as success
*Instances:* the truncated review read as an accept (H1, H2). The report said "all accepted" on a failed run (row 145, fixed). A converged or oscillating node is accepted with a deficiency (by design, but the deficiency is easy to overlook). A worker that hands back the same file is "converged". A plan with no review ships. The default `verdict = "accept"`.
*Probably also in:* every parser that starts with a success default. Grep for `verdict = "accept"`, `= true;   //` defaults and `catch (...) { return {}; }`. For example, `Enhancement::fromJson` returns an empty record on any parse error, so a corrupt `enhancement.json` silently restarts the enhancement rounds. The design check's `slipsIn`, `validator.cpp` (the visual review's severity parsing, fixed once already in `4582d237`), and the review JSON parse in `registeredFindings` (`if (!review) continue;`, so a broken review file means its findings disappear silently).

*General rule:* every judgement has three results (pass, fail, unknown), and unknown never becomes pass. Make it a type (`Judged<T>` with `unknown`), so it cannot be bypassed by a default value.

### T4. Agreement between prompt wording and code
*Instances:* the `no item edits src/<file>` phrase. `unowned:` as a text prefix. Owner status from the label suffix. `VERDICT:` parsing tolerant of decoration. Brief errata appended as prose. `CONVERGED` detected at position 0 in the ideation reply (`designer.cpp`).
*Problem:* a prompt edit, a translation, or a model that rephrases breaks the code without any test failing.
*General rule:* anything the code acts on is a structured field (a category, a key, a fenced block), and every field the code parses has a census test that the prompt names it. The prompt census (`tests/data/prompts/census`) already exists, so the test can be added there.

### T5. Fixed for the web kit, sitting in the core
*Instances:* M3 in full, plus `parent.id == "app"`, `isWebApp`, `fixStaticScaffolds` only for `web/`, `.test.mjs` as the default test suffix, the `src/` prefix in about 10 places in `plan_checks.cpp` and `base_product.cpp`, and the Three.js names in `unmetCalls`.
*Why it matters:* every new project type will meet these as silent no-ops. They do not fail loudly; they just don't run (`if (!kitId.starts_with("web/")) return;`). A Python brownfield run would get no static import check, no signature guard and no unowned-file owner, and nothing would say so.

### T6. Loops that cannot tell oscillation from progress
*Instances:* the plan review (section 0). Design polish with 6 rounds and the same stop checks. The node loop was fixed today (`converged` and `oscillation` on), but the plan loop and the design loop have only an exact-signature stagnation check. `oscillationReason` in `termination.cpp` is the right idea ("resolved at pass i, raised again at pass j"), and it exists only for nodes.
*General rule:* one convergence module for every loop. It gets a fingerprint per finding (a normalised topic: category, plus the symbols or ids named, without item routing or severity). It reports *re-opened* topics and a non-falling *count of blocking findings over a window*, and on either it escalates: one arbitration decision (section 5), then hold with the topics. It never just stops at a cap.

### T7. Revisions that do not reach what depends on them
*Instances:* send-back reopens tests but not consumers (H6). Brief errata are sent to every author (too wide) while card findings go to one (too narrow). An enhancement reopens a node with `downstream: false`. The planner's `--base` signatures guard the base's public functions, but not a contract changed *within* the plan.
*General rule:* the plan is a graph. A change to a node's interface (its contract symbols) marks its readers, through `deps` and reverse `deps`, as needing a re-check: a static check first, then an LLM revision only if the check fails.

### T8. Measured on a single case
*Instances:* one benchmark case, taken from the faults it was tuned against. Run-by-run proof on one product (the rail shooter). Element-run identity pins that fix rendered prompts, not outcomes. The author says this in the limits section, which is to their credit. But the author's audit still claims progress from that one case ("3.5 of 5 ... all five"), and run-9 shows the bottleneck has moved on from recall.

---

## 3. Areas not yet exercised

| Area | What would happen today (inferred) | Guards or checks that do not exist |
|---|---|---|
| **Python / C++ brownfield** | `--base` refuses without `src/`, or copies the files but finds no signatures. The signature guard, unowned-file owner, test-first stubs and static import check are all silent no-ops. Hyphenated `.py` names cannot be imported. | A per-kit language adapter (section 4): symbol extraction (Python `ast`, C++ via ctags or clang `-ast-dump=json`), import graph, stub generation. |
| **Library projects** | The design check refuses new API with no internal caller. "Entry" assumptions. Composition findings ("nothing calls X") are wrong for a public API. | Public-API roots, an API-stability check (semver: removed or changed symbols), docs and examples as consumers, a consumer-compile check. |
| **CLI and services** | No "entry" concept beyond `index.html`. No process lifecycle, ports or health checks in the gate. | Kit-declared run probes (start, health, stop). Contract tests at the API boundary (OpenAPI or JSON schema). A check that the test opened a real socket. |
| **Refactors, renames, deletions** | The signature guard forces old signatures back (M4). `stageBase` keeps every base test as `base-*`, so a deleted feature's tests can never be retired. The unowned-file mechanism adds owners, but nothing removes a module. | A "change set" in the plan: removed and renamed symbols and files declared explicitly, with the base tests that cover them retired by a reviewed decision. A check that no caller still uses a removed symbol. |
| **Concurrency** | Nothing. JavaScript in one thread hides it. C++ or Python services would meet data races and deadlocks the gate never sees. | Kit options for TSan, `-race` or stress repeats. A "shared state" pass in the plan review (PASS 2 covers values, not who writes when). |
| **Data and schema migrations** | Nothing. | Kit migration runner, forward and backward fixtures, idempotence, data preservation checks. |
| **Non-functional requirements** (performance, memory, start-up time, bundle size, accessibility) | Only the web scene measurements and footprint for the harness itself. A request clause like "60 fps on a phone" has no owner check. | The request clause classifier marks NFR clauses. The kit declares instruments for them (benchmarks, Lighthouse, `time`, RSS). The plan review's coverage pass must name an instrument per NFR clause. |
| **Security** | Nothing beyond the sandbox. The hosted bridge sends code off the machine under an approval. Products are never scanned. | Kit-level static scanners (semgrep rules, bandit, `npm audit` offline, `-fsanitize`). A secrets scanner on the product. A threat-model pass when a request mentions auth, input from users, files or network. |
| **Resource cost of the harness itself** | Run-9: up to 12 whole-plan reviews at a 48k cap, each followed by up to 14 author calls, then a likely failed planner and a full retry. The "$0.52 of $1.50" accounting exists for the bridge, but no stage has a budget that ends it on cost-to-progress. | Cost per resolved blocking finding as a stop signal. A keep-best-plan rule. Per-stage token budgets in the process, derived from size, not fixed. |
| **Long carry-over across slices** | Named by the author as the largest gap. `--base` carries files only. | A "product ledger": decisions (conventions such as axis sign and units), registered findings, limitations, owner requirements and concerns, carried as input to the next slice's design and plan, with each decision's source and expiry. |
| **Model and provider differences** | `thinking = true` set on any review engine. Adapters for chat-template kwargs. Truncation behaviour differs by provider. Today's prompts are tuned on qwen 35B through one bridge. | Per-engine profiles carrying tested reply budgets and thinking support. The bench run per engine. A prompt variant only when the bench shows a difference. |
| **Scale** | 234-node Lylat run done. Whole-plan review every round does not scale. Brief errata to every author does not scale. | Review by neighbourhood (cards plus the contracts they touch) with a whole-plan check only every few rounds. A routed-finding fan-out bound to the cards actually named. |
| **Non-determinism and flaky tests** | Not seen yet (tests are run, but repeats are not analysed). | The gate's repeat runs, flaky classification, quarantine with an owner decision. |
| **External dependencies** (packages, network, versions) | Kits forbid them. Real projects need them. | Vendoring and lockfile kits. Offline mirrors. A check against licences. |
| **Human-in-the-loop answer quality** | Owner answers are taken as given and kept forever (L3). | Expiry, and a supersede link from a contract revision to the owner requirement it replaces. |

---

## 4. Architecture for extensibility

What exists today and can be built on:

- **Kits** (`registry/kits/*/kit.json`) already declare runner, test suffix, source glob, judge thresholds and briefs, and own files.
- **Processes** (`registry/processes/*.json`) already declare stages, moves, budgets, stop rules and flags.
- **Mends** (`registry/mends.json`) are data: match, requires, action, fixture.
- **Diagnostics** (`registry/diagnostics.json`) are data: match, hint, fixture.
- **decide.moves** is an ordered list of named policies.
- The **prompt census** and the **prompt index** (`registry/prompt-index.md`) check rendered prompts.

What is missing is a single extension point for *checks*: deterministic or LLM-based passes over a plan, a node or a product, each declared per kit or per process, each with a fixture and a measured history.

### 4.1 Language adapter per kit (removes T5 from the core)

Add to `kit.json` a `language` block naming an adapter, built-in or an external script with a JSON protocol:

```
"language": {
  "adapter": "es-modules",                 // or "python-ast", "cpp-clang", "external:tools/adapter.py"
  "moduleOf": "src/{slug}.js",             // id <-> path mapping, both directions
  "roots": ["index.html"],                 // what counts as called: entry, exported API, registry file
  "testImports": true                      // can stub names imported by tests
}
```

The adapter has one small interface: `symbols(file) -> [{name, kind, params}]`, `imports(file) -> [{path, names}]`, `stub(names, kind) -> text`, `pathOf(id)` and `idOf(path)`, `roots(plan)`. Every check in `plan_checks.cpp` and `base_product.cpp` that now says `src/`, `.js` or `export` calls the adapter instead. When no adapter is declared, every dependent check **reports that it did not run** (T3) rather than silently passing.

### 4.2 Checks as registry data

`registry/checks.json` (schema `checks-1`), with kit- and process-level opt-in:

```
{"name": "unowned-existing-file",
 "stage": "plan",                      // design | plan | node | integrate | validate | product
 "kind": "mechanical",                 // mechanical | llm-pass | instrument
 "needs": ["language.symbols"],        // adapter capabilities; refused cleanly if absent
 "emits": "finding",                   // or "mend" when the fix is fully determined
 "route": "named-ids",                 // who gets it: named-ids | readers-of-symbol | arbiter | owner
 "fixture": "tests/data/checks/unowned-file/",
 "since": "2026-12-22", "origin": "interventions#157"}
```

Kits list the checks they enable or disable (a library kit disables `uncalled-new-module` and enables `api-stability`). Processes can narrow them. The core runs them in stage order, logs each result as `ran`, `skipped: <reason>` or `refused: missing <capability>`, and records each finding with the check's name.

LLM passes are checks too. The plan-review "passes" (request, shared values, change over time, existing code) become named `llm-pass` checks that a kit can add to: a concurrency pass for a service kit, a migration pass for a database kit, an API-stability pass for a library kit. Each pass is a prompt fragment, a `needs` list (the input sections the composer must supply, which enforces T1) and an output category list (which enforces T4).

### 4.3 Responsibilities declared with their inputs

For every role (author, tester, reviewer, plan reviewer, arbitrator, repairer), declare in the prompt index: its duties, the input section each duty requires, and the output field the code reads. The census test fails if a duty is rendered without its input, or a parsed field is missing from the prompt. This turns T1 and T4 into tests.

### 4.4 The learning loop: from a new fault to a permanent, measured check

1. **Observe.** A run ends or a person finds a fault. The fault becomes an `interventions.md` row (this already happens), with a *fault class* tag from a small fixed vocabulary (wrong routing, missing input, phrase contract, silent default, overfit, unmeasured stage, ...).
2. **Reproduce.** Extract the smallest failing input from the run store (plan, card, gate text) into `tests/data/checks/<name>/` as a fixture with its expected finding or mend. For LLM checks, it becomes a benchmark case with a fault pattern **and** a matched clean case.
3. **Encode.** If the fix is fully determined, write a mechanical check or mend. Otherwise write an LLM pass or a prompt change, measured on the bench before and after with at least 3 trials, as the experiments rule already requires.
4. **Generalise before landing.** The check must state which kits it applies to and why. If it needs a language capability, it goes through the adapter. A second fixture from a different kit, or a written reason it cannot apply elsewhere, is required before it is marked general.
5. **Measure in production.** Every check records per run: ran / skipped, findings raised, findings that led to a change, findings later overturned (by a reviewer, arbitrator or owner), cost (tokens, wall time). This goes into the run store, so it is queryable across runs.
6. **Review and retire.** A periodic report (per N runs) lists, for each check: fire rate, precision (raised and not overturned), *yield* (findings that led to an accepted change), cost per yield, and last fire date. Rules: a check with 0 fires over M runs on kits where it applies becomes a candidate for removal (if the fault class is extinct) or for test hardening (if the check is broken). A check with low precision has its prompt or pattern reviewed. A check whose cost per yield exceeds its stage's budget is moved later or made sampling-only. Retirement keeps the fixture, so the regression is still tested.

### 4.5 How to tell a check is earning its cost

Report per check: `yield = accepted fixes it caused / runs it ran in`, `precision = findings not overturned / findings raised`, `cost = tokens + wall time`, and `catch-later = faults of its class found later in the pipeline (integration, validation, owner) while it ran`. The last is the honest one: a check that runs and passes while its fault class is still caught downstream is not working. This needs the fault class tag (step 1) to be on downstream findings too.

---

## 5. Prioritised improvements

### Do now (small, high leverage, low risk)

1. **Derive the plan-review verdict from the findings; "unknown" holds the plan.** *Problem:* H1, H2. *Mechanism:* a pure function `reviewOutcome(reply) -> {accept, revise, none}` with unit tests. Any blocking or major finding means revise. No verdict and no findings means none. An engine error means none. `none` after one retry with a larger budget holds the plan with a reason. *Effect:* no silent accept. *Cost:* about 50 lines and a test. *Verify:* unit tests, plus replaying run-9's trace files through the function.

2. **Route a finding to every item it names, and give authors the contracts their module touches.** *Problem:* H3, H4, the cause of run-9's non-convergence. *Mechanism:* (a) route to `f.item` plus every plan id quoted in the finding's text (the run-9 texts already name both sides: "dev-app-collision says ... while dev-app-player-damage says ..."). (b) On revision, add a "Contracts you must agree with" section: the contracts of this module's `deps` and of the items whose contracts name this module's symbols, with clipping labelled. (c) Brief errata go to the items whose cards contain the corrected term, not to all. *Effect:* both sides of a contradiction see the same finding and the same other contract. Fewer modules re-authored per round. *Cost:* moderate, all in `planner.cpp`. *Verify:* replay run-9's round-1 plan through a revision with the bench, and measure blocking findings across 3 rounds, compared with run-9.

3. **One convergence rule for the plan and design loops: topic fingerprints, keep the best, escalate once.** *Problem:* T6, run-7 and run-9. *Mechanism:* fingerprint a finding by category plus the sorted symbols or ids it names. If a topic resolved earlier comes back, or the blocking count has not fallen over 3 rounds, stop revising. Send the recurring topics, each with both sides' quoted words, to **one** arbitration call that decides the convention ("forward is -Z", "health is on shipState"). Write the decision into a "Decisions" section that every card shows, then run one more round. If still blocked, hold with the topic list for the owner. Keep the plan with the fewest blocking findings as the output candidate rather than the last one. *Effect:* ends 12-round oscillation. Gives the owner a decision to make rather than a failed job. *Cost:* moderate; it reuses `oscillationReason`'s idea. *Verify:* on run-9's review history, the rule would have stopped at round 5 (axis sign reopened); measure on the next run.

4. **Turn mechanical findings into mends.** *Problem:* M6. *Mechanism:* the static import-without-dependency fault adds the dependency (as `waitForCalledModules` does). A missing stub export adds it. The signature mend is recorded in `mendsMade` (M4). *Effect:* fewer LLM rounds, fewer new contradictions. *Cost:* small. *Verify:* `test_plan` cases. The run-9 log's static faults become zero LLM calls.

5. **Make every silent skip and truncation say so.** *Problem:* T3, M1, M5. *Mechanism:* log and record `skipped: <reason>` when a check cannot apply (non-web kit, path not mappable, no adapter), and label every clipped source with what was left out plus the signatures of the rest. *Effect:* gaps become visible instead of assumed covered. *Cost:* small. *Verify:* a census case with a clipped file, and a py-kit plan producing "skipped" lines.

6. **Protect accepted work from the enhancement stage.** *Problem:* H5. *Mechanism:* keep the accepted pass, rebuild as a candidate, adopt it only if the node, its dependents, integration and validation are no worse; otherwise restore. Raise the default `min-value` to 2. *Effect:* an optional stage can no longer turn a success into a failure. *Cost:* moderate (it needs a restore path in retry). *Verify:* a `test_project` case where the enhancement attempt fails and the workflow ends `succeeded` with the accepted pass.

7. **Fix send-back to reopen all test items and notify every dependent.** *Problem:* H6. *Mechanism:* dispute every test dependency. Re-run `unmetCalls` and `changedSignatures` on the revised plan. Dispute dependents whose contracts name a changed symbol. *Cost:* small. *Verify:* extend `test_loop_engine`'s send-back case with two test items and one consumer.

### Later (structural)

8. **Language adapter per kit** (section 4.1). Move every `src/`, `.js`, `export` and `index.html` assumption out of `planner.cpp`, `plan_checks.cpp`, `base_product.cpp` and `kit_gate.cpp`. Until it exists, refuse `--base` on kits without an adapter. *Verify:* one Python brownfield slice and one C++ library change through the same checks.

9. **Checks registry with measured yield and retirement** (sections 4.2, 4.4, 4.5). Start by registering today's mechanical checks (unmet calls, signatures, unowned file, uncalled modules, import deps, kit files present) with their fixtures, then the plan-review passes as `llm-pass` checks.

10. **A real benchmark set.** At least one clean plan, one Python and one C++ plan, and one library plan, each with known faults. Inputs are built by the production composer from stored plan JSON. Scoring covers recall, precision, routing correctness, verdict presence and tokens. The node reviewer, test audit and visual review each get two cases (the author's item 2).

11. **Product ledger for slice carry-over.** Decisions (from the arbitration in item 3), registered findings, limitations, owner requirements with expiry, and unanswered concerns go into the next slice's design and plan inputs, each with source and date. This is what makes improvements compound: the axis-sign decision made in slice 2 is an input to slice 3, not something to rediscover.

12. **Responsibility census** (section 4.3). Each "you own / check / verify" line in a prompt must have its input section present at render time. Each parsed field must be named in the prompt.

13. **Non-functional and security instruments, declared by kits** (section 3), with the plan review's coverage pass required to name an instrument per non-functional clause.

### Remove or simplify

- **Remove the `common` name list in `unmetCalls`** (`plan_checks.cpp:271`). Replace it with the adapter's knowledge of which receivers are module objects, or limit the check to calls on names that are plan module ids. The list hides the most important calls (`update`) and is specific to Three.js.
- **Remove "say `no item edits src/<file>` in those words" from the plan-review prompt.** Replace it with a structured category (M1).
- **Remove the whole-plan re-authoring caused by brief errata.** Route errata to the cards that use the corrected term.
- **Simplify strict plan review.** With topic convergence in place, revise minor findings only in the final polish pass. Revising them in every review round is a main source of new contradictions. Strictness then becomes a polish setting, not a review setting.
- **Lower `--max-plan-reviews 12` and `--plan-polish-rounds 6`** once item 3 lands. They are runaway ceilings, and they should be described as such in the process description (M7), which should be generated from the arguments.
- **Retire the designer's `parent.id == "app"` special cases** in favour of a root flag on the section, so a design whose root is named differently (a library, a service) gets the same checks.
- **Merge the three parsers of review replies** (plan review inline in `planner.cpp`, node review in `review.cpp`, visual review in `validator.cpp`) into one tested parser with the three-state outcome. Each has had its own silent-default bug (`4582d237`, H1).

---

## 6. On the author's own audit (`harness-gap-review-2026-12-22.md`)

- The "Found and fixed" table is accurate as to what changed, but two rows overstate it. "No verdict is `none`, and the round is repeated" is only true when there are no findings (H1), and the repeat consumes a round with the same budget (H2). "Module authors were told they own agreement between cards" is a prompt line without the input to act on it (H4); run-9 shows that agreement is the thing not converging.
- The open list misses the largest current fault: routing and convergence of the plan loop. That is visible in run-7 (7 rounds, 3 to 6 blocking findings throughout) and run-9, both of which the audit cites.
- Open item 2 (unmeasured reviewers) is right. I would add that the plan reviewer is also unmeasured on precision and routing, and on any plan other than the one it was tuned on.
- Open item 6 ("ten passes per leaf, lower it") is right in direction. The same applies more strongly to the plan loop's 12 rounds.
- The "Limits of this evidence" section is honest and correct.

---

## 7. What I verified and what I did not

Verified by reading code: H1, H2, H3 (routing), H4 (what authors see), H5 (accepted.json removed, no restore path found), H6 (`return` inside the dependency loop), M1, M2, M3 (each bullet), M4, M5, M6 (from the run-9 log), M7, M8, L1 to L6. Verified from run data: the run-7 and run-9 review histories and the recurring topics, and the 14-module re-authoring in run-9's events.

Inferred, not executed: the SyntaxError from a duplicate `export function` against `export default function` (M3); the py per-module path being unrun and hyphenated `.py` names failing to import; the claim that a failed enhancement leaves the workflow failed (I found no restore, but I did not trace every path through `advanceLeaf` after a retry); the round-5 stopping point for the proposed convergence rule. The benchmark trial replies are in this session's scratchpad (`verify/b`, `verify/c`), not in the repository, so the "3.5 of 5" claim cannot be checked from the repository. The arm-b replies (presumably the new prompt) have 10, 16, 16 and 19 FINDING lines against 5 known faults. Recall went up, and so did the number of findings. With no clean case and no precision score, the benchmark cannot tell a better reviewer from a noisier one (M8). That noise also feeds the plan loop's oscillation (section 0).
