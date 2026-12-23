#!/usr/bin/env python3
"""Record the reviewed normal-return ECX preservation chain at Rally 0x3147d.
Checks pinned decoded instructions and terminal sites; NOT a general alias/CFG prover.
The review assumes valid stack/resource state and normal returns. Fault/termination
paths do not reach the store. It does not close other callback aliases.
"""
import hashlib,json
from pathlib import Path
root=Path.cwd();out=root/'build/verification/rally-f0'
image=root/'build/assessment/rally-re/rally-fixed.bin'
assert hashlib.sha256(image.read_bytes()).hexdigest()=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
facts=json.loads((out/'rally-facts.json').read_text());index={f['entry']:f for f in facts['functions']}
ins={i['at']:i for f in facts['functions'] for i in f['instructions']}
ins.update({i['at']:i for i in facts['unowned_instructions']})
checks={'0x31459':'MOV ECX,0x382d8','0x3147d':'MOV dword ptr [0x0013490c],ECX',
 '0x4295a':'PUSH ECX','0x42a3b':'POP ECX','0x42893':'PUSH ECX','0x42956':'POP ECX',
 '0x423d2':'PUSH ECX','0x424f1':'POP ECX','0x43d06':'PUSH ECX','0x4322f':'POP ECX',
 '0x11805':'PUSH ECX','0x11774':'POP ECX','0x45c38':'PUSH ECX','0x45c5d':'POP ECX',
 '0x45248':'PUSH ECX','0x453f5':'POP ECX','0xae2ad':'PUSHAD','0xb20f4':'POPAD',
 '0x77822':'PUSHAD','0x77852':'POPAD'}
for at,text in checks.items():assert ins[at]['text']==text,(at,ins[at])
# These wrappers never mention ECX themselves; their calls preserve it on return.
wrappers={'0x3efc4':{'0x42959','0x423d1'},'0x43d92':{'0x42959','0x42892'},
 '0x2d414':{'0x45c35','0x45247','0x43dd3'},'0x43dd3':{'0xae2ac','0x77822'}}
exports={f['entry']:f for f in json.loads((out/'rally-functions.json').read_text())}
for entry,calls in wrappers.items():
 assert not any('ECX' in i['text'] or i['text'].startswith(('LOOP','REP','MOVSD.REP','PUSHAD','POPAD')) for i in index[entry]['instructions']),entry
 assert set(exports[entry]['calls'])==calls and not exports[entry]['indirect_flows'] and not exports[entry]['external_jumps'],entry
chain=['0x3efc4','0x43d05','0x43d92','0x11804','0x2d414']
observed=[r['target'] for i in ins.values() if 0x3145e<=int(i['at'],16)<=0x31472 for r in i.get('references',[]) if r['type']=='UNCONDITIONAL_CALL']
assert observed==chain,observed
review={
 '0x43d05':'Saves ECX; shared epilogue 0x4322c restores it at 0x4322f.',
 '0x11804':'Saves ECX; shared epilogue 0x11771 restores it at 0x11774.',
 '0x3efc4':'Does not write ECX; normal returns of 0x42959 and error service 0x423d1 restore saved ECX. Nonreturning error paths do not reach the callback store.',
 '0x43d92':'Does not write ECX; 0x42959/0x42892 restore saved ECX.',
 '0x2d414':'Does not write ECX; 0x45c35/0x45247 save/restore ECX; RET 0x10 in 0x45247 consumes the four pushed arguments. 0x43dd3 uses PUSHAD/POPAD preserving children.',
 'limits':'Manual disassembly/normal-return contract review, with machine-shape assertions. Not proof against stack corruption, async interrupts corrupting registers, or unknown aliases of the callback word.'}
ssa=json.loads((root/'build/verification/scope-reconciliation/menu-callback-ssa.json').read_text());rows={}
for r in ssa:
 if r['decoded_write']:
  if r['address'] in rows:
   assert (rows[r['address']]['targets'],rows[r['address']]['unresolved'])==(r['targets'],r['unresolved']),r['address']
   rows[r['address']]['owners'].append(r['owner'])
  else:
   rows[r['address']]={k:r[k] for k in ['address','targets','unresolved']}
   rows[r['address']]['owners']=[r['owner']]
refs=json.loads((root/'build/verification/scope-reconciliation/menu-callback-references.json').read_text())
stores={r['address']:r for r in refs if r['reference_type']=='WRITE'}
assert set(stores)-set(rows)=={'0x30656','0x3147d'}
for at,target in [('0x30656','0x0'),('0x3147d','0x382d8')]:
 rows[at]=dict(address=at,owners=[stores[at]['owner']],targets=[target],unresolved=False,evidence='prior manual zero review' if at=='0x30656' else 'F0 normal-return register review')
assert len(rows)==84
assert not any(r['unresolved'] for r in rows.values())
result={'image_sha256':hashlib.sha256(image.read_bytes()).hexdigest(),'status':'decoded_literal_writes_resolved_under_normal_return_contract','site':'0x3147d','target':'0x382d8','chain':chain,'review':review,'instruction_assertions':checks,'decoded_writes_resolved':84,'decoded_writes_total':84,'alias_coverage_complete':False,'targets':sorted({t for r in rows.values() for t in r['targets']}),'writes':list(rows.values())}
(out/'callback-normal-return-review.json').write_text(json.dumps(result,indent=2)+'\n');print('84/84 decoded writes accounted for; aliases/full page graph remain open')
