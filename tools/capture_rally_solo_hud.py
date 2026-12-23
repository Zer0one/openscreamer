"""Record standing, lap and clock submissions from the original single-player Arcade HUD."""
import json
from pathlib import Path
import struct

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, hud_entries, profiles, read as register


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    info=register('race-instruments')['profiles'][name]
    pos=int(info['race_labels']['position']['label_draw'],16)
    draw=int(info['services']['text'],16)
    end=hud_entries[name][1]
    sites=[op.address for op in decode.disasm(image[pos:end],pos)
           if op.mnemonic=='call' and op.operands[0].imm==draw][:13]
    assert len(sites)==13 and sites[2]==int(info['race_labels']['lap']['label_draw'],16)
    demo,name_page,main,active,_,_,reader=SITES[args.exe]

    def observe(out,tmp,base,cmd,arm,wait,read,word,key,main_slot):
        for _ in range(8):
            if word(main_slot)==0:break
            key('RIGHT')
        assert word(main_slot)==0
        cmd('BREAK')
        arm(pos)
        for _ in range(60):
            key('ENTER')
            if cmd('EXEC EV EIP').splitlines()[-1].strip()==f'{base+pos:x}':break
        wait([pos])
        draws=[]
        for i,pc in enumerate(sites):
            if i:
                arm(pc)
                wait([pc])
            args_line=cmd('EXEC EV EDX EBX ECX ESP').splitlines()[-1].split()
            x,y,string,sp=[int(v,16) for v in args_line]
            face,colour,gap=struct.unpack('<iii',read(sp,12))
            label=read(string,32).split(b'\0')[0].decode('latin1')
            draws.append(dict(pc=hex(pc),x=x,y=y,text=label,face=face,colour=colour,gap=gap))
        (out/'text.json').write_text(json.dumps(draws,indent=2)+'\n')

    capture(args,main_probe=observe,menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    parser=arguments()
    parser.set_defaults(pro_track=None,fresh_profile=False)
    run(parser.parse_args())
