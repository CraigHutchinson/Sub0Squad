# Slot model for statement and expression grain (GW12 rungs L2 and L3): design

Status: design only, nothing built. Rungs L0 (whole) and L1 (function grain, written as pending data) exist; L2 and L3 need what is below.

## The problem
At function grain an item owns a whole function body, so items are independent files or functions. At statement grain several items fill statements of one function, and at expression grain several fill parts of one statement. Nothing in the plan or the harness can say "this item fills this hole in that body", so L2 and L3 cannot be written as data.

## A slot
A slot is a named hole in a skeleton: `{id, owner item, kind (statement|expression), type, in-scope names}`. The skeleton is written once by a primer and compiled with every hole filled by a typed placeholder (the existing compile precheck, extended to holes).

## What the plan carries
* per item: `slots` it fills, and the grain it was planned at (the U2 lever, not built);
* per slot: type and in-scope names, so a filler can be checked without the rest.

## Checks (none exist)
1. every slot has exactly one owner;
2. a filler uses only the slot's in-scope names and returns the slot's type;
3. the filled skeleton compiles after each slot is filled, in plan order.

## Order of work
U2 grain lever first (L1 becomes runnable), then the slot record and check 1 to 3 as plan checks, then L2 data, then L3. L2 and L3 fixtures are written only when checks pass on L1-sized slots.

## Not decided
Whether holes are marked in source (comment markers the harness parses) or kept in a side file. Recommendation: side file, so the skeleton stays valid source.

## Corrections (Opus review, 2026-12-02)
A typed placeholder does not exist in JavaScript or Python. Compiling after each fill in plan order serialises the fillers. A slot should be a canvas anchor,
so that slots and claims name one target.
