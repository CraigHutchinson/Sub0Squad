# Iterating on harness faults

A short loop for the cheapest faults: the calls that fail, repeat or lead nowhere. It changes the harness or Sub0Canvas,
never a recorded result.

## The loop

All scripts are in [validation/antigravity_sandbox](../../../validation/antigravity_sandbox) and need
`SUB0CANVAS_EXE` and `SUB0CANVAS_MCP` set.

1. **Rank.** `shootout_triage.py` reads the private journals and prints failed calls by kind, sessions of 8 calls or
   more, and each model's calls and failures against its own Control.
2. **Pick** the fault with the most calls behind it, and replay one refused call offline to read what the worker was told.
3. **Fix and test.** Every fix adds a test. A fault in the server's own behaviour belongs in Sub0Canvas.
4. **Rehearse** with no model calls: `iterate_064.py --series qwen-iterN`.
5. **Run** the Canvas arms: add `--live-day UTCDATE`, and `--cells` to limit them. Each is compared with the first pass's
   Control, recorded as class `iteration` and kept out of the overview. Spend is capped by the
   [shared bucket](../qwen-smoke.md#spend-cap).
6. **Judge** by passes first, then calls and failed calls per worker, then input tokens. Read the largest cell before a
   total: one loop can outweigh the other fifteen. One run per cell shows a direction, not a rate.

## Measured

Qwen4 35B, 16 cells of release 0.6.4, Canvas arms. The Control column of the first pass applies to all three.

| Run | Passed | Calls per worker | Failed per worker | Input tokens | Largest cell |
|---|---|---|---|---|---|
| Control | 13 | 3.2 | 0.12 | 378,678 | |
| First pass | 11 | 5.4 | 0.60 | 349,041 | 63,766 |
| Iteration 1 | 12 | 5.5 | 0.82 | 464,609 | 146,072 |
| Iteration 2 | 14 | 4.2 | 0.30 | 338,426 | 80,007 |

* **Iteration 1** passed the server's error text to the worker, listed the fold levels in the tool schema, accepted the
  `#name` target forms and stopped a repeated identical call. It raised input tokens: one worker had a module-level
  import refused 20 times with a generic message, and its arguments changed each time, so no breaker fired.
* **Iteration 2** says which rule a refused edit broke and ends a worker after six refused calls in a row.

## Next candidates

| Where | Fault | Idea |
|---|---|---|
| Sub0Canvas | A Markdown target that matches nothing does not say what would match | List the headings, as Python symbol misses already do |
| Sub0Canvas | A search hit gives the line only | Add the target that opens its section |
| Sub0Canvas | `open: ["*"]` is refused | Say in the refusal what to send instead |
| Adapter | `isolated` without `files` and `open` | State the pairing in the tool schema |
| Fixture | Both cart pricing Canvas arms fail in every run | Read their transcripts before changing anything |
| Measurement | One run per cell | Repeat the cells whose result flips |
