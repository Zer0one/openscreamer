"""Compare the active Rally dial line writers against their native pixel footprints."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import (UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,
                               UC_X86_REG_EDX,UC_X86_REG_EIP,UC_X86_REG_ESP)
from rally_f0_page_routes import decode, profiles, read, stack
from rally_f0_replays import Original, STOP, u32


def check(name, native):
    image=Path(profiles[name]['image']).read_bytes()
    original=Original(name)
    uc=original.machine
    needle=int(read('race-instruments')['profiles'][name]['services']['needle'],16)
    entry=int(original.functions[needle]['calls'][-1],16)
    ops=list(decode.disasm(image[entry:entry+1000],entry))
    fbslot=next(op.operands[1].mem.disp for op in ops
                if op.mnemonic=='add' and op.op_str.startswith('edi, dword ptr [0x'))
    clips=list(dict.fromkeys(op.operands[1].mem.disp for op in ops
                          if op.mnemonic=='mov' and op.op_str.startswith('ebp, dword ptr [0x')))
    assert len(clips)>=4
    w=640 if name in ('STARTH','START65H') else 320
    h=w*5//8
    stride=2 if '65' in name else 1
    for at,v in zip(clips[:4],(0,h,0,w)):uc.mem_write(at,u32(v))
    colour_slot=next(op.operands[1].mem.disp for op in ops if op.mnemonic=='mov'
                     and op.op_str.startswith(('al, byte ptr [0x','ax, word ptr [0x')))
    uc.mem_write(colour_slot,struct.pack('<H',91))
    screen=0x500000
    uc.mem_map(screen,0x100000)
    uc.mem_write(fbslot,u32(screen))
    # Small grid includes zero length, reverse directions, tie cases, both axes
    # and all octants. A separate 60-pixel sweep covers the high-resolution dial.
    offsets=[(x,y) for x in range(-8,9) for y in range(-8,9)]
    offsets += [(x,y) for i in range(-60,61,3) for x,y in ((60,i),(i,-60),(-60,i),(i,60))]
    left,top=68,40
    rows=125
    for x,y in offsets:
        uc.mem_write(screen+top*w*stride,bytes(rows*w*stride))
        start_x,start_y=left+60,top+62
        for reg,v in ((UC_X86_REG_EAX,start_x),(UC_X86_REG_EBX,start_x+x),
                      (UC_X86_REG_EDX,start_y),(UC_X86_REG_ECX,start_y+y),(UC_X86_REG_ESP,stack+0x8000)):
            uc.reg_write(reg,v)
        uc.mem_write(stack+0x8000,u32(STOP))
        uc.emu_start(entry,STOP,count=5000)
        assert uc.reg_read(UC_X86_REG_EIP)==STOP
        # The same sweep is positioned in a 128-wide local tile on the host.
        buf=(C.c_ubyte*(128*rows))()
        native(buf,60,62,60+x,62+y)
        raw=bytes(uc.mem_read(screen+top*w*stride,rows*w*stride))
        crop=b''.join(raw[(row*w+left)*stride:(row*w+left+128)*stride:stride] for row in range(rows))
        assert bytes(buf)==crop,(name,x,y)
    return dict(entry=hex(entry),lines=len(offsets))


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        source=root/'needle.c'
        source.write_text('#include "screamerrally/sr_hud_instruments.h"\n'
                          'static void put(void *p,int x,int y){((unsigned char*)p)[128*y+x]=91;}\n'
                          'void line(void *p,int x,int y,int ex,int ey){rally_software_needle_line(x,y,ex,ey,put,p);}\n')
        lib=root/'needle.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',lib],check=True)
        raster=C.CDLL(str(lib)).line
        raster.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_int]
        result={n:check(n,raster) for n in ('rally','STARTH','START65L','START65H')}
    out=Path('build/verification/rally-f2/needle-raster')
    out.mkdir(exist_ok=True,parents=True)
    (out/'software.json').write_text(json.dumps(result,indent=2)+'\n')
    print(result)
