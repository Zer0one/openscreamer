"""Run the original PTH destination selector on each supplied Rally track header."""
import hashlib
import json
import re
import struct
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP

from dat_container import read_container
from lzw import lzw_decode
from rally_f0_page_routes import decode, directory, original_machine, profiles, read, stack


def tracks():
    archives = read('asset-index')['archives']
    cd = Path('build/assessment/series/rally-cd')
    result = {}
    for number in range(1,8):
        name = f'MAP{number}'
        archive = f'DATA/{name}.DAT'
        data, records = read_container(cd/archive)
        assert hashlib.sha256(data).hexdigest()==archives[archive]['sha256']

        def unpack(filename):
            [r]=[r for r in records if r['name']==filename]
            packed = data[r['offset']:r['offset']+r['stored']]
            return lzw_decode(packed,r['uncompressed']) if r['method'] else packed

        pth = unpack(name+'.PTH')
        at = 4
        headers=[]
        for _ in range(struct.unpack_from('<I',pth)[0]):
            header = pth[at:at+100]
            at += 100
            pos=[]
            for _ in range(3):
                keys, = struct.unpack_from('<I',pth,at+28)
                assert keys
                pos.append(struct.unpack_from('<f',pth,at+48+12)[0])
                at+=48+keys*44
            headers.append((header,pos))
        assert at==len(pth)
        dtr=unpack(name+'DAT.DTR').decode('ascii').split('ANIMATIONS',1)[1].split('END_LIST',1)[0]
        rows=[l.split() for l in dtr.splitlines() if l.strip() and not l.lstrip().startswith('*')]
        result[name]=(headers,[int(r[5][1:]) for r in rows])
    return result


def profile(name, meta, fixtures):
    blob=Path(meta['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==meta['image_sha256']
    [r]=[r for r in read(name+'-census') if any(s['text']=='%s.pth' for s in r['original_strings'])]
    start=int(r['entry'],16)
    ops=list(decode.disasm(blob[start:start+r['bytes']],start))
    numeric=next(i for i,op in enumerate(ops) if op.mnemonic=='cmp' and op.op_str.endswith(', 0x30'))
    legacy = name=='s2'
    first=ops[numeric if legacy else numeric-1]
    end=next(op for op in ops[numeric:] if op.mnemonic=='call')
    machine=original_machine(blob)
    address = stack+0x4000
    frame=UC_X86_REG_EBP if legacy else UC_X86_REG_ESP
    disp = first.operands[0 if legacy else 1].mem.disp
    stored={}
    for track,(headers,sources) in fixtures.items():
        original={}
        native_decimal={}
        history=[]
        origin=None
        calibration = next(h for h in headers if re.match(rb'MV_1[^0-9]',h[0][8:]))
        for header,pos in [calibration,*headers]:
            machine.reg_write(frame,address)
            machine.reg_write(UC_X86_REG_ESP,address if not legacy else address-0x300)
            machine.mem_write(address+disp-11,header)
            machine.emu_start(first.address,end.address,count=70)
            assert machine.reg_read(UC_X86_REG_EIP)==end.address
            assert machine.reg_read(UC_X86_REG_ECX)==address+disp-11
            targets=[machine.reg_read(reg) for reg in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX)]
            label=header[8:].split(b'\0',1)[0].decode()
            assert label.startswith('MV_')
            declared=int(re.match(r'MV_([0-9]+)',label)[1])-1
            if origin is None:
                assert declared==0
                origin=targets
                continue
            indexes=[(t-o)//stride for t,o,stride in zip(targets,origin,(4,12,12))]
            slot=indexes[0]
            assert all(t==o+slot*stride for t,o,stride in zip(targets,origin,(4,12,12)))
            assert declared not in native_decimal
            native_decimal[declared]=pos
            original[slot]=pos
            history.append(dict(header=label,original_slot=slot,decimal_slot=declared))
        assert all(s in native_decimal for s in sources)
        stored[track]=dict(headers=history,sound_rows=len(sources),
                            absent_slots=[s for s in sources if s not in original],
                            changed_positions=[s for s in sources if s in original and original[s]!=native_decimal[s]])
    return dict(entry=r['entry'],first=hex(first.address),call=hex(end.address),tracks=stored)


if __name__=='__main__':
    fixtures=tracks()
    results={n:profile(n,m,fixtures) for n,m in profiles.items()}
    (directory/'ambient-slots.json').write_text(json.dumps(results,indent=2)+'\n')
    for track,r in results['rally']['tracks'].items():
        print(track,'headers',len(r['headers']),'rows',r['sound_rows'],'without slot',r['absent_slots'],
              'changed first point',r['changed_positions'])
