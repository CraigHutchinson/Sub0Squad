# Plan needed for workflow {{workflowId}}

You are asked to act as the **architect** (a frontier model or a person). Triage found no blueprint for this task, so the squad needs a plan.
Answer with ONE file in `plan-4` JSON and supply it with `sub0squad project plan {{workflowId}} --file plan.json`.
Plan every part of the task, or declare what cannot be built or verified under `limitations` (below). Never shrink, simplify or drop a requirement to fit.

## Task

{{task}}

## Triage

```json
{{triage}}
```

## What the squad can do

- The workers are small local models, and each sees only its own work card. The work is test-first: a tester item (it writes only under tests/ and has no dependencies), then the developer item that depends on it and names its test file in `card.include` and `gate.tests`.
- Gates are declarative: a test file ends in its kit's test suffix, and a tester item's tests are judged by what each says it does. A plan never contains commands.

{{kitIndex}}

Explore the same snapshot (use the directory containing this handoff as `<workflow-dir>`):
`sub0squad kit list --workflow-dir <workflow-dir> --query TEXT`
Optionally filter with `--task`, `--theme`, `--target` or `--runner`. Read the chosen kit before writing the plan:
`sub0squad kit show ID --workflow-dir <workflow-dir>`

## plan-4 syntax

Angle brackets are placeholders; one tester item and one developer item per deliverable.
The scaffold goes **inside** the JSON, as the `scaffold` array below — there are no separate file blocks, and each `content` is a JSON string.

```json
{"schema":"plan-4","task":"<the task>","kit":"<kit id>","project":"<short-name>","reasons":["<why this split>"],"limitations":[],
 "scaffold":[{"path":"<a file the kit's plan must supply>","content":"<its text: a header, or a stub that returns a neutral value and never throws>"}],
 "items":[
{{> common/plan-item-form}}
 ]}
```

### Limitations (`limitations`)

Before splitting the work, check every part of the task against the chosen kit: *can a worker build it, and can an automated check verify it?*
- If yes for everything, leave `"limitations": []`.
- For each gap, add an entry to `"limitations"` and still plan the rest of the task as asked.

Example entry (a timer whose kit cannot verify audio):
{"need":"a chime when the timer ends","missing":"no check can hear sound","proposal":"a kit that records audio output","blocking":false,"kit":"cpp/app@1","wants":""}

Field rules:
- `blocking`: `true` if the part cannot be delivered as asked or nothing can prove it works (holds the run for the owner); `false` if it can be built but only partly verified. How good something looks or feels is never a blocking limit.
- `wants`: name of a kit that provides the missing capability, or `""` if none.
- Never declare a limitation for something the chosen kit already marks as available and testable.

## Rules the plan is held to

{{> common/plan-item-rules}}
- Ids are unique; dependencies exist and are acyclic; files are relative, with no `..`.
- "scaffold" holds what the chosen kit says its plan must supply (`kit show` lists it): the project's headers and a stub of every file a developer item writes. A plan without a scaffold is given the kit's default stubs, which belong to another project.
- The gate of a tester item requires its tests to do what their stated intent says, so tests must really exercise the contract.

## Pre-flight checklist

Before supplying the plan, check:
- [ ] The answer is ONE `plan-4` JSON file, supplied with `sub0squad project plan {{workflowId}} --file plan.json`.
- [ ] `"kit"` is the id of a kit read with `kit show`, and every part of the task is either planned as items or recorded in `limitations`.
- [ ] Every developer item lists its tester item in `deps`, and names the test file in `card.include` and `gate.tests`.
- [ ] Every tester and developer item has at least 3 worked `examples`, the same on the tester item and its developer item, and `gate.minTests` is from 3 to the number of examples.
- [ ] `scaffold` supplies the project's headers and a stub of every file a developer item writes; no reliance on the kit's default stubs.
- [ ] Ids are unique, dependencies exist and are acyclic, and files are relative with no `..`.
