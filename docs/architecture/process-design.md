# Process Design (As Built)

How workflows are defined as data, driven by predicates, self-mended, clarified, and launched via `wizard`. Historical Rev 2/Slice 1 design drafts are in [../archive.md](../archive.md); future unified workflow phases are in [../sessions/unified-workflow.md](../sessions/unified-workflow.md).

## 1. Processes & Stages as Data

A workflow is a `Process` (`name`, `version`, `description`, `stages[]`) loaded from `registry/processes/` or `$SUB0SQUAD_HOME/state/processes/`. The full process definition is copied into `workflowSubmitted` so running workflows are immutable.

- **Two stage kinds:**
  - `job`: runs one tool from the closed stage-tool registry (`mock-designer`, `llm-designer`, `mock-planner`, `llm-planner`, `harness:integrate`, `qa`, `plan-lint`, `plan-questions`) with `${task}`, `${sandbox}`, `${workflow}`, `${engine}`, `${request}`, `${maxTokens}` placeholders. Stage `tier` cannot enable frontier.
  - `items`: executes the plan's work items (executors, escalation ladder rungs, wall-time budgets).
- **Built-in processes:** `standard` (plan, build, integrate), `sections` (forked sections, no module division), `reviewed` (adds `review` QA stage), `planned` (bare-request `llm-planner`), `clarified` (adds `clarify` stage).
- **CLI:** `sub0squad process list|show|add|check|tools|mends` (`--from`, `--set`, `--without`, `--file`).
- **Action goldens:** set `SUB0SQUAD_WRITE_GOLDENS=1` when running `test_workflow` to regenerate `tests/data/actions/<scenario>.ndjson`.

## 2. Predicate Language (`predicate.hpp`)

Stage `startWhen` / `doneWhen` conditions use a small pure predicate language evaluated on every `advance()` pass:
- Vocabulary: `always`, `plan.present`, `brief.present`, `stage.NAME.done|active|failed`, `items.all|any|count(STATE)`, `job(STEP).succeeded|failed|active|tries`, `requests.openBlocking`, boolean `!`, `&&`, `||`.
- Invariants: stages may reference only earlier stages (acyclic); `all()` over an empty set is `false`; stage status is derived every pass (`derive()`, `stageStatuses()` reports `waitingOn = Predicate::firstFalse`).

## 3. Self-Mending, Diagnostics & Gate Exit Codes

- **Mends (`registry/mends.json`, schema `mends-1`):** closed action set (`add-section`, `silence-unused`). Built-in mends: `undefined-contract-symbol`, `helper-never-defined`, `unused-entity`, `undefined-declared-member`. `contract.hpp` treats scaffold stubs as the contract. Workflows install custom tables via `project submit --mends FILE` (process files may only *disable* mends).
- **Diagnostics (`registry/diagnostics.json`, schema `diagnostics-1`):** known compiler-diagnostic hints (currently `iterator-for-const-iterator-ref` for GCC, edit `const-iterators`).
- **Fork resilience:** keeps best passing state across rounds; thrash detection + one `think` turn (`leaf.thrashControl`, `leaf.memberSections`, `leaf.allow.thinkFirst` are ON by default with off-switches); `attempt-N/failure.json` records `lastFailure`.
- **Gate & agent exit codes:**

| Exit | Meaning | Engine response |
|---|---|---|
| `1` | Normal gate failure | Repair / ladder |
| `3` | Near pass | Keep best state, targeted repair |
| `4` | Agent oversize (agent exit) | Escalate / split |
| `5` | Tests suspect (files changed, identical failures) | Route to test dispute |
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
