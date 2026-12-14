# History: helper-composition

Every arm of this scenario in date order, including iteration rounds, other versions and voided runs. Development detail, not the headline: see the [overview](../README.md). Raw values are in [results/arms.csv](../results/arms.csv).

## Unseries arms

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `codex-luna-064-helper-composition-shared-s4-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | shared | `neutral` | 12 | 6 / 0 | 169,126 | 30,502 | 15,262 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-shared-s4-neutral-1.control` | control |  | codex-cli / gpt-6-luna | shared | `neutral-control` | 14 | 12 / 2 | 209,741 | 32,333 | 17,391 | pass | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-shared-s4-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | shared | `targeted-text` | 10 | 6 / 0 | 133,955 | 20,675 | 13,913 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-shared-s4-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | shared | `neutral-control` | 15 | 12 / 1 | 228,705 | 44,385 | 18,914 | pass | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s1-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | spread | `neutral` | 12 | 6 / 0 | 166,976 | 26,304 | 15,116 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s1-neutral-1.control` | control |  | codex-cli / gpt-6-luna | spread | `neutral-control` | 14 | 11 / 1 | 211,175 | 40,679 | 18,085 | pass | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s1-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | spread | `targeted-text` | 9 | 6 / 0 | 119,868 | 24,252 | 13,621 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s1-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | spread | `neutral-control` | 13 | 11 / 2 | 192,876 | 36,716 | 17,097 | pass | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s16-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | spread | `neutral` | 12 | 6 / 0 | 167,880 | 30,280 | 15,183 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s16-neutral-1.control` | control |  | codex-cli / gpt-6-luna | spread | `neutral-control` | 15 | 12 / 2 | 280,102 | 47,270 | 25,907 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s16-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | spread | `targeted-text` | 9 | 6 / 0 | 120,252 | 20,924 | 13,955 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s16-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | spread | `neutral-control` | 14 | 11 / 2 | 254,501 | 55,589 | 22,500 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | spread | `neutral` | 12 | 6 / 0 | 167,520 | 26,720 | 15,134 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s4-neutral-1.control` | control |  | codex-cli / gpt-6-luna | spread | `neutral-control` | 13 | 10 / 1 | 185,645 | 28,461 | 15,917 | pass | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s4-targeted-text-1.canvas` | canvas | 0.6.4 | codex-cli / gpt-6-luna | spread | `targeted-text` | 9 | 6 / 0 | 119,879 | 27,591 | 13,620 | FAIL | valid |
| 2026-12-14 | `codex-luna-064-helper-composition-spread-s4-targeted-text-1.control` | control |  | codex-cli / gpt-6-luna | spread | `neutral-control` | 14 | 11 / 1 | 214,365 | 49,117 | 17,689 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | shared | `neutral` | 12 | 9 / 0 | 79,448 | 9,860 | 7,751 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 13 | 13 / 0 | 140,283 | 22,852 | 14,224 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | shared | `neutral` | 12 | 13 / 0 | 87,339 | 13,890 | 10,595 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 86,967 | 19,866 | 11,733 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | shared | `neutral` | 12 | 12 / 0 | 79,826 | 10,154 | 8,059 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 87,013 | 19,918 | 11,807 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | shared | `targeted-text` | 12 | 9 / 0 | 77,775 | 8,579 | 7,391 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 10 | 10 / 0 | 99,078 | 20,211 | 12,175 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | shared | `targeted-text` | 12 | 9 / 0 | 77,791 | 7,490 | 7,346 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 86,892 | 19,767 | 11,762 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | shared | `targeted-text` | 12 | 12 / 0 | 79,838 | 8,443 | 7,731 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-shared-s4-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | shared | `neutral-control` | 9 | 9 / 0 | 86,945 | 19,800 | 11,722 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 13 | 13 / 0 | 88,752 | 11,088 | 8,252 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,621 | 18,629 | 9,853 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 10 / 0 | 82,694 | 11,764 | 9,480 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,730 | 14,214 | 9,866 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 10 / 0 | 81,200 | 11,038 | 8,789 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,838 | 14,316 | 9,865 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 12 | 10 / 0 | 81,841 | 10,427 | 9,002 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,817 | 14,247 | 9,910 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 12 | 9 / 0 | 77,540 | 7,178 | 7,521 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,910 | 14,332 | 9,890 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 12 | 12 / 0 | 79,771 | 8,167 | 7,875 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s1-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 75,890 | 14,316 | 9,917 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 12 / 0 | 79,087 | 9,954 | 7,919 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,314 | 40,128 | 18,476 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 12 / 0 | 79,035 | 9,881 | 7,955 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 10 | 10 / 0 | 145,776 | 40,259 | 18,810 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 12 | 9 / 0 | 78,248 | 9,444 | 7,361 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 126,950 | 39,764 | 18,440 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 10 | 7 / 0 | 63,180 | 8,052 | 7,319 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 127,095 | 39,832 | 18,416 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 17 | 18 / 0 | 150,217 | 21,174 | 18,155 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 10 | 10 / 0 | 146,343 | 40,740 | 19,149 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 12 | 13 / 0 | 110,966 | 18,775 | 18,534 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s16-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 10 | 10 / 0 | 146,052 | 40,527 | 19,023 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 14 | 15 / 0 | 122,080 | 23,457 | 17,386 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-neutral-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,757 | 19,119 | 11,501 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-neutral-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 13 | 10 / 0 | 88,442 | 10,993 | 8,882 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-neutral-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,781 | 19,131 | 11,499 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-neutral-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `neutral` | 13 | 11 / 0 | 86,472 | 10,151 | 7,860 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-neutral-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 86,035 | 19,391 | 11,711 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-targeted-text-1.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 15 | 17 / 0 | 112,482 | 14,511 | 12,098 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-targeted-text-1.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,913 | 19,217 | 11,545 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-targeted-text-2.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 9 | 6 / 0 | 55,938 | 5,984 | 6,936 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-targeted-text-2.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 85,777 | 19,083 | 11,475 | pass | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-targeted-text-3.canvas` | canvas | 0.6.4 | claude-code / claude-haiku-5-5 | spread | `targeted-text` | 11 | 11 / 0 | 72,348 | 7,838 | 8,059 | FAIL | valid |
| 2026-12-14 | `h55v064-helper-composition-spread-s4-targeted-text-3.control` | control |  | claude-code / claude-haiku-5-5 | spread | `neutral-control` | 9 | 9 / 0 | 86,328 | 19,634 | 11,676 | pass | valid |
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
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `neutral` | 12 | 18 / 4 | 20,094 | 7,294 | 4,310 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | shared | `neutral-control` | 8 | 8 / 0 | 27,001 | 18,553 | 8,211 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `targeted-text` | 12 | 18 / 2 | 19,003 | 8,763 | 5,314 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | shared | `neutral-control` | 7 | 7 / 0 | 18,633 | 10,441 | 6,946 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 11 | 15 / 1 | 24,146 | 10,834 | 3,965 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 9 | 9 / 0 | 22,631 | 13,159 | 5,902 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 10 | 16 / 2 | 9,775 | 4,143 | 1,489 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 10 | 10 / 0 | 28,514 | 6,754 | 5,902 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 13 | 13 / 3 | 27,755 | 9,579 | 6,833 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 12 | 15 / 0 | 76,396 | 33,132 | 11,250 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 13 | 18 / 2 | 13,266 | 4,562 | 1,467 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 13 | 19 / 0 | 72,413 | 9,949 | 11,298 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-neutral-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 12 | 15 / 1 | 20,955 | 10,971 | 4,844 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-neutral-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 9 | 15 / 0 | 26,522 | 15,514 | 7,959 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-targeted-text-1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 13 | 13 / 3 | 12,888 | 4,184 | 1,271 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-targeted-text-1.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 11 | 14 / 0 | 46,489 | 14,489 | 8,079 | FAIL | void (harness_error) |

## Qwen turn-limit rerun

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-neutral-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `neutral` | 19 | 26 / 6 | 30,529 | 8,257 | 3,771 | FAIL | void (harness_error) |
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-neutral-1-turn40.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `neutral` | 20 | 27 / 6 | 34,557 | 9,725 | 4,028 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-neutral-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 13 | 25 / 1 | 63,766 | 26,902 | 15,646 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-targeted-text-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 14 | 20 / 2 | 16,132 | 3,332 | 2,079 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-neutral-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 20 | 27 / 3 | 45,001 | 18,633 | 10,398 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-targeted-text-1-turn12.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 10 | 19 / 1 | 10,543 | 3,375 | 1,886 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-targeted-text-1-turn12.control` | control |  | qwencloud-api / qwen4-35b-a3b | spread | `neutral-control` | 9 | 12 / 0 | 29,934 | 15,342 | 7,999 | pass | valid |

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

