"""Read the Time Attack preview's camera, projected centre, live model and final RGB565 surface."""
import json
from pathlib import Path
import struct

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_selector_frame import read_menu_surface
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read as register
from verify_rally_projection_software import PATHS


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    entry=int(register('menu-slot-variants')[name]['page_pointer_correspondences']['0x34658']['entry'],16)
    code=list(decode.disasm(image[entry:entry+2600],entry))
    angle=next(i for i,o in enumerate(code) if o.op_str=='ecx, 0xa' and i>250)
    camera=next(o for o in code[angle-12:angle+8] if o.mnemonic=='mov' and o.op_str.startswith('eax, 0x'))
    slot=next(o for o in code if o.mnemonic=='cmp' and o.op_str.startswith('ecx, dword ptr [0x'))
    models=next(o for o in code if o.mnemonic=='imul' and '[edi +' in o.op_str)
    object_base=next(o for o in code if o.mnemonic=='mov' and o.op_str.startswith('eax, dword ptr [eax + 0x') and o.operands[1].mem.disp>0x10000)
    after=next(i for i,o in enumerate(code) if o.op_str=='eax, 0x7f')
    final=next(o for o in code[after:] if o.mnemonic=='fld')
    demo,name_page,main,active,_,_,reader=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,read,word,key,main_slot):
        for _ in range(8):
            if word(main_slot)==2:break
            key('RIGHT')
        assert word(main_slot)==2
        cmd('BREAK')
        arm(entry)
        for _ in range(6):
            key('ENTER')
            if cmd('EXEC EV EIP').strip().splitlines()[-1].strip()==f'{base+entry:x}':break
        wait([entry])
        # Stop after the sprite calls and before the first fade/presentation.
        arm(final.address)
        wait([final.address])
        selected=word(word(base+slot.address+slot.disp_offset))
        handles=word(base+models.address+models.disp_offset)
        records=word(base+object_base.address+object_base.disp_offset)
        actor=word(records+28*word(handles+8*selected))
        cam=word(base+camera.address+camera.imm_offset)
        pose=dict(slot=selected,model=list(struct.unpack('<8i',read(actor,32))),
                  camera=list(struct.unpack('<6i',read(cam,24))),entry=hex(entry),frame_end=hex(final.address))
        read_menu_surface(args,image,out,tmp,base,cmd,read,word,pose)
        if args.shade_table:
            # 0x33f4c calls the software modal shade over the same map bank.
            loads={'STARTL':0x457f1,'STARTH':0x45c11,'START65L':0xc692b,'START65H':0xc6dab}
            pc=loads[args.exe]
            op=next(decode.disasm(image[pc:pc+12],pc))
            assert op.op_str.startswith('esi, dword ptr [0x')
            table=word(word(base+pc+op.disp_offset))
            ops=list(decode.disasm(image[pc:pc+128],pc))
            offsets=[o.operands[1].mem.disp for o in ops if o.op_str.startswith(('ebx, dword ptr [esi + eax*4','ebx, dword ptr [eax + esi +'))][:3]
            assert len(offsets)==3 and offsets[0]==0x300
            components=[list(struct.unpack('<'+'I'*n,read(table+offset,n*4)))
                        for offset,n in zip(offsets,(32,64,32))]
            (out/'shade.json').write_text(json.dumps(components)+'\n')
        if name in PATHS or name=='rally-3dfx':
            pc=PATHS[name][0] if name in PATHS else 0x7aae0
            arm(pc,final.address)
            assert wait([pc,final.address])==pc
            op=next(o for o in decode.disasm(image[pc:pc+104],pc) if o.op_str.startswith('ecx, dword ptr [0x'))
            pose['centre']=word(word(base+op.address+op.disp_offset))
        (out/'preview.json').write_text(json.dumps(pose,indent=2)+'\n')
        print(args.exe,pose,flush=True)
    capture(args,main_probe=observe,menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    p=arguments()
    p.add_argument('--shade-table',action='store_true')
    p.set_defaults(pro_track=None,fresh_profile=False)
    args=p.parse_args()
    args.voodoo_surface=args.exe=='STRT3FX'
    run(args)
