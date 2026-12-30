import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { withPage } from './helpers/browser.mjs';

let page;

before(async () => {
  page = await withPage({
    html: `<!DOCTYPE html><html><head></head><body>
<script type="module">
import * as THREE from '/vendor/three.module.min.js';
import { createShip } from '/src/app-ship.js';
window.THREE = THREE;
window.createShip = createShip;
</script>
</body></html>`
  });
});

after(() => page?.close());

test('createShip() returns object with correct initial properties', async () => {
  const ship = await page.evaluate(() => {
    const s = window.createShip();
    return {
      hasMesh: s.mesh instanceof window.THREE.Group,
      positionIsVector3: s.position instanceof window.THREE.Vector3,
      velocityIsVector3: s.velocity instanceof window.THREE.Vector3,
      rotationIsEuler: s.rotation instanceof window.THREE.Euler,
      boundingCapsuleRadius: s.boundingCapsule.radius,
      boundingCapsuleHeight: s.boundingCapsule.height,
      hull: s.hull,
      maxHull: s.maxHull,
      shield: s.shield,
      maxShield: s.maxShield,
      boost: s.boost
    };
  });

  assert.equal(ship.hasMesh, true);
  assert.equal(ship.positionIsVector3, true);
  assert.equal(ship.velocityIsVector3, true);
  assert.equal(ship.rotationIsEuler, true);
  assert.ok(Math.abs(ship.boundingCapsuleRadius - 7.5) < 1e-9);
  assert.ok(Math.abs(ship.boundingCapsuleHeight - 15) < 1e-9);
  assert.equal(ship.hull, 100);
  assert.equal(ship.maxHull, 100);
  assert.equal(ship.shield, 100);
  assert.equal(ship.maxShield, 100);
  assert.equal(ship.boost, 100);
});

test('mesh contains at least 6 child meshes', async () => {
  const childCount = await page.evaluate(() => {
    const s = window.createShip();
    return s.mesh.children.length;
  });

  assert.ok(childCount >= 6, `Expected at least 6 children, got ${childCount}`);
});

test('wing rotation responds to yaw input proportionally', async () => {
  const result = await page.evaluate(() => {
    const s = window.createShip();
    const spline = { getPointAt: () => new window.THREE.Vector3(0, 0, 0) };
    
    // Neutral input
    s.update(0.016, { yaw: 0, boost: false }, spline);
    const wingLeftNeutral = s.mesh.children.find(c => c.name === 'wingLeft')?.rotation.y ?? 0;
    const wingRightNeutral = s.mesh.children.find(c => c.name === 'wingRight')?.rotation.y ?? 0;
    
    // Positive yaw
    for (let i = 0; i < 10; i++) {
      s.update(0.016, { yaw: 1, boost: false }, spline);
    }
    const wingLeftPositive = s.mesh.children.find(c => c.name === 'wingLeft')?.rotation.y ?? 0;
    const wingRightPositive = s.mesh.children.find(c => c.name === 'wingRight')?.rotation.y ?? 0;
    
    // Negative yaw
    for (let i = 0; i < 20; i++) {
      s.update(0.016, { yaw: -1, boost: false }, spline);
    }
    const wingLeftNegative = s.mesh.children.find(c => c.name === 'wingLeft')?.rotation.y ?? 0;
    const wingRightNegative = s.mesh.children.find(c => c.name === 'wingRight')?.rotation.y ?? 0;
    
    return {
      wingLeftNeutral,
      wingRightNeutral,
      wingLeftPositive,
      wingRightPositive,
      wingLeftNegative,
      wingRightNegative
    };
  });

  // Wings should deflect in opposite directions (mirrored)
  assert.ok(result.wingLeftPositive > result.wingLeftNeutral, 'Wing left should rotate positive with positive yaw');
  assert.ok(result.wingRightPositive < result.wingRightNeutral, 'Wing right should rotate negative with positive yaw (mirrored)');
  assert.ok(result.wingLeftNegative < result.wingLeftPositive, 'Wing left should rotate more negative with negative yaw');
  assert.ok(result.wingRightNegative > result.wingRightPositive, 'Wing right should rotate more positive with negative yaw (mirrored)');
});

test('boost drains when boost input is true and recovers when false', async () => {
  const result = await page.evaluate(() => {
    const s = window.createShip();
    const spline = { getPointAt: () => new window.THREE.Vector3(0, 0, 0) };
    
    const boostBefore = s.boost;
    
    // Apply boost for 1 second (drains by 30 per second)
    for (let i = 0; i < 60; i++) {
      s.update(0.016, { yaw: 0, boost: true }, spline);
    }
    const boostAfterDrain = s.boost;
    
    // No boost for 1 second (recovers by 15 per second)
    for (let i = 0; i < 60; i++) {
      s.update(0.016, { yaw: 0, boost: false }, spline);
    }
    const boostAfterRecovery = s.boost;
    
    return { boostBefore, boostAfterDrain, boostAfterRecovery };
  });

  assert.equal(result.boostBefore, 100);
  assert.ok(result.boostAfterDrain < result.boostBefore, 'Boost should decrease while boosting');
  assert.ok(Math.abs(result.boostAfterDrain - 70) < 2, `Boost should drain to ~70, got ${result.boostAfterDrain}`);
  assert.ok(result.boostAfterRecovery > result.boostAfterDrain, 'Boost should recover when not boosting');
  assert.ok(Math.abs(result.boostAfterRecovery - 85) < 2, `Boost should recover to ~85, got ${result.boostAfterRecovery}`);
});

