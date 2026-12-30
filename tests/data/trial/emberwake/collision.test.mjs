import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage, withPage } from './helpers/browser.mjs';

const TOL = 1e-6;

function approx(a, b) { return Math.abs(a - b) < TOL; }
function vecApprox(v, x, y, z) {
  return approx(v.x, x) && approx(v.y, y) && approx(v.z, z);
}

let page;
before(async () => {
  page = await openPage({
    html: `<!DOCTYPE html><html><head></head><body>
<script type="module">
import { createCollisionSystem } from '/src/app-collision.js';
window.createCollisionSystem = createCollisionSystem;
<\/script>
</body></html>`
  });
});
after(() => page?.close());

// ── Spatial hash insert and query ──────────────────────────────────────

test('insert and query return correct entities within radius', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const entity = { position: { x: 0, y: 0, z: 0 }, boundingCapsule: { radius: 10 } };
    cs.insert(entity);
    const hits = cs.query({ x: 30, y: 0, z: 0 }, 25);
    // distance=30, sum of radii=35 → overlap expected
    return { count: hits.length, hasEntity: hits.some(e => e === entity) };
  });
  assert.equal(result.count >= 1, true, 'query should find at least one entity');
  assert.equal(result.hasEntity, true, 'the inserted entity should be in results');
});

test('query excludes entities outside query radius', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const farEntity = { position: { x: 100, y: 0, z: 0 }, boundingCapsule: { radius: 10 } };
    cs.insert(farEntity);
    // Query far from the entity: distance=100 > 10+25=35
    const hits = cs.query({ x: 0, y: 0, z: 0 }, 25);
    return { hasFar: hits.some(e => e === farEntity) };
  });
  assert.equal(result.hasFar, false, 'entity at distance 100 should not appear in query with radius 25');
});

test('remove eliminates entity from spatial hash', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const ent = { position: { x: 5, y: 5, z: 5 }, boundingCapsule: { radius: 8 } };
    cs.insert(ent);
    const beforeRemove = cs.query({ x: 5, y: 5, z: 5 }, 20);
    const foundBefore = beforeRemove.some(e => e === ent);
    cs.remove(ent);
    const afterRemove = cs.query({ x: 5, y: 5, z: 5 }, 20);
    const foundAfter = afterRemove.some(e => e === ent);
    return { foundBefore, foundAfter };
  });
  assert.equal(result.foundBefore, true, 'entity should be found before removal');
  assert.equal(result.foundAfter, false, 'entity should not be found after removal');
});

// ── Swept-sphere projectile detection ──────────────────────────────────

test('checkSweptSphere detects fast projectile passing through small entity', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const enemy = { position: { x: 0, y: 0, z: -200 }, boundingCapsule: { radius: 5 } };
    const projectile = {
      position: { x: 0, y: 0, z: -190 },
      velocity: { x: 0, y: 0, z: -500 }
    };
    const dt = 1 / 60;
    // Sweep from z=-190 to z≈-198.3; enemy surface at z=-195
    const hit = cs.checkSweptSphere(projectile, [enemy], dt);
    if (!hit) return { hit: false };
    return {
      hit: true,
      isCorrectEntity: hit.entity === enemy,
      pointZ: hit.point ? hit.point.z : null,
      normalZ: hit.normal ? hit.normal.z : null
    };
  });
  assert.equal(result.hit, true, 'swept sphere should detect the enemy');
  assert.equal(result.isCorrectEntity, true, 'hit entity should be the enemy');
  assert.ok(Math.abs(result.pointZ - (-195)) < 1, 'hit point z should be near -195 (enemy surface)');
  assert.ok(Math.abs(result.normalZ - 1) < 0.5, 'normal z should point roughly toward projectile origin (+z)');
});

test('checkSweptSphere returns null when projectile misses all entities', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const enemy = { position: { x: 500, y: 500, z: 500 }, boundingCapsule: { radius: 5 } };
    const projectile = {
      position: { x: 0, y: 0, z: -190 },
      velocity: { x: 0, y: 0, z: -500 }
    };
    const hit = cs.checkSweptSphere(projectile, [enemy], 1 / 60);
    return { isNull: hit === null };
  });
  assert.equal(result.isNull, true, 'should return null when no entity is along the sweep path');
});

test('checkSweptSphere handles multiple entities and returns first hit', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const nearEnemy = { position: { x: 0, y: 0, z: -195 }, boundingCapsule: { radius: 3 } };
    const farEnemy = { position: { x: 0, y: 0, z: -250 }, boundingCapsule: { radius: 5 } };
    const projectile = {
      position: { x: 0, y: 0, z: -190 },
      velocity: { x: 0, y: 0, z: -500 }
    };
    const hit = cs.checkSweptSphere(projectile, [farEnemy, nearEnemy], 1 / 60);
    if (!hit) return { hit: false };
    return { hit: true, isFirstHit: hit.entity === nearEnemy };
  });
  assert.equal(result.hit, true, 'should detect a hit among multiple entities');
  assert.equal(result.isFirstHit, true, 'should return the nearest entity along the sweep');
});

// ── Ship collision with canyon wall slide physics ──────────────────────

