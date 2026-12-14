# History: cart-pricing-js

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `codex-luna-064-cart-pricing-js-multi-file-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `neutral` | 12 | 6 / 0 | 167,011 | 35,299 | 15,095 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-cart-pricing-js-multi-file-neutral-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 11 | 8 / 0 | 143,884 | 19,980 | 13,485 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-cart-pricing-js-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | multi-file | `targeted-text` | 9 | 6 / 0 | 119,315 | 24,083 | 13,600 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-cart-pricing-js-multi-file-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | multi-file | `neutral-control` | 11 | 8 / 1 | 145,875 | 25,171 | 15,130 | FAIL | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 10 | 7 / 0 | 63,069 | 8,419 | 7,311 | FAIL | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 49,318 | 8,101 | 6,666 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 10 | 7 / 0 | 62,725 | 8,167 | 7,186 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 49,313 | 8,078 | 6,581 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 8 / 0 | 71,768 | 9,564 | 8,368 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 49,205 | 7,990 | 6,525 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 10 | 7 / 0 | 62,860 | 8,222 | 7,237 | FAIL | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 49,221 | 7,940 | 6,468 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 10 | 7 / 0 | 62,973 | 6,690 | 7,265 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 49,528 | 8,243 | 6,851 | pass | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `targeted-text` | 10 | 7 / 0 | 62,839 | 6,648 | 7,185 | FAIL | valid |
| 2026-12-14 | `h55v064-cart-pricing-js-multi-file-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 48,859 | 7,578 | 6,108 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 13 | 13 / 1 | 11,210 | 4,810 | 1,359 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 6 | 6 / 0 | 4,112 | 2,576 | 919 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 7 | 7 / 1 | 5,414 | 2,342 | 1,132 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral-control` | 7 | 7 / 0 | 5,110 | 2,806 | 1,014 | FAIL | valid |

## Qwen turn-limit rerun

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-neutral-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 12 | 12 / 0 | 11,383 | 4,727 | 1,388 | FAIL | valid |

## kpi-iter3

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i3-cart-pricing-js-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 25 | 22 / 16 | 190,671 | 16,063 | 10,104 | FAIL | valid |
| 2026-12-14 | `i3-cart-pricing-js-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 48,550 | 7,397 | 6,073 | pass | valid |
| 2026-12-14 | `i3-cart-pricing-js-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 26 | 24 / 16 | 199,807 | 16,392 | 10,282 | FAIL | valid |
| 2026-12-14 | `i3-cart-pricing-js-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 48,442 | 7,301 | 6,084 | pass | valid |

## kpi-iter4

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i4-cart-pricing-js-multi-file-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 11 | 8 / 0 | 71,136 | 9,376 | 7,606 | FAIL | valid |
| 2026-12-14 | `i4-cart-pricing-js-multi-file-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 10 | 10 / 0 | 55,337 | 8,062 | 6,723 | pass | valid |
| 2026-12-14 | `i4-cart-pricing-js-multi-file-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | multi-file | `neutral` | 10 | 7 / 0 | 63,156 | 8,614 | 7,321 | FAIL | valid |
| 2026-12-14 | `i4-cart-pricing-js-multi-file-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | multi-file | `neutral-control` | 9 | 9 / 0 | 49,127 | 7,960 | 6,565 | pass | valid |

## qwen-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 7 | 8 / 1 | 5,827 | 3,011 | 1,250 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 11 | 11 / 2 | 10,966 | 3,542 | 1,565 | FAIL | valid |

## qwen-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `neutral` | 8 | 8 / 0 | 7,218 | 2,098 | 1,381 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-cart-pricing-js-multi-file-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | multi-file | `targeted-text` | 10 | 10 / 1 | 10,200 | 2,264 | 1,721 | FAIL | valid |
