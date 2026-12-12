import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {repairWardrobeNames,decodeEnc,checkClientIntegrity} from '../scripts/Repair-WardrobeNames.mjs';
test('client index accepts the original and rejects the independently recompressed names',()=>{
 const index=fs.readFileSync(new URL('../reports/wardrobe-enc-recovery-20261104/xdata.observed.enc',import.meta.url));
 const original=fs.readFileSync(new URL('../reports/wardrobe-20261104-fixes/costume_msg.original.enc',import.meta.url));
 const rejected=fs.readFileSync(new URL('../reports/wardrobe-20261104-fixes/costume_msg.fixed.enc',import.meta.url));
 const name='data/language/portuguese/costume_msg.enc';
 const accepted=checkClientIntegrity(original,index,name);
 assert.equal(accepted.expected,'46a0ebb3e11da30f97f4190da7d37b07');
 assert.equal(accepted.matches,true);
 const invalid=checkClientIntegrity(rejected,index,name);
 assert.equal(invalid.matches,false);
 assert.equal(invalid.actual,'f0a2999d062f6bdd804cbbaac2328cbb');
 assert.throws(()=>checkClientIntegrity(original,Buffer.alloc(8),name));
});
test('repairs only seven empty wardrobe labels and preserves original bytes',()=>{
 const input=fs.readFileSync(new URL('../reports/wardrobe-20261104-fixes/costume_msg.original.enc',import.meta.url));
 const catalog=JSON.parse(fs.readFileSync(new URL('../editor/data/catalog.json',import.meta.url)));
 const result=repairWardrobeNames(input,catalog.items);
 assert.deepEqual(result.repaired.map(x=>x.id),[67109773,67109774,67109775,67109776,67109777,67109778,67109779]);
 let reverted=decodeEnc(result.output).toString('latin1');
 for(const x of result.repaired)reverted=reverted.replace(x.replacement,x.original);
 assert.equal(reverted,decodeEnc(input).toString('latin1'));
 assert.equal(repairWardrobeNames(result.output,catalog.items).repaired.length,0);
 assert.ok(decodeEnc(result.output).includes(Buffer.from('Abóbora','latin1')));
});
test('rejects malformed ENC instead of rewriting an unknown format',()=>{
 assert.throws(()=>repairWardrobeNames(Buffer.alloc(4),{}));
});
