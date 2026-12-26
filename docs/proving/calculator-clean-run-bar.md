# What a clean run of the small calculator means

Fixed on 2026-12-22 (owner), before the run it judges. All four must hold.

1. **The harness's own run:** the plan passes review without being held; every item is accepted without repeating work already accepted; integration, validation,
   enhancement and the final review all run.
2. **Usage test:** [calculator-tiny.accept.mjs](../../validation/plan_bench/requests/calculator-tiny.accept.mjs) passes on the delivered product. Its criteria come
   from the request alone, and it shares no code with the harness's browser helper or server. For the Qt calculator it is
   [calculator-qt.accept.py](../../validation/plan_bench/requests/calculator-qt.accept.py), on the same terms.
3. **Hands-on use:** someone uses the delivered page in a real browser outside both drivers, including keyboard only and a phone-sized window.
4. **Our review:** a fresh subagent that did not steer the run reads the plan, cards, code and tests against the request and the scope level; findings become harness
   fixes, not hand edits of the product.

A run steered or edited by hand does not count. A failed bar names which of the four failed and why.
