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

- A node's work comes from its files: a node that writes only tests (only under tests/) or a node that writes implementation files (never tests).
{{kitIndex}}
Explore the same snapshot with `sub0squad kit list --workflow-dir <workflow-dir> --query TEXT` (optionally filter with `--task`, `--theme`, `--target`, `--runner`). Read the chosen kit with `sub0squad kit show ID --workflow-dir <workflow-dir>` before writing the plan. Use the directory containing this handoff as `<workflow-dir>`.

- Gates are declarative: `{ "tests": [...], "minTests": N }`; a test file ends in its kit's test suffix, and the tests of a node that writes only tests are judged by what each says it does. A plan never contains commands.
- Workers are SMALL local models: keep every item tiny (one to three files), test-first (a tester item with no dependencies, then the developer item that depends on it and `include`s the test file).

## plan-4 syntax

```json
{ "schema": "plan-4", "task": "...", "kit": "<kit id>", "project": "name", "reasons": ["why this split"],
  "items": [ { "id": "short-id", "title": "...", "goal": "one sentence", "files": ["relative/paths"], "deps": ["ids"], "complexity": 1,
    "card": { "context": "1-2 sentences", "contract": "the interface, exact", "acceptance": ["observable checks"], "include": ["files from dependencies to inline"], "notes": [] },
    "gate": { "tests": ["tests/<area><test suffix>"], "minTests": 6 } } ] }
```

## Rules the daemon enforces

- Item ids are `[a-z0-9_-]` and say role and area: `test-NAME` (tester), `dev-NAME` (developer), `int-NAME` (integrator); dependencies exist and are acyclic; editable files are disjoint, relative, no `..`.
- Each work card must be at most about {{cardBudget}} tokens (length/4): that is the context a small model receives. Be exact and brief.
- The gate of a node that writes only tests requires its tests to do what their stated intent says, so tests must really exercise the contract.

