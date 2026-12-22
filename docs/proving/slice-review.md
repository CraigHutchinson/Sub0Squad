# Reviewing by slice

The milestone audit scored the whole game. A run that builds one workstream is compared on that workstream's areas, so progress can be measured before the whole product exists, and a partial
result is never read as a whole one.

## Slices

The 16 areas of the [milestone audit](lylat-milestone-audit.md), each in exactly one slice (`slices` in `validation/scorecard/rubric.json`; `scorecard.py selftest` checks the cover):

| Slice | Areas | Milestone, squad build | Milestone, hand-repaired |
|---|---|---|---|
| flight_core | menu, keyboard, touch, ship, environment, hud, pause, lifecycle | 1.8 | 5.6 |
| combat | aim and fire, lock-on, roll and deflection, enemies and boss | 0.0 | 0.0 |
| progression | end screens and high score, AI pilot | 0.0 | 0.0 |
| presentation | lighting and particles, audio | 1.0 | 2.0 |
| whole request | all 16 | 1.0 | 3.1 |

## Scoring a slice run

1. Score the slice's areas 0, 0.5 or 1, as the audit did, by driving the delivered page. Someone who did not steer the run does it.
2. Put them in an oracle file (`areas` under a view name) and run `python3 -I validation/scorecard.py score RUN --oracle FILE --view NAME`. Only complete slices are scored; a whole-product number
   appears only when every area is present.
3. The plan of a slice is judged against the slice's own obligations. It is not comparable with a whole-game plan score; to compare plans, plan the milestone's own request (`validation/plan_bench/requests/lylat-wars.txt`).

A slice accepted once stays in the regression set: a later slice that lowers an earlier slice's score is a failure, which `scorecard.py compare` reports.
