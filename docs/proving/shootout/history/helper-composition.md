# History: helper-composition

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `haiku55-helper-composition-shared-s4-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | shared | `neutral` | 13 | 11 / 0 | 127,100 | 18,783 | 13,632 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 86,826 | 19,741 | 11,697 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | shared | `neutral` | 12 | 11 / 0 | 118,606 | 18,780 | 12,974 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 87,113 | 20,024 | 11,813 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | shared | `neutral` | 11 | 8 / 0 | 100,408 | 15,695 | 11,368 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 86,861 | 19,764 | 11,755 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | shared | `targeted-text` | 14 | 11 / 1 | 116,992 | 11,196 | 10,130 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 10 | 10 / 0 | 99,371 | 20,447 | 12,258 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | shared | `targeted-text` | 13 | 10 / 0 | 107,973 | 9,900 | 10,128 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 12 | 12 / 0 | 121,326 | 21,278 | 12,561 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | shared | `targeted-text` | 13 | 10 / 0 | 107,206 | 9,671 | 9,826 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-shared-s4-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 10 | 10 / 0 | 99,471 | 20,536 | 12,254 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 15 | 14 / 1 | 148,146 | 20,503 | 13,060 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,877 | 18,889 | 9,961 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 13 | 11 / 0 | 121,321 | 17,042 | 12,452 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 76,062 | 14,494 | 9,991 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 16 | 16 / 1 | 161,597 | 22,160 | 13,354 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,982 | 14,460 | 9,930 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 19 | 16 / 0 | 171,609 | 15,879 | 12,332 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,962 | 14,394 | 9,914 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 26 | 23 / 0 | 253,102 | 17,338 | 14,598 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,886 | 14,308 | 9,919 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 24 | 21 / 0 | 223,006 | 15,798 | 12,043 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s1-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 76,104 | 14,468 | 9,951 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 13 | 10 / 0 | 120,515 | 16,594 | 11,806 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,167 | 39,977 | 18,453 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 16 | 14 / 1 | 159,796 | 19,649 | 14,133 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,043 | 39,865 | 18,406 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 14 | 12 / 0 | 132,358 | 17,471 | 12,870 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,207 | 40,025 | 18,445 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 19 | 16 / 0 | 168,496 | 15,006 | 10,750 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 10 | 10 / 0 | 146,347 | 40,600 | 19,194 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 16 | 13 / 0 | 139,209 | 12,136 | 10,851 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,390 | 40,162 | 18,611 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 19 | 18 / 0 | 176,338 | 16,270 | 11,946 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s16-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,166 | 39,938 | 18,480 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 14 | 13 / 0 | 136,019 | 19,720 | 12,998 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,778 | 19,134 | 11,504 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-neutral-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 13 | 11 / 0 | 123,312 | 17,913 | 12,462 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,846 | 19,206 | 11,501 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-neutral-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `neutral` | 15 | 13 / 0 | 143,849 | 19,089 | 12,533 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,833 | 19,185 | 11,536 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-targeted-text-1.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 18 | 16 / 0 | 161,855 | 15,882 | 11,409 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 86,063 | 19,365 | 11,573 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-targeted-text-2.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 17 | 14 / 0 | 146,980 | 12,087 | 10,114 | FAIL | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,860 | 19,172 | 11,522 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-targeted-text-3.canvas` | canvas | 0.6.3 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 16 | 13 / 0 | 139,967 | 12,721 | 11,430 | pass | valid |
| 2026-12-14 | `haiku55-helper-composition-spread-s4-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,972 | 19,272 | 11,598 | pass | valid |

## kpi-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i1-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 16 | 14 / 1 | 123,225 | 15,942 | 11,285 | FAIL | valid |
| 2026-12-14 | `i1-helper-composition-spread-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,822 | 19,220 | 11,546 | pass | valid |
| 2026-12-14 | `i1-helper-composition-spread-s4-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 11 | 9 / 0 | 75,175 | 9,469 | 8,206 | FAIL | valid |
| 2026-12-14 | `i1-helper-composition-spread-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,959 | 19,347 | 11,666 | pass | valid |

## kpi-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i2-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 14 | 11 / 2 | 95,280 | 10,719 | 8,319 | pass | valid |
| 2026-12-14 | `i2-helper-composition-spread-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,794 | 19,192 | 11,525 | pass | valid |
| 2026-12-14 | `i2-helper-composition-spread-s4-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 15 | 12 / 3 | 103,407 | 11,761 | 8,699 | pass | valid |
| 2026-12-14 | `i2-helper-composition-spread-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,912 | 19,302 | 11,519 | pass | valid |

## kpi-iter3

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `i3-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 10 / 0 | 79,926 | 10,360 | 8,351 | pass | valid |
| 2026-12-14 | `i3-helper-composition-spread-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,713 | 19,105 | 11,473 | pass | valid |
| 2026-12-14 | `i3-helper-composition-spread-s4-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 9 / 0 | 78,015 | 9,375 | 7,396 | pass | valid |
| 2026-12-14 | `i3-helper-composition-spread-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,960 | 19,368 | 11,555 | pass | valid |
