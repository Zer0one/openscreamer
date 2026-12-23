"""Compare installed and measured Arcade finishes with a Pro DOS profile on MAP6."""
import argparse
import csv
import hashlib
import json
import os
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from verify_rally_spring_reach import instrument
from verify_rally_dos_profile_routes import crypt


def check(binary, media, home, res, render, backend):
    home.mkdir()
    counts = home/'reads.csv'
    args = [binary, '-game', '3', '-data', media, '-home', home, '-res', res, '-backend', backend]
    args += ['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
               OS_NOINTRO='1', OS_RALLY_MENU_SCRIPT='EEEE' + '.'*12, OS_RALLY_FAST_RACE='1',
               OS_RALLY_RACE_CAPTURE=str(home/'result.ppm'), OS_RALLY_FRAMES='106',
               OS_RALLY_GRID_TRACE='1', OS_RALLY_NAME_TRACE='1', RALLY_SPRING_COUNTS=str(counts))
    proc = subprocess.run(args,env=env,capture_output=True,text=True,timeout=120)
    log = proc.stdout+proc.stderr
    assert proc.returncode==0, log[-1400:]
    grid = re.findall(r'Rally grid: track=6 mode=1 entrant=(\d+) ghost=0 .* skill=(\d+) damage=(\S+)', log)
    assert [(int(i),int(s),float(f)) for i,s,f in grid]==[(i,0,5) for i in range(6)], log[-2500:]
    replay=(home/'openscreamer.rally.replay6.osr').read_bytes()
    assert replay[:7]==b'OSRRPL4' and replay[-16:-12]==b'END4'
    return dict(frames=struct.unpack_from('<I',replay,72)[0],
                replay_sha256=hashlib.sha256(replay).hexdigest(),
                result_sha256=hashlib.sha256((home/'result.ppm').read_bytes()).hexdigest())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','build','data','choice','output'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--fifth-car',action='store_true',help='Start with the fifth model unlocked and selected for the team.')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as t:
        tmp=Path(t)
        measured=instrument(args.build.resolve(),tmp)
        media=tmp/'media';media.mkdir()
        for item in args.data.resolve().iterdir():
            if item.name.upper()!='CONFIG':(media/item.name).symlink_to(item)
        config=media/'CONFIG';config.mkdir()
        for item in (args.data.resolve()/'CONFIG').iterdir():
            if item.name.upper()!='CHOICE.DAT':(config/item.name).symlink_to(item)
        profile=bytearray(crypt(args.choice.read_bytes(),False))
        for offset,value in [(0,1),(0x1c,3),(0x24,4),(0x44,2),(0x50,1)]:
            struct.pack_into('<I',profile,offset,value)
        if args.fifth_car:
            struct.pack_into('<II',profile,0xc4+0x188,4,1)
        (config/'CHOICE.DAT').write_bytes(crypt(profile,True))
        result={}
        variants=[(r,c,'metal') for c in ('256','65k') for r in ('low','high')]
        variants.extend(('high','3dfx',b) for b in ('metal','opengl'))
        for res,render,backend in variants:
            name=f'{res}-{render}-{backend}'
            live=check(args.binary.resolve(),media,tmp/(name+'-installed'),res,render,backend)
            home=tmp/name
            other=check(measured,media,home,res,render,backend)
            assert live==other,(name,live,other)
            with (home/'reads.csv').open() as src:
                reads=[tuple(map(int,row)) for row in csv.reader(src)]
            result[name]=dict(**live,compressions=sum(n for _,_,n in reads),
                last_row_outside=sum(n for row,i,n in reads if row==49 and i>=100),
                index_114=sum(n for row,i,n in reads if row==49 and i==114))
            print(name,result[name],flush=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    main()