test('checkShipCollision returns glancing slideVelocity close to ship speed', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const ship = {
      position: { x: 0, y: 0, z: 0 },
      velocity: { x: 0, y: 0, z: -200 },
      boundingCapsule: { radius: 15 },
      isInvincible: () => false
    };
    const wallProximity = { nearest: 100, direction: { x: 1, y: 0, z: 0 } };
    const res = cs.checkShipCollision(ship, [], wallProximity);
    if (!res.wallHit) return { hasWallHit: false };
    const sv = res.wallHit.slideVelocity;
    const mag = Math.sqrt(sv.x * sv.x + sv.y * sv.y + sv.z * sv.z);
    return { hasWallHit: true, magnitude: mag };
  });
  assert.equal(result.hasWallHit, true, 'wallHit should be present for glancing angle');
  assert.ok(
    Math.abs(result.magnitude - 200) < 50,
    `glancing slideVelocity magnitude should be close to 200, got ${result.magnitude}`
  );
});

test('checkShipCollision returns near-zero slideVelocity for head-on wall impact', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const ship = {
      position: { x: 0, y: 0, z: 0 },
      velocity: { x: 0, y: 0, z: -200 },
      boundingCapsule: { radius: 15 },
      isInvincible: () => false
    };
    const wallProximity = { nearest: 5, direction: { x: 0, y: 0, z: -1 } };
    const res = cs.checkShipCollision(ship, [], wallProximity);
    if (!res.wallHit) return { hasWallHit: false };
    const sv = res.wallHit.slideVelocity;
    const mag = Math.sqrt(sv.x * sv.x + sv.y * sv.y + sv.z * sv.z);
    return { hasWallHit: true, magnitude: mag };
  });
  assert.equal(result.hasWallHit, true, 'wallHit should be present for head-on impact');
  assert.ok(
    result.magnitude < 30,
    `head-on slideVelocity magnitude should be near 0, got ${result.magnitude}`
  );
});

test('checkShipCollision shrinks capsule radius to 60% during invincibility', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const ship = {
      position: { x: 0, y: 0, z: 0 },
      velocity: { x: 0, y: 0, z: -200 },
      boundingCapsule: { radius: 15 },
      isInvincible: () => true
    };
    // With invincibility the effective radius is 9 (60% of 15).
    // Place an entity just outside 9 but inside 15 to see if it's detected or not.
    const nearEntity = { position: { x: 12, y: 0, z: 0 }, boundingCapsule: { radius: 1 } };
    // Distance from ship center to entity = 12
    // Normal radius check: 15 + 1 = 16 > 12 → would collide
    // Invincible radius check: 9 + 1 = 10 < 12 → should NOT collide
    const res = cs.checkShipCollision(ship, [nearEntity], { nearest: 1000, direction: { x: 1, y: 0, z: 0 } });
    return {
      collidedEntities: res.entities ? res.entities.length : 0,
      collided: res.collided
    };
  });
  // With 60% radius (9), entity at distance 12 with radius 1: 9+1=10 < 12 → no collision
  assert.equal(result.collidedEntities, 0, 'invincible ship should not collide with entity at distance 12 (effective radius 9)');
});

test('checkShipCollision detects entity collision at normal radius', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const ship = {
      position: { x: 0, y: 0, z: 0 },
      velocity: { x: 0, y: 0, z: -200 },
      boundingCapsule: { radius: 15 },
      isInvincible: () => false
    };
    const nearEntity = { position: { x: 12, y: 0, z: 0 }, boundingCapsule: { radius: 1 } };
    // Distance 12, normal radius 15+1=16 > 12 → should collide
    const res = cs.checkShipCollision(ship, [nearEntity], { nearest: 1000, direction: { x: 1, y: 0, z: 0 } });
    return {
      collidedEntities: res.entities ? res.entities.length : 0,
      collided: res.collided
    };
  });
  assert.equal(result.collidedEntities >= 1, true, 'ship should collide with nearby entity at normal radius');
});

test('checkShipCollision returns sparks on wallHit', async () => {
  const result = await page.evaluate(() => {
    const cs = window.createCollisionSystem();
    const ship = {
      position: { x: 0, y: 0, z: 0 },
      velocity: { x: 0, y: 0, z: -200 },
      boundingCapsule: { radius: 15 },
      isInvincible: () => false
    };
    const wallProximity = { nearest: 5, direction: { x: 0, y: 0, z: -1 } };
    const res = cs.checkShipCollision(ship, [], wallProximity);
    if (!res.wallHit) return { hasWallHit: false };
    return {
      hasWallHit: true,
      hasNormal: res.wallHit.normal !== null && res.wallHit.normal !== undefined,
      hasSparks: res.wallHit.sparks !== null && res.wallHit.sparks !== undefined,
      hasSlideVelocity: res.wallHit.slideVelocity !== null && res.wallHit.slideVelocity !== undefined
    };
  });
  assert.equal(result.hasWallHit, true, 'wallHit should exist');
  assert.equal(result.hasNormal, true, 'wallHit should have a normal vector');
  assert.equal(result.hasSparks, true, 'wallHit should have sparks data');
  assert.equal(result.hasSlideVelocity, true, 'wallHit should have slideVelocity');
});
