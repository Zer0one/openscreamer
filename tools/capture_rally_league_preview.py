"""Measure the original colour change across the Championship exit-dialog draw, on one frame."""
import json
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_selector_frame import read_menu_surface
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read as register


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    pages=register('menu-slot-variants')[name]['page_pointer_correspondences']
    league=int(pages['0x382d8']['entry'],16)
    entry=int(pages['0x33f4c']['entry'],16)
    ops=list(decode.disasm(image[entry:entry+2600],entry))
    enter=next(i for i,o in enumerate(ops) if o.op_str=='eax, 0x20')
    roundop=next(o for o in ops[enter+1:enter+6] if o.mnemonic=='cmp')
    # The original divides the round-zero immediate return from the later modal here.
    assert roundop.op_str.startswith('dword ptr [0x') and roundop.op_str.endswith(', 0')
    first=next(i for i,o in enumerate(ops) if i>310 and o.op_str in ('ecx, 0x190','ecx, 0xc8','ecx, 0x280','ecx, 0x140'))
    shade=next(i for i in range(first,first+12) if ops[i].mnemonic=='call')
    end=next(o.address for o in ops[shade:] if o.mnemonic=='test' and o.op_str.endswith(', 3'))
    demo,name_page,main,active,_,_,reader=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,read,word,key,main_slot):
        def hit(pc,button):
            cmd('BREAK')
            arm(pc)
            for _ in range(10):
                key(button)
                if cmd('EXEC EV EIP').strip().splitlines()[-1].strip()==f'{base+pc:x}':break
            wait([pc],15)
        for _ in range(8):
            if word(main_slot)==1:break
            key('RIGHT')
        assert word(main_slot)==1
        hit(league,'ENTER')
        arm()
        time.sleep(.8)
        hit(entry,'ENTER')
        addr=word(base+roundop.address+roundop.disp_offset)
        cmd(f'EXEC SMP {addr:x} d:1')
        assert word(addr)==1
        # The input poll is downstream of the rendering and accepts a fresh Esc.
        arm()
        time.sleep(1.)
        hit(ops[shade].address,'ESC')
        captures={}
        for label,site in [('before',ops[shade].address),('after',ops[shade+1].address),('dialog',end)]:
            if label!='before':
                arm(site)
                wait([site])
            dest=out/label
            dest.mkdir(exist_ok=True)
            meta={}
            read_menu_surface(args,image,dest,tmp,base,cmd,read,word,meta)
            captures[label]=meta
        (out/'preview.json').write_text(json.dumps(dict(round=1,callback=hex(entry),shade=hex(ops[shade].operands[0].imm),
                                                   captures=captures),indent=2)+'\n')
        print(args.exe,hex(entry),captures['after'],flush=True)
    capture(args,main_probe=observe,menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    p=arguments()
    p.set_defaults(pro_track=None,fresh_profile=False)
    args=p.parse_args()
    args.voodoo_surface=args.exe=='STRT3FX'
    run(args)
