"""Compare local direction signs for both HUDs against the five original routines."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX
from rally_f0_page_routes import decode,hud_entries,profiles,stack
from rally_f0_replays import Original,u32

class PathView(C.Structure):
    _fields_=[('bytes',C.c_void_p),('size',C.c_size_t),('count',C.c_int)]

class Sign(C.Structure):
    _fields_=[('next',C.c_int),('kind',C.c_int),('remaining',C.c_float)]


def verify(name,lib):
    original=Original(name)
    pc=int(original.functions[hud_entries[name][0]]['calls'][12],16)
    f=original.functions[pc]
    blob=Path(profiles[name]['image']).read_bytes()
    ops=list(decode.disasm(blob[pc:pc+f['bytes']],pc))
    ref=lambda ins,k: ins.operands[k].mem.disp
    mode=ref(next(i for i in ops if i.mnemonic=='test'),0)
    car=next(i.operands[1].imm for i in ops if i.op_str.startswith('esi, 0x') and i.mnemonic=='add')
    next_sign=ref(next(i for i in ops if i.op_str.startswith('ecx, dword ptr [edx +')),1)
    head=ref(next(i for i in ops if i.op_str.startswith('ecx, dword ptr [0x')),1)
    timer=ref(next(i for i in ops if i.mnemonic=='fsubr'),0)
    kind=ref(next(i for i in ops if i.op_str.startswith('dword ptr [edx +') and i.op_str.endswith('], ecx')),0)
    dt=ref(next(i for i in ops if i.op_str.startswith('dword ptr [0x') and i.mnemonic=='fld'),0)
    loc=next(i for i in ops if i.op_str.startswith('eax, dword ptr [esi +'))
    assert ref(loc,1)==0x4d8
    uc=original.machine
    path=stack+0x400
    nodes=stack+0x1800
    uc.mem_write(head,u32(path));uc.mem_write(path,u32(nodes))
    draw=int(f['calls'][-1],16)
    draws=[]
    uc.mem_write(draw,b'\xc3')
    def capture(uc,at,size,data):
        draws.append((uc.reg_read(UC_X86_REG_EAX),uc.reg_read(UC_X86_REG_EDX)))
    uc.hook_add(UC_HOOK_CODE,capture,begin=draw,end=draw)
    cases=0
    for track in range(1,8):
        data=Path(f'build/assessment/series/rally-dec/MAP{track}/MAP{track}DIR.SPL').read_bytes()
        view=PathView()
        assert lib.rally_path_read(data,len(data),C.byref(view))==1
        uc.mem_write(path+0x1c,u32(view.count));uc.mem_write(nodes,data[8:])
        for index in range(view.count):
            cx,cz=struct.unpack_from('<2i',data,8+index*56+4)
            for flags,player in [(1,0),(4,0),(64,0),(64,1),(128,0),(256,0)]:
                slot=player if flags&64 else 0
                for dx,dz,delta in [(0,0,.04),(7999,0,.1),(8000,0,.5),(0,-8001,.75),(4800,6400,1.),(4799,6400,0.)]:
                    x,z=cx+dx,cz+dz
                    state=Sign(index,3,.5)
                    for addr,value in [(mode,flags),(next_sign+4*slot,index),(kind+4*slot,3),
                                       (car+0xcc8*player+0x4d8,x),(car+0xcc8*player+0x4e0,z)]:
                        uc.mem_write(addr,struct.pack('<i',value))
                    uc.mem_write(timer+4*slot,struct.pack('<f',.5))
                    uc.mem_write(dt,struct.pack('<f',delta))
                    draws.clear()
                    original.run(pc,player,0)
                    sprite=C.c_int();y=C.c_int()
                    shown=lib.rally_direction_step(C.byref(view),C.byref(state),x,z,C.c_float(delta),
                                                   flags,player,C.byref(sprite),C.byref(y))
                    assert draws==([(sprite.value,y.value)] if shown else []),(name,index,flags,dx,dz,draws)
                    actual=(state.next,state.kind,state.remaining)
                    expected=tuple(struct.unpack(fmt,uc.mem_read(addr+slot*4,4))[0]
                                   for addr,fmt in [(next_sign,'<i'),(kind,'<i'),(timer,'<f')])
                    assert actual==expected,(name,index,dx,expected,actual)
                    cases+=1
    return dict(entry=hex(pc),cases=cases,tracks=7,sha256=profiles[name]['image_sha256'])


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        dll=Path(tmp)/'path.dylib'
        subprocess.run(['cc','-Iport/src','-shared','port/src/screamerrally/sr_world_path.c','-o',dll],check=True)
        lib=C.CDLL(str(dll))
        report={name:verify(name,lib) for name in profiles if name!='s2'}
    out=Path('build/verification/rally-f2/direction-signs')
    out.mkdir(parents=True,exist_ok=True)
    (out/'routines.json').write_text(json.dumps(report,indent=2)+'\n')
    print(sum(r['cases'] for r in report.values()),'direction-sign cases')
