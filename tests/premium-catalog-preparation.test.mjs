import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {buildPremiumPreparation} from '../scripts/Build-PremiumPreparation.mjs';
const catalog=JSON.parse(fs.readFileSync(new URL('../editor/data/catalog.json',import.meta.url)));
const evidence=JSON.parse(fs.readFileSync(new URL('../reports/premium-20261103/messages-evidence.json',import.meta.url)));
test('prepares every current Premium and bead item without conflating their client service identifiers',()=>{
 const rows=buildPremiumPreparation(catalog,evidence);
 assert.equal(rows.length,100);
 assert.equal(rows.filter(x=>x.itemType===79).length,15);
 assert.equal(rows.filter(x=>x.itemType===38).length,85);
 assert.equal(new Set(rows.map(x=>x.itemID)).size,100);
 const diamond=rows.find(x=>x.itemID===2246),exp=rows.find(x=>x.itemID===916);
 assert.equal(diamond.serverServiceID,6);assert.equal(diamond.clientOption0,1);
 assert.equal(exp.clientBenefitID,2);assert.equal(exp.serverServiceID,null);
 assert.equal(exp.customization.percent,10);
 assert.equal(exp.implementation,'pending');
 assert.equal(rows.filter(x=>x.implementation==='unused').length,3);
 assert.equal(rows.find(x=>x.itemID===33554918).serverServiceID,null);
 assert.ok(rows.every(x=>x.source.file&&x.source.sha256.length===64));
});
test('rejects missing provenance instead of silently producing an incomplete service catalog',()=>{
 assert.throws(()=>buildPremiumPreparation(catalog,{...evidence,manifest:[]}),/origem/i);
});
