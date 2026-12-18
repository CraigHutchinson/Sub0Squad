/* ═══════════════════════════════════════════════════════════════
   Tennis Championship – Deterministic Match Engine
   Pure logic, no DOM. Court dimensions in metres.
   ═══════════════════════════════════════════════════════════════ */

// ── Court constants ──────────────────────────────────────────────
const COURT_HALF_X = 4.115;
const BASELINE_A   = 0;
const BASELINE_B   = 23.77;
const NET_Z        = 11.885;
const NET_HEIGHT   = 0.91;
const GRAVITY      = 9.81;
const BALL_RADIUS  = 0.033;
const SERVICE_BOX_DEPTH = 5.95;
const SERVICE_BOX_HALF_X = 2.06;
const PLAYER_SPEED = 6.0;
const SWING_RANGE  = 1.8;
const HIT_POWER    = 12.0;
const SERVE_SPEED  = 14.0;
const BOUNCE_DAMPING = 0.65;

// ── RNG ──────────────────────────────────────────────────────────
export function createRng(seed) {
  let s = seed | 0;
  if (s === 0) s = 1;
  return function () {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return ((s >>> 0) / 4294967296);
  };
}

// ── Player helpers ───────────────────────────────────────────────
function makePlayerState(desc, side) {
  const baseZ = side === 0 ? BASELINE_A : BASELINE_B;
  return {
    desc,
    side,
    x: 0,
    z: baseZ,
    hasHit: false,
    triedShot: -1,
    swinging: false,
    swingTimer: 0
  };
}

// ── createMatch ──────────────────────────────────────────────────
export function createMatch(p1, p2) {
  const match = {
    players: [p1, p2],
    points: [0, 0],
    games: [0, 0],
    ball: { x: 0, y: 1.0, z: BASELINE_A + 0.5, vx: 0, vy: 0, vz: 0 },
    phase: 'serve',
    server: 0,
    hitCount: 0,
    finished: false,
    winner: null,
    lastHitter: null,
    _players: [makePlayerState(p1, 0), makePlayerState(p2, 1)],
    _lastBounceSide: -1,
    _ballCrossedNet: false,
    _pointPauseTimer: 0,
    _serveTimer: 0
  };
  resetForServe(match);
  return match;
}

function resetForServe(match) {
  const srv = match.server;
  const ps = match._players[srv];
  const rp = match._players[1 - srv];
  ps.x = 0;
  ps.z = srv === 0 ? BASELINE_A - 0.5 : BASELINE_B + 0.5;
  ps.hasHit = false;
  ps.triedShot = -1;
  ps.swinging = false;
  ps.swingTimer = 0;
  rp.x = 0;
  rp.z = rp.side === 0 ? BASELINE_A + 1.0 : BASELINE_B - 1.0;
  rp.hasHit = false;
  rp.triedShot = -1;
  rp.swinging = false;
  rp.swingTimer = 0;
  match.ball.x = ps.x;
  match.ball.y = 1.5;
  match.ball.z = ps.z;
  match.ball.vx = 0;
  match.ball.vy = 0;
  match.ball.vz = 0;
  match.phase = 'serve';
  match.hitCount = 0;
  match.lastHitter = null;
  match._ballCrossedNet = false;
  match._lastBounceSide = -1;
  match._serveTimer = 0;
}

// ── scorePoint ───────────────────────────────────────────────────
export function scorePoint(match, side) {
  if (match.finished) return;
  match.points[side]++;
  const p0 = match.points[0];
  const p1 = match.points[1];
  if (p0 >= 4 || p1 >= 4) {
    const diff = Math.abs(p0 - p1);
    if (diff >= 2) {
      const gameWinner = p0 > p1 ? 0 : 1;
      match.games[gameWinner]++;
      match.points[0] = 0;
      match.points[1] = 0;
      match.server = 1 - match.server;
      if (match.games[gameWinner] >= 2) {
        match.finished = true;
        match.winner = gameWinner;
      }
    }
  }
}

// ── isMatchOver ──────────────────────────────────────────────────
export function isMatchOver(match) {
  return match.finished;
}

// ── getMatchWinner ───────────────────────────────────────────────
export function getMatchWinner(match) {
  if (!match.finished) return null;
  return match.winner;
}

// ── Physics helpers ──────────────────────────────────────────────
function isInCourt(x, z) {
  return Math.abs(x) <= COURT_HALF_X && z >= BASELINE_A && z <= BASELINE_B;
}

function whichSide(z) {
  return z < NET_Z ? 0 : 1;
}

