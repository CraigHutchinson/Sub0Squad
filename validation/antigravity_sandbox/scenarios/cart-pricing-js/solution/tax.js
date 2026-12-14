function addTax(amount, rate) {
  return rate > 0 ? amount + Math.round(amount * rate) : amount;
}

module.exports = { addTax };
