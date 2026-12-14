# Trend across Sub0Canvas versions

Median change in input tokens (including cache) of Canvas against its own Control, per cell and version; `n` valid arms in brackets. A blank means the cell was not run at that version. Cells differ in host, model and prompt profile, so read across a row, never down a column.

| Scenario | Layout | Host / model | Profile | 0.5.0 | 0.6.2 | 0.6.3 |
|---|---|---|---|---:|---:|---:|
| helper-composition | shared | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +36.2% (3) |
| helper-composition | shared | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +7.8% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +4.0% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +15.1% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +95.2% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +193.0% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +58.6% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +71.2% (3) |
| order-ledger | multi-file | antigravity-subagent / gemini-3.5-flash-lite | `multi-action-v6-isolated-062` `isolated=true;returnFold=false` |  | -17.0% (1) |  |
| order-ledger | multi-file | antigravity-subagent / gemini-3.5-flash-lite | `neutral-canvas` | -41.7% (1) |  |  |
| order-ledger | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +30.2% (5) |
| order-ledger | multi-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +10.5% (5) |
| order-ledger | single-file | antigravity-subagent / gemini-3.5-flash-lite | `multi-action-v6-isolated-062` `isolated=true;returnFold=false` |  | -50.7% (1) |  |
| order-ledger | single-file | antigravity-subagent / gemini-3.5-flash-lite | `neutral-canvas` | -50.6% (1) |  |  |
| order-ledger | single-file | antigravity-subagent / gemini-3.5-flash-lite | `prefold-v7-modular` `isolated=true;returnFold=false;compact=text;workspace=server;prefold=coordinator` |  |  | -67.7% (1) |
| order-ledger | single-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +49.0% (5) |
| order-ledger | single-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | -14.0% (5) |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `neutral` `compact=0` |  |  | +102.4% (2) |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `neutral` `compact=1` |  |  | +82.2% (1) |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `targeted` `compact=1` |  |  | -4.3% (2) |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `targeted-text` `compact=text;workspace=server` |  |  | -10.1% (1) |
| report-pipeline | multi-file | antigravity-subagent / gemini-3.5-flash-lite | `R0-initial` | +73.9% (1) |  |  |
| report-pipeline | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +103.0% (5) |
| report-pipeline | multi-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +116.0% (5) |
| report-pipeline | single-file | antigravity-subagent / gemini-3.5-flash-lite | `R0-initial` | +22.1% (1) |  |  |
