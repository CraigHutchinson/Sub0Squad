<!-- finish-status -->
> **Workflow w-000001 finished: succeeded** — all items accepted; integration passed
>
> Items: 4 accepted of 4. Open blocking requests: 0.
<!-- /finish-status -->

# sci-calc-cpp

Request: calculator-cpp

## What was built

| item | work | files |
|---|---|---|
| test-engine | tests | tests/eval.test.cpp |
| dev-engine | code | src/calc.cpp |
| test-app | tests | tests/cli.test.cpp |
| dev-app | code | src/main.cpp |

## Verification

22 tests passed over the merged project, built with AddressSanitizer and UBSan.

## The app's screen (capture)

```
+--------------------------------------+
| 2^3^2                                |
| = 512                                |
+--------------------------------------+
```

## Run it

```sh
cd product
cmake -S . -B build -G Ninja && cmake --build build
build/app
```

## How each item was built

| item | built by | attempt | checked by its gate |
|---|---|---|---|
| test-engine | mock | 1 | 16 test(s), 16 failing |
| dev-engine | mock | 1 | 16 test(s), 0 failing |
| test-app | mock | 1 | 6 test(s), 6 failing |
| dev-app | mock | 1 | 6 test(s), 0 failing |

**0 of 4 items were built by a model.** 4 were written by the MOCK agent (reference templates, no model at all). 

No prompt left this machine.

## Why this split

- task is a program with testable logic: the engine and the app are separate deliverables with a clear interface
- test-first: a tester item writes tests from the contract, the developer item is graded by tests it did not write
- decision: split into 4 items (2 testers, 2 developers)
