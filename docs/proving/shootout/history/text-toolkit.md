# History: text-toolkit

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `codex-luna-064-text-toolkit-multi-file-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `neutral` | 26 | 16 / 3 | 381,278 | 76,638 | 16,748 | pass | valid |
| 2026-12-14 | `codex-luna-064-text-toolkit-multi-file-neutral-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 15 | 11 / 0 | 197,894 | 29,446 | 13,832 | pass | valid |
| 2026-12-14 | `codex-luna-064-text-toolkit-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `targeted-text` | 36 | 31 / 25 | 492,721 | 52,145 | 15,098 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-text-toolkit-multi-file-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 16 | 13 / 0 | 211,091 | 36,755 | 13,828 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 19 | 15 / 0 | 129,532 | 15,037 | 8,300 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 13 | 13 / 0 | 72,831 | 11,171 | 6,692 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 18 | 14 / 0 | 122,091 | 14,866 | 8,452 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 12 | 12 / 0 | 66,432 | 10,935 | 6,653 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 16 | 12 / 0 | 106,267 | 14,420 | 8,129 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 13 | 13 / 0 | 72,685 | 11,210 | 6,757 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 20 | 16 / 1 | 138,039 | 15,892 | 8,950 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 12 | 12 / 0 | 66,369 | 10,810 | 6,454 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 18 | 14 / 0 | 121,446 | 12,165 | 8,345 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 12 | 12 / 0 | 66,161 | 10,592 | 6,469 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 18 | 14 / 0 | 122,128 | 12,760 | 8,388 | pass | valid |
| 2026-12-14 | `h55v064-text-toolkit-multi-file-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 12 | 12 / 0 | 65,891 | 10,324 | 6,371 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 16 | 17 / 4 | 13,433 | 6,009 | 1,672 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 11 | 11 / 1 | 9,212 | 4,604 | 1,308 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 19 | 19 / 6 | 15,959 | 5,463 | 1,520 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 11 | 11 / 1 | 9,125 | 2,469 | 1,221 | pass | valid |

## Qwen turn-limit rerun

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-neutral-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 20 | 21 / 4 | 22,573 | 7,213 | 2,245 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-targeted-text-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 24 | 24 / 4 | 25,492 | 5,780 | 1,667 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-targeted-text-1-turn40.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 29 | 29 / 4 | 35,571 | 7,411 | 2,477 | pass | valid |

## kpi-iter3

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i3-text-toolkit-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 19 | 15 / 0 | 129,137 | 14,966 | 8,324 | pass | valid |
| 2026-12-14 | `i3-text-toolkit-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 12 | 12 / 0 | 66,495 | 11,048 | 6,574 | pass | valid |
| 2026-12-14 | `i3-text-toolkit-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 17 | 13 / 0 | 112,979 | 14,422 | 8,040 | pass | valid |
| 2026-12-14 | `i3-text-toolkit-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 12 | 12 / 0 | 66,064 | 10,619 | 6,458 | pass | valid |

## qwen-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 47 | 49 / 21 | 146,072 | 14,232 | 5,680 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 17 | 17 / 4 | 15,565 | 6,349 | 1,621 | pass | valid |

## qwen-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 11 | 13 / 1 | 10,908 | 3,740 | 1,715 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-text-toolkit-multi-file-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 13 | 13 / 1 | 11,941 | 4,773 | 1,537 | pass | valid |
