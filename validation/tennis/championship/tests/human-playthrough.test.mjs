import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

let page;
before(async () => { page = await openPage({path:'/?test=1'}); });
after(async () => { if (page) await page.close(); });

test('keyboard-only human play wins quarterfinal, semifinal and final', async () => {
  await page.click('#play-championship');
  const started = await page.eval(() => window.tennis.snapshot());
  assert.equal(started.mode,'championship');
  assert.equal(started.round,1);
  const firstPlayer = started.players.find(player=>!player.ai).name;
  let state=started, strikes=0;
  for(let batch=0;batch<150 && state.screen==='play';batch++) {
    const result=await page.eval(() => {
      const game=window.tennis;
      let s=game.snapshot(), strikes=0;
      const emit=(key,pressed)=>document.dispatchEvent(new KeyboardEvent(pressed?'keydown':'keyup',{
        key,code:key===' '?'Space':key,bubbles:true,cancelable:true
      }));
      for(let frame=0;frame<240&&s.screen==='play';frame++) {
        const p=s.players.find(player=>!player.ai), b=s.ball;
        const incoming=s.lastHitter===1;
        const lead=incoming?Math.max(0,Math.min(.55,(b.z-6)/Math.max(.1,-b.vz))):0;
        const tx=incoming?Math.max(-4.5,Math.min(4.5,b.x+b.vx*lead)):0;
        const tz=incoming?Math.max(-.9,Math.min(10.8,b.z+b.vz*lead)):3;
        const dx=tx-p.x,dz=tz-p.z;
        const keys=[];
        if(dx>.08)keys.push('ArrowRight');
        if(dx<-.08)keys.push('ArrowLeft');
        if(dz>.08)keys.push('ArrowUp');
        if(dz<-.08)keys.push('ArrowDown');
        if(s.hits===0||(incoming&&b.z<11.4&&b.y<2.4&&Math.hypot(b.x-p.x,b.z-p.z)<1.7))keys.push(' ');
        for(const key of keys)emit(key,true);
        game.step(1/60);
        for(const key of keys)emit(key,false);
        const next=game.snapshot();
        if(next.hits>s.hits&&next.lastHitter===0)strikes++;
        s=next;
      }
      return {state:s,strikes};
    });
    state=result.state;
    strikes+=result.strikes;
  }
  assert.equal(state.screen,'result');
  assert.equal(state.champion,firstPlayer);
  assert.equal(state.eliminated,false);
  assert.equal(state.completedRounds.length,3);
  assert.equal(new Set(state.completedRounds.map(round=>round.player2)).size,3);
  assert.ok(state.completedRounds.every(round=>round.winner===firstPlayer));
  assert.ok(strikes>9,'real keyboard swings must produce numerous contact events');
  const visible=await page.eval(()=>document.body.innerText);
  assert.match(visible,/champion/i);
  assert.ok(visible.includes(firstPlayer));
  assert.deepEqual(page.errors,[]);
});
