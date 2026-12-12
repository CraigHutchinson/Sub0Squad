# Recorded-reply cases (block 1 of docs/proving/block-proving-grounds.md)

This directory preserves the historical copies from the original proving ground. `test_blocks` and
`sub0squad block run --block 1` read their fixtures from the Sub0Canvas checkout selected by CMake.
New protocol cases belong in that checkout. [Sub0Canvas recorded replies](https://github.com/CraigHutchinson/Sub0Canvas/tree/main/fixtures/replies)

One `.case` file is one reply (or a reply cut off at the token limit and its continuations) with the files before and the outcome that must follow. They are
the original inputs; every reply form the workers use has a case, and every malformed reply must be refused with a
named error and change nothing. The cases are written after the reply shapes seen on the real runs (docs/proving/interventions.md rows 4, 5, 8, 29, 34, 35, 36); they are
not byte-for-byte captures. Add a case whenever a run shows a new shape.

```
# name: lines-edit
# classic: yes                 (the classic applier `applyEdits` must agree)
# expect-error: text           (the reply must be refused with a message containing this; nothing changes)
# expect-reads: 2              (the reply holds only read requests, this many)
# allowed: a b                 (the files the worker may write; default: those of base and want)
--- base <path>                (a file before; several allowed)
--- reply [cut]                (a reply; `cut` marks one that ended at the token limit, the next reply continues it)
--- want <path>                (a file after)
```
A section's text runs to the next `--- ` line; a reply loses its final newline (a cut-off reply ends mid-line).
