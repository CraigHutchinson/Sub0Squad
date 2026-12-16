# Plan needed for workflow {{workflowId}}

You are asked to act as the **architect** (a frontier model or a person). Triage found no blueprint for this task, so the squad needs a plan.
Answer with ONE file in `plan-4` JSON and supply it with `sub0squad project plan {{workflowId}} --file plan.json`.

## Task

{{task}}

## Triage

```json
{{triage}}
```

## What the squad can do

- The workers are small local models, and each sees only its own work card. The work is test-first: a tester item (it writes only under tests/ and has no dependencies), then the developer item that depends on it and `include`s its test file.
{{kitIndex}}
Explore the same snapshot with `sub0squad kit list --workflow-dir <workflow-dir> --query TEXT` (optionally filter with `--task`, `--theme`, `--target`, `--runner`). Read the chosen kit with `sub0squad kit show ID --workflow-dir <workflow-dir>` before writing the plan. Use the directory containing this handoff as `<workflow-dir>`.

- Gates are declarative: a test file ends in its kit's test suffix, and the tests of a node that writes only tests are judged by what each says it does. A plan never contains commands.

## plan-4 syntax

Angle brackets are placeholders; one tester item and one developer item per deliverable.

```json
{"schema":"plan-4","task":"<the task>","kit":"<kit id>","project":"<short-name>","reasons":["<why this split>"],"limitations":[],
 "scaffold":[{"path":"<a file the kit's plan must supply>","content":"<its text: a header, or a stub that returns a neutral value and never throws>"}],
 "items":[
{{> common/plan-item-form}}
 ]}
```

## Rules the daemon enforces

{{> common/plan-item-rules}}
- Ids are unique; dependencies exist and are acyclic; files are relative, with no `..`.
- "scaffold" holds what the chosen kit says its plan must supply (`kit show` lists it): the project's headers and a stub of every file a developer item writes. A plan without a scaffold is given the kit's default stubs, which belong to another project.
- The gate of a node that writes only tests requires its tests to do what their stated intent says, so tests must really exercise the contract.

