#!/usr/bin/env python3
"""Follow the local two-player name route in the read-only Italian STARTL guest."""
import json
import re
import struct
import time
from pathlib import Path

from capture_rally_attract_reference import arguments, original_session

parser=arguments()
parser.add_argument('--backdrops',action='store_true',help='capture both original 3Dfx sky submissions and the Voodoo back buffer')
parser.add_argument('--cars', action='store_true', help='follow local car and transmission selection')
parser.add_argument('--race',action='store_true',help='also capture the original Battle roster and race HUD')
parser.add_argument('--opponents',action='store_true',help='enable extra Battle opponents using the Options page')
args=parser.parse_args()
if args.opponents or args.backdrops: args.race=True
if args.backdrops and args.exe!='STRT3FX': parser.error('--backdrops requires STRT3FX')
if args.race: args.cars=True
if args.exe not in ('STARTL','STRT3FX'):
    parser.error('The live breakpoint tables cover Italian STARTL and STRT3FX.')
glide=args.exe=='STRT3FX'
# Corresponding instruction sites in the pinned Italian 3Dfx overlay.
sites={0x34d79:0x45fe1,0x35404:0x4666c,0x30a3e:0x41cba,0x2f6ec:0x40946,
       0x35180:0x463e8,0x30610:0x418a0,0x37528:0x487c4,0x314f8:0x42774,
       0x34d60:0x45fc8,0x35b14:0x46d80,0x35e45:0x4709e,0x36994:0x47c10,
       0x361ac:0x47405,0x23670:0x345d0,0x2c62f:0x3d6e3,0x3af88:0x4c1a0,
       0x23b66:0x34b09,0x42f19:0x53320}
def site(offset):
    return sites[offset] if glide else offset
