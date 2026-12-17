"use strict";

const TICK = 1 / 120;

function checkPlayableTennis({ game, frame, hashes = {}, canvas } = {}) {
  const createGame = globalThis.createTennisGame;
  game ||= createGame();
  const playableGame = game;

  const assert = {
    ok(condition, detail) { if (!condition) throw new Error(detail || "Tennis check failed"); },
    equal(actual, expected, detail) {
      assert.ok(actual === expected, (detail ? detail + " · " : "") + "Expected " + expected + ", got " + actual);
    },
    match(actual, pattern) { assert.ok(pattern.test(actual), "Expected " + pattern + " in " + actual); },
  };

  function send(target, type, key) {
    if (canvas && target === game) {
      const character = key === "Space" ? " " : key;
      const code = key.length === 1 && key !== " " ? "Key" + key.toUpperCase() : key === " " ? "Space" : key;
      const { KeyboardEvent } = canvas.ownerDocument.defaultView;
      canvas.dispatchEvent(new KeyboardEvent(type, { key: character, code, bubbles: true, cancelable: true }));
    } else if (type === "keydown") {
      target.keyDown(key);
    } else {
      target.keyUp(key);
    }
  }

  let rallyPng;
  let drewRally = false;

  function checkpoint(label) {
    frame?.(game.state, label);
    if (!frame || !canvas) return;
    const owner = canvas.ownerDocument;
    assert.equal(owner.querySelector("#near-score").textContent, game.state.score.playerLabel, "Visible near score");
    assert.equal(owner.querySelector("#far-score").textContent, game.state.score.opponentLabel, "Visible opponent score");
    const png = canvas.toDataURL("image/png").split(",")[1];
    assert.ok(png?.length > 0, "Canvas did not produce a PNG");
    let hash = 2166136261;
    for (let index = 0; index < png.length; index++) {
      hash = Math.imul(hash ^ png.charCodeAt(index), 16777619);
    }
    hashes[label] = (hash >>> 0).toString(16).padStart(8, "0");
    if (label === "rally") rallyPng = png;
  }

  function tap(target, key) {
    send(target, "keydown", key);
    send(target, "keyup", key);
  }

  function stepUntil(game, condition, keysForFrame = () => [], frames = 3600) {
    for (let frame = 0; frame < frames && !condition(); frame++) {
      const keys = keysForFrame();
      keys.forEach(key => send(game, "keydown", key));
      game.step(TICK);
      keys.forEach(key => send(game, "keyup", key));
    }
    assert.ok(condition(), "Expected the simulated match to reach the requested state");
  }

  function playPoint(game, returnShots) {
    const state = game.state;
    tap(game, "Space");
    assert.equal(state.phase, "rally");
    stepUntil(game, () => state.phase !== "rally", () => {
      if (!returnShots) return [];
      if (game === playableGame && state.hits >= 3 && !drewRally) {
        drewRally = true;
        checkpoint("rally");
      }
      const { ball, player, opponent } = state;
      const incoming = ball.hitter === "opponent";
      const targetZ = 5.2;
      const arrival = incoming ? Math.max(0, (targetZ - ball.z) / ball.vz) : 0;
      const targetX = incoming ? ball.x + arrival * ball.vx : 0;
      if (incoming && ball.z > 0.25 && ball.y > 0.16 && ball.y < 2.45 &&
          Math.hypot(player.x - ball.x, player.z - ball.z) < 1.35) {
        return [opponent.x > 0 ? "ArrowLeft" : "ArrowRight", "Space"];
      }
      const keys = [];
      if (targetX - player.x > 0.13) keys.push("ArrowRight");
      if (targetX - player.x < -0.13) keys.push("ArrowLeft");
      if (targetZ - player.z < -0.13) keys.push("ArrowUp");
      if (targetZ - player.z > 0.13) keys.push("ArrowDown");
      return keys;
    });
    assert.ok(state.hits >= (returnShots ? 3 : 2), "Serve, AI return and controlled rally");
  }

  const state = game.state;
  checkpoint("initial");
  assert.equal(state.phase, "serve");
  assert.equal(state.score.display, "0–0");
  const startingX = state.player.x;
  stepUntil(game, () => state.player.x > startingX + 0.18, () => ["d"]);
  assert.equal(state.ball.x, state.player.x);
  tap(game, "Enter");
  assert.equal(state.player.x, startingX);
  assert.ok(state.player.z > 0 && state.opponent.z < 0);

  for (const score of ["0–15", "0–30", "0–40"]) {
    playPoint(game, false);
    assert.equal(state.phase, "point");
    assert.equal(state.score.display, score);
  }
  for (const score of ["15–40", "30–40", "Deuce", "Advantage · You"]) {
    playPoint(game, true);
    assert.equal(state.score.display, score);
    if (score === "Deuce") checkpoint("deuce");
  }
  playPoint(game, false);
  assert.equal(state.score.display, "Deuce");
  playPoint(game, true);
  assert.equal(state.score.display, "Advantage · You");
  playPoint(game, true);
  assert.equal(state.score.display, "Game · You");
  assert.equal(state.phase, "game-over");
  assert.equal(state.winner, "player");
  assert.equal(state.score.player, 6);
  assert.equal(state.score.opponent, 4);
  checkpoint("win");
  tap(game, "Enter");
  assert.equal(state.phase, "serve");
  assert.equal(state.winner, null);
  assert.equal(state.score.display, "0–0");
  checkpoint("restarted");

  function wrongSideServe() {
    send(game, "keydown", "ArrowRight");
    tap(game, " ");
    send(game, "keyup", "ArrowRight");
    stepUntil(game, () => state.phase !== "rally");
  }
  wrongSideServe();
  assert.equal(state.phase, "fault");
  assert.match(state.status, /second serve/);
  assert.equal(state.score.display, "0–0");
  wrongSideServe();
  assert.equal(state.phase, "point");
  assert.match(state.status, /Double fault/);
  assert.equal(state.score.display, "0–15");

  tap(game, "Enter");
  tap(game, "Space");
  stepUntil(game, () => state.ball.hitter === "opponent");
  stepUntil(game, () => state.phase === "point" || state.ball.hitter === "player", () => {
    const { ball, player } = state;
    if (ball.z > 0.25 && ball.y > 0.16 && ball.y < 2.45 && player.x < -2.73 &&
        Math.hypot(player.x - ball.x, player.z - ball.z) < 1.58) {
      return ["ArrowLeft", "Space"];
    }
    const keys = [];
    if (player.x > -2.86) keys.push("ArrowLeft");
    if (player.z > 7.05) keys.push("ArrowUp");
    return keys;
  });
  assert.equal(state.ball.hitter, "player", "Player should make a deliberately wide return");
  stepUntil(game, () => state.phase === "point");
  assert.match(state.status, /Out/);
  assert.equal(state.score.display, "0–15");

  tap(game, "Enter");
  for (let point = 0; point < 4; point++) playPoint(game, false);
  assert.equal(state.phase, "game-over");
  assert.equal(state.winner, "opponent");
  assert.equal(state.score.display, "Game · CPU");

  tap(game, "Enter");
  checkpoint("final");
  if (frame && canvas) {
    assert.ok(hashes.rally !== hashes.initial, "Rally frame has the same pixels as the serve frame");
  }
  const result = {
    passed: true,
    hashes,
    results: {
      movement: true, serve: true, rally: true, playerWin: "6–4", cpuWin: "0–4",
      deuce: true, advantageReset: true, lineFault: true, doubleFault: true, restart: true,
    },
  };
  const proof = canvas?.ownerDocument.querySelector("#proof");
  if (proof) {
    proof.dataset.result = JSON.stringify(result);
    if (rallyPng) proof.dataset.png = rallyPng;
  }
  return result;
}

globalThis.checkPlayableTennis = checkPlayableTennis;
if (typeof module === "object" && module.exports) {
  require("./game.js");
  module.exports = { checkPlayableTennis };
  if (require.main === module) {
    checkPlayableTennis();
    console.log("Tennis keyboard checks passed: movement, serve, rally, line fault, double fault, deuce, advantage, game and restart");
  }
}
