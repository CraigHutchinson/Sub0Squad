# Status, Open Decisions, and Standing Rules

One home for what is proven, what awaits the owner, and the binding standing rules. **History lives in `git log` and [../../CHANGELOG.md](../../CHANGELOG.md); current focus is [resume.md](resume.md).** `Sub0Squad` is a working title; pre-1.0 milestone tags (`v0.1.0`) mark verified checkpoints (no production release yet).

## 1. Proven Without a Model

| Capability | Proof (`ctest`) |
|---|---|
| Durable jobs: journal, store, spec, shim, supervisor, resume, host guards, memory shedding | `test_journal`, `test_job_store`, `test_job_spec`, `test_shim`, `test_idle`, `test_host_guard`, `test_e2e` |
| Workflow engine: the loop core (`process-2`, nodes, moves, contracts, budgets, the test-intent rule), predicates, action goldens | `test_workflow`, `test_workflow_outcomes`, `test_workflow_checkpoints`, `test_workflow_stages`, `test_workflow_mends`, `test_loop_process`, `test_loop_engine`, `test_loop_cases`, `test_nodes`, `test_predicate`, `test_policy` |
| Kits as data, chosen per plan node: one gate, judge and integrator over three runners (web app, web library, C++ and Python applications), fixtures, replay | `test_kit`, `test_judge`, `test_kit_gate`, `test_kit_cases`, `test_kit_process`, `test_runner_node`, `test_runner_ctest`, `test_runner_unittest`, `test_platforms`, `test_project`, `test_plan` |
| What several kits share written once (`registry/parts`: fields, paragraphs and files; no override, `kit show --sources`), the judge's test rule stated only by the judge, and a test for every kind of copy | `test_kit`, `test_kit_lint`, `test_prompts_census` |
| What each supplied file provides read from its code and told to every worker and the planner, never hand-listed | `test_kit`, `test_prompts_census` |
| A gate rule's refusal names its rule, file, line and excerpt and can be disputed by name; a disputed rule that refuses changed work for the same thing again is put on trial (the refusal stands and the owner judges: `retry` voids the attempts it refused, `uphold` keeps them charged and the ladder goes on); every refusing rule accepts the work recorded runs accepted (`tests/data/corpus/`) | `test_kit_gate`, `test_kit` |
| A failed test that passes when run on its own is said to (to the developer and, on a send-back, the tester); a review moves the page only to a module it says is to own it | `test_kit_gate`, `test_module_planner` |
| Built-in static 3D mesh kit: box and capsule geometry, editable Blender source, checked GLB revision and independent browser preview | [Mesh kit and primitive-stack proofs](../architecture/3d-modelling-kits.md#implementation-order-and-acceptance) |
| An enhancement round never costs a product that passed: validated repairs outlive re-integration, and a round that fails validation is taken back | `test_reviewer`, `test_kit_gate` |
| Nothing raised is narrowed or lost: a later version of the project checks never covers less; a finding that needs another node's files is registered for that owner, never sent back; every concern of an accepted node reaches the report and the node that can act on it | `test_reviewer`, `test_nodes`, `test_loop_engine`, `test_project`, `test_stance` |
| README mock path end to end; its run, as the real writer wrote it, is the golden the Python readers are tested on (`tests/data/golden-run/`, drift by structure fails) | `test_readme`, `test_golden_run`, `test_run_kpis`, `test_context_report`, `test_qwen_smoke` |
| Fresh-build guard (fails on stale/unlinked Ninja builds) | `build_current` |
| Executors `session`, `canvas`, `fork` (recorded replies + real daemon) | `test_agent`, `test_canvas_agent`, `test_fork`, `test_executors` |
| Turn control: early abort, continuation, overlap trimming, bounded reads | `test_stream`, `test_agent` |
| Self-healing: mends table, `add-section`, `silence-unused`, per-workflow mends | `test_mends`, `test_mends_harness`, `test_workflow_mends`, `test_heal` |
| Near-pass keep, class members as sections, thrash control, first-cause attribution | `test_nearpass`, `test_thrash`, `test_judge` |
| Planner from bare request: validation, plan checks, repair edits, JSON mends, prose mode | `test_planner` |
| Clarify stage (`--process clarified`, remembered answers) & `sub0squad wizard` | `test_clarify`, `test_wizard` |
| Stances, `CONCERN` channel, tester→planner request loop (`decide.requests`, off by default) | `test_stance`, `test_agent`, `test_workflow`, `test_executors` |
| Harness diagnostics (`--harness-diagnostics`, a developer option, off by default): every model call, strict-JSON roles included, may report faults in the harness as `CONCERN: harness` lines, taken out before the reply is read and never acted on; with the harness's own signals (cut-off replies, a refusal repeated), published on the run store's `harness` layer, grouped per run in `harness-diagnostics.md` (with an index of the files and items several groups name) and across runs by `run_kpis.py` | `test_harness_diagnostics`, `test_run_kpis`, `test_prompts_census` |
| Portal, archive, model-free blocks, scenarios, coverage, topic guard, design, ladder, single-file | `test_portal`, `test_portal_page` (node), `test_archive`, `test_blocks`, `test_scenarios`, `test_coverage`, `test_topic`, `test_design`, `test_ladder`, `test_single_file` |
| Unified run store (`runs`/`orchestration`/`control`/`bench`/`issues`/`concerns`, `.bodies/`, `feeds/`), scheduler inbox (`B4`), daemon `run_document` & section claims (`B3`, `K2`–`K4`, `R1`, `M1`), Sub0Canvas front door (`F1`–`F5`: controls, inbox requests with their detail and options as buttons that send a resolution, scoping, `presence@1`, `resolve`, `?archive=1`), opt-in `designed` process, legacy side-file retirement (`B5`) | `test_run_store`, `test_backbone`, `test_run_document`, `test_process`, `test_coverage`, `test_portal`, `test_portal_page`, `test_portal_inbox_browser`, `test_single_file` |
| Codified CLI docs parity, doc-hygiene/link guard, and MCP multi-agent sandbox/replay | `test_cli_docs`, `test_agent_sandbox`, `test_agent_multi_sandbox` |
| Delegation inside one file: the fork executor (skeleton, one worker per function), `run_document` section claims; each section's function a claimed volatile region, its writes through `applyWithinClaims` | `test_fork`, `test_run_document` |
| Plan review that traces and derives its verdict, shared findings, settled disagreements, best plan kept; a scope lever (`--scope`) | `test_plan`, `test_planner`, `validation/plan_bench/review_bench.py` |
| Text fitted to a reader without ending part-way (`fitText`); what each role of a run was sent, its reads, blind failures and doubly accepted paths | `test_plan`, `test_context_report` |
| The canvas worker's one project view under a token band, a composed turn with its record, reads kept per role and item and free while they show something new | `test_view`, `test_canvas_agent`, `test_executors` |
| The session executor's and validator's turns composed and recorded, their files shown by the same view (whole while they fit), one read rule | `test_agent`, `test_reviewer` |
| The run record (content ids over the run store, every change logged) as the only accepted work; an attempt logged and resumed from its last commit; views kept as `view.put@1`; a `since` brief; decisions mounted; findings marked at their lines; a composed plan review | `test_canvas_agent`, `test_view`, `test_kit_gate` |
| The run's artefacts recorded as items (`run_artefacts.hpp`): a revision is a new item that revises the last, with one writer helper and one reader; every plan the run is given (planned, supplied, divided, revised) is a `planning/plan@rN`, `plan.json` its working copy, and so are the design documents, plan reviews, project checks, validation report and drive text (`planning`, `evidence`), which the portal shows from the record; what a gate found (`gate`), who objected and what was ruled (`review`) and what a worker was handed beside its card (`guidance`) are items by node and pass, read by every role from there (a file of the name is a working copy; `test_topic` refuses a path to one), taken back rather than deleted, and a run recorded before the record is read, and goes on, from its files | `test_run_store`, `test_project`, `test_golden_run`, `test_topic` |
| A run's files and its record agree, or the difference is named: `project check-record` (working copies, acceptance, accepted list and edit log, concerns), asked of the golden run too; a bundle names no directory of this machine and a node's bundle holds that node's issues only | `test_record_check`, `test_golden_run`, `test_project` |
| The run's record asked for from outside: `project items`, `show` and `accepted` (JSON, texts and links both ways), the Python tools' and the hosted adapter's one way to it (`validation/run_record.py`); what names this machine stays hidden | `test_project`, `test_qwen_smoke`, `test_run_kpis`, `test_context_report` |
| Acceptance landed over what others had accepted since the attempt began (rebased, or refused naming them); reviewers shown whole files or one change view they can READ | `test_canvas_agent`, `test_reviewer` |
| Test-first and scaffold stubs from the kit's import form and stub (JavaScript and Python); a hosted worker's canvas MCP locked to its attempt | `test_plan`, `test_kit_gate`, `test_cli_backend` |
| One engine ladder (`ladder-1`) for every role: workers climb rungs by `maxTaskAttempts`, chat roles take their own rungs else the planner's, each only under the owner's consent, the rest pauses; unknown fields refused; the rungs shown in the run's settings | `test_engine_ladder`, `test_ladder_failover`, `test_workflow_outcomes` |
| Claude engines behind one capped budget (a bridge for every role, hosted workers through it); what every call used (cache read and write, US dollars, calls, cut-offs, refusals, replays) in the ledger; one comparable run report | `test_claude_bridge`, `test_stream`, `test_workflow_outcomes`, `test_cli_backend`, `test_run_kpis` |
| Strict downward layering + OS isolation (`Sub0Platform` only) | `layering`, `link_kernel` … `link_presentation` |
| `Sub0Platform` (process, `/proc`, host, files, sockets/locks, waits) | `Sub0Platform` tests (`test_platform_*`) |

## 2. Not Yet Verified on a Real Model

Mends (`undefined-contract-symbol`, `undefined-declared-member`, `unused-entity`), contract/member sections, near-pass keep, `think` on stuck sections, diagnostics table, thrash detection, first-cause gate rule, `llm-planner` clarify stage, and stances/push-back. See [../proving/experiments.md](../proving/experiments.md).

## 3. Build, Test, and Run Quick-Ref

Canonical commands live in [../dev/dev-setup.md](../dev/dev-setup.md) ("Building (Linux, Windows, WSL)" and "Test Tiers & CI") and are not restated here: source `scripts/dev-env.sh`, build all of `out/build/dev` using all available cores (`-j$(nproc)`), read the result, then run the smoke tier (`ctest --test-dir out/build/dev -L smoke -j1`) for a routine change.

## 4. Open Owner Decisions

All open owner decisions live here (provisional defaults apply per "Automate with best judgement" unless marked **stop**):

| # | Decision | Default / Recommendation | Source |
|---|---|---|---|
| 1 | Final project name (**stop** before rename) | `Sub0Squad` | [decisions.md](decisions.md) |
| 2 | Enabling any live frontier tier (**stop**) | Stays `off`/`stub` | [decisions.md](decisions.md) |
| 3 | Wizard/build fetching `llama.cpp`, starting engine, or fetching models (**stop**: downloads/installs) | Ask first | [../architecture/process-design.md](../architecture/process-design.md) |
| 4 | Strata engine repository path for manifest | Wait for owner pointer | [decisions.md](decisions.md) |
| 5 | Clarify stage: should "bar for done" and "which engine" become questions? | Wait until process/engines are replaceable post-submit | [../architecture/process-design.md](../architecture/process-design.md) |
| 6 | Remembered answers scope: one record per state dir? | Yes | [../architecture/process-design.md](../architecture/process-design.md) |
| 7 | `registry/diagnostics.json`: grow only from real runs or pre-seed? | Real runs only | [../architecture/process-design.md](../architecture/process-design.md) |
| 8 | Confirm `author.thrashControl`, `author.memberSections` and the `think-if-stuck` move ON by default | Keep ON (defect fixes with off-switches) | [../architecture/process-design.md](../architecture/process-design.md) |
| 9 | Separate format model + grammar/JSON-schema for JSON plan | Moot once JSON plan retires in U8 | [../proving/experiments.md](../proving/experiments.md) |
| 10 | Metrics: (a) oracle (ref suite vs human acceptance); (b) healed run counts as success?; (c) show load-dependent wall time beside ticks? | (a) ref + human on large; (b) healed=yes, manual=no; (c) show both, label wall time | [../proving/metrics.md](../proving/metrics.md) |
| 11 | Unified workflow: (a) per-role local engine profile for architect/arbitrator; (b) arbitrator limits/escalation order; (c) approve U8 planning-only local engine time (~30 h) | (a) yes, local only; (b) as in unified-workflow; (c) approve planning stage first | [../sessions/unified-workflow.md](../sessions/unified-workflow.md) |
| 12 | Design-first: (a) who approves weakening/removing a test; (b) how far a round may extend past request; (c) `design.maxDepth` / `design.maxChildren` | (a) test owner → arbitrator → owner; (b) traced or `Extra:` rated; (c) **uncapped by default** (`0` = unlimited; owner, 2026-12-18) | [../sessions/design-first.md](../sessions/design-first.md) |
| 13 | Many-writers (6 choices): switch location, doc history form, job↔doc channel, `Workspace` sessions now/later, order vs `traceability-f1`, many-writers before S1–D6 | Process lever; lean revisions+claims; daemon socket now; `Workspace` later; K0 beside/K1 in/K2–K4 after T1–T5; many-writers first | [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md) |
| 14 | Tool surface: (a) Inkling 2 Mini `tools` template check; (b) `request` signal vs review queue; (c) 5-op grain vs narrower verbs | Check read-only first; keep 5-op grain | [../tooling/tool-surface.md](../tooling/tool-surface.md) |
| 15 | T0 layers: (a) may a `quick` PASS unblock T1 if an earlier commit passed `release`?; (b) release leaf repeat count (1 vs 2) | (a) No (same build only); (b) TBD | [../proving/block-proving-grounds.md](../proving/block-proving-grounds.md) |
| 16 | Remote portal access & scheduling controls (**stop** before exposing data beyond LAN or installing Tailscale/ngrok): allowed fields, audience allowlist, scheduling UI | LAN bind approved (`--lan` / `--host`, loopback default); public/remote Tailscale/ngrok summary viewer & scheduling UI still gated | [../architecture/portal-work-overview.md](../architecture/portal-work-overview.md), [../sessions/portal-access.md](../sessions/portal-access.md) |

## 5. Standing Rules

This list is complete and binding. Everything needed to work here stays in this repository; add new owner rules here in the same change.

- **Work to [project.md](project.md)** *(owner, 2026-12-01)*: update it in the same change if direction changes.
- **No legacy** *(owner, 2026-12-02)*: remove dead code, compatibility shims, and retired docs (git + [../archive.md](../archive.md) keep them). Keep single-file and multi-file canvas views closely aligned.
- **Strong foundational increments** *(owner, 2026-12-14)*: plan work as a few solid, whole increments, not long chains of small ones; where a class or module clearly needs rework, rewrite it clean-room.
- **Leave it better than you found it** *(owner, 2026-12-03, boy-scout rule)*: fix stale statements, wrong statuses, obsolete paths, or concrete cleanup/dedup opportunities met in passing, or log the owning backlog item/brief.
- **Automate with best judgement** *(owner, 2026-12-02)*: take the recommended option and mark it provisional instead of blocking on questions (in the squad's own design, settle clarifications the same way with justification recorded), except for **Stop and ask** items below.
- **Strong model for plans/reviews** *(owner, 2026-12-02)*: a new decision or out-of-plan design is planned or reviewed by an Opus-class agent before treating it as settled (standing permission).
- **Stop and ask:** final project name; enabling any frontier tier; changes to `Sub0Pipeline` or `Sub0Pub`; downloads; installing software; credentials.
- **Nothing leaves the machine:** local models only (`frontier off`); no uploading code or data. Hosted-bridge runs require an explicit owner request for that run; once approved for a session, starting `validation/antigravity_sandbox/qwen_bridge.py` outside the sandbox is permitted (owner, 2026-12-18). This repo is public: never name or link private repositories (checked by `.githooks/pre-push`).
- **Style:** C++23, `camelCase`, Doxygen on every interface, `#pragma once`, `[[nodiscard]]`, `-Wall -Wextra -Werror` clean; `std::format`/`std::print` (not `printf`) and `contains`/`starts_with`/`ends_with` ([decisions.md](decisions.md)). New capabilities off by default. Documentation spelling is en-GB (`artefact`, `catalogue`, `licence`); identifiers, quoted external text and model-facing fixture specs keep their own spelling.
- **Dynamic, structural guards — no arbitrary fixed limits** *(owner, 2026-12-18)*: guards, caps, and thresholds must be structural, ratio-based, or progress/stagnation-driven (catching churn, repeated failures, or actual structural violations) rather than arbitrary fixed line/count limits that constrain larger projects, miss small-task violations, or incentivise single-line compression. High ceilings exist only as runaway failsafes.
- **Self-mending & experiments:** every manual fix gets a detector, mend, and regression fixture ([../proving/interventions.md](../proving/interventions.md)). Prompt experiments review rendered system messages and make ≥3 distinct paired iterations ([../proving/experiments.md](../proving/experiments.md)).
- **Report faithfully:** report failing tests with output; state what was not verified.
- **Dependencies & Sub0Canvas** *(owner, 2026-12-01)*: Sub0 libraries and `Version.cmake` follow default branches during dev (tags pinned at release). Keep `CPM_Sub0Canvas_SOURCE` set to the local sibling checkout (do not clear it with other `CPM_*` vars unless testing a fresh-`main` build); make canvas fixes there first, record the Sub0Canvas revision with any measurement, push `Sub0Canvas` before pushing dependent Squad changes, then check CI. (Prose/URLs/CPM: `Sub0Canvas`; code identifiers: `sub0canvas::` / `sub0canvas/`.)
- **Git, commits, pushes, tags** *(push/merge 2026-12-01; version tags 2026-11-30)*: commit as you go to `main` (fetch, rebase, build, test first) as the owner's GitHub identity already set in the clone, with a `Co-Authored-By` trailer. Pushing and merging **done, verified** work is permitted without asking—say what went where (never force-push or skip hooks; never commit while a push is running; in shared checkouts commit only your own files and use a worktree instead of stashing/switching; when the owner says "all work", include other agents' uncommitted files). Version tags have standing permission once release checks pass (never move a pushed tag).
- **Clean up as you go** *(owner, 2026-11-17)*: after verifying work really is merged or superseded, delete its local & remote branches, worktrees, stale `out/` run dirs, and integrated one-off notes. ("Never throw work away" protects unique, unmerged work only.)
- **CI discipline:** verify locally, check only the smoke CI run after routine pushes; reserve `ci-full` for releases, milestones, or batched platform-only checks.
- **Git is the record of work done** *(owner, 2026-12-02)*: status pages, backlog, and briefs hold only what is current and open—delete entries when work lands.
- **Follow-up briefs:** write separate-session work as a brief in [../sessions/README.md](../sessions/README.md), link from [backlog.md](backlog.md), close with `## Outcome`, move open points to backlog, then delete the brief. Briefs may contain the detail required for implementation, with sections and links for navigation.
- **Shared engine (port 8092)** *(owner, 2026-12-02)*: shared across sessions. Main session may start it when needed after checking none is running; never stop, restart, or retune a running server, and never start a second on port 8092. Use it for small sandbox tests; long validation runs wait until the backlog is nearly done; coordinate T0 runs with the session running them.

## 6. Host Safety

- Builds and tests run under the machine lease, which lets several share the host and gives timing runs the host alone (owner, 2026-12-23): `python3 ../Sub0Perf/tools/perf/bench_check.py lease run -- <command>` (at most 3 at once, 8 jobs each, 2 GiB free to start; a wait names its holder and ends in status 75, meaning retry). `scripts/verify.sh` does this itself. Add `--exclusive` only for timing; never wrap `git push`. Never build while a real local model run needs the host (35B needs ~23 GB of 30 GB).
- Run process-spawning tests/commands under `ulimit -u $(( $(ps -u $USER -L --no-headers | wc -l) + 400 ))` and a timeout. Never re-execute `/proc/self/exe` (row 32: fork bomb); pass and verify binary paths.
- Delegated agents never start, stop, or restart an engine, daemon, portal, or service that is **not their own test's**, and never run real-model runs (the main session's one exception is starting the local engine per §5).
- Never edit source files while the compiler is reading them (`SIGBUS`).
- Write files containing `${...}` with the file tool, not shell heredocs.
