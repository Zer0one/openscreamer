"""Run the STRT3FX placement, size table and bitmap resampler on actual race artwork."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EAX,UC_X86_REG_EBP,UC_X86_REG_EBX,
                               UC_X86_REG_ECX,UC_X86_REG_EDX,UC_X86_REG_EIP,UC_X86_REG_ESP)
from rally_f0_replays import Original, STOP, stack, u32


def check(lib):
    orig=Original('rally-3dfx')
    u=orig.machine
    u.reg_write(UC_X86_REG_EBP,stack+0x6000)
    u.emu_start(0x551f1,0x55249,count=300000)
    assert u.reg_read(UC_X86_REG_EIP)==0x55249
    table=struct.unpack('<2048i',u.mem_read(0xaa6cc,8192))
    assert list(table)==[lib.y(i) for i in range(2048)]
    for y in range(-32,481):
        u.reg_write(UC_X86_REG_ESP,stack+0x6000)
        u.mem_write(stack+0x6000,struct.pack('<i',y))
        u.reg_write(UC_X86_REG_EBX,stack+0x5000);u.reg_write(UC_X86_REG_EAX,0)
        u.emu_start(0xbfcd4,0xbfcec,count=40)
        assert struct.unpack('<i',u.mem_read(stack+0x5008,4))[0]==lib.y(y)
    src,dst=0x500000,0x600000
    u.mem_map(src,0x80000);u.mem_map(dst,0x80000)
    results={}
    for bank in ['GAMEH','ATTRACTH']:
        data=Path(f'build/assessment/series/rally-dec/GAME2/{bank}.SPR').read_bytes()
        count,banks=struct.unpack_from('<II',data)
        total=0
        for i in range(count):
            _,oy,w,h,off,_=struct.unpack_from('<ii4I',data,12+24*i)
            size=table[h]
            base=12+24*count+512*banks+off
            bitmap=data[base:base+w*h]
            u.mem_write(src,bitmap);u.mem_write(dst,b'\xff'*(w*size))
            sp=stack+0x8000
            u.mem_write(sp,u32(STOP)+u32(src)+u32(dst))
            for reg,value in [(UC_X86_REG_ESP,sp),(UC_X86_REG_EAX,w),(UC_X86_REG_EDX,h),
                              (UC_X86_REG_EBX,w),(UC_X86_REG_ECX,size)]:
                u.reg_write(reg,value)
            u.emu_start(0xdb470,STOP,count=4000000)
            assert u.reg_read(UC_X86_REG_EIP)==STOP
            expected=bytes(u.mem_read(dst,w*size))
            native=b''.join(bitmap[j*w:(j+1)*w] for j in (lib.row(r,h,size) for r in range(size)))
            assert native==expected and table[oy]==lib.y(oy),i
            total+=len(expected)
        results[bank]=dict(sprites=count,pixels=total)
    return dict(table_entries=len(table),anchor_cases=513,banks=results)



if __name__=='__main__':
    with tempfile.TemporaryDirectory() as temp:
        src=Path(temp)/'rows.c';dll=src.with_suffix('.dylib')
        src.write_text('#include "screamerrally/sr_hud_instruments.h"\nint y(int r){return rally_glide_hud_y(r);}\n'
                       'int row(int r,int h,int n){return rally_glide_sprite_row(r,h,n);}\n')
        subprocess.run(['cc','-shared','-Iport/src',src,'-o',dll],check=True)
        result=check(C.CDLL(str(dll)))
    out=Path('build/verification/rally-f2/battle-window')
    out.mkdir(parents=True,exist_ok=True)
    (out/'original-hud-rows.json').write_text(json.dumps(result,indent=2)+'\n')
    print(result)
