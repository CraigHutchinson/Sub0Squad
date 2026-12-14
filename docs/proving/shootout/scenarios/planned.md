# Planned scenarios

Not built; listed so their names are not reused. Status lives in the [registry](registry.json).

- **multi-module-refactor** (formerly `S3`): 25 to 40 KB of spec and docs, 600 to 1,000 lines over six or more files with class methods, cross-module types and a unit suite. Forces Control past a 16k budget while exercising `grep`, `zoom` and claims.
- **pinned-commit-dogfood** (formerly `S4`): a real pinned Sub0Squad commit (a `printf` to `std::print` slice, or a new CLI subcommand with docs and a unit test), gated by `cmake` and `ctest`. Tests conflict avoidance and cross-language outlining on non-synthetic code.

Both brief details are in [../../../sessions/canvas-multi-action-and-dogfood.md](../../../sessions/canvas-multi-action-and-dogfood.md).
