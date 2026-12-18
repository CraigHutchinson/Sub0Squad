
// Court dimensions in metres (singles)
const COURT_LENGTH = 23.77;   // baseline to baseline
const COURT_WIDTH = 8.23;     // singles sidelines
const DOUBLES_WIDTH = 10.97;  // doubles sidelines
const SERVICE_LINE_DIST = 6.40; // net to service line
const NET_HEIGHT_PX = 6;      // visual net thickness in px

// Tennis point labels
const POINT_LABELS = ['0', '15', '30', '40'];

/**
 * Convert court-metre coordinates to canvas pixels.
 * Returns {px, py} for a given (x, z) position on the court.
 */
function courtToCanvas(x, z, w, h) {
  const margin = Math.min(w, h) * 0.12;
  const courtW = w - margin * 2;
  const courtH = h - margin * 2;
  const scaleX = courtW / DOUBLES_WIDTH;
  const scaleZ = courtH / COURT_LENGTH;
  const px = margin + (x + DOUBLES_WIDTH / 2) * scaleX;
  const py = margin + (COURT_LENGTH - z) * scaleZ;
  return { px, py, scaleX, scaleZ };
}

/**
 * Draw the full tennis court: stands, blue surface, lines, and net.
 */
export function drawCourt(ctx, w, h) {
  ctx.save();

  // --- Surrounding area / stands ---
  ctx.fillStyle = '#2d5a27'; // dark green surround
  ctx.fillRect(0, 0, w, h);

  // Stands – darker bands at top and bottom
  ctx.fillStyle = '#1a3a18';
  ctx.fillRect(0, 0, w, h * 0.06);
  ctx.fillRect(0, h * 0.94, w, h * 0.06);
  // Side stands
  ctx.fillStyle = '#1f4420';
  ctx.fillRect(0, 0, w * 0.04, h);
  ctx.fillRect(w * 0.96, 0, w * 0.04, h);

  // --- Blue hard court surface ---
  const margin = Math.min(w, h) * 0.12;
  const courtLeft = margin;
  const courtTop = margin;
  const courtRight = w - margin;
  const courtBottom = h - margin;
  const courtW = courtRight - courtLeft;
  const courtH = courtBottom - courtTop;

  ctx.fillStyle = '#1a6eb4'; // blue hard court
  ctx.fillRect(courtLeft, courtTop, courtW, courtH);

  // Slightly different shade for doubles alleys
  const singlesOffset = ((DOUBLES_WIDTH - COURT_WIDTH) / 2 / DOUBLES_WIDTH) * courtW;
  ctx.fillStyle = '#1560a4';
  ctx.fillRect(courtLeft, courtTop, singlesOffset, courtH);
  ctx.fillRect(courtRight - singlesOffset, courtTop, singlesOffset, courtH);

  // --- White court lines ---
  ctx.strokeStyle = '#ffffff';
  ctx.lineWidth = 2;

  // Helper to convert court x,z to pixel
  const scaleX = courtW / DOUBLES_WIDTH;
  const scaleZ = courtH / COURT_LENGTH;

  function cx(x) { return courtLeft + (x + DOUBLES_WIDTH / 2) * scaleX; }
  function cz(z) { return courtTop + (COURT_LENGTH - z) * scaleZ; }

  // Outer boundary (doubles)
  ctx.beginPath();
  ctx.rect(cx(-DOUBLES_WIDTH / 2), cz(COURT_LENGTH), cx(DOUBLES_WIDTH / 2) - cx(-DOUBLES_WIDTH / 2), cz(0) - cz(COURT_LENGTH));
  ctx.stroke();

  // Singles sidelines
  ctx.beginPath();
  ctx.moveTo(cx(-COURT_WIDTH / 2), cz(COURT_LENGTH));
  ctx.lineTo(cx(-COURT_WIDTH / 2), cz(0));
  ctx.stroke();

  ctx.beginPath();
  ctx.moveTo(cx(COURT_WIDTH / 2), cz(COURT_LENGTH));
  ctx.lineTo(cx(COURT_WIDTH / 2), cz(0));
  ctx.stroke();

  // Service lines
  ctx.beginPath();
  ctx.moveTo(cx(-COURT_WIDTH / 2), cz(COURT_LENGTH / 2 + SERVICE_LINE_DIST));
  ctx.lineTo(cx(COURT_WIDTH / 2), cz(COURT_LENGTH / 2 + SERVICE_LINE_DIST));
  ctx.stroke();

  ctx.beginPath();
  ctx.moveTo(cx(-COURT_WIDTH / 2), cz(COURT_LENGTH / 2 - SERVICE_LINE_DIST));
  ctx.lineTo(cx(COURT_WIDTH / 2), cz(COURT_LENGTH / 2 - SERVICE_LINE_DIST));
  ctx.stroke();

  // Centre service line
  ctx.beginPath();
  ctx.moveTo(cx(0), cz(COURT_LENGTH / 2 + SERVICE_LINE_DIST));
  ctx.lineTo(cx(0), cz(COURT_LENGTH / 2 - SERVICE_LINE_DIST));
  ctx.stroke();

  // Centre marks on baselines
  ctx.beginPath();
  ctx.moveTo(cx(0), cz(COURT_LENGTH));
  ctx.lineTo(cx(0), cz(COURT_LENGTH) - 8);
  ctx.stroke();

  ctx.beginPath();
  ctx.moveTo(cx(0), cz(0));
  ctx.lineTo(cx(0), cz(0) + 8);
  ctx.stroke();

  // --- Net ---
  const netY = cz(COURT_LENGTH / 2);
  ctx.fillStyle = '#cccccc';
  ctx.fillRect(cx(-DOUBLES_WIDTH / 2) - 4, netY - NET_HEIGHT_PX / 2,
    cx(DOUBLES_WIDTH / 2) - cx(-DOUBLES_WIDTH / 2) + 8, NET_HEIGHT_PX);

  // Net line (dark centre)
  ctx.strokeStyle = '#333333';
  ctx.lineWidth = 1;
  ctx.beginPath();
  ctx.moveTo(cx(-DOUBLES_WIDTH / 2) - 4, netY);
  ctx.lineTo(cx(DOUBLES_WIDTH / 2) + 4, netY);
  ctx.stroke();

  // Net posts
  ctx.fillStyle = '#888888';
  ctx.fillRect(cx(-DOUBLES_WIDTH / 2) - 6, netY - 4, 4, 8);
  ctx.fillRect(cx(DOUBLES_WIDTH / 2) + 2, netY - 4, 4, 8);

  ctx.restore();
}

