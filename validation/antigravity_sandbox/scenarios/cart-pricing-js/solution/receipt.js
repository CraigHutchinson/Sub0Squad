function money(c) {
  return "$" + Math.floor(c / 100) + "." + String(c % 100).padStart(2, "0");
}

function formatReceipt(lines, total) {
  const rows = lines.map((l) => `${l.name} x${l.qty} ${money(l.qty * l.unit)}`);
  rows.push(`TOTAL ${money(total)}`);
  return rows.join("\n");
}

module.exports = { formatReceipt };
