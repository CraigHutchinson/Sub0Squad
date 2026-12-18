import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createMatch, tickMatch } from '../src/engine.js';

test('a legal first bounce remains a winner even when the ball escapes the court after it', () => {
  const match = createMatch({ name: 'Server', ai: false, skill: 0.9 }, { name: 'Receiver', ai: false, skill: 0.2 });
  const rng = () => 0.7;
  tickMatch(match, rng, 1 / 60, { swing: true });
  assert.equal(match.lastHitter, 0);
  let landed = null;
  for (let i = 0; i < 420 && match.points[0] + match.points[1] === 0; i++) {
    const descending = match.ball.vy < 0;
    tickMatch(match, rng, 1 / 60);
    if (!landed && descending && match.ball.vy > 0) {
      landed = { x: match.ball.x, z: match.ball.z };
    }
  }
  assert.ok(landed, 'the serve clears the net and lands');
  assert.ok(Math.abs(landed.x) <= 4.115 && landed.z > 11.885 && landed.z <= 17.835,
    'the first bounce is in the opposite service depth');
  assert.deepEqual(match.points, [1, 0], 'the receiver misses the legal serve');
});
