# Cart pricing design

All amounts are integer cents. Functions are pure and exported with `module.exports` from their own file (`discount.js`, `tax.js`, `receipt.js`). Do not use any package.

## applyDiscount(subtotal, code)

Returns the subtotal after one discount code.

- `"SAVE10"` takes 10% off, rounded down to whole cents (`Math.floor`).
- `"FIVEOFF"` takes 500 off but never below 0.
- `"HALF"` takes 50% off, rounded up (`Math.ceil` of the remaining amount).
- Any other code, including `undefined`, changes nothing.

## addTax(amount, rate)

Returns `amount` (an integer number of cents) plus tax at `rate` (a fraction such as `0.2`), the tax rounded to a whole number of cents with halves rounding up (`Math.round`). A `rate` of 0 or less adds nothing.

## formatReceipt(lines, total)

`lines` is an array of `{ name, qty, unit }` objects (`unit` in cents). Returns a string of one row per line, then a total row, joined with `"\n"`:

- Row: `` `${name} x${qty} ${money(qty * unit)}` ``.
- Total row: `` `TOTAL ${money(total)}` ``.
- `money(c)` is `"$"` followed by dollars and two-digit cents, so `1234` is `"$12.34"` and `5` is `"$0.05"`.
- No lines gives just the total row.
