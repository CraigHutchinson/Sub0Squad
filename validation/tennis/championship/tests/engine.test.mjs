import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRng, createMatch, scorePoint, isMatchOver, getMatchWinner, tickMatch,
  createTournament, advanceTournament, getTournamentState } from '../src/engine.js';

const player = (name, skill = .6) => ({ name, ai:true, skill });
const roster = ['Nia', 'Ivo', 'Sami', 'Ellis'];

test('comeback from 0-40 still needs a two-point lead', () => {
  const m = createMatch(player('Nia'), player('Ivo'));
  for (let i = 0; i < 3; i++) scorePoint(m,0);
  for (let i = 0; i < 4; i++) scorePoint(m,1);
  assert.deepEqual(m.points, [3,4]);
  assert.deepEqual(m.games,[0,0]);
  scorePoint(m,1);
  assert.deepEqual(m.games,[0,1]);
  assert.deepEqual(m.points,[0,0]);
});

test('best of three ends at two games and stays live at one each', () => {
  const m = createMatch(player('Nia'), player('Ivo'));
  for (const side of [0,1]) for (let i = 0; i < 4; i++) scorePoint(m,side);
  assert.deepEqual(m.games,[1,1]);
  assert.equal(isMatchOver(m),false);
  for (let i = 0; i < 4; i++) scorePoint(m,0);
  assert.deepEqual(m.games,[2,1]);
  assert.equal(isMatchOver(m),true);
  assert.equal(getMatchWinner(m),0);
});

test('persistent human beats one named opponent per round to win the final', () => {
  const t = createTournament(roster,{spectator:false});
  for (let round = 0; round < 3; round++) {
    let state = getTournamentState(t);
    assert.equal(state.round,round);
    assert.deepEqual(state.currentMatch,{player1:'Nia',player2:roster[round+1]});
    advanceTournament(t,{...state.currentMatch,winner:'Nia'});
    state = getTournamentState(t);
    assert.equal(state.results.length,round+1);
    assert.equal(state.champion,round===2?'Nia':null);
  }
});

test('human loss eliminates and spectator loss advances the winning AI', () => {
  const human = createTournament(roster,{spectator:false});
  const watch = createTournament(roster,{spectator:true});
  for (const t of [human,watch]) advanceTournament(t,{player1:'Nia',player2:'Ivo',winner:'Ivo'});
  assert.equal(getTournamentState(human).eliminated,true);
  assert.equal(getTournamentState(human).currentMatch,null);
  assert.equal(getTournamentState(watch).round,1);
  assert.deepEqual(getTournamentState(watch).currentMatch,{player1:'Ivo',player2:'Sami'});
});

function simulate(seed, firstSkill=.6, secondSkill=.6) {
  const rng = createRng(seed);
  const m = createMatch(player('A',firstSkill),player('B',secondSkill));
  const hitSides = new Set();
  let count = m.hitCount;
  for (let i=0; i<16000 && !isMatchOver(m); i++) {
    tickMatch(m,rng,1/60);
    if (m.hitCount > count && m.lastHitter != null) hitSides.add(m.lastHitter);
    count=m.hitCount;
  }
  return {winner:getMatchWinner(m),games:[...m.games],hitSides:[...hitSides].sort(),over:isMatchOver(m)};
}

test('seeded autoplay makes serves and returns from both sides and finishes', () => {
  const result=simulate(42);
  assert.equal(result.over,true);
  assert.deepEqual(result.hitSides,[0,1]);
  assert.equal(result.games[result.winner],2);
  assert.deepEqual(simulate(42),result);
});

test('higher skill improves results from either court end', () => {
  let improved = 0;
  for (let seed=1; seed<=8; seed++) {
    if (simulate(seed,.9,.2).winner===0) improved++;
    if (simulate(seed,.2,.9).winner===1) improved++;
  }
  assert.ok(improved>8, 'strong CPU wins a majority across side-swapped seeded games');
});
