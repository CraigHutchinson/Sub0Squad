# Process Design (As Built)

How workflows are defined as data, driven by predicates, self-mended, clarified, and launched via `wizard`. Historical Rev 2/Slice 1 design drafts are in [../archive.md](../archive.md); future unified workflow phases are in [../sessions/unified-workflow.md](../sessions/unified-workflow.md).

## 1. Processes & Stages as Data

A workflow is a `LoopProcess` (`process-2`: [loop-core.md](loop-core.md) section 5.1; `name`, `version`, `description`, `root[]`, `delegate`, `author`, `critique`, `decide`, `budget`, `stop`, `acceptance`, `wallSeconds`, `resume`, `child`) loaded from `registry/processes/*@2.json` or `$SUB0SQUAD_HOME/state/processes/`. The full process definition is copied into `workflowSubmitted` so running workflows are immutable. A `process-1` file is refused: "process-1 is retired: write process-2".

- **Root steps** run one job each from the closed stage-tool registry (`mock-designer`, `llm-designer`, `mock-planner`, `llm-planner`, `kit:integrate`, `qa`, `plan-lint`, `plan-questions`) with `${task}`, `${sandbox}`, `${workflow}`, `${engine}`, `${request}`, `${maxTokens}` placeholders; a step's `stage` is `frame`, `shape` or `integrate`. The `delegate` block builds the plan's nodes (executors, the move list, wall-time budgets); every node runs the six stages under the one engine, `advanceLoop`.
- **Built-in processes:** `standard` (plan, build, integrate), `adaptive` (adds `repair-near-pass`, scoped `adaptive-repair` review with `reviseTests` diagnosis handback, and `accept-near-pass` with recorded gaps), `full-polish` (unified `design` with `--frame --design-polish`, `plan` with `--per-module --plan-review --plan-review-strictness strict --plan-polish-rounds 2`, `adaptive` build with independent per-node critique, `integrate`, and post-integration `qa` review), `sections` (forked sections, no module division), `reviewed` (adds `review` QA step), `planned` (bare-request `llm-planner`), `clarified` (adds `clarify` step), `designed` (design first), `iterative` (independent review, acceptance statements, termination rules). Every one sets `resume.lostJob: rerun`.
- **Stage & node checkpointing:** `--stop-after <stage|node>` pauses cleanly (`paused`) once a stage reaches `done` or a node is `accepted`; `--start-from <stage>` skips earlier stages (reusing existing sandbox artefacts such as `design.md` or `plan.json`); `project pause ID`, `project resume ID [--stop-after ...]`, and `project retry ID [NODE...] [--no-downstream]` let operators and agents isolate and iterate on failing stages/nodes in-place without re-running already-accepted work, reserving full end-to-end sweeps for final verification once wrinkles are cleared.
- **CLI:** `sub0squad process list|show|add|check|tools|mends` (`--from`, `--set PATH=VALUE`, `--without STEP`, `--file`); `process show standard` lists every `--set` path.
- **Action goldens:** set `SUB0SQUAD_WRITE_GOLDENS=1` when running `test_workflow` to regenerate `tests/data/actions/<scenario>.ndjson`.

## 2. Predicate Language (`predicate.hpp`)

A step's `when` / `done` conditions use a small pure predicate language evaluated on every `advance()` pass:
- Vocabulary: `always`, `plan.present`, `brief.present`, `stage.NAME.done|active|failed`, `nodes.all|any|count(STATE)`, `job(STEP).succeeded|failed|active|tries`, `requests.openBlocking`, boolean `!`, `&&`, `||`.
- Invariants: stages may reference only earlier stages (acyclic); `all()` over an empty set is `false`; stage status is derived every pass (`derive()`, `stageStatuses()` reports `waitingOn = Predicate::firstFalse`).

## 3. Self-Mending, Diagnostics & Gate Exit Codes

- **Mends (`registry/mends.json`, schema `mends-1`):** closed action set (`add-section`, `silence-unused`). Built-in mends: `undefined-contract-symbol`, `helper-never-defined`, `unused-entity`, `undefined-declared-member`. `contract.hpp` treats scaffold stubs as the contract. Workflows install custom tables via `project submit --mends FILE` (process files may only *disable* mends).
- **Diagnostics (`registry/diagnostics.json`, schema `diagnostics-1`):** known compiler-diagnostic hints (currently `iterator-for-const-iterator-ref` for GCC, edit `const-iterators`).
- **Fork resilience:** keeps best passing state across rounds; thrash detection + one `think` turn (`author.thrashControl`, `author.memberSections` and the `think-if-stuck` move are ON by default with off-switches); `pass-N/failure.json` records `lastFailure`.
- **Gate & agent exit codes:**

| Exit | Meaning | Engine response |
|---|---|---|
| `1` | Normal gate failure | Repair / ladder |
| `3` | Near pass | Keep best state, targeted repair |
| `4` | Agent oversize (agent exit) | Escalate / split |
| `5` | Tests suspect (files changed, identical failures) | Route to `reviseTests` first; if the identical failure persists after test revision, skip `divide` (the coordinator still runs the original tests) and move to `rearchitect` / escalation |
| `6` | Interface gap | Escalate / contract check |
| `7` | Stuck near pass (unchanged files) | `think` turn first |
| `8` | Unaccepted fork section | Section retry / mend |

## 4. Clarify Stage (`clarified@1`)

- Runs `plan-questions` → writes `questions.json` (`clarify-1`) → raises blocking clarification request → `settleBrief` → `workflowBriefed` (`brief-1`).
- Currently asks only `platform` and `executor` when unspecified. Answers are remembered in `<state>/project-answers.json` (`sub0squad project answers [--forget]`).

## 5. Wizard (`sub0squad wizard`)

Interactive onboarding over `doctorChecks()` (`src/wizard.cpp`; supports `--yes` and `--script` for tests). Safety bounds: never starts services without consent, never downloads/installs software, frontier stays `off`, non-loopback endpoints require confirmation, model advice is never executed. Deliberately outside the workflow engine because it runs before any daemon/state exists.

## 6. Known As-Built Limits

- Plan-less processes through the daemon are untested; `silence-unused` is C/C++ only; per-workflow mend matching and portal mend badges are untested e2e; wrong-value test failures have no automatic owner.
- Wizard lacks engine/model fetch (owner decision #3), plan preview/edit, blueprint picker, and auto-opening the browser.
- Open owner decisions (#3, #5–#8): [../core/status.md](../core/status.md#4-open-owner-decisions).
