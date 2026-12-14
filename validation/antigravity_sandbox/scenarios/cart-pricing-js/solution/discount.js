function applyDiscount(subtotal, code) {
  if (code === "SAVE10") return subtotal - Math.floor(subtotal * 0.1);
  if (code === "FIVEOFF") return Math.max(0, subtotal - 500);
  if (code === "HALF") return Math.ceil(subtotal / 2);
  return subtotal;
}

module.exports = { applyDiscount };
