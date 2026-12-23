"""Play a port-created ranked recording from the original Italian DOS High Scores menu."""
import hashlib
import json
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_spring_reference import capture


# DOS callback addresses from the F0 page register. The two interior menu
# breakpoints identify the demo timer and the input-ready name page. The
# replay reader has the same rebased body in all five executables.
# Columns: demo, name, main, main cursor address operand, Options, scores, reader.
SITES = {
    'STARTL':  (0x2f6ec,0x35180,0x30610,0x30a3e,0x37528,0x37944,0x3dc60),
    'STARTH':  (0x2f980,0x35520,0x30970,0x30d9e,0x37908,0x37d44,0x3e070),
    'START65L':(0x304fc,0x35e5d,0x31348,0x31762,0x381f0,0x38618,0x3e8f0),
    'START65H':(0x30790,0x36205,0x316a8,0x31ac2,0x385e4,0x38a28,0x3ed00),
    'STRT3FX': (0x40946,0x463e8,0x418a0,0x41cba,0x487c4,0x48c00,0x4ef10),
}


def run(args, *, choice=None, sample=None, after_scores=None):
    demo,name,main,active,options,scores,reader=SITES[args.exe]
    fetch=reader+0x74
    terminal=reader+0x24
    data = args.replay.read_bytes()
    count, pilot = struct.unpack_from('<II', data)
    window=getattr(args,'stage_window',None)
    if window and not (args.observe and args.exe=='STARTL' and 1<=window[0]<=window[1]<count):
        raise ValueError('A stage window requires STARTL, --observe and playable update indices')
    assert len(data) == 724 + 32*count and pilot in ((0,1) if args.ghost else (0,))
    if args.traffic and (not args.observe or args.ghost):
        raise ValueError('Traffic capture requires an observed six-car race')
    if args.ghost:
        circuit,=struct.unpack_from('<I',data,344+4)
        assert args.replay.name.upper()==f'ATTACK{circuit}.RPL'
    profile = args.profile.read_bytes() if args.profile else None
    assert profile is not None or choice is not None or args.ghost
    assert profile is None or choice is None
    if profile is not None:
        assert profile[:8] == b'OSRALLY4' and len(profile) == 6144+34048

    def menu(output,tmp,base,cmd,arm,wait,read,word,key,active):
        end=time.monotonic()+30
        selector=2 if args.ghost else 4
        while word(active)!=selector and time.monotonic()<end:
            key('RIGHT')
        assert word(active)==selector,(args.exe,'main menu',word(active))
        def enter(site, keys):
            cmd('BREAK')
            arm(site)
            for button in keys:
                key(button)
            # The first click can fall inside the preceding page fade.
            # Once the page callback is hit DOS is stopped at its entry.
            for attempt in range(6):
                try:
                    wait([site],3)
                    break
                except TimeoutError:
                    if attempt==5:
                        raise
                    key(keys[-1])
            arm()
            time.sleep(.7)
        if not args.ghost:
            enter(options, ['ENTER'])
            for _ in range(8):
                key('DOWN')
            enter(scores,['ENTER'])
            for _ in range(4):
                key('RIGHT')
        cmd('BREAK')
        arm(fetch)
        for _ in range(60 if args.ghost else 1):
            key('ENTER')
            if f'\n160 {base+fetch:x}\n' in cmd('EXEC EV CS EIP'):
                break
        wait([fetch],35)
        count_addr=word(base+reader+0x1b)
        index_addr=word(base+reader+0x11)
        ptr=word(word(base+fetch+1))
        assert word(count_addr)==count and word(index_addr)==0
        assert read(ptr,len(data)-724)==data[724:]
        roster=word(base+reader+0x34)-4
        car=roster+pilot*0xcc8
        row=lambda: struct.unpack('<3i',read(car+0x4d8,12))
        if args.observe:
            extra=f' {window[0]} {window[1]}' if window else ''
            if args.traffic:
                extra=(extra or ' 0 0')+' 1'
            reply=cmd(f'EXEC REFPLAYBACK {base+fetch:x} {index_addr:x} {roster:x} {args.body_count} {args.driver} {pilot}{extra}')
            assert (f'observer ready pilot {pilot}' if pilot else 'observer ready') in reply,reply
        initial=row()
        result=dict(executable=args.exe,filename=args.replay.name,records=count,start=initial,
                    sha256=hashlib.sha256(data).hexdigest(),body_matched=True)
        print('DOS loaded all',count,'native records; initial position',initial,flush=True)
        if sample is not None:
            sample(output,tmp,base,cmd,arm,wait,read,word,fetch,index_addr,car)
        # Observe the last-slot boundary directly. Typical native one-lap
        # recordings span several real minutes under the 100 Hz game clock.
        arm(terminal)
        wait([terminal],args.timeout)
        result.update(consumed=word(index_addr),end=row(),lap=word(car+0x4a8))
        assert result['consumed']==count-1
        if args.observe:
            assert 'observer closed' in cmd('EXEC REFPLAYBACK')
            if window:
                stages=(tmp/'STAGES.DAT').read_bytes()
                stride=12+6*0xcc8
                assert stages and len(stages)%stride==0
                ticks={struct.unpack_from('<I',stages,i)[0] for i in range(0,len(stages),stride)}
                assert ticks==set(range(window[0],window[1]+1))
                (output/'stages.dat').write_bytes(stages)
            # The terminal branch skips the input fetch. Its entry still
            # exposes the state after the final playable update.
            last=read(roster,6*0xcc8)
            assert len(last)==6*0xcc8
            trace=(tmp/'PLAYBACK.DAT').read_bytes()
            assert len(trace)==72*(count-1), (len(trace),count)
            player=(0x4d8,0x4dc,0x4e0,0x4e8,0x500,0x660,0xbc,0xc80,0xc7c,
                    0x4c,0x4a8,0x1ec,0x1e4,0x1e8,0x510,0x44,0x4d4)
            trace+=struct.pack('<I',count-1)+b''.join(last[pilot*0xcc8+k:pilot*0xcc8+k+4] for k in player)
            (output/'driver.dat').write_bytes(trace)
            field=(tmp/'FIELD.DAT').read_bytes()
            assert len(field)==6*32*(count-1)
            field+=b''.join(last[base+k:base+k+4] for base in range(0,len(last),0xcc8)
                            for k in (0x4d8,0x4dc,0x4e0,0x4e8,0x500,0x4c,0x4a8,0xc3c))
            (output/'field.dat').write_bytes(field)
            if args.traffic:
                rows=(tmp/'TRAFFIC.DAT').read_bytes()
                assert len(rows)==6*28*(count-1)
                rows+=b''.join(last[car+k:car+k+4] for car in range(0,len(last),0xcc8)
                               for k in (0x660,0xbc,0x1ec,0x1e4,0x1e8,0xc80,0xc7c))
                (output/'traffic.dat').write_bytes(rows)
            if args.body_count:
                bodies=(tmp/'DRIVER.DAT').read_bytes()
                assert len(bodies)==0xcc8*min(args.body_count,count-1)
                (output/'bodies.dat').write_bytes(bodies)
        if not args.ghost:
            arm(scores)
            wait([scores],40)
            result['returned_to_high_scores']=True
            if after_scores:
                after_scores(output,base,cmd,arm,wait,read,word,key,active)
        elif args.tail:
            loops={'STARTL':0x2438c,'STARTH':0x2441c,'START65L':0x251c8,
                   'START65H':0x25260,'STRT3FX':0x353e0}
            loop=loops[args.exe]
            step=word(base+loop+0x26)
            after=loop+0x132
            states=[]
            for i in range(args.tail):
                arm(after)
                wait([after],10)
                raw=read(car,0xcc8)
                control=struct.unpack_from('<I',raw,0xb4)[0]
                states.append(dict(clock=struct.unpack('<2f',read(step,8)),
                                   controls=struct.unpack('<6i',read(control+168,24)),
                                   index=word(index_addr),flags=struct.unpack_from('<I',raw,0x4c)[0],
                                   delay=struct.unpack_from('<f',raw,4)[0]))
                (output/f'tail-{i}.dat').write_bytes(raw)
            result['terminal_updates']=states
        (output/'result.json').write_text(json.dumps(result,indent=2)+'\n')
        print(result,flush=True)

    if profile is not None:
        choice=bytearray(profile[6140:-4])
    if args.menu_team is not None:
        # Word zero has no CHOICE.DAT encoding offset. This selects only the
        # startup menu's asset bank in the disposable DOS overlay.
        struct.pack_into('<I',choice,0,args.menu_team)
    args.fresh_profile=choice is None
    capture(args,main_probe=menu,choice=choice,replay=args.replay,
            menu_sites=(demo,name,main,active,reader+0x52))

