# Traceability for F1: what a run keeps, what it loses, and the layout

Status: audit and design, 2026-12-02; built so far: the first section below. Owner (2026-12-02): for development every step and model capture is needed, to trace issues,
replay behaviour and mine scripts for patterns; **capture is on by default**; iterate a concise storage and cleanup layout now; the canvas, as the backbone,
captures all of it and has a lifetime concept so an area, task or project's logs and layers can be cleaned up.

Evidence: the state directory of a small real run (one tester item, one forked developer item, build `72d8d4a`) and the source at `a199d9c`. The audit
covers that path (planner, canvas agent, fork, gate, daemon). Ladder rescue paths, the architect, the overseer and requests were not exercised.

## Built (2026-12-02)
* **T0:** `SUB0SQUAD_STORE` reaches jobs.
* **T1, T3, T9 and the missing call sites:** every engine request made by a job appends one `model-call-1` line to `jobs/<id>/run-<n>/model-calls.ndjson`: the
  request body as sent, the reply, reasoning, tokens and timings or the error, and UTC start and end. On unless `SUB0SQUAD_CAPTURE=0`.
* **T2:** a request with no profile seed gets a drawn one. **T4:** fork records carry their label (section and try).
* **T8, in part:** `run-info.json` lists the `SUB0SQUAD_*` switches. The engine server's identity and defaults are not recorded.
* **Not yet:** blobs (each record repeats its whole request, so size grows with turns), the wizard's call (not a job), raw stream (T10), T5 to T7, the layout
  below and any cleanup.

## What is kept today
Per attempt: `conversation*.md` (messages sent, reply, returned reasoning), `calls.ndjson` (turn, engine, finish, tokens), `canvas.json` and every file
revision, `gate.txt`, `fork.json`, workspaces. Per job: `spec.json` (argv, engine profile string), events, stdout, stderr, exit. Per run: journal, ledger,
`run-info.json` (build), the `orchestration` layer (only with `SUB0SQUAD_STORE=1`).

## Gaps, in priority order

| # | Gap | Effect | Fix |
|---|---|---|---|
| T1 | The exact request is not saved. Conversations are appended from an index and then trimmed, and `max_tokens`, `min_p`, penalties, template switches and slot per call are not written | no replay; a script must parse markdown | one record per call holding the request body as sent |
| T2 | No seed is sent when the profile has none (`seed -1`) | a reply cannot be reproduced | choose and record a seed for every request |
| T3 | A call that fails (HTTP error, timeout, connection) writes no call record | the faults most worth tracing are only in logs | record the call with its error and any partial text |
| T4 | A fork call record has no section, only a counter | calls cannot be joined to sections | subject, section and purpose on every record |
| T0 | **The store switch never reaches the workers**: `src/shim.cpp` rebuilds each job's environment from a list without `SUB0SQUAD_STORE` (the counter run's `agent.json` says `"store":false` while the daemon wrote its layer) | turning the store on does nothing in a job | pass it through; first of all |
| T5 | The per-attempt event log is written by the canvas agent only, and the store is off by default | F1 cannot follow a forked worker | every executor writes it; on by default |
| T6 | Gate and tool commands are not recorded; a pass keeps one line, failures are cut to a few hundred characters | a wrong pass cannot be examined | command, exit, duration and full output per tool run |
| T7 | Candidate trees checked before commit are deleted, and refused edits survive only as text in a conversation | rejected work is not queryable | a refused event referencing the call and the reason |
| T8 | Run environment is not recorded: about twenty `SUB0SQUAD_*` switches, engine server identity and its defaults | two runs cannot be compared | a run manifest written at start |
| T9 | Times are `HH:MM:SS` in conversations; call records have no time or duration | no timeline, no date across midnight | UTC milliseconds, start and end |
| T10 | Raw response and stream timing are dropped | latency and stream faults cannot be studied | keep the final response fields; raw stream behind a switch |

T0 to T5 come first: they are what F1 follows and what replay needs.

## Layout (proposed)

```
runs/<wf>/
  run.json                 manifest (T8)
  events.ndjson            workflow level: decisions, requests, commands, gate verdicts
  items/<item>/a<N>/
    events.ndjson          canvas-events-1: calls, tool runs, revisions, refusals
    scratch/               ws, out, candidates: deletable at any time
  blobs/<hh>/<hash>        request, reply, reasoning, tool output: stored once
```

* An event names its bodies by content hash, so the shared prompt text of many calls is stored once.
* `conversation.md` and `report.md` become views generated from events and blobs, not a second record.
* Forward only: the old files go when their readers do (the `run coverage` reply-file scan first).
* Three classes: **record** (events, blobs), **artefact** (accepted, project), **scratch**. Cleanup takes a class and a scope, and shows what it would remove first.

## Lifetime
The canvas side is Sub0Canvas `docs/sessions/capture-and-lifetime.md`. The squad's part: choose the scope (project, run, item, attempt) and class when it
writes, and decide when a scope closes. Nothing is removed by default.

## Privacy
Captures hold prompts, code and replies. They stay on this machine. A remote transcript (Sub0Canvas backlog item 22) filters what it shows.

## Replay
Replay means feeding recorded replies back through the harness (deterministic, the main use), which needs T1, T3, T4 and the manifest. Asking the engine again
is a separate experiment and is not guaranteed to match, even with a seed.

## Corrections and further gaps (Opus review, 2026-12-02)
* Some calls write **no record at all**: the architect, the planner's prose step, the plan-first call and the wizard. The fork numbers calls as they finish, not as sent.
  So the one record is written inside `chatCompleteMessages` (section, purpose, start, end, seed, error), which covers T1 to T4 and T9.
* The proposed workflow-level `events.ndjson` would copy the **journal**, which already holds ladder decisions, requests and amendments. Keep the journal as that
  record, point to its entries, and give `jobs/<id>/run-<n>` and the ledger a place in the layout.
* The `orchestration` layer is a rewritten snapshot (lamport restarts, no time, written when polled). It must become append-only with a writer id per process.
* Also lost: `card-override.json` and `dispute.txt` (overwritten), `accepted/` (replaced in place), HTTP error bodies past 300 characters, each job's real
  environment (`spec.json` lists one variable), the portal's engine samples (memory only). The integrator and `qa.txt` were not audited.
* **Order:** T0 and a run manifest; the single call record; the lifetime rules, then CL1 and CL2; every executor writes the attempt log; tool, gate and refusal capture.
