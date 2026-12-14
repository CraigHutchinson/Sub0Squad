# History: order-ledger

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-11 | `ag.order-ledger.multi-file.canvas.neutral` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `neutral-canvas` | 12 | 9 / 0 | 72,147 | 39,848 | 7,146 | pass | valid |
| 2026-12-11 | `ag.order-ledger.multi-file.control` | control |  | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `neutral-control` | 14 | 12 / 0 | 123,839 | 59,025 | 10,474 | pass | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.neutral` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `neutral-canvas` | 13 | 10 / 0 | 96,685 | 46,061 | 11,266 | pass | valid |
| 2026-12-11 | `ag.order-ledger.single-file.control` | control |  | antigravity-subagent / gemini-3.5-flash-lite | single-file | `neutral-control` | 18 | 15 / 0 | 195,730 | 67,918 | 14,329 | pass | valid |
| 2026-12-12 | `codex-terra-neutral.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `neutral` | 15 |  / 0 | 296,442 | 50,298 | 29,775 | pass | valid |
| 2026-12-12 | `codex-terra-neutral.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 143,792 | 21,680 | 17,772 | pass | valid |
| 2026-12-13 | `codex-terra-compact-profile.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `compact` | 15 |  / 0 | 237,729 | 24,353 | 18,825 | pass | valid |
| 2026-12-13 | `codex-terra-compact-profile.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 142,340 | 21,124 | 17,596 | pass | valid |
| 2026-12-13 | `codex-terra-server-compact.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `neutral` | 15 |  / 0 | 258,123 | 37,707 | 22,757 | pass | valid |
| 2026-12-13 | `codex-terra-server-compact.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 141,696 | 21,504 | 17,556 | pass | valid |
| 2026-12-13 | `codex-terra-server-default.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `neutral` | 15 |  / 0 | 285,567 | 44,159 | 30,192 | pass | valid |
| 2026-12-13 | `codex-terra-server-default.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 143,802 | 21,690 | 17,746 | pass | valid |
| 2026-12-13 | `codex-terra-targeted.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `targeted` | 9 |  / 0 | 129,261 | 13,933 | 15,288 | pass | valid |
| 2026-12-13 | `codex-terra-targeted.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 143,719 | 21,735 | 17,710 | pass | valid |
| 2026-12-14 | `codex-terra-targeted-reference.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `targeted` | 10 |  / 1 | 143,754 | 18,826 | 15,531 | pass | valid |
| 2026-12-14 | `codex-terra-targeted-reference.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 141,709 | 18,317 | 17,814 | pass | valid |
| 2026-12-14 | `codex-terra-targeted-text.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `targeted-text` | 9 |  / 0 | 127,447 | 13,399 | 15,009 | pass | valid |
| 2026-12-14 | `haiku55-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `neutral` | 27 | 29 / 12 | 349,087 | 67,605 | 30,519 | FAIL | void (runtime_fault) |
| 2026-12-14 | `haiku55-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 10 | 10 / 0 | 100,676 | 28,222 | 13,979 | pass | valid |
| 2026-12-14 | `haiku55-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `neutral` | 12 | 13 / 0 | 132,709 | 25,592 | 16,317 | pass | valid |
| 2026-12-14 | `haiku55-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 86,736 | 27,124 | 12,800 | pass | valid |
| 2026-12-14 | `haiku55-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `neutral` | 13 | 13 / 0 | 140,600 | 25,261 | 16,348 | pass | valid |
| 2026-12-14 | `haiku55-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 10 | 10 / 0 | 99,854 | 27,760 | 13,171 | pass | valid |
| 2026-12-14 | `haiku55-neutral-4.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `neutral` | 12 | 13 / 0 | 131,744 | 26,955 | 16,434 | pass | valid |
| 2026-12-14 | `haiku55-neutral-4.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 86,621 | 27,013 | 12,769 | pass | valid |
| 2026-12-14 | `haiku55-neutral-5.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `neutral` | 13 | 14 / 0 | 144,603 | 24,696 | 16,351 | pass | valid |
| 2026-12-14 | `haiku55-neutral-5.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 10 | 10 / 0 | 100,053 | 27,947 | 13,278 | pass | valid |
| 2026-12-14 | `haiku55-neutral-6.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `neutral` | 11 | 11 / 0 | 129,200 | 29,379 | 18,008 | pass | valid |
| 2026-12-14 | `haiku55-neutral-6.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 86,701 | 27,105 | 12,760 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `targeted-text` | 9 | 6 / 0 | 74,693 | 11,399 | 9,717 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 87,011 | 27,357 | 12,960 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `targeted-text` | 9 | 6 / 0 | 74,703 | 9,812 | 9,715 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 86,826 | 27,178 | 12,793 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `targeted-text` | 9 | 6 / 0 | 74,930 | 9,973 | 9,702 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 86,837 | 27,161 | 12,791 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-4.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `targeted-text` | 9 | 6 / 0 | 74,711 | 9,811 | 9,703 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-4.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 10 | 10 / 0 | 100,919 | 28,414 | 14,014 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-5.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | single-file | `targeted-text` | 9 | 6 / 0 | 75,119 | 10,073 | 9,744 | pass | valid |
| 2026-12-14 | `haiku55-targeted-text-5.control` | control |  | claude-code / claude-haiku-5-5 | single-file | `neutral-control` | 9 | 9 / 0 | 86,878 | 27,218 | 12,849 | pass | valid |

## order-ledger-multi-action

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-11 | `ag.order-ledger.multi-file.canvas.M6` | canvas | 0.6.2 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `multi-action-v6-isolated-062` | 14 | 11 / 2 | 102,789 | 46,137 | 8,766 | FAIL | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.M1` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `multi-action-v1` | 12 | 9 / 0 | 84,354 | 43,878 | 9,042 | pass | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.M2` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `multi-action-v2-budget5k` | 18 | 15 / 6 | 124,987 | 58,328 | 9,406 | pass | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.M3` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `multi-action-v3-py-dsl` | 13 | 10 / 1 | 90,059 | 43,537 | 8,532 | pass | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.M4` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `multi-action-v4-py-no-f11` | 14 | 11 / 2 | 96,426 | 45,889 | 8,576 | pass | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.M5` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `multi-action-v5-budget3200` | 17 | 14 / 5 | 122,824 | 58,160 | 10,359 | FAIL | valid |
| 2026-12-11 | `ag.order-ledger.single-file.canvas.M6` | canvas | 0.6.2 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `multi-action-v6-isolated-062` | 13 | 10 / 1 | 96,499 | 51,957 | 9,494 | pass | valid |
| 2026-12-13 | `ag.order-ledger.single-file.canvas.M7-prefold` | canvas | 0.6.3 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `prefold-v7-modular` | 10 | 7 / 1 | 63,194 | 36,929 | 7,245 | pass | valid |