with original_session(args) as (cmd, tmp):
    def read(address,size):
        assert '0 inaccessible' in cmd(f'EXEC REFREAD {address:x} {size:x} DATA.BIN')
        return (tmp/'DATA.BIN').read_bytes()
    def word(address):
        return int.from_bytes(read(address,4),'little')
    def key(name):
        cmd('EXEC REFKEY '+name+' 1');time.sleep(.17);cmd('EXEC REFKEY '+name+' 0');time.sleep(.30)
    def wait_ip(offset,seconds=30):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            state=cmd('EXEC EV CS EIP')
            if f'\n160 {base+offset:x}\n' in state:return
            time.sleep(.08)
        raise TimeoutError((hex(offset),state))
    def arm(offset):
        cmd('EXEC BPDEL *');cmd(f'EXEC BP 160:{base+offset:x}')
    def resume():
        cmd('EXEC BPDEL *');cmd('EXEC RUN')

    # Segment placement differs between DOSBox configurations.
    base=None
    signature=bytes.fromhex('53 51 52 56 57 55 89 e5 81 ec 90 00 00 00 83 e4 f8') if glide else bytes.fromhex('57 89 c8 c1 e9 02 f2 a5 8a c8 80 e1 03 f2 a4')
    signature_at=0x45fc8 if glide else 0x2fb4f
    limit=time.monotonic()+25
    while base is None and time.monotonic()<limit:
        time.sleep(.45)
        if '\n160 ' not in cmd('EXEC EV CS EIP'):continue
        cmd('BREAK')
        block=read(0x100000,0x280000)
        for page in range(0,0x200000,4096):
            # The terminal palette copy is part of the pinned overlay.
            if block[page+signature_at:page+signature_at+len(signature)]==signature:
                base=0x100000+page;break
        if base is None:cmd('EXEC RUN')
    if base is None:raise RuntimeError(f'{args.exe} code not found')
    player=word(base+site(0x34d79))
    first=word(base+site(0x35404))
    active=word(base+site(0x30a3e))
    records=[]
    def visit(label,offset,expected_slot,keys=()):
        offset=site(offset)
        arm(offset);cmd('EXEC RUN')
        for name in keys:key(name)
        if keys:
            for attempt in range(5):
                try:
                    wait_ip(offset,4)
                    break
                except TimeoutError:
                    if attempt==4:raise
                    key(keys[-1])
        else:wait_ip(offset)
        slot=word(player)
        assert slot==expected_slot,(label,slot)
        records.append(dict(page=label,player=slot,names=read(first,8).hex()))
        (args.output/'live-routes.json').write_text(json.dumps(records,indent=2)+'\n')
        print(label,slot,flush=True)
    visit('demo',0x2f6ec,0)
    resume();time.sleep(.40);cmd('BREAK')
    visit('single-name',0x35180,0,['ESC'])
    resume();time.sleep(.55);cmd('BREAK')
    visit('main',0x30610,0,['ENTER'])
    resume();time.sleep(1.2)
    if args.opponents:
        for _ in range(6):
            if word(active)==4:break
            key('RIGHT')
        assert word(active)==4
        cmd('BREAK');visit('options',0x37528,0,['ENTER'])
        resume();time.sleep(1)
        for _ in range(4):key('DOWN')
        if not word(first+0x44):key('ENTER')
        assert word(first+0x44)==1
        cmd('EXEC REFSCREEN');time.sleep(.2)
        cmd('BREAK');visit('main-after-options',0x30610,0,['ESC'])
        resume();time.sleep(1)
    # Select the original fourth main-menu item by reading its real index.
    deadline=time.monotonic()+22
    while word(active)!=3 and time.monotonic()<deadline:
        key('RIGHT')
        time.sleep(.25)
    assert word(active)==3,('Battle menu selector',word(active))
    cmd('BREAK');visit('multiplayer',0x314f8,0,['ENTER'])
    resume();time.sleep(.65);cmd('BREAK')
    visit('name-1',0x35180,1,['ENTER'])
    if not args.cars:
        resume();time.sleep(.65);cmd('EXEC REFSCREEN');cmd('BREAK')
        visit('cancel-name-1',0x314f8,1,['ESC'])
        resume();time.sleep(.65);cmd('BREAK')
        visit('name-1-again',0x35180,1,['ENTER'])
        resume();time.sleep(.65);cmd('BREAK')
        visit('name-2',0x34d60,2,['ENTER'])
        visit('name-2-ready',0x35180,2)
        resume();time.sleep(.65);cmd('EXEC REFSCREEN');time.sleep(.15);cmd('BREAK')
        visit('cancel-name-2',0x314f8,2,['ESC'])
        resume();time.sleep(.65);cmd('BREAK')
        visit('name-1-final',0x35180,1,['ENTER'])
        resume();time.sleep(.65);cmd('BREAK')
    visit('name-2-final',0x34d60,2,['ENTER'])
    visit('name-2-final-ready',0x35180,2)
    resume();time.sleep(.65);cmd('BREAK')
    visit('car-1',0x35b14,1,['ENTER'])

    if args.cars:
        # Wait for actual polling after every page transition, then enter
        # different cars and transmissions. Read the four committed globals.
        visit('car-1-ready',0x35e45,1)
        resume();time.sleep(.8)
        key('DOWN')
        key('ENTER')
        key('DOWN')
        cmd('EXEC REFSCREEN');time.sleep(.18);cmd('BREAK')
        visit('car-2',0x35b14,2,['ENTER'])
        visit('car-2-ready',0x35e45,2)
        resume();time.sleep(.8)
        key('DOWN')
        key('DOWN')
        cmd('EXEC REFSCREEN');time.sleep(.18)
        key('ENTER')
        key('UP')
        cmd('BREAK')
        visit('battle-circuit',0x36994,1,['ENTER'])
        address=word(base+site(0x361ac))
        selectors=[word(address+i*4) for i in range(4)]
        assert selectors==[1,0,1,2],selectors
        (args.output/'cars.json').write_text(json.dumps(dict(
            transmission=selectors[:2], cars=selectors[2:]),indent=2)+'\n')

        if args.race:
            # The dispatcher constructs the roster before entering the race.
            resume();time.sleep(1.6);cmd('BREAK')
            visit('race-entry',0x23670,0,['ENTER'])
            race=word(base+site(0x2c62f))
            entrants=word(race)
            assert entrants==(6 if args.opponents else 2) and word(race+0x120)==0x40
            roster=[]
            for i in range(entrants):
                row=race+16+44*i
                roster.append(dict(team=word(row),model=word(row+4),
                                   name=read(row+8,4).hex(),automatic=word(row+12),
                                   setup=[int.from_bytes(read(row+20+4*j,4),'little',signed=True) for j in range(6)]))
            assert [a['model'] for a in roster[:2]]==selectors[2:]
            (args.output/'race.json').write_text(json.dumps(
                dict(mode=64,track=word(race+4),entrants=roster),indent=2)+'\n')
            visit('race-instruments',0x3af88,0)
            # Read the camera headers while the game is stopped at the HUD, after both scene draws.
            cameras=[]
            start=word(base+site(0x23b66))
            for index in range(2):
                pointer=word(start+index*4)
                header=read(pointer,0xaec)
                def field(offset):
                    return int.from_bytes(header[offset:offset+4],'little')
                cameras.append(dict(player=index,view=field(0xae4),flags=field(0xae0),rows=field(0x1c),
                                    car=field(0xadc),position=[field(v) for v in (0xa70,0xa74,0xa78)]))
            assert cameras[0]['car']!=cameras[1]['car']
            grid_ptr=word(word(base+site(0x42f19)))
            grid=read(grid_ptr,0x50)
            fields={hex(i):int.from_bytes(grid[i:i+4],'little',signed=True)
                    for i in range(0x14,0x50,4)}
            (args.output/'views.json').write_text(json.dumps(dict(cameras=cameras,viewport=fields),indent=2)+'\n')
            if args.backdrops:
                def stop_at(address):
                    arm(address)
                    cmd('EXEC RUN')
                    wait_ip(address)
                for player in range(2):
                    stop_at(0x7b30a)
                    camera=word(base+0x81e0c)
                    state=dict(executable=args.exe,service='0xcb6b0',camera=struct.unpack('<6i',read(camera,24)),
                               centre=word(base+0x81e3c),height=word(base+0x81e24),mirror=word(base+0xaa5b0),
                               x_offset=word(base+0xaa6b8),y_offset=word(base+0xaa6bc),
                               arguments=struct.unpack('<5i',read(base+0xaa5b8,20)))
                    x_table=word(base+0xaa6c4)
                    state['axes']={name:[struct.unpack('<f',read(addr+4*i,4))[0] for i in indices]
                                   for name,addr,indices in [('x',x_table,(0,1,319,639)),('y',base+0xac6cc,(0,1,100,267,399))]}
                    stop_at(0xcb99a)
                    state['vertices']=[struct.unpack('<15f',read(word(base+push+1),60))
                                       for push in (0xcb937,0xcb907,0xcb8ee,0xcb99f)]
                    stop_at(0x7b310)
                    surface=cmd('EXEC REFVOODOOSURFACE')
                    draw=re.search(r'Voodoo surfaces 640 480 [0-9]+ [0-9]+ ([01])',surface)
                    assert draw,surface
                    dest=args.output/f'player-{player+1}'
                    dest.mkdir(exist_ok=True)
                    (dest/'before-scenery.rgb565').write_bytes((tmp/('BACK.565' if draw[1]=='1' else 'FRONT.565')).read_bytes())
                    (dest/'backdrop.json').write_text(json.dumps(state,indent=2)+'\n')
            resume();time.sleep(2);cmd('EXEC REFSCREEN');time.sleep(.4)
