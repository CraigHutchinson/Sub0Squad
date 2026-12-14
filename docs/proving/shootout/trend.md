# Trend across Sub0Canvas versions

Median change in input tokens (including cache) of Canvas against its own Control, per cell and version; `n` valid arms in brackets. A blank means the cell was not run at that version. Cells differ in host, model and prompt profile, so read across a row, never down a column.

| Scenario | Layout | Host / model | Profile | 0.5.0 | 0.6.2 | 0.6.3 | 0.6.4 |
|---|---|---|---|---:|---:|---:|---:|
| cart-pricing-js | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | +27.9% (3) |
| cart-pricing-js | multi-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  |  | +27.7% (3) |
| cart-pricing-js | multi-file | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | +16.1% (1) |
| cart-pricing-js | multi-file | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -18.2% (1) |
| cart-pricing-js | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +176.8% (1) |
| cart-pricing-js | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | +5.9% (1) |
| helper-composition | shared | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +36.2% (3) |  |
| helper-composition | shared | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | -8.3% (3) |
| helper-composition | shared | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +7.8% (3) | -10.5% (3) |
| helper-composition | shared | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | -19.4% (1) |
| helper-composition | shared | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -41.4% (1) |
| helper-composition | shared | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +13.1% (1) |
| helper-composition | shared | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | +2.0% (1) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +4.0% (3) |  |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | -38.4% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +15.1% (3) | -24.0% (3) |
| helper-composition | spread | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | -40.1% (1) |
| helper-composition | spread | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -52.7% (1) |
| helper-composition | spread | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | -16.5% (1) |
| helper-composition | spread | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | -77.7% (1) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +95.2% (3) |  |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | +9.2% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +193.0% (3) | +5.1% (3) |
| helper-composition | spread | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | -20.9% (1) |
| helper-composition | spread | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -37.9% (1) |
| helper-composition | spread | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +6.7% (1) |
| helper-composition | spread | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | -65.7% (1) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +58.6% (3) |  |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | +3.1% (3) |
| helper-composition | spread | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +71.2% (3) | -16.2% (3) |
| helper-composition | spread | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | -9.8% (1) |
| helper-composition | spread | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -44.1% (1) |
| helper-composition | spread | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +69.7% (1) |
| helper-composition | spread | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | -64.8% (1) |
| order-ledger | multi-file | antigravity-subagent / gemini-3.5-flash-lite | `multi-action-v6-isolated-062` `isolated=true;returnFold=false` |  | -17.0% (1) |  |  |
| order-ledger | multi-file | antigravity-subagent / gemini-3.5-flash-lite | `neutral-canvas` | -41.7% (1) |  |  |  |
| order-ledger | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +30.2% (5) |  |
| order-ledger | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | -8.3% (3) |
| order-ledger | multi-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +10.5% (5) | -15.1% (3) |
| order-ledger | multi-file | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | -16.8% (1) |
| order-ledger | multi-file | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -39.2% (1) |
| order-ledger | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +53.8% (1) |
| order-ledger | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | -43.7% (1) |
| order-ledger | single-file | antigravity-subagent / gemini-3.5-flash-lite | `multi-action-v6-isolated-062` `isolated=true;returnFold=false` |  | -50.7% (1) |  |  |
| order-ledger | single-file | antigravity-subagent / gemini-3.5-flash-lite | `neutral-canvas` | -50.6% (1) |  |  |  |
| order-ledger | single-file | antigravity-subagent / gemini-3.5-flash-lite | `prefold-v7-modular` `isolated=true;returnFold=false;compact=text;workspace=server;prefold=coordinator` |  |  | -67.7% (1) |  |
| order-ledger | single-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +49.0% (5) |  |
| order-ledger | single-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | -14.0% (5) |  |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `neutral` `compact=0` |  |  | +102.4% (2) |  |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `neutral` `compact=1` |  |  | +82.2% (1) |  |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `targeted` `compact=1` |  |  | -4.3% (2) |  |
| order-ledger | single-file | codex-cli / gpt-6.1-terra low | `targeted-text` `compact=text;workspace=server` |  |  | -10.1% (1) |  |
| report-pipeline | multi-file | antigravity-subagent / gemini-3.5-flash-lite | `R0-initial` | +73.9% (1) |  |  |  |
| report-pipeline | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=0` |  |  | +103.0% (5) |  |
| report-pipeline | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | +11.6% (3) |
| report-pipeline | multi-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  | +116.0% (5) | +11.0% (3) |
| report-pipeline | multi-file | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | +35.6% (1) |
| report-pipeline | multi-file | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | -15.7% (1) |
| report-pipeline | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +22.3% (1) |
| report-pipeline | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | -22.5% (1) |
| report-pipeline | single-file | antigravity-subagent / gemini-3.5-flash-lite | `R0-initial` | +22.1% (1) |  |  |  |
| text-toolkit | multi-file | claude-code / claude-haiku-5-5 low | `neutral` `compact=default` |  |  |  | +77.9% (3) |
| text-toolkit | multi-file | claude-code / claude-haiku-5-5 low | `targeted-text` `compact=text;workspace=server` |  |  |  | +85.3% (3) |
| text-toolkit | multi-file | codex-cli / gpt-6-luna low | `neutral` `compact=default` |  |  |  | +92.7% (1) |
| text-toolkit | multi-file | codex-cli / gpt-6-luna low | `targeted-text` `compact=text;workspace=server` |  |  |  | +133.4% (1) |
| text-toolkit | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `neutral` `compact=default` |  |  |  | +145.0% (1) |
| text-toolkit | multi-file | qwencloud-api / qwen4-35b-a3b thinking-off | `targeted-text` `compact=text;workspace=server` |  |  |  | +179.4% (1) |
