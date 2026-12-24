"""Execute the original garage key dispatcher and compare its state and sample requests."""
import argparse
import ctypes as C
import itertools
import json
from pathlib import Path
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles, read
from verify_rally_car import Original


class Garage(C.Structure):
    _fields_=[(s,C.c_int) for s in ('stage','car','slot','action')]


def section(name):
    image=Path(profiles[name]['image']).read_bytes()
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    entry=int(pages['0x31ff4']['entry'],16)
    ops=list(decode.disasm(image[entry:entry+0x1000],entry))
    end=next(i for i,o in enumerate(ops) if o.op_str=='edx, 0x384' and ops[i-1].mnemonic=='je')
    start=next(ops[i+1].operands[0].imm
                  for i in range(end-20,end) if ops[i].op_str=='eax, 0x20')
    return image,[o for o in ops if start<=o.address<=ops[end].address],pages


def compare(name,base,native):
    image,ops,pages=section(name)
    assert [o.mnemonic for o in base]==[o.mnemonic for o in ops]
    addr={};stack={};pc={}
    for source,dest in zip(base,ops,strict=True):
        pc[source.address]=dest.address
        for a,b in zip(source.operands,dest.operands,strict=True):
            if a.type==3:
                table=stack if source.reg_name(a.mem.base)=='esp' else addr
                assert table.setdefault(a.mem.disp,b.mem.disp)==b.mem.disp
    service=next(o.operands[0].imm for o in ops if o.mnemonic=='call')
    dos=Original(image)
    calls=[]
    def record(u,_pc,_size,_data):
        sp=u.reg_read(UC_X86_REG_ESP)
        calls.append((u.reg_read(UC_X86_REG_EDX),u.reg_read(UC_X86_REG_ECX),dos.geti(sp+8)))
        assert (u.reg_read(UC_X86_REG_EBX),dos.geti(sp+4))==(0,0)
    dos.u.hook_add(UC_HOOK_CODE,record,begin=service,end=service)
    dos.u.mem_write(service,b'\xc2\x08\x00')
    count=0
    for mode,fifth,slot,stage in itertools.product((1,2),range(2),range(5),range(3)):
        for car in range(4+fifth):
            if car==4 and stage==1 or stage==2 and mode==1 and (not slot or car==4):
                continue
            for action,nav in itertools.product(range(3 if mode==2 and slot and car<4 else 2),range(6)):
                key=(4,8,1,2,16,32)[nav]
                for field,value in ((0x12a388,0),(0x12a44c,car),(0x12a450,fifth),(0x13494c,stage),
                        (0x134954,0 if mode==1 else 2),(0x1347d4,slot),(0x134958,0),
                        (0x13490c,0),(0x134378,key)):
                    dos.i(addr[field],value)
                dos.i(dos.STACK+stack[0x17c],0)
                dos.i(dos.STACK+stack[0x180],action)
                calls.clear()
                dos.run(pc[0x32b41],pc[0x32b86])
                page=dos.geti(addr[0x13490c])
                expected=3 if page==int(pages['0x333dc']['entry'],16) else 2 if dos.geti(addr[0x134958]) else int(bool(page))
                garage=Garage(stage,car,slot,action)
                cue=(C.c_int*3)()
                result=native(C.byref(garage),mode,fifth,nav,C.byref(cue))
                assert result==expected and calls==([tuple(cue)] if cue[0]>=0 else []),(name,stage,nav,calls,tuple(cue))
                assert (garage.stage,garage.car,garage.slot,garage.action)==(
                    dos.geti(addr[0x13494c]),dos.geti(addr[0x12a44c]),dos.geti(addr[0x1347d4]),dos.geti(dos.STACK+stack[0x180]))
                count+=1
    return dict(cases=count,entry=hex(pc[0x32b41]),sound=hex(service),image=profiles[name]['image_sha256'])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        lib=Path(work)/'garage.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','-o',lib],check=True)
        native=C.CDLL(str(lib)).rally_garage_input
        base=section('rally')[1]
        rows={name:compare(name,base,native) for name in profiles if name!='s2'}
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(rows,indent=2)+'\n')
    print({k:v['cases'] for k,v in rows.items()})
