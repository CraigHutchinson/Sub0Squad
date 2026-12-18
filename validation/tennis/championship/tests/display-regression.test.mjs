import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { openPage } from './helpers/browser.mjs';

let page;
before(async()=>{page=await openPage({path:'/?test=1'});});
after(async()=>{if(page)await page.close();});

test('spectators can identify two contrasting named players and see the full match history', async()=>{
  await page.click('#watch-ai');
  const opening=await page.eval(()=>{
    const state=window.tennis.snapshot();
    const canvas=document.querySelector('#game');
    const rgba=canvas.getContext('2d').getImageData(0,0,canvas.width,canvas.height).data;
    let gold=0,red=0;
    for(let i=0;i<rgba.length;i+=4){
      if(rgba[i]===232&&rgba[i+1]===212&&rgba[i+2]===77)gold++;
      if(rgba[i]===224&&rgba[i+1]===80&&rgba[i+2]===80)red++;
    }
    return {names:state.players.map(p=>p.name),gold,red};
  });
  assert.equal(new Set(opening.names).size,2);
  assert.ok(opening.names.every(name=>name.trim()&&!/^(You|AI Bot|Pro Ace|Champion)$/i.test(name)),
    'spectator players have their own fictional names');
  assert.ok(opening.gold>100,'near-side gold player is actually painted');
  assert.ok(opening.red>100,'far-side coral player is actually painted');
  const result=await page.eval(()=>{
    let s=window.tennis.snapshot();
    for(let i=0;i<36000&&!s.champion;i++){window.tennis.step(1/60);s=window.tennis.snapshot();}
    return {state:s, text:document.body.innerText};
  });
  assert.equal(result.state.completedRounds.length,3);
  assert.ok(result.state.champion);
  for(const [i,round] of result.state.completedRounds.entries()){
    assert.match(result.text,new RegExp(['Quarterfinal','Semifinal','Final'][i],'i'));
    assert.ok(result.text.includes(round.player1)&&result.text.includes(round.player2));
    assert.ok(Array.isArray(round.games)&&round.games.length===2&&Math.max(...round.games)===2);
    assert.ok(result.text.includes(round.games.join('–'))||result.text.includes(round.games.join('-')));
  }
  assert.deepEqual(page.errors,[]);
});
