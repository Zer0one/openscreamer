"""Identify the runtime records behind the remaining baseline structured calls."""
import json
import re
import struct
from collections import Counter
from pathlib import Path

from rally_f0_page_routes import directory, profiles, read


def review(name):
    blob = Path(profiles[name]['image']).read_bytes()
    old = read('callback-catalog')[name]['calls']
    traced = read('callback-sources')[name]
    functions = {r['entry']:r['instructions'] for r in read('direct-closure/'+name+'-facts')['functions']}
    startup = {r['target'] for s in read('control-flow-review')[name]['register_calls'].values()
               for r in s.get('records', [])}
    stores = {}
    for entry in startup:
        ops = functions.get(entry, [])
        if len(ops) == 2 and ops[1]['text'] == 'RET':
            m = re.fullmatch(r'MOV dword ptr \[(0x[0-9a-f]+)\],(0x[0-9a-f]+)',ops[0]['text'])
            if m:
                stores[int(m[1],16)] = (entry,int(m[2],16))
    result = {}
    for pc,site in old.items():
        if site['status'] != 'target provenance open' or pc in traced:
            continue
        ops = functions[site['owner']]
        pos = next(i for i,s in enumerate(ops) if s['at']==pc)
        text = [s['text'] for s in ops]
        before = text[:pos]
        operand = site['instruction'].removeprefix('CALL dword ptr ')
        # For the four vector calls require the last write to the base register
        # to be the original indexed vector load, and recover registered targets.
        reg = operand[1:4]
        loads = [x for x in before if x.startswith('MOV '+reg+',')]
        m = re.fullmatch(r'MOV \w+,dword ptr \[\w+\*0x4 \+ (0x[0-9a-f]+)\]',loads[-1]) if loads else None
        info = dict(owner=site['owner'],operand=operand)
        if m:
            base = int(m[1],16)
            offset = int(operand.split(' + ')[1][:-1],16) if ' + ' in operand else 0
            entries = {}
            for index in (2,3):
                initializer,table = stores[base+4*index]
                target = struct.unpack_from('<I',blob,table+offset)[0]
                assert 0 < target < len(blob)
                entries[index] = dict(initializer=initializer,table=hex(table),target=hex(target))
            info.update(family='Watcom registered dispatch', registration=entries, table_base=hex(base),
                        limit='registered kinds 2 and 3; other dynamic kinds require their own provenance')
        elif operand.endswith(('0x5c]','0x60]')):
            assert {'CMP dword ptr [EBP + 0xc],0x8','CMP dword ptr [EBP + 0xc],0x10','AND EAX,0x7fff'} <= set(text)
            assert 'CMP dword ptr '+operand+',0x0' in before[-20:]
            info.update(family='8/16-bit sample mixing callback', target_status='caller-supplied record')
        elif operand.endswith(('0x122]','0x12a]','0x11e]')):
            assert all('CMP dword ptr [EBP + -0x14],'+hex(i) in text for i in range(0x80,0xf0,0x10))
            assert 'AND EAX,0xf0' in text
            disp = operand.split(' + ')[1]
            assert 'CMP dword ptr [EAX + '+disp+',0x0' in before[-24:]
            info.update(family='MIDI channel-event callback', target_status='caller-supplied record')
        elif operand in ('[ESI + 0x5]','[EBX + 0x5]'):
            assert 'CALL dword ptr [ESI + 0x5]' in text and 'CALL dword ptr [EBX + 0x5]' in text
            info.update(family='packed descriptor at offset 5',target_status='descriptor-dependent')
        elif operand in ('[ESI + 0xa]','[ESI + 0x6]','[ESP + 0x18]'):
            if operand=='[ESI + 0xa]':
                assert 'TEST EBX,ECX' in before and 'ADD EAX,dword ptr [ESI + 0x6]' in before
            else:
                assert 'CALL dword ptr [ESP + 0x18]' in text and 'MOV dword ptr [ESP + 0x18],EAX' in text
                assert 'CALL dword ptr [ESI + 0x4]' in text
            info.update(family='runtime cleanup record',target_status='descriptor-dependent')
        else:
            raise ValueError((name,pc,operand))
        result[pc] = info
    assert len(result)==15
    return result


if __name__=='__main__':
    result = {name:review(name) for name in profiles}
    (directory/'record-callbacks.json').write_text(json.dumps(result,indent=2)+'\n')
    for name,sites in result.items():
        print(name,dict(Counter(s['family'] for s in sites.values())))
