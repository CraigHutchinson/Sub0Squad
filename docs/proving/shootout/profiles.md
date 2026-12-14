# Prompt profiles and server options

A row's `profile` says what the worker was told about the tools; `server_options` says how the Canvas server was configured. Both are part of a cell, because
either changes what a worker does and what it costs. The profile text lives in `validation/antigravity_sandbox/canvas_prompts.py` (one builder per host); the
shared assignment sentence is identical across profiles and arms, so profiles differ only in the tool clause.

## Profiles

| Profile | Class | What the worker is told | Why it exists |
|---|---|---|---|
| `neutral-control` | control | "Use ordinary file reading and editing tools." (Codex and Antigravity: the host's own tools by name.) | The Control. Same assignment, no Canvas. |
| `neutral` | neutral | Use the `canvas_*` tools, given the workspace root and its actor name. Nothing about which tool to call first. | The headline: what an agent does with Canvas and no coaching. Costs include exploration (`info`, extra `zoom` calls). |
| `targeted` | tuned | Names the exact first call, `canvas_fold` of the design file and the target file, opened on the target with `isolated`, then `canvas_edit_section` with `returnFold` off. Workspace root passed explicitly. | Removes exploration: the ceiling for a prompt that knows the tools. |
| `targeted-text` | tuned | `targeted`, with the workspace configured on the server (no `workspaceRoot` in calls) and the compact text response mode below. | `targeted` plus the smallest tool traffic; what a well-configured integration would ship. |
| `compact` | iteration | Codex only: discover the Canvas tools by name, read the design heading and code section (declarative batch reads), echo only `result.content`. | An early Codex iteration on prompt wording; history only. |
| `prefold` | prefold | The coordinator folds once and puts the spec and stub into every worker's prompt; the worker only calls `canvas_edit_section`. | Measures the ceiling when read cost is paid once by someone else; the coordinator's tokens are a side channel noted on the row. |

Classes decide where a row appears: `control`, `neutral`, `tuned` and `prefold` in version overviews, `iteration` in history only.

### Samples

The assignment sentence, then the clause. Control (`report-pipeline`, worker `normalize`):

> You are one of three concurrent workers on a three-stage report pipeline. In workspace `<sandbox>`, implement only normalize_records in part_normalize.py according to spec.md, preserving all other code. Other workers are editing the other two stages. Do not modify their files, test_pipeline.py or spec.md. Do not run tests while the other workers are active. Work yourself without delegation. Do not inspect the reference harness or the other arm. **Use ordinary file reading and editing tools.**

`neutral` replaces the last sentence with:

> **Use `mcp__sub0canvas__canvas_*` tools with workspaceRoot=`<sandbox>` and actor=normalize.**

`targeted-text` drops the workspace from the assignment and ends with:

> **Read via `mcp__sub0canvas__canvas_fold` ({"files": ["spec.md", "part_normalize.py"], "open": ["*#normalize_records"], "level": "context", "isolated": true, "actor": "normalize"}), then edit via `mcp__sub0canvas__canvas_edit_section` ({"file": "part_normalize.py", "target": "normalize_records", "actor": "normalize", "returnFold": false}).**

Complete prompts of every run are retained as `logs/<run>/<arm>/<worker>/prompt.txt`.

## Server options

| Option | Values | Effect |
|---|---|---|
| `compact` | `0` (off), `1`, `text` | Environment `SUB0CANVAS_MCP_COMPACT_RESPONSES`. `1` removes the rendered text duplicated inside `structuredContent`; `text` removes `structuredContent` entirely, leaving only the text the model reads. Smaller tool results, same information for a text client. |
| `workspace` | `server` or per-call | `server`: `SUB0CANVAS_WORKSPACE` fixes the root, so calls omit `workspaceRoot`. Shorter calls and schema use; the worker cannot name another root. |
| `isolated` | per call | A fold that shows only the opened section and its enclosing header, not the whole file. The main lever on result size. |
| `returnFold` | per call | `false`: an edit returns a receipt, not a re-fold of the file. |

The Claude Code runner maps `neutral` to `compact=0` and `targeted-text` to `compact=text;workspace=server`; the `isolated` and `returnFold` settings come from the profile text.
A change to a default in the server is a new Sub0Canvas revision, and so a new cell, not a silent re-run of an old one.

## Reading a result by profile

`neutral` answers "does Canvas help an unprompted agent"; `targeted-text` answers "what is the best a prompt and configuration can do". The gap between them is the
cost of discovery. A tuned profile that wins while `neutral` loses is a finding about prompting and server defaults, not about folding.
