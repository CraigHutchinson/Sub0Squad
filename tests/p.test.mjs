import {test,before,after} from 'node:test'; import assert from 'node:assert/strict';
import {openPage} from './helpers/browser.mjs';
let page; before(async()=>{page=await openPage()}); after(()=>page.close());
const r=()=>page.eval(()=>document.getElementById('r').textContent);
for (const [x,y,want] of [['2','3','5'],['1234','0','1234'],['0.1','0.2','0.30000000000000004'],['-7','3','-4'],['1e3','1','1001'],['.5','1','1.5'],['','1','empty'],['5','','empty']])
 test(x+'+'+y, async()=>{await page.fill('#a',x); await page.fill('#b',y); await page.click('#add'); assert.equal(await r(),want)});
test('fill text maxlength', async()=>{await page.fill('#t','ab'); await page.fill('#t','cd'); assert.equal(await page.eval(()=>t.value),'cd')});
