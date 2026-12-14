# History: cart-pricing-js

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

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