## qwen-iter1

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `neutral` | 12 | 15 / 0 | 33,188 | 15,780 | 5,728 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `targeted-text` | 11 | 17 / 2 | 15,372 | 7,436 | 5,484 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 12 | 17 / 0 | 22,899 | 11,891 | 3,971 | FAIL | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 16 | 21 / 3 | 21,560 | 7,224 | 2,383 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 11 | 19 / 0 | 53,967 | 25,295 | 8,911 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 15 | 22 / 4 | 16,482 | 4,450 | 1,638 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-neutral-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 14 | 24 / 1 | 47,980 | 17,004 | 5,729 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-targeted-text-1-qwen-iter1.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 10 | 19 / 1 | 11,130 | 4,730 | 2,044 | pass | valid |

## qwen-iter2

| Date | Arm | Role | Version | Host / model | Layout | Profile | Requests | Calls / fails | Input | Uncached | Peak | Oracle | Validity |
|---|---|---|---|---|---|---|---:|---:|---:|---:|---:|---|---|
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `neutral` | 11 | 15 / 2 | 31,822 | 15,694 | 5,680 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-shared-s4-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | shared | `targeted-text` | 13 | 19 / 1 | 15,611 | 3,579 | 2,098 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 9 | 11 / 0 | 18,105 | 6,841 | 3,971 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s1-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 13 | 19 / 2 | 15,960 | 4,952 | 2,499 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 13 | 19 / 0 | 80,007 | 25,735 | 14,092 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s16-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 12 | 20 / 2 | 13,063 | 2,823 | 2,037 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-neutral-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `neutral` | 11 | 12 / 0 | 52,231 | 26,119 | 11,387 | pass | valid |
| 2026-12-14 | `qwen4-35b-064-helper-composition-spread-s4-targeted-text-1-qwen-iter2.canvas` | canvas | 0.6.4 | qwencloud-api / qwen4-35b-a3b | spread | `targeted-text` | 10 | 18 / 0 | 10,697 | 2,761 | 1,913 | pass | valid |
