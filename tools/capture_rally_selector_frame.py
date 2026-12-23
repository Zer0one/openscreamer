"""Capture the selected car, scene camera and active surface at the end of the DOS menu draw."""
import json
import re
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import profiles,read as register,decode
from verify_rally_projection_software import PATHS
from verify_rally_ranked_glass import reflection_loop,read_reflected_vertices


def read_menu_surface(args,image,out,tmp,base,cmd,read,word,state):
    if args.exe in ('START65H','START65L'):
        high=args.exe=='START65H'
        start,clear=(0xe2d80,0xe357d) if high else (0xe38a8,0xe409d)
        slot=word(base+image.rindex(bytes.fromhex('0335'),start,clear)+2)
        surface=word(slot)
        rows=word(base+clear-0x62)
        w=word(rows+4)//2
        assert w in (320,640),w
        h=w*5//8
        pix=read(surface,w*h*2)
        (out/'dos.rgb565').write_bytes(pix)
        state.update(width=w,height=h)
    if args.exe in ('STARTL','STARTH'):
        high=args.exe=='STARTH'
        start=0xcb260 if high else 0xcbd48
        end=image.index(bytes.fromhex('81e37f7f0000'),start)
        slot=word(base+image.rindex(bytes.fromhex('0335'),start,end)+2)
        rows=word(base+image.rindex(bytes.fromhex('8b3cbd'),start,end)+3)
        stride=word(rows+4)
        w=640 if high else 320
        h=w*5//8
        lut=0x43c86 if high else 0x4387a
        table=struct.unpack('<256I',read(word(word(base+lut+2)),1024))
        assert all((c>>16)==(c&65535) for c in table)
        # The input raster row table still counts indexed units, but menu
        # 3D runs in VESA LIN16 and expands each index to a 16-bit pixel.
        mode=cmd('EXEC VGA MODE')
        assert 'M_LIN16' in mode and stride==w,(args.exe,stride,mode)
        pixels=read(word(slot),w*h*2)
        (out/'dos.rgb565').write_bytes(pixels)
        (out/'dos-palette.rgb565').write_bytes(struct.pack('<256H',*(c&65535 for c in table)))
        state.update(width=w,height=h,logical_pitch=stride,source_pitch=2*w,mode="M_LIN16")
    if args.voodoo_surface:
        assert args.exe=='STRT3FX'
        result=cmd('EXEC REFVOODOOSURFACE')
        m=re.search(r'Voodoo surfaces 640 480 (\d+) (\d+) ([01])',result)
        assert m,result
        front,back,draw=map(int,m.groups())
        state.update(width=640,height=480,front=front,back=back,draw_buffer=draw)
        for i,f in enumerate(('FRONT.565','BACK.565')):
            pixels=(tmp/f).read_bytes()
            assert len(pixels)==640*480*2
            (out/('dos.rgb565' if i==draw else 'other.rgb565')).write_bytes(pixels)


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    pages=register('menu-slot-variants')[name]['page_pointer_correspondences']
    page=int(pages['0x35b14']['entry'],16)
    circuit=int(pages['0x36994']['entry'],16)
    code=list(decode.disasm(image[page:page+3200],page))
    i=next(i for i,op in enumerate(code) if op.op_str=='ecx, 0xfffffbb4')
    first=code[i+1]
    slots=code[i+10]
    assert slots.mnemonic=='add' and slots.op_str.startswith('ecx, 0x')
    selected=next(op for op in code[i:] if op.op_str.startswith('ebp, dword ptr [esp +') and op.mnemonic=='cmp')
    i=next(i for i in range(i,len(code)-4) if code[i].mnemonic=='call' and code[i+1].op_str.startswith('eax, 0x') and code[i+2].mnemonic=='call' and code[i-2].op_str.startswith('eax, 0x'))
    camera=code[i-2]
    done=code[i+3].address
    demo,name_page,main,active,_,_,reader=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,read,word,key,active):
        def hit(pc,button=None):
            cmd('BREAK')
            arm(pc)
            if button:
                for _ in range(7):
                    key(button)
                    if cmd('EXEC EV EIP').strip().splitlines()[-1].strip()==f'{base+pc:x}':break
            wait([pc],20)
        def until_menu(pc,button):
            hit(pc,button)
            arm()
            time.sleep(.85)
        for _ in range(6):
            if word(active)==0:break
            key('RIGHT')
        assert word(active)==0
        until_menu(circuit,'ENTER')
        hit(page,'ENTER')
        arm(done)
        wait([done])
        def pose():
            sp=int(cmd('EXEC EV ESP').strip().splitlines()[-1],16)
            car=word(sp+selected.operands[1].mem.disp)
            slot=word(base+slots.address+2)
            assert car<5,car
            first_slot=word(word(base+first.address+2))
            actor=word(slot+28*(first_slot+car)+12)
            c=word(base+camera.address+1)
            return dict(car=car,object=list(struct.unpack('<8i',read(actor,32))),
                        camera=list(struct.unpack('<6i',read(c,24))))
        for _ in range(7):
            if pose()['car']==2:break
            arm()
            key('DOWN')
            hit(done)
        assert pose()['car']==2,pose()
        # The current frame's transforms and pixels are sampled at the return
        # of its own renderer, before any presentation or input clock can run.
        target=args.yaw
        for _ in range(120):
            state=pose()
            angle=state['object'][6]&2047
            if target is None or abs((angle-target+1024)%2048-1024)<=args.tolerance:break
            arm(done)
            wait([done])
        else:raise RuntimeError(('selector angle',state,target))
        state.update(page=hex(page),render_return=hex(done))
        read_menu_surface(args,image,out,tmp,base,cmd,read,word,state)
        (out/'selector.json').write_text(json.dumps(state,indent=2)+'\n')
        print(args.exe,state,flush=True)
        if args.display:
            previous=set(out.glob('*.png'))
            cmd('EXEC REFSCREEN')
            intervening=[]
            for _ in range(5):
                arm(done)
                wait([done])
                intervening.append(pose()['object'][6]&2047)
                images=set(out.glob('*.png'))-previous
                if images:
                    captured,=images
                    captured.replace(out/'display.png')
                    break
            else:raise RuntimeError('No displayed frame')
            state['next_draw_yaws']=intervening
        if name in PATHS or args.exe=='STRT3FX':
            pc=PATHS[name][0] if name in PATHS else 0x7aae0
            arm(pc,done)
            at=wait([pc,done])
            assert at==pc,('selector projection',hex(at),hex(pc))
            ops=list(decode.disasm(image[pc:pc+104],pc))
            centre=next(op for op in ops if op.op_str.startswith('ecx, dword ptr [0x'))
            state['projection']={'pc':hex(pc),'centre':word(word(base+centre.address+2))}
            (out/'selector.json').write_text(json.dumps(state,indent=2)+'\n')
        if args.reflection:
            procedure=reflection_loop(image)
            vertex_return=procedure+0xbb69f
            arm(vertex_return)
            wait([vertex_return])
            row=read_reflected_vertices(base+procedure,read,word)
            assert row['actor'][0]==state['object'][0] and len(row['uv'])==141
            row['camera']=struct.unpack('<6i',read(word(base+camera.address+1),24))
            (out/'original-uv.json').write_text(json.dumps([row])+'\n')
    capture(args,main_probe=observe,choice=args.choice.read_bytes() if args.choice else None,menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    p=arguments()
    p.add_argument('--voodoo-surface',action='store_true')
    p.add_argument('--display',action='store_true')
    p.add_argument('--reflection',action='store_true')
    p.add_argument('--choice',type=Path)
    p.add_argument('--yaw',type=int)
    p.add_argument('--tolerance',type=int,default=20)
    p.set_defaults(pro_track=None,fresh_profile=False)
    run(p.parse_args())