// ── Ball trajectory computation ──────────────────────────────────
function computeTrajectory(ballX, ballY, ballZ, targetX, targetZ, speed) {
  const dx = targetX - ballX;
  const dz = targetZ - ballZ;
  const distance = Math.hypot(dx, dz);
  if (distance < 0.01) return null;

  let duration = distance / (speed * 0.9);
  const netFraction = (NET_Z - ballZ) / dz;
  if (netFraction > 0 && netFraction < 1) {
    const baselineHeight = ballY * (1 - netFraction) + BALL_RADIUS * netFraction;
    const clearance = NET_HEIGHT + BALL_RADIUS + 0.16 - baselineHeight;
    if (clearance > 0) {
      const netDuration = Math.sqrt(2 * clearance / (GRAVITY * netFraction * (1 - netFraction)));
      duration = Math.max(duration, netDuration);
    }
  }
  return {
    vx: dx / duration,
    vy: (BALL_RADIUS - ballY) / duration + 0.5 * GRAVITY * duration,
    vz: dz / duration
  };
}

// ── AI serve ─────────────────────────────────────────────────────
function aiDoServe(player, match, rng) {
  const skill = player.desc.skill || 0.5;
  const srv = player.side;
  const sign = srv === 0 ? 1 : -1;

  const targetX = (rng() - 0.5) * SERVICE_BOX_HALF_X * 1.2 * skill;
  const clampedX = Math.max(-SERVICE_BOX_HALF_X * 0.85,
                   Math.min(SERVICE_BOX_HALF_X * 0.85, targetX));
  const targetZ = NET_Z + sign * (1.5 + rng() * (SERVICE_BOX_DEPTH - 2.5));

  const speed = SERVE_SPEED * (0.8 + skill * 0.4);
  const traj = computeTrajectory(
    match.ball.x, match.ball.y, match.ball.z,
    clampedX, targetZ, speed
  );
  if (!traj) return;


  match.ball.vx = traj.vx;
  match.ball.vy = traj.vy;
  match.ball.vz = traj.vz;
  match.phase = 'rally';
  match.hitCount++;
  match.lastHitter = srv;
  player.hasHit = true;
  match._ballCrossedNet = false;
  match._lastBounceSide = -1;
}

// ── AI return ────────────────────────────────────────────────────
function aiDoReturn(player, match, rng) {
  const skill = player.desc.skill || 0.5;
  const oppSide = 1 - player.side;
  const sign = oppSide === 0 ? -1 : 1;

  const targetX = (rng() - 0.5) * COURT_HALF_X * 1.4 * skill;
  const clampedX = Math.max(-COURT_HALF_X * 0.8,
                   Math.min(COURT_HALF_X * 0.8, targetX));
  const depthRange = BASELINE_B - NET_Z - 2.0;
  const targetZ = NET_Z + sign * (2.0 + rng() * depthRange * skill);

  const speed = HIT_POWER * (0.7 + skill * 0.5);
  const traj = computeTrajectory(
    match.ball.x, match.ball.y, match.ball.z,
    clampedX, targetZ, speed
  );
  if (!traj) return;


  match.ball.vx = traj.vx;
  match.ball.vy = traj.vy;
  match.ball.vz = traj.vz;
  match.hitCount++;
  match.lastHitter = player.side;
  player.hasHit = true;
  match._ballCrossedNet = false;
  match._lastBounceSide = -1;
}

// ── AI movement ──────────────────────────────────────────────────
function aiMoveTowardBall(player, match, dt) {
  const skill = player.desc.skill || 0.5;
  const speed = PLAYER_SPEED * (0.5 + skill * 0.5);
  const dx = match.ball.x - player.x;
  const dz = match.ball.z - player.z;
  const dist = Math.sqrt(dx * dx + dz * dz);
  if (dist > 0.1) {
    player.x += (dx / dist) * speed * dt;
    player.z += (dz / dist) * speed * dt;
  }
  player.x = Math.max(-COURT_HALF_X - 1, Math.min(COURT_HALF_X + 1, player.x));
  if (player.side === 0) {
    player.z = Math.max(BASELINE_A - 2, Math.min(NET_Z - 0.5, player.z));
  } else {
    player.z = Math.min(BASELINE_B + 2, Math.max(NET_Z + 0.5, player.z));
  }
}

// ── AI swing attempt ─────────────────────────────────────────────
function tryAiSwing(player, match, rng) {
  if (player.side === match.lastHitter || player.triedShot === match.hitCount ||
      !match._ballCrossedNet || whichSide(match.ball.z) !== player.side ||
      match.ball.y < BALL_RADIUS || match.ball.y > 2.55 ||
      (match.hitCount === 1 && match._lastBounceSide !== player.side)) {
    return false;
  }

  const distance = Math.hypot(match.ball.x - player.x, match.ball.z - player.z);
  if (distance >= SWING_RANGE) return false;
  // One timing decision per incoming shot; retrying every frame erases the skill difference.
  player.triedShot = match.hitCount;
  const skill = player.desc.skill ?? 0.5;
  if (rng() >= 0.2 + skill * 0.8) return false;
  aiDoReturn(player, match, rng);
  return true;
}