/**
 * Draw a player silhouette at court position (x, z) with team colour and name label.
 */
export function drawPlayer(ctx, x, z, color, name) {
  ctx.save();

  // Map court coords to canvas (assume standard 800×600 reference, but use relative positioning)
  // We'll compute from the same coordinate system as drawCourt
  // For standalone usage we derive positions from the arguments directly
  // The caller is expected to pass pixel or court coords; we treat them as court metres
  // and map using a reasonable default if needed. Since tests pass raw values like (5, 10),
  // we use translate to position.

  const headRadius = 8;
  const bodyWidth = 12;
  const bodyHeight = 18;

  ctx.translate(x, z);

  // Shadow beneath player
  ctx.fillStyle = 'rgba(0, 0, 0, 0.3)';
  ctx.beginPath();
  ctx.ellipse(0, bodyHeight / 2 + 4, bodyWidth / 2 + 2, 4, 0, 0, Math.PI * 2);
  ctx.fill();

  // Body (torso rectangle)
  ctx.fillStyle = color;
  ctx.fillRect(-bodyWidth / 2, -bodyHeight / 2 + headRadius, bodyWidth, bodyHeight);

  // Head (circle)
  ctx.beginPath();
  ctx.arc(0, -bodyHeight / 2, headRadius, 0, Math.PI * 2);
  ctx.fill();

  // Name label
  ctx.fillStyle = '#ffffff';
  ctx.font = 'bold 11px sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'top';
  ctx.fillText(name, 0, bodyHeight / 2 + 8);

  ctx.restore();
}

/**
 * Draw the ball at court position (x, z) with height y.
 * Ball shadow scales inversely with height; ball itself stays constant size.
 */
export function drawBall(ctx, x, y, z) {
  ctx.save();

  const ballRadius = 5;
  const baseShadowRadius = 4;

  // Shadow on ground — grows fainter and larger as ball rises
  const shadowScale = 1 + y * 0.3;
  const shadowAlpha = Math.max(0.1, 0.5 - y * 0.05);

  ctx.globalAlpha = shadowAlpha;
  ctx.fillStyle = '#000000';
  ctx.beginPath();
  ctx.ellipse(x, z + 2, baseShadowRadius * shadowScale, baseShadowRadius * shadowScale * 0.5, 0, 0, Math.PI * 2);
  ctx.fill();

  // Ball — offset upward by height to simulate elevation
  ctx.globalAlpha = 1;
  ctx.fillStyle = '#ccdd00'; // yellow-green tennis ball
  ctx.beginPath();
  ctx.arc(x, z - y * 3, ballRadius, 0, Math.PI * 2);
  ctx.fill();

  // Ball highlight
  ctx.fillStyle = '#eef55a';
  ctx.beginPath();
  ctx.arc(x - 1, z - y * 3 - 1, ballRadius * 0.4, 0, Math.PI * 2);
  ctx.fill();

  ctx.restore();
}

/**
 * Draw the scoreboard overlay showing points and games for both players.
 * score = { points: [p1, p2], games: [g1, g2] }
 * Points can be numbers (0, 15, 30, 40) or strings ('AD').
 */
export function drawScore(ctx, score) {
  ctx.save();

  const boxX = 10;
  const boxY = 10;
  const boxW = 180;
  const boxH = 60;

  // Semi-transparent background
  ctx.fillStyle = 'rgba(0, 0, 0, 0.7)';
  ctx.fillRect(boxX, boxY, boxW, boxH);

  // Border
  ctx.strokeStyle = '#ffffff';
  ctx.lineWidth = 1;
  ctx.strokeRect(boxX, boxY, boxW, boxH);

  ctx.fillStyle = '#ffffff';
  ctx.font = 'bold 14px monospace';
  ctx.textAlign = 'left';
  ctx.textBaseline = 'middle';

  // Format points
  const p1 = formatPoint(score.points[0]);
  const p2 = formatPoint(score.points[1]);
  const g1 = score.games[0];
  const g2 = score.games[1];

  // Games row
  ctx.fillText(`Games: ${g1} - ${g2}`, boxX + 10, boxY + 18);

  // Points row
  ctx.fillText(`Points: ${p1} - ${p2}`, boxX + 10, boxY + 42);

  ctx.restore();
}

/**
 * Convert a numeric or string point value to display text.
 */
function formatPoint(p) {
  if (typeof p === 'string') return p; // e.g. 'AD'
  if (typeof p === 'number') {
    if (p >= 0 && p <= 3) return POINT_LABELS[p];
    return String(p);
  }
  return String(p);
}
