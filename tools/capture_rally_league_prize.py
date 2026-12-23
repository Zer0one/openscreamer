"""Observe a final Championship report, prize decision and rendered page in the original game."""
import json
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_selector_frame import read_menu_surface
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, read as register
from verify_rally_league_prizes import addresses


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image,award,_,fields=addresses(name)
    pages=register('menu-slot-variants')[name]['page_pointer_correspondences']
    report=int(pages['0x38a44']['entry'],16)
    pause=int(register('pause-selection')[name]['entry'],16)
    pos=int(register('race-instruments')['profiles'][name]['race_labels']['position']['label_draw'],16)
    ops=list(decode.disasm(image[report:report+3500],report))
    end=next(op.address for op in ops if op.address>award+650 and op.mnemonic=='test'
             and op.op_str.startswith('dword ptr [') and op.op_str.endswith('0x7fffffff'))
    win=next(i for i,op in enumerate(ops) if op.address>award and op.op_str=='edi, 1' and op.mnemonic=='cmp')
    camera_z=next(op.operands[0].mem.disp for op in reversed(ops[:win]) if op.mnemonic=='fistp' and op.op_str.startswith('dword ptr [0x'))
    cup_index=ops[win+3].operands[1].mem.disp
    cup_table=ops[win+4].operands[1].mem.disp
    demo,name_page,main,active,_,_,reader=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,read,word,key,main_slot):
        def hit(pc,button,n=60):
            cmd('BREAK')
            arm(pc)
            for _ in range(n):
                if cmd('EXEC EV EIP').splitlines()[-1].strip()==f'{base+pc:x}':break
                key(button)
            wait([pc],10)

        for _ in range(8):
            if word(main_slot)==1:break
            key('RIGHT')
        assert word(main_slot)==1
        hit(pos,'ENTER')
        arm()
        time.sleep(1)
        hit(pause,'ESC')
        arm(report)
        time.sleep(.6)
        key('UP')
        key('ENTER')
        wait([report])
        # Preserve the race, rank ordering, renderer and assets. Seed the
        # last round and points before the unmodified final-report callback.
        data_base=word(base+award+2)-fields['level']
        def set_value(address,value):cmd(f'EXEC SMP {data_base+address:x} d:{value:x}')
        def get_value(field):return word(data_base+fields[field])
        level=args.league
        rounds=struct.unpack_from('<I',image,fields['league_table']+28*level)[0]
        set_value(fields['level'],level)
        set_value(fields['round'],rounds)
        points=next(op.operands[1].mem.disp for op in ops if op.op_str.startswith('ebx, dword ptr [ecx +') and report+900<op.address<award)
        for i in range(6):set_value(points+12*i,50 if i==int(args.loss) else 0)
        hit(award,'ENTER')
        assert get_value('stage')==0 and get_value('round')==rounds
        pre=[get_value(k) for k in ('leagues','tracks')]
        frames=[]
        for i in range(50):
            arm(end)
            wait([end])
            if i in (0,15,49):
                dest=out/str(i);dest.mkdir(exist_ok=True)
                info={}
                read_menu_surface(args,image,dest,tmp,base,cmd,read,word,info)
                sp=int(cmd('EXEC EV ESP').splitlines()[-1].strip(),16)
                item=word(data_base+cup_table+28*word(data_base+cup_index+8*level))
                info['draw_camera_z']=struct.unpack('<i',read(data_base+camera_z,4))[0]
                info['draw_yaw']=word(item+0x18)
                info['camera_z']=struct.unpack('<f',read(sp+0x184,4))[0]
                info['labels_y']=struct.unpack('<2f',read(sp+0x17c,8))
                frames.append(info)
        state=get_value('stage')
        assert state==(2 if args.loss else 1),(get_value('local'),state,hex(points))
        info=dict(league=level,round=rounds,stage=state,pre=pre,post=[get_value(k) for k in ('leagues','tracks')],
                  fifth=[word(data_base+fields['fifth']+392*i) for i in range(4)],frames=frames)
        (out/'award.json').write_text(json.dumps(info,indent=2)+'\n')
        print(args.exe,info,flush=True)
    choice=(args.guest/'SR/CONFIG/CHOICE.DAT').read_bytes()
    capture(args,choice=choice,main_probe=observe,menu_sites=(demo,name_page,main,active,reader+0x52))


if __name__=='__main__':
    p=arguments()
    p.set_defaults(pro_track=None,fresh_profile=False)
    p.add_argument('--league',type=int,choices=range(4),required=True)
    p.add_argument('--loss',action='store_true')
    a=p.parse_args()
    a.voodoo_surface=a.exe=='STRT3FX'
    run(a)
