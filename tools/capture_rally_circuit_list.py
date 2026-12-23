"""Read the seven Arcade circuit slots and their animated thumbnails from a running DOS menu."""
import json
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_selector_frame import read_menu_surface
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read as register
from verify_rally_dos_profile_routes import crypt


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    pages=register('menu-slot-variants')[name]['page_pointer_correspondences']
    entry=int(pages['0x36994']['entry'],16)
    ops=list(decode.disasm(image[entry:entry+2600],entry))
    last=next(i for i,op in enumerate(ops) if op.mnemonic=='mov' and op.op_str=='ecx, 0x56')
    end=next(i for i in range(last,last+10) if ops[i].mnemonic=='call')+1
    tick=next(i for i,op in enumerate(ops[:last]) if op.op_str.endswith(', 0x20') and op.mnemonic=='test')
    clock=ops[tick-1]
    slot=next(op for op in ops[:tick] if op.mnemonic=='cmp' and op.op_str.startswith(('edi, dword ptr [0x','esi, dword ptr [0x')) and op.address>ops[tick-10].address)
    sprite=ops[end-1].operands[0].imm
    draws=[op.address for op in ops[tick-25:end] if op.mnemonic=='call' and op.operands[0].imm==sprite]
    assert len(draws)==6
    frame=next(op.address for op in ops[:tick] if op.mnemonic=='imul' and op.op_str=='esi, esi, 0x28')
    demo,name_page,main,active,_,_,reader=SITES[args.exe]
    choice=bytearray(crypt((args.guest/'SR/CONFIG/CHOICE.DAT').read_bytes(),False))
    struct.pack_into('<I',choice,0x1c,0)
    struct.pack_into('<I',choice,0x24,4)
    def observe(out,tmp,base,cmd,arm,wait,read,word,key,main_slot):
        for _ in range(8):
            if word(main_slot)==0:break
            key('RIGHT')
        assert word(main_slot)==0
        cmd('BREAK')
        arm(entry)
        for _ in range(10):
            key('ENTER')
            if cmd('EXEC EV EIP').splitlines()[-1].strip()==f'{base+entry:x}':break
        wait([entry])
        selected=word(base+slot.address+slot.disp_offset)
        ticks=word(base+clock.address+clock.disp_offset)
        rows=[]
        for target in range(7):
            arm()
            time.sleep(.8)
            for _ in range(8):
                if word(selected)==target:break
                key('DOWN')
            assert word(selected)==target
            time.sleep(1.2)
            cmd('BREAK')
            arm(frame)
            wait([frame])
            calls=[]
            sites=[*draws,ops[end].address]
            for _ in range(11):
                arm(*sites)
                if wait(sites)==ops[end].address:break
                values=cmd('EXEC EV EDX EBX ECX').splitlines()[-1].strip().split()
                calls.append([int(value,16) for value in values])
            assert len(calls)==10,(args.exe,calls)
            sp=int(cmd('EXEC EV ESP').splitlines()[-1].strip(),16)
            sprite_state=struct.unpack('<47f',read(sp,188))
            row=dict(slot=word(selected),ticks=word(ticks),sprites=calls,callback=hex(entry),
                     positions=[[sprite_state[i*3],sprite_state[i*3+1]] for i in range(7)],
                     thumbnail_x=sprite_state[42])
            dest=out/str(target)
            dest.mkdir(exist_ok=True)
            read_menu_surface(args,image,dest,tmp,base,cmd,read,word,row)
            rows.append(row)
        (out/'list.json').write_text(json.dumps(rows,indent=2)+'\n')
        print(args.exe,len(rows),flush=True)
    capture(args,main_probe=observe,choice=crypt(choice,True),menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    parser=arguments()
    parser.set_defaults(pro_track=None,fresh_profile=False)
    args=parser.parse_args()
    args.voodoo_surface=args.exe=='STRT3FX'
    run(args)
