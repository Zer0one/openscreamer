"""Trace callback arguments for typed arrays, formatted input and runtime hooks."""
import json
import struct
from pathlib import Path
from rally_f0_page_routes import decode,directory,profiles,read


def audit(name):
    report=read('callback-catalog')[name]['calls']
    rows=read('direct-closure/'+name+'-functions')
    functions={f['entry']:f['instructions'] for f in read('direct-closure/'+name+'-facts')['functions']}
    blob=Path(profiles[name]['image']).read_bytes()
    offsets=read('object-records')[name]
    rec={}
    for pc,site in report.items():
        if site['status']!='target provenance open':
            continue
        owner=site['owner']
        at=int(pc,16)
        op=site['instruction']
        if owner==offsets['array']:
            rec[pc]=dict(contract='element constructor from descriptor +1; stride at +13',
                         targets=[v['constructor'] for v in offsets['records'].values()])
        elif op in ('CALL dword ptr [EDX]', 'CALL dword ptr [EBX + 0x4]') and len(functions[owner])==5:
            # Wa­tcom register wrappers around the first two words in the
            # formatted-input reader. Trace the actual suppliers of the pair.
            convert=[r for r in rows if owner in r['calls']]
            core=next(r for r in convert if len(set(r['calls']) & {x['entry'] for x in convert})>=3)
            wrappers=[r for r in rows if core['entry'] in r['calls']]
            assert len(wrappers)==2
            sinks={}
            for r in wrappers:
                ops=functions[r['entry']]
                selects={}
                for i in ops:
                    pc2=int(i['at'],16)
                    ins=next(decode.disasm(blob[pc2:pc2+i['length']],pc2,count=1))
                    if ins.mnemonic=='mov' and ins.op_str.startswith(('ecx, 0x','esi, 0x')):
                        selects[ins.op_str.split(',')[0]]=ins.operands[1].imm
                assert len(selects)==2
                assert any(i['text']=='MOV dword ptr [ESP],ECX' for i in ops)
                assert any(i['text']=='MOV dword ptr [ESP + 0x4],ESI' for i in ops)
                sinks[r['entry']]=hex(selects['ecx' if '[EDX]' in op else 'esi'])
            rec[pc]=dict(contract='formatted input read or pushback',suppliers=sinks,core=core['entry'])
        elif op in ('CALL dword ptr [ESP]','CALL dword ptr [ESP + 0x4]'):
            # Only classify a stack call when a prior absolute load was copied
            # to exactly the called stack offset and tested in the same routine.
            ops=functions[owner]
            idx=next(i for i,v in enumerate(ops) if v['at']==pc)
            stackdest=op.removeprefix('CALL ')
            store=next(i for i in reversed(range(idx)) if ops[i]['text']=='MOV '+stackdest+',EAX')
            load=ops[store-1]
            assert load['text'].startswith('MOV EAX,[0x')
            assert any(x['text']=='TEST EAX,EAX' for x in ops[store:idx])
            data=int(load['text'][9:-1],16)
            rec[pc]=dict(contract='guarded runtime hook',source=hex(data),
                         initial_value=hex(int.from_bytes(blob[data:data+4],'little')),
                         literal_read=load['at'])
    return rec


if __name__=='__main__':
    result={n:audit(n) for n in profiles}
    (directory/'callback-sources.json').write_text(json.dumps(result,indent=2)+'\n')
    for n,r in result.items():
        print(n,len(r))
