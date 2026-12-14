const assert = require("node:assert");
const { applyDiscount } = require("./discount");
const { addTax } = require("./tax");
const { formatReceipt } = require("./receipt");

assert.strictEqual(applyDiscount(1999, "SAVE10"), 1800);
assert.strictEqual(applyDiscount(300, "FIVEOFF"), 0);
assert.strictEqual(applyDiscount(1000, "FIVEOFF"), 500);
assert.strictEqual(applyDiscount(1001, "HALF"), 501);
assert.strictEqual(applyDiscount(1000, "NOPE"), 1000);
assert.strictEqual(applyDiscount(1000, undefined), 1000);

assert.strictEqual(addTax(1000, 0.2), 1200);
assert.strictEqual(addTax(1005, 0.1), 1106);
assert.strictEqual(addTax(1000, 0), 1000);
assert.strictEqual(addTax(1000, -0.5), 1000);

assert.strictEqual(
  formatReceipt([{ name: "pen", qty: 3, unit: 150 }, { name: "ink", qty: 1, unit: 5 }], 455),
  "pen x3 $4.50\nink x1 $0.05\nTOTAL $4.55"
);
assert.strictEqual(formatReceipt([], 0), "TOTAL $0.00");
console.log("ok");