test('triggerBarrelRoll makes ship invincible for 0.4 seconds', async () => {
  const result = await page.evaluate(() => {
    const s = window.createShip();
    const spline = { getPointAt: () => new window.THREE.Vector3(0, 0, 0) };
    
    const invincibleBefore = s.isInvincible();
    
    s.triggerBarrelRoll(1);
    const invincibleAfterTrigger = s.isInvincible();
    
    // Update for 0.3 seconds (still within roll duration)
    for (let i = 0; i < 18; i++) {
      s.update(0.016, { yaw: 0, boost: false }, spline);
    }
    const invincibleMidRoll = s.isInvincible();
    
    // Update for another 0.2 seconds (past roll duration)
    for (let i = 0; i < 13; i++) {
      s.update(0.016, { yaw: 0, boost: false }, spline);
    }
    const invincibleAfterRoll = s.isInvincible();
    
    return { invincibleBefore, invincibleAfterTrigger, invincibleMidRoll, invincibleAfterRoll };
  });

  assert.equal(result.invincibleBefore, false);
  assert.equal(result.invincibleAfterTrigger, true);
  assert.equal(result.invincibleMidRoll, true);
  assert.equal(result.invincibleAfterRoll, false);
});

test('applyDamage drains shield first and returns correct damage type', async () => {
  const result = await page.evaluate(() => {
    const s = window.createShip();
    
    // First damage: shield absorbs fully
    const damageType1 = s.applyDamage(30);
    const shieldAfterFirst = s.shield;
    const hullAfterFirst = s.hull;
    
    // Second damage: shield partially absorbs, remainder hits hull
    const damageType2 = s.applyDamage(50);
    const shieldAfterSecond = s.shield;
    const hullAfterSecond = s.hull;
    
    return {
      damageType1,
      shieldAfterFirst,
      hullAfterFirst,
      damageType2,
      shieldAfterSecond,
      hullAfterSecond
    };
  });

  assert.equal(result.damageType1, 'shield');
  assert.equal(result.shieldAfterFirst, 70);
  assert.equal(result.hullAfterFirst, 100);
  
  assert.equal(result.damageType2, 'both');
  assert.equal(result.shieldAfterSecond, 20);
  assert.equal(result.hullAfterSecond, 80);
});

test('getDamageState returns correct flags based on hull thresholds', async () => {
  const result = await page.evaluate(() => {
    const s = window.createShip();
    
    // Hull at 81 (no damage states active)
    s.hull = 81;
    const state81 = s.getDamageState();
    
    // Hull at 70 (scorch active)
    s.hull = 70;
    const state70 = s.getDamageState();
    
    // Hull at 60 (smoke active)
    s.hull = 60;
    const state60 = s.getDamageState();
    
    // Hull at 40 (wing detached active)
    s.hull = 40;
    const state40 = s.getDamageState();
    
    // Hull at 30 (canopy cracks active)
    s.hull = 30;
    const state30 = s.getDamageState();
    
    // Hull at 20 (sparks active)
    s.hull = 20;
    const state20 = s.getDamageState();
    
    return { state81, state70, state60, state40, state30, state20 };
  });

  // At hull 81, no damage states should be active
  assert.equal(result.state81.scorch, false);
  assert.equal(result.state81.smoke, false);
  assert.equal(result.state81.wingDetached, false);
  assert.equal(result.state81.canopyCracks, false);
  assert.equal(result.state81.sparks, false);
  
  // At hull 70, scorch should be active
  assert.equal(result.state70.scorch, true);
  assert.equal(result.state70.smoke, false);
  assert.equal(result.state70.wingDetached, false);
  assert.equal(result.state70.canopyCracks, false);
  assert.equal(result.state70.sparks, false);
  
  // At hull 60, smoke should be active
  assert.equal(result.state60.scorch, true);
  assert.equal(result.state60.smoke, true);
  assert.equal(result.state60.wingDetached, false);
  assert.equal(result.state60.canopyCracks, false);
  assert.equal(result.state60.sparks, false);
  
  // At hull 40, wing detached should be active
  assert.equal(result.state40.scorch, true);
  assert.equal(result.state40.smoke, true);
  assert.equal(result.state40.wingDetached, true);
  assert.equal(result.state40.canopyCracks, false);
  assert.equal(result.state40.sparks, false);
  
  // At hull 30, canopy cracks should be active
  assert.equal(result.state30.scorch, true);
  assert.equal(result.state30.smoke, true);
  assert.equal(result.state30.wingDetached, true);
  assert.equal(result.state30.canopyCracks, true);
  assert.equal(result.state30.sparks, false);
  
  // At hull 20, sparks should be active
  assert.equal(result.state20.scorch, true);
  assert.equal(result.state20.smoke, true);
  assert.equal(result.state20.wingDetached, true);
  assert.equal(result.state20.canopyCracks, true);
  assert.equal(result.state20.sparks, true);
});
