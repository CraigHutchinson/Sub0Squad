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
| 2026-12-14 | `codex-luna-064-ledger-pilot.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | single-file | `targeted-text` | 11 | 6 / 0 | 151,737 | 36,921 | 15,096 | pass | valid |
| 2026-12-14 | `codex-luna-064-ledger-pilot.control` | control |  | codex-cli / gpt-6-luna | single-file | `neutral-control` | 13 | 10 / 0 | 202,915 | 38,307 | 17,448 | pass | valid |
| 2026-12-14 | `codex-luna-064-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `neutral` | 12 | 6 / 0 | 173,992 | 35,496 | 16,846 | pass | valid |
| 2026-12-14 | `codex-luna-064-order-ledger-multi-file-neutral-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 14 | 12 / 2 | 209,129 | 40,809 | 19,358 | pass | valid |
| 2026-12-14 | `codex-luna-064-order-ledger-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `targeted-text` | 9 | 6 / 0 | 123,210 | 27,210 | 14,652 | pass | valid |
| 2026-12-14 | `codex-luna-064-order-ledger-multi-file-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 14 | 11 / 1 | 202,646 | 32,790 | 16,412 | pass | valid |
| 2026-12-14 | `codex-terra-targeted-reference.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `targeted` | 10 |  / 1 | 143,754 | 18,826 | 15,531 | pass | valid |
| 2026-12-14 | `codex-terra-targeted-reference.control` | control |  | codex-cli / gpt-6.1-terra | single-file | `neutral-control` | 9 |  /  | 141,709 | 18,317 | 17,814 | pass | valid |
| 2026-12-14 | `codex-terra-targeted-text.canvas` | canvas | 0.6.3 | codex-cli / gpt-6.1-terra | single-file | `targeted-text` | 9 |  / 0 | 127,447 | 13,399 | 15,009 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 9 / 0 | 79,827 | 25,963 | 9,293 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,139 | 26,185 | 12,709 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 10 | 7 / 0 | 69,837 | 11,654 | 8,592 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,171 | 21,669 | 11,932 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 60,846 | 10,584 | 8,168 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 72,014 | 19,568 | 10,645 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 60,890 | 10,448 | 8,219 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,183 | 21,643 | 11,942 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 61,176 | 9,049 | 8,218 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 72,064 | 19,556 | 10,597 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 61,212 | 9,081 | 8,221 | pass | valid |
| 2026-12-14 | `h55v064-order-ledger-multi-file-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 72,097 | 19,593 | 10,596 | pass | valid |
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
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 12 / 0 | 111,408 | 22,054 | 13,776 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 11 / 0 | 80,276 | 23,746 | 12,771 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 11 / 0 | 100,667 | 17,210 | 12,560 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 11 / 0 | 80,294 | 23,748 | 12,726 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 12 / 0 | 101,431 | 17,363 | 12,917 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,031 | 21,539 | 11,863 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-4.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 11 / 0 | 100,479 | 16,668 | 12,080 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-4.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 11 / 0 | 80,285 | 23,737 | 12,702 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-5.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 11 / 0 | 99,071 | 16,121 | 11,624 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-neutral-5.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,064 | 21,586 | 11,918 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 75,178 | 11,822 | 9,799 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 72,213 | 19,709 | 10,649 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 10 | 7 / 0 | 84,164 | 10,263 | 9,752 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,159 | 21,631 | 11,933 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 10 | 8 / 0 | 86,175 | 11,410 | 10,625 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 72,065 | 19,551 | 10,594 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-4.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 74,965 | 9,972 | 9,795 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-4.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 72,058 | 19,546 | 10,593 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-5.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 11 | 9 / 0 | 95,247 | 11,664 | 10,510 | pass | valid |
| 2026-12-14 | `haiku55-order-ledger-multi-file-targeted-text-5.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 10 / 0 | 76,214 | 21,664 | 11,885 | pass | valid |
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
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 11 | 11 / 0 | 15,272 | 8,616 | 3,823 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 7 | 7 / 1 | 17,825 | 12,193 | 4,943 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 8 | 8 / 2 | 10,120 | 5,000 | 2,211 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 9 | 9 / 2 | 17,972 | 6,452 | 4,943 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-prefold-pilot.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `prefold` | 3 | 6 / 0 | 2,729 | 2,729 | 1,104 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-prefold-pilot.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 3 | 0 / 0 | 11,316 | 11,316 | 3,979 | pass | valid |

## Qwen turn-limit rerun

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-neutral-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 12 | 12 / 1 | 27,422 | 13,854 | 5,730 | pass | valid |

## kpi-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i1-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 12 | 9 / 1 | 94,297 | 29,259 | 11,308 | pass | valid |
| 2026-12-14 | `i1-order-ledger-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 12 / 0 | 84,299 | 25,773 | 12,729 | pass | valid |
| 2026-12-14 | `i1-order-ledger-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 10 / 0 | 83,198 | 13,969 | 9,331 | pass | valid |
| 2026-12-14 | `i1-order-ledger-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 12 / 0 | 84,296 | 25,752 | 12,646 | pass | valid |

## kpi-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i2-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 13 | 10 / 1 | 96,852 | 26,083 | 10,069 | pass | valid |
| 2026-12-14 | `i2-order-ledger-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 12 / 0 | 85,313 | 29,081 | 12,844 | pass | valid |
| 2026-12-14 | `i2-order-ledger-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 12 | 10 / 1 | 97,649 | 17,726 | 13,008 | pass | valid |
| 2026-12-14 | `i2-order-ledger-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 12 / 0 | 84,230 | 25,712 | 12,667 | pass | valid |

## kpi-iter3

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i3-order-ledger-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 7 / 0 | 62,747 | 24,205 | 8,268 | pass | valid |
| 2026-12-14 | `i3-order-ledger-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 11 / 0 | 80,120 | 23,632 | 12,694 | pass | valid |
| 2026-12-14 | `i3-order-ledger-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 60,689 | 10,476 | 8,151 | pass | valid |
| 2026-12-14 | `i3-order-ledger-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 71,869 | 19,459 | 10,565 | pass | valid |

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

## qwen-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 12 | 14 / 2 | 43,604 | 17,492 | 6,804 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 6 | 6 / 0 | 6,200 | 3,896 | 1,695 | pass | valid |

## qwen-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 11 | 12 / 2 | 37,311 | 15,039 | 6,370 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-order-ledger-multi-file-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 6 | 6 / 0 | 6,210 | 1,346 | 1,695 | pass | valid |
