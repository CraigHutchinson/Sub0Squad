# Scenario: cart-pricing-js

Three workers each implement one JavaScript function (`applyDiscount`, `addTax`, `formatReceipt`) in its own file, from a `design.md` whose headings carry the call signatures
(`## applyDiscount(subtotal, code)`). Node, no dependencies.

- **Defined by data:** `validation/antigravity_sandbox/scenarios/cart-pricing-js/`.
- **Oracle:** `node test.js`; unassigned files must stay byte-identical.
- **Use:** a held-out scenario in a second language. The Python paths of the Canvas server (AST symbol spans) are not exercised; JavaScript goes through the CLI's structural outline.