if __name__=='__main__':
    parser=arguments()
    parser.add_argument('--profile',type=Path)
    parser.add_argument('--ghost',action='store_true',help='Play ATTACKn.RPL alongside the live Time Attack driver')
    parser.add_argument('--replay',type=Path,required=True)
    parser.add_argument('--observe',action='store_true')
    parser.add_argument('--traffic',action='store_true',help='Capture steering, pedals, gear and RPM of all six entrants at each fetch')
    parser.add_argument('--driver',type=int,choices=range(6),default=0)
    parser.add_argument('--menu-team',type=int,choices=range(4),
                        help='Override the startup menu garage in the isolated DOS profile')
    parser.add_argument('--body-count',type=int,default=0)
    parser.add_argument('--stage-window',nargs=2,type=int,metavar=('FIRST','LAST'),
                        help='Capture the six cars at each physics stage of these STARTL updates')
    parser.add_argument('--timeout',type=float,default=420.)
    parser.add_argument('--tail',type=int,choices=range(1,9),
                        help='Observe successive ghost physics updates after the final input')
    parser.set_defaults(pro_track=None,fresh_profile=False)
    args=parser.parse_args()
    if args.observe and args.dosbox==parser.get_default('dosbox'):
        args.dosbox=Path('build/verification/rally-f4/dos-observer/observer')
    run(args)
