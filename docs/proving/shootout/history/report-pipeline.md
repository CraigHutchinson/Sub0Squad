# History: report-pipeline

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-11 | `ag.report-pipeline.multi-file.control` | control |  | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `neutral-control` | 12 | 12 / 0 | 81,230 | 44,925 | 7,356 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.control` | control |  | antigravity-subagent / gemini-3.5-flash-lite | single-file | `neutral-control` | 12 | 12 / 0 | 83,107 | 46,786 | 7,571 | pass | valid |
| 2026-12-14 | `codex-luna-064-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `neutral` | 14 | 6 / 0 | 199,571 | 40,211 | 16,050 | pass | valid |
| 2026-12-14 | `codex-luna-064-report-pipeline-multi-file-neutral-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 11 | 8 / 1 | 147,162 | 22,874 | 15,438 | pass | valid |
| 2026-12-14 | `codex-luna-064-report-pipeline-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `targeted-text` | 10 | 6 / 0 | 134,073 | 19,129 | 14,081 | pass | valid |
| 2026-12-14 | `codex-luna-064-report-pipeline-multi-file-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 12 | 9 / 1 | 159,009 | 22,177 | 13,901 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 56,793 | 8,371 | 7,262 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,734 | 8,480 | 6,405 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 56,648 | 8,315 | 7,351 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,755 | 8,495 | 6,418 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 56,487 | 8,250 | 7,248 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,752 | 8,510 | 6,441 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 56,425 | 8,004 | 7,053 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,833 | 8,525 | 6,422 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 56,535 | 6,505 | 7,154 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,980 | 8,682 | 6,487 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 9 | 6 / 0 | 56,471 | 6,503 | 7,105 | pass | valid |
| 2026-12-14 | `h55v064-report-pipeline-multi-file-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,828 | 8,526 | 6,426 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 13 | 12 / 0 | 113,087 | 12,919 | 10,731 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,867 | 7,303 | 6,486 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 12 | 12 / 0 | 103,016 | 13,938 | 10,411 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,745 | 8,489 | 6,412 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 11 / 0 | 94,237 | 13,466 | 10,505 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 57,623 | 8,961 | 6,896 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-4.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 12 | 12 / 0 | 104,058 | 14,558 | 10,503 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-4.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,719 | 8,475 | 6,404 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-5.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 12 | 10 / 0 | 102,021 | 12,859 | 10,928 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-neutral-5.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 57,703 | 9,041 | 6,966 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 15 | 12 / 1 | 125,899 | 12,965 | 9,968 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 57,979 | 9,261 | 7,165 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 13 | 10 / 0 | 110,160 | 11,357 | 10,549 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 51,007 | 8,703 | 6,597 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 13 | 10 / 0 | 108,791 | 11,052 | 10,299 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,826 | 8,528 | 6,428 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-4.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 13 | 11 / 1 | 109,842 | 11,730 | 10,114 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-4.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,842 | 8,542 | 6,430 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-5.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 13 | 11 / 0 | 110,760 | 11,790 | 10,136 | pass | valid |
| 2026-12-14 | `haiku55-report-pipeline-multi-file-targeted-text-5.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,808 | 8,518 | 6,426 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 9 | 9 / 0 | 9,128 | 4,776 | 1,745 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 8 | 8 / 1 | 7,463 | 3,623 | 1,475 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 6 | 6 / 0 | 4,507 | 2,203 | 990 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 9 | 9 / 2 | 9,033 | 2,633 | 1,748 | FAIL | void (harness_error) |

## Qwen turn-limit rerun

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-targeted-text-1-turn12.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 7 | 7 / 0 | 5,815 | 1,719 | 1,196 | pass | valid |

## kpi-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i1-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 8 / 1 | 75,055 | 9,983 | 7,985 | pass | valid |
| 2026-12-14 | `i1-report-pipeline-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 57,713 | 9,114 | 6,991 | pass | valid |
| 2026-12-14 | `i1-report-pipeline-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 10 | 7 / 0 | 67,720 | 9,634 | 8,448 | pass | valid |
| 2026-12-14 | `i1-report-pipeline-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 57,569 | 8,965 | 6,919 | pass | valid |

## kpi-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i2-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 56,959 | 7,742 | 7,035 | pass | valid |
| 2026-12-14 | `i2-report-pipeline-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,644 | 8,440 | 6,394 | pass | valid |
| 2026-12-14 | `i2-report-pipeline-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 57,371 | 8,164 | 7,304 | pass | valid |
| 2026-12-14 | `i2-report-pipeline-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 57,725 | 9,133 | 7,095 | pass | valid |

## kpi-iter3

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i3-report-pipeline-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 56,533 | 8,281 | 7,161 | pass | valid |
| 2026-12-14 | `i3-report-pipeline-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,628 | 8,428 | 6,393 | pass | valid |
| 2026-12-14 | `i3-report-pipeline-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 9 | 6 / 0 | 56,479 | 8,239 | 7,317 | pass | valid |
| 2026-12-14 | `i3-report-pipeline-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 50,878 | 8,674 | 6,569 | pass | valid |

## qwen-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 9 | 9 / 0 | 9,161 | 4,553 | 1,653 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 6 | 6 / 0 | 4,636 | 2,332 | 1,010 | pass | valid |

## qwen-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 9 | 9 / 2 | 10,173 | 4,029 | 1,792 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-report-pipeline-multi-file-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 8 | 8 / 1 | 6,969 | 1,593 | 1,318 | pass | valid |

## report-pipeline-hardening

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R0` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R0-initial` | 25 | 22 / 10 | 141,243 | 89,153 | 7,615 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R1` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R1-v2-batch` | 13 | 10 / 1 | 70,375 | 48,226 | 6,107 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R2` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R2-v3-esc-hint` | 13 | 10 / 1 | 72,073 | 47,903 | 6,104 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R3` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R3-v4-clean` | 13 | 10 / 1 | 72,082 | 47,911 | 6,087 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R4` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R4-v5-single-quote` | 14 | 11 / 0 | 82,405 | 52,157 | 7,223 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.multi-file.canvas.R5` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | multi-file | `R5-v6-lowercase` | 13 | 10 / 1 | 72,190 | 48,017 | 6,101 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R0` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R0-initial` | 18 | 15 / 3 | 101,502 | 59,252 | 6,572 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R1` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R1-v2-batch` | 14 | 11 / 2 | 78,601 | 44,355 | 6,294 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R2` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R2-v3-esc-hint` | 15 | 12 / 3 | 87,513 | 51,240 | 6,765 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R3` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R3-v4-clean` | 13 | 10 / 1 | 74,361 | 42,108 | 6,382 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R4` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R4-v5-single-quote` | 12 | 9 / 0 | 68,467 | 40,236 | 6,482 | pass | valid |
| 2026-12-11 | `ag.report-pipeline.single-file.canvas.R5` | canvas | 0.5.0 | antigravity-subagent / gemini-3.5-flash-lite | single-file | `R5-v6-lowercase` | 13 | 10 / 1 | 74,570 | 42,315 | 6,405 | pass | valid |
