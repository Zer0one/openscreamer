"""Draw the Free Driving board through each original rasterizer and compare installed race pixels."""
from array import array
import argparse
import json
from pathlib import Path
import struct

from unicorn.x86_const import (UC_X86_REG_EAX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_EDX,
                               UC_X86_REG_EIP,UC_X86_REG_ESP)
from rally_f0_replays import Original,STOP,stack,u32
from rally_f0_page_routes import read


def reference(name,scale,high,glide,regular,*,options=None,loading=None,regular_times=None,race_lines=None):
    original=Original(name)
    text_pc=int(read('race-instruments')['profiles'][name]['services']['text'],16)
    w,h=320*scale,480 if glide else 200*scale
    machine=original.machine
    screen=0x500000;context=0x600000;data=0x700000
    for where in (screen,context,data):machine.mem_map(where,0x100000)
    def write32(at,value):machine.mem_write(at,u32(value))
    assets=Path('build/assessment/series/rally-dec')
    bank='GRAF2/MENU' if options is not None or loading is not None else f"GAME{2 if high else 1}/GAME"
    font=(assets/f"{bank}{'H' if scale==2 else 'L'}.FNT").read_bytes()
    count=font[0]
    glyphs=data+0x10000
    machine.mem_write(data,font[1:1+32*count]);ptr=1+32*count
    for i in range(count):
        n=struct.unpack_from('<I',font,1+32*i+8)[0]
        machine.mem_write(glyphs+i*1280,font[ptr:ptr+8*n]);ptr+=8*n
    size=struct.unpack_from('<I',font,ptr)[0]
    palbytes=512 if high else 0
    machine.mem_write(data+0x30000,font[ptr+4+palbytes:ptr+4+palbytes+size])
    if high:
        machine.mem_write(data+0x20000,font[ptr+4:ptr+516])
    shift=0 if high else 4
    for offset,value in [(0x40,data+0x30000),(0x44,count),(0x48,glyphs),(0x4c,data),
                         (0x54,data+0x20000),(0x58,0),(0x5c,w),(0x60,0),(0x64,h)]:
        write32(context+offset+shift,value)
    fbptr={'rally':0x1371d4,'STARTH':0x1371dc,'START65L':0x146e44,'START65H':0x146e64,'rally-3dfx':0x1479a4}
    write32(fbptr[name],screen)
    if glide:
        # Supply the physical buffer at the Glide boundary only.
        machine.mem_write(0xeea21,b'\xc2\x18\0');machine.mem_write(0xeea30,b'\xc2\x08\0')
        write32(0xc448c,1280)
    sentinel=0xfaad if high else 0xfe
    machine.mem_write(screen,struct.pack('<H' if high else 'B',sentinel)*(w*h))
    def text(x,y,s,colour,face=3,gap=-1,*,physical=False):
        sp=stack+0x8000
        machine.mem_write(sp,struct.pack('<Iiii',STOP,face,colour,gap))
        machine.mem_write(stack+0x400,s+b'\0')
        for reg,value in [(UC_X86_REG_ESP,sp),(UC_X86_REG_EAX,context),(UC_X86_REG_EBX,y if physical else y*scale),
                          (UC_X86_REG_EDX,x if physical else x*scale),(UC_X86_REG_ECX,stack+0x400)]:
            machine.reg_write(reg,value)
        machine.emu_start(text_pc,STOP,count=1000000 if options is not None or loading is not None else 100000)
        assert machine.reg_read(UC_X86_REG_EIP)==STOP
    if loading is not None:
        for label,x,y,face,colour,gap in loading:
            text(x//scale,y//scale,label.encode('latin1'),colour,face,gap)
    elif options is not None:
        values,selected=options
        strings=[s for s in (assets/'LOCAL/STRINGS.TXT').read_bytes().splitlines() if not s.startswith(b'*')]
        rows=struct.unpack_from('<I',font,1+3*32)[0]//scale
        y=48
        for i in range(9):
            lit=i==selected
            text(10,y,strings[112+i],3 if lit and i==8 else 1,3 if lit and i==8 else 2,2*scale)
            if i<8:
                text(200,y,strings[values[i]],3 if lit else 1,3 if lit else 2,2*scale)
                if lit:
                    text(200,y,b':',1,2,2*scale)
            y=int(y+1.2*rows)
    elif race_lines is not None:
        for x,y,label,face,colour,gap in race_lines:
            text(x,y,label,colour,face,gap,physical=True)
    elif regular_times is not None:
        for i,value in enumerate(regular_times):
            text(270,64+16*i,b'\1'+value,1)
    elif regular:
        for x,y,label in [(8,56,b'THIS LAP'),(8,72,b'TOTAL'),(270,56,b'BEST LAP'),(270,72,b'BEST TOTAL')]:
            text(x,y,label,3)
            text(x,y+8,b'\1'+(b'00:00:00' if x==8 else b'--:--:--'),1)
        text(8,2,b'LAP',3)
    else:
        for i in range(5):
            y=56+8*i
            for x in (8,261):text(x,y,bytes([65+i]),3)
            text(18,y,b'\1'+(b'00:00:00' if i==0 else b'--:--:--'),1)
            text(266,y,b'\1 --:--:--',1)
        for x,label,value in [(8,b'THIS LAP',b'00:00:00'),(270,b'BEST LAP',b'--:--:--')]:
            text(x,16,label,3);text(x,24,b'\1'+value,1)
    frame=array('H' if high else 'B')
    frame.frombytes(machine.mem_read(screen,w*h*(2 if high else 1)))
    def rgb(v):
        if high:
            r,g,b=v>>11,v>>5&63,v&31
            return bytes(((r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)))
        return bytes((c<<2)|(c>>4) for c in pal[3*v:3*v+3])
    pal=(assets/'MAP31/MAP3.COL').read_bytes()
    return [(i,rgb(v)) for i,v in enumerate(frame) if v!=sentinel]


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=Path('build/verification/rally-f2/free-sectors/installed'))
    parser.add_argument('--regular',action='store_true')
    args=parser.parse_args()
    root=args.root
    result={}
    profiles={'rally':('low','256'),'STARTH':('high','256'),'START65L':('low','65k'),
              'START65H':('high','65k'),'rally-3dfx':('high','3dfx')}
    for name,(res,render) in profiles.items():
        width=640 if res=='high' else 320
        original=reference(name,width//320,render!='256',render=='3dfx',args.regular)
        assert len(original)>500
        for backend in (('metal','opengl') if render=='3dfx' else ('metal',)):
            case=f'{res}-{render}-{backend}'
            p=(root/case/('garage-regular.ppm' if args.regular else 'garage-free.ppm')).read_bytes().split(b'\n',3)[3]
            misses=[i for i,rgb in original if p[3*i:3*i+3]!=rgb]
            result[case]=dict(matched=len(original)-len(misses),original=len(original))
            print(case,result[case],[(i%width,i//width) for i in misses[:3]])
    (root/('original-regular.json' if args.regular else 'original-board.json')).write_text(json.dumps(result,indent=2)+'\n')
    assert all(r['matched']==r['original'] for r in result.values())
