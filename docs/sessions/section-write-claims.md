# Per-section write claims in the fork executor (B3): design

Status: design only, nothing built.

## The problem
The fork executor runs one conversation per section against one shared file and one shared canvas-events store. Sub0Canvas's claims API (`claims.hpp`) assumes one holder per claimed block. Today the fork serialises section commits itself, so two sections can never write at once and a claim would add nothing but a record. A claim matters only if sections run in parallel, or if a later pass (integration, a repair) may touch a section another holder is working on.

## What a claim would give
* A seeded conflict (two holders for one section) refused with the holder named (B3 in `canvas-backbone-adoption.md`).
* The holder visible in the `orchestration` item for the section (owner = the claim), so status and the portal can say who is writing what.

## Proposal
1. Claim at section start, release at commit or give-up, recorded as events in the store (the store is off by default, so claims are too).
2. One claim holder id per section conversation: `<item>/<section>/<attempt>`.
3. A second claim on a held section is refused and recorded as a refused event; the caller waits or gives up, never overwrites.
4. Parallel sections stay out of scope until the slot model (GW12 L2/L3) exists; with serial commits the only conflict the claims can catch is a bug, and that is the test: a seeded second writer is refused.

## Not decided
Whether a claim should expire (a crashed holder blocks the section until the run ends). Recommendation: no expiry inside a run; a resumed run releases claims whose attempt directory has no live job.
