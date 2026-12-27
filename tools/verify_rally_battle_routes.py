#!/usr/bin/env python3
"""Verify the installed Rally local battle name pages with isolated profiles."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary',type=Path,required=True)
parser.add_argument('--output',type=Path,default=Path('build/verification/rally-f1/battle-name/installed'))
parser.add_argument('--window',action='store_true',help='run the two 3Dfx configurations in real macOS windows')
args=parser.parse_args()
args.output.mkdir(parents=True,exist_ok=True)

def lasting(raw):
    """Profile without CHOICE word 0x68 and the CRC: each demo selects the next circuit."""
    return raw[:6244]+raw[6248:-4]

def run(home,keys,log):
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
             OS_NOINTRO='1',OS_MENU_KEYS='E',OS_RALLY_MENU_SCRIPT=keys,
             OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_NAME_TRACE='1')
    if args.window:
        env['SDL_VIDEODRIVER']='cocoa'; env['OS_NOPADS']='1'
    with log.open('w') as stream:
        subprocess.run([str(args.binary.resolve()),'-home',str(home)],env=env,stdout=stream,
                       stderr=subprocess.STDOUT,check=True,timeout=120)
    data=log.read_text()
    return data, [(int(p),int(slot),n,a,b,int(q)) for p,slot,n,a,b,q in re.findall(
        r'Rally name route: page=(\d+) player=(\d+) name=(\w+) first=(\w+) second=(\w+) quit=(\d+)',data)]

def contains(rows,expected):
    at=0
    for row in rows:
        if row==expected[at]:
            at+=1
            if at==len(expected):
                return
    raise AssertionError((expected[at:],rows))

profiles=[(g,r,1) for g in (5,6) for r in (0,1)]+[(7,1,b) for b in (1,2)]
if args.window:
    profiles=[p for p in profiles if p[0]==7]
report=[]
for game,high,backend in profiles:
    case=args.output/f'{game}-{high}-{backend}';case.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=case) as tmp:
        home=Path(tmp).resolve()
        (home/'openscreamer.cfg').write_text(f'game={game}\n')
        (home/'launcher.cfg').write_text(f'resolution={high}\ncolors={int(game!=5)}\nrenderer={int(game==7)}\nbackend={backend}\n')
        # Normal launcher, skip demo, confirm the single player, enter Battle.
        # Cancel partial names in both slots. Re-enter and submit distinct
        # values, visit the first car and return to the multiplayer page.
        keys='XabcE'+'RRRE'+'EtX'+'EoneE'+'zX'+'EEtwoE'+'X'+'X'+'Q'
        data,rows=run(home,keys,case/'route.log')
        contains(rows,[(21,0,'ABC','ABC','MIL',0),(17,1,'ABC','ABC','MIL',0),
                       (21,0,'TBC','ABC','MIL',0),(17,1,'ABC','ABC','MIL',0),
                       (17,2,'MIL','ONE','MIL',0),(21,0,'ZIL','ONE','MIL',0),
                       (17,1,'ONE','ONE','MIL',0),(17,2,'MIL','ONE','MIL',0),
                       (12,1,'TWO','ONE','TWO',0),(21,0,'TWO','ONE','TWO',0),
                       (0,0,'TWO','ONE','TWO',0)])
        assert not any(row[5] for row in rows)
        saved=(home/'openscreamer.rally.profile').read_bytes()
        assert saved[16:20]==b'ONE\0' and saved[2248:2252]==b'TWO\0'
        fmt=('256' if game==5 else '65K','3Dfx' if game==7 else 'software','Metal' if backend==1 else 'OpenGL')
        assert 'colours=%s renderer=%s backend=%s'%fmt in data
        _,restart=run(home,'XE'+'RRREEEQ',case/'restart.log')
        contains(restart,[(17,1,'ONE','ONE','TWO',0),(17,2,'TWO','ONE','TWO',0)])
        assert lasting((home/'openscreamer.rally.profile').read_bytes())==lasting(saved)
        if game==5 and high==0:
            data,idle=run(home,'XERRREEE'+'.'*1600+'XQ',case/'idle.log')
            assert data.count('end=1 entrants=6 mode=80')==2
            assert idle.count((17,2,'TWO','ONE','TWO',0))==2, idle
            assert lasting((home/'openscreamer.rally.profile').read_bytes())==lasting(saved)
        report.append(dict(game=game,high=high,backend=fmt[-1],route=True,restart=True))
        print(game,high,fmt[-1],flush=True)
(args.output/'results.json').write_text(json.dumps(report,indent=2)+'\n')