// ── Human input handling ─────────────────────────────────────────
function handleHumanInput(player, match, dt, input) {
  const speed = PLAYER_SPEED * (0.5 + (player.desc.skill || 0.5) * 0.5);
  const mx = (input.moveX || 0);
  const mz = (input.moveZ || 0);
  player.x += mx * speed * dt;
  player.z += mz * speed * dt;
  player.x = Math.max(-COURT_HALF_X - 1, Math.min(COURT_HALF_X + 1, player.x));
  if (player.side === 0) {
    player.z = Math.max(BASELINE_A - 2, Math.min(NET_Z - 0.5, player.z));
  } else {
    player.z = Math.min(BASELINE_B + 2, Math.max(NET_Z + 0.5, player.z));
  }
  if (input.swing && !player.hasHit) {
    const dx = match.ball.x - player.x;
    const dz = match.ball.z - player.z;
    const dist = Math.sqrt(dx * dx + dz * dz);
    if (dist < SWING_RANGE) {
      const skill = player.desc.skill || 0.5;
      const oppSide = 1 - player.side;
      const sign = oppSide === 0 ? -1 : 1;
      const targetZ = NET_Z + sign * 5.0;
      const targetX = 0;
      const spd = HIT_POWER * (0.7 + skill * 0.5);
      const traj = computeTrajectory(
        match.ball.x, match.ball.y, match.ball.z,
        targetX, targetZ, spd
      );
      if (traj) {
        match.ball.vx = traj.vx;
        match.ball.vy = traj.vy;
        match.ball.vz = traj.vz;
        match.hitCount++;
        match.lastHitter = player.side;
        player.hasHit = true;
        match._ballCrossedNet = false;
        match._lastBounceSide = -1;
      }
    }
  }
}

// ── Point resolution ─────────────────────────────────────────────
function awardPointTo(match, side) {
  scorePoint(match, side);
  if (!match.finished) {
    match.phase = 'between_points';
    match._pointPauseTimer = 0.5;
  }
}

