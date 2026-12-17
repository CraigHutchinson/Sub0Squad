(() => {
  "use strict";

  const HALF_WIDTH = 8.23 / 2;
  const BASELINE = 11.885;
  const SERVICE_LINE = 6.4;
  const GRAVITY = 15;
  const STEP = 1 / 120;
  const clamp = (value, low, high) => Math.min(high, Math.max(low, value));
  const approach = (value, target, amount) => value + clamp(target - value, -amount, amount);
  const normalise = key => key === "Space" || key === "Spacebar" ? " " : key.toLowerCase();

  function createTennisGame() {
    const player = { x: 0, z: 9.2, swing: 0 };
    const opponent = { x: 0, z: -7.4, swing: 0 };
    const ball = { x: 0, y: 1.32, z: 8.8, vx: 0, vy: 0, vz: 0, bounces: 0, hitter: null };
    const state = {
      player, opponent, ball,
      score: { player: 0, opponent: 0, playerLabel: "0", opponentLabel: "0", display: "0–0" },
      phase: "serve", server: "player", status: "", winner: null, time: 0, hits: 0, faults: 0,
    };
    const held = new Set();
    let accumulator = 0;
    let queuedSwing = 0;
    let queuedAim = 0;
    let nextServeAt = 0;
    let serviceDirection = 1;
    let serveInFlight = false;
    let netCrossed = false;
    let landingX = 0;
    let landingZ = 0;
    let pointCount = 0;
    const pressed = (...keys) => keys.some(key => held.has(key));

    function displayScore() {
      const score = state.score;
      const difference = score.player - score.opponent;
      const names = ["0", "15", "30", "40"];
      if (state.winner) {
        score.playerLabel = state.winner === "player" ? "GAME" : "";
        score.opponentLabel = state.winner === "opponent" ? "GAME" : "";
        score.display = state.winner === "player" ? "Game · You" : "Game · CPU";
      } else if (Math.min(score.player, score.opponent) >= 3) {
        score.playerLabel = difference > 0 ? "AD" : "40";
        score.opponentLabel = difference < 0 ? "AD" : "40";
        score.display = difference === 0 ? "Deuce" : (difference > 0 ? "Advantage · You" : "Advantage · CPU");
      } else {
        score.playerLabel = names[score.player];
        score.opponentLabel = names[score.opponent];
        score.display = score.playerLabel + "–" + score.opponentLabel;
      }
    }

    function ready() {
      const side = pointCount % 2 ? -1 : 1;
      Object.assign(player, { x: side * 0.75, z: 11.97, swing: 0 });
      Object.assign(opponent, { x: -side, z: -7.4, swing: 0 });
      Object.assign(ball, { x: player.x, y: 1.72, z: player.z - 0.45, vx: 0, vy: 0, vz: 0, bounces: 0, hitter: null });
      state.phase = "serve";
      state.hits = 0;
      state.status = state.faults ? "Second serve · Space" : "Space to serve";
      serviceDirection = side;
      queuedSwing = 0;
    }

    function restart() {
      held.clear();
      state.score.player = 0;
      state.score.opponent = 0;
      state.winner = null;
      state.faults = 0;
      pointCount = 0;
      displayScore();
      ready();
    }

    function point(winner, reason) {
      state.score[winner] += 1;
      pointCount += 1;
      state.faults = 0;
      const loser = winner === "player" ? "opponent" : "player";
      if (state.score[winner] >= 4 && state.score[winner] - state.score[loser] >= 2) {
        state.winner = winner;
        state.phase = "game-over";
        state.status = (winner === "player" ? "You win" : "CPU wins") + " · Enter to play again";
      } else {
        state.phase = "point";
        state.status = (winner === "player" ? "Point to you" : "Point to CPU") + " · " + reason;
        nextServeAt = state.time + 1.20;
      }
      displayScore();
    }

    function fault(reason) {
      if (serveInFlight && ++state.faults === 1) {
        state.phase = "fault";
        state.status = reason + " · second serve";
        nextServeAt = state.time + 1.20;
      } else {
        const receiver = ball.hitter === "player" ? "opponent" : "player";
        point(receiver, serveInFlight ? "Double fault" : reason);
      }
    }

    function launch(hitter, x, z, duration, serve = false) {
      ball.bounces = 0;
      ball.hitter = hitter;
      ball.vx = (x - ball.x) / duration;
      ball.vz = (z - ball.z) / duration;
      ball.vy = (0.045 - ball.y) / duration + GRAVITY * duration / 2;
      landingX = x;
      landingZ = z;
      serveInFlight = serve;
      netCrossed = false;
      state.hits += 1;
      state.phase = "rally";
      state.status = serve ? "Serve in play" : "Rally · " + state.hits + " shots";
      state[hitter].swing = 1;
    }

    function serve() {
      const directionalServe = pressed("arrowleft", "a") ? -1 : pressed("arrowright", "d") ? 1 : -serviceDirection;
      ball.x = player.x;
      ball.y = 1.72;
      ball.z = player.z - 0.45;
      launch("player", directionalServe * 2.1, -5.45, 1.05, true);
    }

    function canHit(actor, side) {
      return ball.z * side > 0.25 && ball.y > 0.16 && ball.y < 2.45 &&
        Math.hypot(actor.x - ball.x, actor.z - ball.z) < 1.62 &&
        (!serveInFlight || ball.bounces > 0);
    }

    function horizontalInput() {
      return Number(pressed("arrowright", "d")) - Number(pressed("arrowleft", "a"));
    }

    function movePlayer(dt) {
      const dx = horizontalInput();
      const dz = Number(pressed("arrowdown", "s")) - Number(pressed("arrowup", "w"));
      const speed = 8.8 * dt / (dx && dz ? Math.SQRT2 : 1);
      player.x = clamp(player.x + dx * speed, -5.1, 5.1);
      player.z = clamp(player.z + dz * speed, 0.72, BASELINE + 2.5);
    }

    function tick(dt) {
      state.time += dt;
      player.swing = Math.max(0, player.swing - dt * 3.5);
      opponent.swing = Math.max(0, opponent.swing - dt * 3.5);
      if (state.phase === "point" || state.phase === "fault") {
        if (state.time >= nextServeAt) ready();
        return;
      }
      if (state.phase === "serve") {
        const dx = horizontalInput();
        player.x = serviceDirection * clamp(serviceDirection * (player.x + dx * 4.2 * dt), 0.15, HALF_WIDTH);
        ball.x = player.x;
        return;
      }
      if (state.phase !== "rally") return;

      movePlayer(dt);
      queuedSwing = Math.max(0, queuedSwing - dt);
      if (queuedSwing && ball.hitter === "opponent" && canHit(player, 1)) {
        queuedSwing = 0;
        launch("player", queuedAim === 0 ? 0.1 : queuedAim * 3.25 + player.x * 0.32, -8.85, 0.99);
      }

      const receiving = ball.hitter === "player";
      const trackingX = receiving ? clamp(ball.bounces ? ball.x : landingX, -4.45, 4.45) : 0;
      const trackingZ = receiving ? clamp((ball.bounces ? ball.z : landingZ) - 1.0, -12.7, -2.4) : -7.2;
      const trackingSpeed = state.hits > 5 ? 2.5 : 4.6;
      opponent.x = approach(opponent.x, trackingX, trackingSpeed * dt);
      opponent.z = approach(opponent.z, trackingZ, 6.4 * dt);
      if (receiving && ball.bounces && canHit(opponent, -1)) {
        const direction = state.hits % 4 < 2 ? -1 : 1;
        launch("opponent", direction * (state.hits > 3 ? 2.6 : 1.35), 7.55, 1.13);
      }

      const oldZ = ball.z;
      const oldY = ball.y;
      ball.x += ball.vx * dt;
      ball.z += ball.vz * dt;
      ball.y += ball.vy * dt - GRAVITY * dt * dt / 2;
      ball.vy -= GRAVITY * dt;
      if (!netCrossed && (oldZ > 0) !== (ball.z > 0)) {
        netCrossed = true;
        const crossingY = oldY + (ball.y - oldY) * (oldZ / (oldZ - ball.z));
        if (crossingY < 0.914 + 0.045) {
          fault("Net");
          return;
        }
      }
      if (ball.y > 0.045) return;

      ball.y = 0.045;
      ball.bounces += 1;
      if (ball.bounces === 1) {
        const targetSide = ball.hitter === "player" ? -1 : 1;
        const outside = Math.abs(ball.x) > HALF_WIDTH || ball.z * targetSide < 0 ||
          Math.abs(ball.z) > (serveInFlight ? SERVICE_LINE : BASELINE) ||
          (serveInFlight && ball.x * serviceDirection >= 0);
        if (outside) {
          fault(serveInFlight ? "Service fault" : "Out");
          return;
        }
        ball.vy = Math.max(2.7, -ball.vy * 0.54);
        ball.vx *= 0.68;
        ball.vz *= 0.60;
      } else {
        point(ball.hitter, "Second bounce");
      }
    }

    function step(dtSeconds) {
      if (!Number.isFinite(dtSeconds) || dtSeconds <= 0) return;
      accumulator += Math.min(dtSeconds, 0.1);
      while (accumulator >= STEP) {
        tick(STEP);
        accumulator -= STEP;
      }
    }

    function keyDown(input) {
      const key = normalise(input);
      if (held.has(key)) return;
      held.add(key);
      if (key === "enter") {
        restart();
        held.add(key);
      } else if (key === " ") {
        if (state.phase === "point" || state.phase === "fault") ready();
        if (state.phase === "serve") serve();
        else if (state.phase === "rally") {
          queuedSwing = 0.30;
          queuedAim = horizontalInput();
          player.swing = 1;
        }
      }
    }

    function keyUp(key) {
      held.delete(normalise(key));
    }

    restart();
    return { state, step, keyDown, keyUp };
  }

  globalThis.createTennisGame = createTennisGame;
  if (typeof module === "object" && module.exports) module.exports = { createTennisGame };
})();
