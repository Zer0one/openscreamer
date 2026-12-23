"""Trace the original array constructors and exercise their per-record defaults."""
import hashlib
import json
import struct
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP
from rally_f0_page_routes import directory, profiles, read, original_machine, stack

def originals(name):
    p=Path(profiles[name]['image'])
    blob=p.read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    rows=read('direct-closure/'+name+'-functions')
    facts={r['entry']:r['instructions'] for r in read('direct-closure/'+name+'-facts')['functions']}
    [array]=[r for r in rows if any(s['instruction']=='CALL dword ptr [ESP + 0x20]' for s in r['indirect_flows'])]
    callers=[r for r in rows if array['entry'] in r['calls']]
    assert len(callers)==2
    machine=original_machine(blob)
    docs={}
    for c in callers:
        ops=facts[c['entry']]
        end=next(i for i,op in enumerate(ops) if any(ref['target']==array['entry'] and ref['type']=='UNCONDITIONAL_CALL' for ref in op['references']))
        setter=max(i for i in range(end) if ops[i]['text'].startswith('MOV EBX,0x'))
        desc=int(ops[setter]['text'].split(',')[1],16)
        constructor,copy,dtor,size=struct.unpack_from('<4I',blob,desc+1)
        env=stack+0x400
        stop=stack+0xc000
        sp=stack+0x8000
        fill=b'\xa5'*(size+16)
        machine.mem_write(env-8,fill)
        machine.mem_write(sp,struct.pack('<I',stop))
        machine.reg_write(UC_X86_REG_EAX,env)
        machine.reg_write(UC_X86_REG_ESP,sp)
        machine.emu_start(constructor,stop,count=120)
        assert machine.reg_read(UC_X86_REG_EIP)==stop and machine.reg_read(UC_X86_REG_ESP)==sp+4
        out=bytes(machine.mem_read(env-8,len(fill)))
        assert out[:8]==out[-8:]==b'\xa5'*8
        changed={hex(i):v for i in range(0,size,4)
                 if (v:=struct.unpack_from('<I',out,i+8)[0])!=0xa5a5a5a5}
        if size==44:
            assert changed=={'0x0':0,'0x4':0,'0x1c':2,'0x28':1}
            role='PTH spline key'
        else:
            assert size in (4,8) and changed=={hex(i):0 for i in range(0,size,4)}
            count=4 if name=='s2' else 6
            assert any(op['text']==f'MOV EDX,{count:#x}' for op in ops[setter:end])
            role='startup object array'
        docs[role]=dict(caller=c['entry'],record_descriptor=hex(desc),constructor=hex(constructor),
                        elements=count if role=='startup object array' else 'PTH channel key count',
                        descriptor_at_5=hex(copy),descriptor_at_9=hex(dtor),size=size,defaults=changed,
                        intervening_calls=[i['text'] for i in ops[setter:end] if i['text'].startswith('CALL')])
    assert len(docs)==2
    return dict(array=array['entry'],records=docs)


if __name__=='__main__':
    result={n:originals(n) for n in profiles}
    (directory/'object-records.json').write_text(json.dumps(result,indent=2)+'\n')
    for n,r in result.items():
        print(n,[(k,v['constructor'],v['size']) for k,v in r['records'].items()])