// ── tickMatch ────────────────────────────────────────────────────
export function tickMatch(match, rng, dt, input = {}) {
  if (match.finished) return;
  if (dt <= 0) return;

  if (match.phase === 'between_points') {
    match._pointPauseTimer -= dt;
    if (match._pointPauseTimer <= 0) {
      resetForServe(match);
    }
    return;
  }

  // ── Serve phase ──
  if (match.phase === 'serve') {
    match._serveTimer += dt;
    const serverPlayer = match._players[match.server];

    if (serverPlayer.desc.ai) {
      if (match._serveTimer > 0.3) {
        aiDoServe(serverPlayer, match, rng);
      }
    } else {
      if (input.swing) {
        const skill = serverPlayer.desc.skill || 0.5;
        const srv = match.server;
        const sign = srv === 0 ? 1 : -1;
        const targetZ = NET_Z + sign * (1.5 + rng() * (SERVICE_BOX_DEPTH - 2.5));
        const targetX = (rng() - 0.5) * SERVICE_BOX_HALF_X * skill;
        const speed = SERVE_SPEED * (0.8 + skill * 0.4);
        const traj = computeTrajectory(
          match.ball.x, match.ball.y, match.ball.z,
          targetX, targetZ, speed
        );
        if (traj) {
          match.ball.vx = traj.vx;
          match.ball.vy = traj.vy;
          match.ball.vz = traj.vz;
          match.phase = 'rally';
          match.hitCount++;
          match.lastHitter = srv;
          serverPlayer.hasHit = true;
          match._ballCrossedNet = false;
          match._lastBounceSide = -1;
        }
      }
      handleHumanInput(serverPlayer, match, dt, input);
    }
    return;
  }

  // ── Rally phase ──
  for (let i = 0; i < 2; i++) {
    const pl = match._players[i];
    if (pl.desc.ai) {
      aiMoveTowardBall(pl, match, dt);
    }
  }

  if (!match._players[0].desc.ai) {
    handleHumanInput(match._players[0], match, dt, input);
  }

  for (let i = 0; i < 2; i++) {
    const pl = match._players[i];
    if (pl.desc.ai && match.phase === 'rally') {
      tryAiSwing(pl, match, rng);
    }
  }

  // ── Ball physics ──
  const prevZ = match.ball.z;
  const prevY = match.ball.y;
  const prevVy = match.ball.vy;

  match.ball.x += match.ball.vx * dt;
  match.ball.y += prevVy * dt - 0.5 * GRAVITY * dt * dt;
  match.ball.z += match.ball.vz * dt;
  match.ball.vy -= GRAVITY * dt;

  // ── Net collision ──
  if ((prevZ < NET_Z && match.ball.z >= NET_Z) || (prevZ > NET_Z && match.ball.z <= NET_Z)) {
    const crossingTime = dt * (NET_Z - prevZ) / (match.ball.z - prevZ);
    const crossingHeight = prevY + prevVy * crossingTime - 0.5 * GRAVITY * crossingTime * crossingTime;
    if (crossingHeight < NET_HEIGHT + BALL_RADIUS) {
      const hitter = match.lastHitter;
      if (hitter != null) {
        awardPointTo(match, 1 - hitter);
      } else {
        awardPointTo(match, 1 - match.server);
      }
      return;
    }
    match._ballCrossedNet = true;
  }

  // ── Ground bounce ──
  if (match.ball.y <= BALL_RADIUS) {
    match.ball.y = BALL_RADIUS;
    match.ball.vy = Math.abs(match.ball.vy) * BOUNCE_DAMPING;

    const bounceSide = whichSide(match.ball.z);
    const lastHitter = match.lastHitter;
    if (match._lastBounceSide !== -1) {
      awardPointTo(match, lastHitter ?? match.server);
      return;
    }

    if (!match._ballCrossedNet) {
      if (lastHitter != null) {
        awardPointTo(match, 1 - lastHitter);
      } else {
        awardPointTo(match, 1 - match.server);
      }
      return;
    }

    const receiverSide = lastHitter != null ? 1 - lastHitter : 1 - match.server;
    const inCourt = isInCourt(match.ball.x, match.ball.z);
    const onCorrectSide = bounceSide === receiverSide;

    if (!inCourt || !onCorrectSide) {
      awardPointTo(match, receiverSide);
      return;
    }

    const receiverPlayer = match._players[receiverSide];
    receiverPlayer.hasHit = false;

    match._lastBounceSide = bounceSide;
  }

  // A playable first bounce makes a subsequent escape a missed return, not an out shot.
  if (Math.abs(match.ball.x) > COURT_HALF_X + 3 || match.ball.z < -5 || match.ball.z > BASELINE_B + 5) {
    const hitter = match.lastHitter ?? match.server;
    awardPointTo(match, match._lastBounceSide === -1 ? 1 - hitter : hitter);
  }
}

// ── Tournament ───────────────────────────────────────────────────
export function createTournament(names, opts = {}) {
  const spectator = !!opts.spectator;
  const humanName = names[0];
  const opponents = names.slice(1); // up to 3 opponents for QF/SF/Final

  const t = {
    names: [...names],
    humanName,
    spectator,
    round: 0,
    results: [],
    eliminated: false,
    champion: null,
    currentMatch: { player1: humanName, player2: opponents[0] },
    _opponents: opponents
  };
  return t;
}

export function advanceTournament(t, matchResult) {
  const { player1, player2, winner } = matchResult;

  t.results.push({ player1, player2, winner, round: t.round });

  if (t.spectator) {
    // In spectator mode, the winner progresses through all rounds
    if (t.round >= 2) {
      // Final round done
      t.champion = winner;
      t.currentMatch = null;
    } else {
      // Advance to next round with next opponent
      t.round++;
      const nextOpponent = t._opponents[t.round];
      if (nextOpponent) {
        t.currentMatch = { player1: winner, player2: nextOpponent };
      } else {
        t.champion = winner;
        t.currentMatch = null;
      }
    }
  } else {
    // Player mode
    if (winner !== t.humanName) {
      // Human lost – eliminated
      t.eliminated = true;
      t.currentMatch = null;
    } else {
      // Human won
      if (t.round >= 2) {
        // Final won
        t.champion = t.humanName;
        t.currentMatch = null;
      } else {
        t.round++;
        const nextOpponent = t._opponents[t.round];
        if (nextOpponent) {
          t.currentMatch = { player1: t.humanName, player2: nextOpponent };
        } else {
          t.champion = t.humanName;
          t.currentMatch = null;
        }
      }
    }
  }

  return {
    round: t.round,
    champion: t.champion,
    eliminated: t.eliminated
  };
}

export function getTournamentState(t) {
  return {
    round: t.round,
    results: [...t.results],
    eliminated: t.eliminated,
    champion: t.champion,
    currentMatch: t.currentMatch ? { ...t.currentMatch } : null
  };
}
