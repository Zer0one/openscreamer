"""Compare the five Rally page clocks and software fade tables with the original code."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP, UC_X86_REG_EIP
from rally_f0_page_routes import decode, profiles, read, stack
from rally_f0_replays import Original, STOP, u32

# STARTL callbacks and their opacity rates. The name page has two phases.
PAGES = {
    '0x30610': [2], '0x314f8': [2], '0x31ff4': [4], '0x333dc': [4],
    '0x33f4c': [4], '0x34658': [4], '0x34d60': [2,3], '0x35b14': [2],
    '0x36994': [2], '0x37528': [2], '0x37944': [2], '0x382d8': [2], '0x38a44': [2]
}


def word(data,addr):
    return struct.unpack_from('<f',data,addr)[0]


def check(name, pages, native):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    machine=Original.from_image(image,{}).machine
    # Identify the name callback's opacity slot by the trailing 3 * dt sum.
    address=int(pages['0x34d60']['entry'],16)
    ins=list(decode.disasm(image[address:address+0x2000],address))
    sums=[i for i in range(2,len(ins)) if ins[i].mnemonic=='fadd' and ins[i-1].mnemonic=='fmul'
          and ins[i-2].mnemonic=='fld' and ins[i+1].mnemonic=='fstp'
          and word(image,ins[i-1].operands[0].mem.disp)==3]
    assert len(sums)==1
    opacity=ins[sums[0]].operands[0].mem.disp
    colour=ins[sums[0]-4].operands[0].imm
    assert ins[sums[0]-4].mnemonic=='call' and ins[sums[0]-5].mnemonic=='push'
    # The target-colour setter immediately follows the white framebuffer clear.
    clear_index=next(i for i in range(sums[0]-45,sums[0]) if ins[i].mnemonic=='call' and
                     any(x.mnemonic=='mov' and x.op_str.endswith(', 0xffff') for x in ins[i-5:i]))
    setter=next(i.operands[0].imm for i in ins[clear_index+1:] if i.mnemonic=='call')
    page_report={}
    for role,expected in PAGES.items():
        address=int(pages[role]['entry'],16)
        body=list(decode.disasm(image[address:address+0x2000],address))
        adds=[i for i,x in enumerate(body) if x.mnemonic=='fadd' and x.operands[0].mem.disp==opacity][:len(expected)]
        assert len(adds)==len(expected),(name,role,adds)
        observed=[]
        for idx,rate in zip(adds,expected,strict=True):
            m=next(j for j in range(idx-3,idx) if body[j].mnemonic=='fmul')
            assert word(image,body[m].operands[0].mem.disp)==rate
            begin=body[m-1]
            assert begin.mnemonic=='fld'
            end_index=next(j for j in range(idx+1,idx+4) if body[j].mnemonic=='fstp')+1
            shade_first=role in ('0x30610','0x31ff4','0x333dc') or (role=='0x34d60' and rate==3)
            shade_at=min((j for j in range(max(0,idx-32),min(len(body),idx+44))
                          if body[j].mnemonic=='call' and body[j].operands[0].imm==colour),key=lambda j:abs(j-idx))
            assert (shade_at<idx)==shade_first,(name,role,rate)
            clocks=0
            for dt in (.02,.04,.05,.13,.2):
                previous=0.
                while previous<1:
                    machine.mem_write(begin.operands[0].mem.disp,struct.pack('<f',dt))
                    machine.mem_write(opacity,struct.pack('<f',previous))
                    machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
                    machine.emu_start(begin.address,body[end_index].address,count=16)
                    assert machine.reg_read(UC_X86_REG_EIP)==body[end_index].address
                    result=min(1.,word(machine.mem_read(opacity,4),0))
                    stored=ctypes.c_float(previous)
                    rendered=native.step(ctypes.byref(stored),dt,rate,shade_first)
                    assert stored.value==result and rendered==(previous if shade_first else result)
                    previous=result
                    clocks+=1
            observed.append(dict(rate=rate,samples=clocks,accumulate=hex(begin.address)))
        page_report[role]=observed
    if name=='rally-3dfx':
        machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
        machine.mem_write(stack+0x8000,u32(STOP))
        for value in (0,255):
            for reg in (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX):machine.reg_write(reg,value)
            machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
            machine.emu_start(setter,STOP,count=30)
            assert struct.unpack('<I',machine.mem_read(0x1479bc,4))[0]==value*0x010101
        entries=0
    else:
        body=list(decode.disasm(image[setter:setter+512],setter))
        body=body[:next(i for i,x in enumerate(body) if x.mnemonic=='ret')]
        slots=[x.operands[1].mem.disp for x in body if x.mnemonic=='mov' and x.op_str.startswith('edx, dword ptr [0x')]
        assert len(slots)==3
        starts=[0x900000,0x901000,0x903000]
        machine.mem_map(starts[0],0x4000)
        for ptr,loc in zip(slots,starts):machine.mem_write(ptr,u32(loc))
        entries=0
        for white in (0,1):
            machine.reg_write(UC_X86_REG_ESP,stack+0x8000)
            machine.mem_write(stack+0x8000,u32(STOP))
            for reg in (UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX):machine.reg_write(reg,white*255)
            machine.emu_start(setter,STOP,count=400000)
            assert machine.reg_read(UC_X86_REG_EIP)==STOP
            for level in range(32):
                rb,green=(ctypes.c_uint16*32)(),(ctypes.c_uint16*64)()
                native.channels(level,white,rb,green)
                for data,offset,ptr in zip((rb,green,rb),(11,0,0),starts):
                    row=[n<<offset for n in data]
                    actual=struct.unpack('<'+'I'*len(row),machine.mem_read(ptr+4*len(row)*level,4*len(row)))
                    assert all(p==(v<<16|v) for p,v in zip(actual,row)),(name,white,level)
                    entries+=len(row)
    return dict(pages=page_report,colour_setter=hex(setter),fade_service=hex(colour),table_entries=entries)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--live-clock',type=Path,nargs='+',help='name.json captures from --free-clock')
    args=parser.parse_args()
    outputs={}
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'fades.dylib'
        source='''#include "screamerrally/sr_menu_fade.h"
float step(float *v,float dt,int r,int first){return rally_menu_fade_step(v,dt,r,first);}
void channels(int l,int w,uint16_t *rb,uint16_t *g){rally_menu_fade_channels(l,w,rb,g);}'''
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],input=source,text=True,check=True)
        native=ctypes.CDLL(str(path))
        native.step.argtypes=[ctypes.POINTER(ctypes.c_float),ctypes.c_float,ctypes.c_int,ctypes.c_int]
        native.step.restype=ctypes.c_float
        for name,facts in read('menu-slot-variants').items():
            if name=='s2':continue
            outputs[name]=check(name,facts['page_pointer_correspondences'],native)
            print(name,outputs[name]['table_entries'])
        for path in args.live_clock or ():
            trace=json.loads(path.read_text())
            steps=iter(trace['steps'])
            assert trace['step'] is None
            for samples,rate,shade_first in ((trace['white'],2,0),([row['opacity'] for row in trace['black']],3,1)):
                stored=ctypes.c_float(0.)
                for expected in samples:
                    assert stored.value<1
                    assert native.step(ctypes.byref(stored),next(steps),rate,shade_first)==expected
                assert stored.value==1
            assert next(steps,None) is None
            print(path.parent.name,'live clock',len(trace['white']),len(trace['black']))
            route_path=path.with_name('arcade.json')
            if route_path.exists():
                routes=json.loads(route_path.read_text())
                for role,shade_first in [('0x30610',1),('0x36994',0)]:
                    stored=ctypes.c_float(0.)
                    route=routes[role]
                    for dt,expected in zip(route['steps'],route['shades'],strict=True):
                        assert native.step(ctypes.byref(stored),dt,2,shade_first)==expected
                    if shade_first:assert stored.value==1
                    else:assert len(route['steps'])==1
                print(path.parent.name,'Arcade entry and Escape',*[len(r['steps']) for r in routes.values()])
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(outputs,indent=2)+'\n')

if __name__=='__main__':
    main()
