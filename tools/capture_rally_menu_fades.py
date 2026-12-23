"""Measure both phases of the name callback in the five original executables."""
import json
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture
from rally_f0_page_routes import decode, profiles, read


def f32(n):
    return struct.unpack('<f',struct.pack('<f',n))[0]


def run(args):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(args.exe,args.exe)
    image=Path(profiles[name]['image']).read_bytes()
    routine=json.loads(args.routines.read_text())[name]
    record=routine['pages']['0x34d60']
    start,end=[int(row['accumulate'],16) for row in record]
    ins=list(decode.disasm(image[start:end+45],start))
    dt_operand=start+ins[0].disp_offset
    add=next(i for i in ins if i.mnemonic=='fadd')
    after_increment_start=ins[next(j for j,x in enumerate(ins) if x.address==end)+1].address
    white_call=next(i for i in ins if i.mnemonic=='call' and i.operands[0].imm==int(routine['fade_service'],16))
    demo,keyboard,main,active,_,_,reader=SITES[args.exe]
    def observe(out,tmp,base,cmd,arm,wait,fetch,word,key):
        def reach(site,button):
            cmd('BREAK')
            arm(site)
            for _ in range(12):
                key(button)
                if cmd('EXEC EV EIP').strip().splitlines()[-1].strip()==f'{base+site:x}':break
            wait([site],10)
        arm(demo)
        wait([demo],55)
        arm()
        time.sleep(.65)
        reach(keyboard,'ESC')
        if args.terminal:
            # First call after the last black-fade accumulation is the page
            # handoff. Its final presenter is also called between Glide clears.
            tail=list(decode.disasm(image[end:end+90],end))
            entry=next(i.operands[0].imm for i in tail if i.mnemonic=='call')
            body=[]
            for i in decode.disasm(image[entry:entry+140],entry):
                body.append(i)
                if i.mnemonic=='ret':break
            calls=[i for i in body if i.mnemonic=='call']
            present=calls[-1].operands[0].imm
            returns=[i.address+i.size for i in calls if i.operands[0].imm==present]
            ptr=next(i for i in body if i.mnemonic=='mov' and 'dword ptr [0x' in i.op_str)
            count=next(i.operands[1].imm for i in body if i.op_str.startswith(('ebx, 0x','edx, 0x')))
            arm()
            time.sleep(.65)
            reach(entry,'ENTER')
            reports=[]
            for ret in returns:
                arm(ret)
                wait([ret])
                if args.exe=='STRT3FX':
                    assert 'Voodoo surfaces 640 480' in cmd('EXEC REFVOODOOSURFACE')
                    pages=[(tmp/(f+'.565')).read_bytes() for f in ('FRONT','BACK')]
                else:
                    buffer=word(word(base+ptr.address+ptr.disp_offset))
                    pages=[fetch(buffer,2*count)]
                reports.append([dict(pixels=len(p)//2,nonblack_words=sum(v[0]!=0 for v in struct.iter_unpack('<H',p))) for p in pages])
            report=dict(entry=hex(entry),fill=hex(calls[0].operands[0].imm),shade=hex(calls[-2].operands[0].imm),
                        presenter=hex(present),words=count,presentations=reports)
            (out/'terminal.json').write_text(json.dumps(report,indent=2)+'\n')
            return
        if args.name_random:
            from verify_rally_random_stream import generator_layout
            generator,getter,setter,_=generator_layout(image)
            slot=word(base+getter+1)
            first=next(i.address for i in decode.disasm(image[keyboard:keyboard+0x2000],keyboard)
                       if i.mnemonic=='call' and i.operands[0].imm==generator)
            release=list(decode.disasm(image[first:first+240],first))
            stop=next(release[j+1].operands[0].imm for j,i in enumerate(release) if i.op_str=='ebx, 0xa80')
            velocity=next(i for i in release if i.mnemonic=='fstp' and 'ebx' in i.op_str)
            data=word(base+velocity.address+velocity.disp_offset)
            before=word(slot)
            arm()
            time.sleep(.65)
            reach(first,'ENTER')
            begin=word(slot)
            arm(stop)
            wait([stop])
            final_seed=word(slot)
            tokens=[struct.unpack('<3f',fetch(data+96*i,12)) for i in range(28)]
            report=dict(edition=args.exe,entry_seed=before,release_seed=begin,final_seed=final_seed,velocity=tokens,
                        generator=hex(generator),getter=hex(getter),seed_setter=hex(setter))
            (out/'name-random.json').write_text(json.dumps(report,indent=2)+'\n')
            return
        arm()
        time.sleep(.65)
        # Stop just before the first white-phase multiply. The game has already
        # read Enter and released its letters. Pin only the filtered test dt.
        reach(start,'ENTER')
        report={}
        dt=word(base+dt_operand)
        opacity=word(base+add.address+add.disp_offset)
        def sample(address):
            return struct.unpack('<f',fetch(address,4))[0]
        if args.selectors:
            arm(main)
            wait([main])
        else:
            steps=[]
            def timestep():
                if not args.free_clock:
                    cmd(f'EXEC SMP {dt:x} d:3ca3d70a')
                value=sample(dt)
                assert value>0 and (args.free_clock or value==f32(.02))
                steps.append(value)
                return value
            alpha=0
            whites=[]
            while alpha<1:
                delta=timestep()
                arm(white_call.address)
                wait([white_call.address])
                alpha=min(1.,f32(alpha+2*delta))
                actual=sample(opacity)
                assert actual==alpha,(args.exe,len(whites),hex(dt),actual,alpha)
                whites.append(alpha)
                if alpha<1:
                    arm(start)
                    wait([start])
            arm(end)
            wait([end])
            alpha=0
            blacks=[]
            while alpha<1:
                actual=sample(opacity)
                assert actual==alpha,(args.exe,len(whites),hex(dt),actual,alpha)
                level=int(alpha*31)
                row=dict(level=level,opacity=alpha)
                if args.exe=='STRT3FX':
                    result=cmd('EXEC REFVOODOOSURFACE')
                    assert 'Voodoo surfaces 640 480' in result
                    for file in ('FRONT','BACK'):
                        data=(tmp/(file+'.565')).read_bytes()
                        row[file]=[struct.unpack_from('<H',data,(y*640+x)*2)[0] for x,y in [(320,240),(160,120),(0,479)]]
                blacks.append(row)
                alpha=f32(alpha+3*timestep())
                if alpha<1:
                    # Rearm after the current instruction has executed.
                    arm(after_increment_start)
                    wait([after_increment_start])
                    arm(end)
                    wait([end])
            arm(main)
            wait([main])
            report.update(white=whites,black=blacks,main=hex(main),steps=steps,step=None if args.free_clock else f32(.02))
            (out/'name.json').write_text(json.dumps(report,indent=2)+'\n')
            print(args.exe,len(whites),len(blacks),'main',flush=True)
        if args.arcade or args.secondary or args.selectors:
            pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
            route={}
            def transition(role,button,destination,*,selection=None,inputs=(),immediate=False):
                target=int(pages[destination]['entry'],16)
                accum=int(routine['pages'][role][0]['accumulate'],16)
                block=list(decode.disasm(image[accum:accum+1400],accum))
                loop=next(i for i,op in enumerate(block) if i>=2 and op.mnemonic=='je' and op.operands[0].imm<accum
                          and block[i-1].mnemonic=='test' and block[i-2].mnemonic=='call')
                present=block[loop-2]
                assert present.mnemonic=='call' and block[loop-1].mnemonic=='test'
                # Some garage editions spend longer loading their geometry.
                # Wait for the first page presentation before sending an action.
                arm(present.address)
                wait([present.address])
                arm()
                time.sleep(.25)
                if selection is not None:
                    cursor=word(base+active)
                    for _ in range(10):
                        if word(cursor)==selection:break
                        key('RIGHT')
                    assert word(cursor)==selection
                for event in inputs:key(event)
                reach(accum,button)
                elapsed=[]
                shades=[]
                while True:
                    before=sample(opacity)
                    delta=sample(dt)
                    arm(present.address)
                    wait([present.address])
                    after=sample(opacity)
                    rate=routine['pages'][role][0]['rate']
                    expected=f32(before+rate*delta)
                    assert after in (expected,min(1.,expected)),(role,after,expected)
                    elapsed.append(delta)
                    shades.append(before if role in ('0x30610','0x31ff4','0x333dc') else min(1.,after))
                    arm(accum,target)
                    if wait([accum,target])==target:break
                    assert len(elapsed)<256
                if immediate:assert len(elapsed)==1,(role,destination,len(elapsed))
                else:assert after>=1,(role,destination,after)
                return dict(steps=elapsed,shades=shades,target=hex(target),immediate=immediate,role=role)
            if args.arcade:
                route['0x30610']=transition('0x30610','ENTER','0x36994',selection=0)
                route['0x36994']=transition('0x36994','ESC','0x30610',immediate=True)
                (out/'arcade.json').write_text(json.dumps(route,indent=2)+'\n')
            if args.secondary:
                route={}
                for label,role,button,dest,selection,inputs,immediate in (
                    ('open-options','0x30610','ENTER','0x37528',4,(),False),
                    ('open-records','0x37528','ENTER','0x37944',None,('DOWN',)*8,False),
                    ('leave-records','0x37944','ESC','0x37528',None,(),True),
                    ('leave-options','0x37528','ESC','0x30610',None,(),True),
                    ('open-multiplayer','0x30610','ENTER','0x314f8',3,(),False),
                    ('leave-multiplayer','0x314f8','ESC','0x30610',None,(),True)):
                    route[label]=transition(role,button,dest,selection=selection,inputs=inputs,immediate=immediate)
                    (out/'secondary.json').write_text(json.dumps(route,indent=2)+'\n')
                print(args.exe,'secondary transitions',*[len(row['steps']) for row in route.values()],flush=True)
            if args.selectors:
                route={}
                championship=(
                    ('open-leagues','0x30610','ENTER','0x382d8',1,False),
                    ('league-preview','0x382d8','ENTER','0x33f4c',None,False),
                    ('league-garage','0x33f4c','ENTER','0x31ff4',None,False),
                    ('back-to-preview','0x31ff4','ESC','0x33f4c',None,False),
                )
                attack=(
                    ('open-attack','0x30610','ENTER','0x34658',2,False),
                    ('attack-garage','0x34658','ENTER','0x31ff4',None,False),
                    ('back-to-attack','0x31ff4','ESC','0x34658',None,False),
                    ('leave-attack','0x34658','ESC','0x30610',None,True))
                editor=attack[:2]+(
                    ('configure','0x31ff4','ENTER','0x333dc',None,False),
                    ('leave-editor','0x333dc','ENTER','0x31ff4',None,False))
                battle=(
                    ('open-multiplayer','0x30610','ENTER','0x314f8',3,False),
                    ('enter-names','0x314f8','ENTER','0x34d60',None,False),
                    ('second-car','0x35b14','ENTER','0x35b14',None,True),
                    ('battle-circuit','0x35b14','ENTER','0x36994',None,True))
                routes=dict(championship=championship,attack=attack,editor=editor,battle=battle)
                inputs={'configure':('ENTER','DOWN','ENTER','RIGHT','RIGHT'),
                        'leave-editor':('ESC',), 'second-car':('ENTER',),'battle-circuit':('ENTER',)}
                for label,role,button,dest,selection,immediate in routes[args.selectors]:
                    if label=='second-car':
                        # The two name callbacks have already been timed separately.
                        # Wait for polling before confirming each default name.
                        for next_page in ('0x34d60','0x35b14'):
                            arm(keyboard)
                            wait([keyboard])
                            arm()
                            time.sleep(.65)
                            reach(int(pages[next_page]['entry'],16),'ENTER')
                    route[label]=transition(role,button,dest,selection=selection,
                                            inputs=inputs.get(label,()),immediate=immediate)
                    (out/(args.selectors+'.json')).write_text(json.dumps(route,indent=2)+'\n')
                    print(args.exe,label,len(route[label]['steps']),flush=True)
    capture(args,attract_probe=observe,menu_sites=(demo,keyboard,main,active,reader+0x52))

if __name__=='__main__':
    p=arguments()
    p.add_argument('--routines',type=Path,required=True)
    p.add_argument('--terminal',action='store_true',help='observe each complete black frame presented at the page handoff')
    p.add_argument('--name-random',action='store_true',help='observe the original name-release random stream and the 28 velocities')
    p.add_argument('--free-clock',action='store_true',help='observe each filtered DOS timestep without changing it')
    p.add_argument('--arcade',action='store_true',help='follow the main confirmation and Arcade Escape at the natural clock')
    p.add_argument('--secondary',action='store_true',help='observe Options, Records and Multiplayer entry and Escape')
    p.add_argument('--selectors',choices=('championship','attack','editor','battle'),help='capture outgoing transitions on the selected menu route')
    p.set_defaults(pro_track=None,fresh_profile=False)
    run(p.parse_args())
