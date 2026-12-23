"""Capture the dial's original draw in an Arcade race, including controlled RPM angles."""
import json
from pathlib import Path
import struct

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read as register


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    needle=int(register('race-instruments')['profiles'][name]['services']['needle'],16)
    ops=list(decode.disasm(image[needle:needle+1024],needle))
    ret=next(i for i,op in enumerate(ops) if op.mnemonic=='ret')
    line=next(op.operands[0].imm for op in reversed(ops[:ret]) if op.mnemonic=='call')
    glide=name=='rally-3dfx'
    ops=list(decode.disasm(image[line:line+1000],line))
    fb=None if glide else next(op for op in ops if op.op_str.startswith('edi, dword ptr [0x') and op.mnemonic=='add')
    w=640 if name in ('STARTH','START65H','rally-3dfx') else 320
    h=480 if glide else w*5//8
    stride=1 if args.exe in ('STARTL','STARTH') else 2
    demo,name_page,main,active,_,_,reader=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,read,word,key,main_slot):
        for _ in range(8):
            if word(main_slot)==0:break
            key('RIGHT')
        assert word(main_slot)==0
        cmd('BREAK')
        arm(needle)
        for _ in range(60):
            key('ENTER')
            if cmd('EXEC EV EIP').splitlines()[-1].strip()==f'{base+needle:x}':break
        wait([needle],10)
        def surface():
            if glide:
                status=cmd('EXEC REFVOODOOSURFACE')
                draw=int(status.split('Voodoo surfaces 640 480 ')[-1].split()[2])
                return (tmp/('BACK.565' if draw else 'FRONT.565')).read_bytes()
            return read(word(word(base+fb.address+fb.disp_offset)),w*h*stride)
        data=[]
        for i,override in enumerate([None,0.,.5,1.,1.5,2.,2.5,3.]):
            if i:
                arm(needle)
                wait([needle])
            regs=cmd('EXEC EV EAX ESP').splitlines()[-1].strip().split()
            pos,sp=(int(k,16) for k in regs)
            centre=list(struct.unpack('<2i',read(pos,8)))
            assert centre==[271,168],(args.exe,centre)
            if override is not None:
                bits=struct.unpack('<I',struct.pack('<f',override))[0]
                cmd(f'EXEC SMP {sp+4:x} d:{bits:x}')
            angle=struct.unpack('<f',read(sp+4,4))[0]
            target=word(sp)-base
            before=surface()
            arm(target)
            wait([target])
            after=surface()
            assert len(before)==len(after)==w*h*stride and before!=after
            x0,x1=w*235//320,w*307//320
            y0,y1=h*132//200,h*199//200
            for label,frame in [('before',before),('after',after)]:
                crop=b''.join(frame[(y*w+x0)*stride:(y*w+x1)*stride] for y in range(y0,y1))
                (out/f'{i}-{label}.bin').write_bytes(crop)
            data.append(dict(angle=angle,centre=centre,box=[x0,y0,x1,y1]))
        (out/'frames.json').write_text(json.dumps(dict(width=w,height=h,bytes_per_pixel=stride,
              needle=hex(needle),line=hex(line),frames=data),indent=2)+'\n')
        print(args.exe,len(data),flush=True)
    capture(args,main_probe=observe,menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    parser=arguments()
    parser.set_defaults(pro_track=None,fresh_profile=False)
    run(parser.parse_args())
