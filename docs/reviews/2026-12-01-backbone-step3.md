# Architecture review: the backbone work of 2026-12-01 (Sub0Squad @ the commit that adds this file, Sub0Canvas @ 6ae9084)

Scope: the canvas loop's store option, the daemon's orchestration layer, the shared `FileEventLog`, `run coverage`, `preflight`, the compact `project status`.
Method: a single reviewer reading the code and the decision records (no fan-out; the diff is small). Read-only except the two safe fixes in section 3.

## 1. Verdict

The direction holds: every new piece writes or reads Sub0Canvas items through one `Store`, and the journal stays the truth for job state. Three things are not yet
one solution: the canvas-events-1 header has three writers, the work graph has two sources (the status JSON and the new layer), and the model-call count that `run
coverage` reports is found by file name, not by a record. None blocks the next step; all three are cheaper to settle before a second consumer reads the layer.

## 2. Canonical decisions

| # | Topic | Decision | Owner |
|---|---|---|---|
| D1 | canvas-events-1 header | One writer in the library (`header(document, producer)` beside `eventJson`); Squad's `FileEventLog::header` and the mock squad's copy become calls to it. Until then the Squad copy escapes its inputs | Sub0Canvas |
| D2 | The work graph | The `orchestration` layer is a projection of `itemStatuses`, never read back to decide. The portal and viewer switch to it only when a test proves the two agree on a recorded workflow; until then the status JSON stays the portal's source | Squad |
| D3 | What a "model call" is | Today a `reply-N.txt` or `planner/turn-N*.txt`. When the engine client records one bench item per call (12.3) the count comes from those and the file scan is deleted, not kept as a cross-check | Squad |
| D4 | Files written on a poll | Anything a status poll writes is written only when its text changed (a viewer follows these files) | Squad |
| D5 | Status scraping | `idsInState` and `workflowTerminal` find ids by text search over the reply; they move to the JSON reader the printers use when a third caller appears | Squad |

## 3. Correctness defects (fixed in this commit)

| Defect | Fix |
|---|---|
| The orchestration file was truncated and rewritten on every status poll, so a viewer following it would see it empty between polls | Built in memory, compared with the file, written only when different; `test_workflow` pins it (D4) |
| The header interpolated the document name unescaped, so a quote or backslash in a workflow id would make the first line invalid JSON | Escaped in `FileEventLog::header` |

## 4. Redundancy

* Three canvas-events-1 header writers become one in the library (D1): done for the file log and Squad; the mock squad uses it too.
* Two readers of the work graph (status JSON, layer) become one (D2), after the agreement test.

## 5. Ordered plan

| Wave | Work | Repo |
|---|---|---|
| 1 | Library `eventsHeader(document, producers)`; the three writers call it | Sub0Canvas, then Squad |
| 2 | The agreement test (layer against status JSON on a recorded workflow), then the portal reads the layer | Squad |
| 3 | The engine client records a bench item per call; `run coverage` reads them (D3) | Squad |

## 6. Owner decisions

None open: each point above is settled by the existing backbone plan or by the evidence.

## 7. Progress

| Wave | State |
|---|---|
| Section 3 fixes | done |
| 1 | done for the library, the file log and Squad (`eventsHeaderLine`, Sub0Canvas 9d9bbd0, pin moved); the mock squad uses it too |
| 2 | half: `readOrchestrationLayer` (the consumer half, through a Store) and its agreement check in `test_workflow` are done; the portal serves the layer at `/api/orchestration` (2026-12-02); the page reads it too (2026-12-02): a node's panel shows its orchestration entry when the layer is present, pinned in `portal_page_test.js`. The graph keeps drawing from the status record: D2's switch is for a viewer that follows the layer FILE without the daemon (the Sub0Canvas front door), and the portal reads the same poll that writes the file, so switching its graph would add nothing and lose the titles and files the layer does not carry |
| D5 | done 2026-12-02: `idsInState` and `workflowTerminal` read the reply as JSON through one `statusEntries` reader (five callers had made the third-caller trigger true); covered by the suites that drive `down`, `preflight` and `project wait` |
| 3 | half (2026-12-02): the session agent, the canvas agent, the fork (every section's call) and the planner write one `calls.ndjson` record per engine call (`call-1`, one `recordCall`), and `run coverage` counts the records where an attempt has them, naming any reply file beyond them as a call with no record (`test_coverage`, `test_agent`); attempts without records still count by reply file. Saved runs from before the records are still counted by reply file, so that scan stays for them |
