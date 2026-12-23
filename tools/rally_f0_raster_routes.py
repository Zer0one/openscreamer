"""Resolve the writers and guards of raster callbacks found by the registration pass."""
import hashlib
import json
import struct
from pathlib import Path

from rally_f0_page_routes import decode,directory,profiles,read


def examine(name,meta):
    seed=read('registered-entries/'+name+'-registered')
    image=Path(meta['image'])
    blob=image.read_bytes()
    assert hashlib.sha256(blob).hexdigest()==seed['image_sha256']
    le=json.loads(image.with_name(image.stem.replace('3dfx-fixed','3dfx')+'-layout.json').read_text())
    fixups=set(le['fixup_sites'])
    extra=seed['additional_indirect_sites']
    clock=[i['address'] for i in extra if i['instruction']=='INT 0x21']
    assert len(clock)==3 and all(blob[int(a,16)-2:int(a,16)+2]==bytes.fromhex('b42ccd21') for a in clock)
    other=[i for i in extra if i['address'] not in clock]
    operands={next(decode.disasm(blob[int(i['address'],16):int(i['address'],16)+8],int(i['address'],16))).operands[0].mem.disp
              for i in other}
    [slot]=operands
    literal=struct.pack('<I',slot)
    refs={s for s in fixups if blob[s:s+4]==literal}
    offset=0
    while (pos:=blob.find(literal,offset))>=0:
        assert pos in refs
        offset=pos+1
    tables={}
    stores={}
    calls=[]
    jumps=[]
    for ref in sorted(refs):
        opcode=blob[ref-2:ref]
        if opcode==bytes.fromhex('ff25'):
            jumps.append(hex(ref-2))
        elif opcode==bytes.fromhex('ff15'):
            calls.append(hex(ref-2))
        elif opcode==bytes.fromhex('c705'):
            assert ref+4 in fixups
            stores[hex(ref-2)]=dict(constant=hex(struct.unpack_from('<I',blob,ref+4)[0]))
        else:
            reg='eax' if blob[ref-1]==0xa3 else 'edi'
            assert reg=='eax' or opcode==bytes.fromhex('893d')
            store=ref-(1 if reg=='eax' else 2)
            mov=next(decode.disasm(blob[store-7:store],store-7))
            assert mov.size==7 and mov.mnemonic=='mov' and mov.op_str.startswith(reg+', dword ptr ['+reg+'*4')
            base=mov.operands[1].mem.disp
            stores[hex(store)]=dict(table=hex(base),index=reg)
            if hex(base) in tables:
                continue
            end=base
            while end in fixups:
                end+=4
            values=struct.unpack_from('<'+'I'*((end-base)//4),blob,base)
            start=values[0]
            step=bytes.fromhex('515603ca03f5') # push ecx, push esi, add ecx,edx, add esi,ebp
            count=0
            for idx,target in enumerate(values[1:],1):
                if target!=start-idx*len(step) or blob[target:target+len(step)]!=step:
                    break
                count+=1
            assert count==640 and len(values)>count+1
            tail=values[count+1:]
            assert all(base<=t<end for t in tail)
            tables[hex(base)]=dict(entries=len(values),verified_indices=[0,count],
                                   unrolled_code=[hex(values[count]),hex(start)],
                                   pointers_into_table=len(tail),table_end=hex(end))
    assert set(i['address'] for i in other)<=set(calls+jumps)
    info=dict(slot=hex(slot),clock=clock,jumps=jumps,calls=calls,stores=stores,tables=tables)
    if calls and not stores:
        assert not any(blob[slot:slot+8])
        for site in calls:
            a=int(site,16)
            assert blob[a-9:a-8]==b'\xa1' and struct.unpack_from('<I',blob,a-8)[0]==slot+4
            assert blob[a-4:a]==bytes.fromhex('0bc07406')
        info['guard']='Adjacent zero-initialized flag. All literal calls skip when clear.'
    return info


if __name__=='__main__':
    results={n:examine(n,m) for n,m in profiles.items()}
    (directory/'raster-callback-routes.json').write_text(json.dumps(results,indent=2)+'\n')
    for n,r in results.items():
        print(n,len(r['clock']),len(r['jumps']),len(r['calls']),len(r['stores']),len(r['tables']))
