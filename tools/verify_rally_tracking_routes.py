"""Replay sampled installed race cursor updates against each matching DOS tracking routine."""
import argparse
import csv
import hashlib
import json
import os
import struct
import subprocess
import tempfile
from collections import Counter
from pathlib import Path
from types import SimpleNamespace

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EDX, UC_X86_REG_EIP
from rally_f0_page_routes import profiles
from rally_f0_replays import indexed, match
from verify_rally_car import Original


class Tracker:
    def __init__(self, name):
        catalog = SimpleNamespace(functions=indexed(name))
        fields = {}
        self.entry = match(catalog, indexed('rally'), 0x146f8, fields)
        raw = Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(raw).hexdigest() == profiles[name]['image_sha256']
        self.dos = Original(raw)
        self.dos.CAR = 0x280000
        self.dos.i(fields[0x128a4c], 0x291000)
        self.events = []
        for site, event in ((0x15601, 'split'), (0x1561a, 'lap')):
            call = self.entry + site - 0x146f8
            assert raw[call] == 0xe8
            pc = call + 5 + struct.unpack_from('<i', raw, call+1)[0]
            self.dos.u.mem_write(pc, b'\xc3')
            self.dos.u.hook_add(UC_HOOK_CODE, self.callback, event, pc, pc)

    def callback(self, machine, pc, size, event):
        value = machine.reg_read(UC_X86_REG_EDX)
        self.events.append((event, value if value < 2**31 else value-2**32))

    def load(self, assets, track):
        path = (assets/f'MAP{track}'/f'MAP{track}OPP.SPL').read_bytes()
        self.nodes = struct.unpack_from('<i', path)[0]
        assert len(path) == 8 + 56*self.nodes
        self.dos.i(0x291000, 0x292000)
        self.dos.i(0x29101c, self.nodes)
        self.dos.u.mem_write(0x292000, path[8:])

    def compare(self, row):
        dos = self.dos
        car = dos.CAR
        # Each sampled call is independent. The original copies its incoming
        # spline cursor and uses scratch space below ESP.
        dos.u.mem_write(car,bytes(0xcc8))
        dos.u.mem_write(dos.STACK-0x900,bytes(0x900))
        frame, entrant, x, y, z = map(int, row[:5])
        heading, previous = map(float, row[5:7])
        height, split, laps, node, half = map(int, row[7:12])
        share, progress, lateral = map(float, row[12:15])
        px, py, pz, wrap = map(int, row[15:])
        for offset, value in ((0x4a8,laps), (0x4b0,split), (0xd8,height),
                              (0x4d8,x), (0x4dc,y), (0x4e0,z)):
            dos.i(car+offset, value)
        dos.f(car+0x4b8, previous)
        dos.f(car+0x4c4, heading)
        self.events.clear()
        try:
            dos.run(self.entry)
        except Exception as error:
            raise RuntimeError((frame,entrant,row,hex(dos.u.reg_read(UC_X86_REG_EIP)))) from error
        vals = [dos.geti(car+i) for i in (0xc8,0xd0,0xd4,0xd8,0xdc)]
        assert vals == [node,half,px,py,pz], (frame,entrant,vals,row)
        for native,offset in ((share,0xcc),(progress,0x4b8),(lateral,0x4c0)):
            assert struct.pack('<f',native) == dos.u.mem_read(car+offset,4), (frame,entrant,offset,native,dos.getf(car+offset))
        new_split = int(dos.getf(car+0x4b8)*5/self.nodes)
        expected = ([('split',new_split-split)] if new_split!=split else []) + ([('lap',wrap)] if wrap else [])
        assert self.events == expected, (frame,entrant,self.events,expected)


def route(ref, args, profile, backend, track, reverse):
    res = 'low' if profile in ('rally','START65L') else 'high'
    colors = '256' if profile in ('rally','STARTH') else '65k'
    options = ['-renderer','3dfx'] if profile=='rally-3dfx' else ['-colors',colors]
    ref.load(args.assets,track)
    with tempfile.TemporaryDirectory() as tmp:
        home = Path(tmp)
        trace = home/'track.csv'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
                   OS_RALLY_RACE='1', OS_RALLY_ENTRANTS='6', OS_CAR='3', OS_COND='0',
                   OS_RALLY_TRACK_TRACE=str(trace), OS_RALLY_LAPS='1', OS_RALLY_RUN='6000',
                   OS_RALLY_UNTIL_FINISH='1')
        if reverse:
            replay = home/'controls.csv'
            with replay.open('w') as output:
                for frame in range(700):
                    steer = -1 if 110<=frame<175 else 0
                    print(frame,1,0,steer,1,0,0,0,sep=',',file=output)
            env.update(OS_RALLY_REPLAY=str(replay),OS_RALLY_RUN='700',OS_RALLY_ENTRANTS='1')
        cmd = [args.binary.resolve(),'-game','3','-home',tmp,'-data',args.data.resolve(),
               '-res',res,'-backend',backend,*options,f'build/dec/MAP{track}',str(track),
               '--shot',home/'race.ppm','10','850','0']
        done = subprocess.run(cmd,env=env,capture_output=True,text=True,timeout=180)
        assert done.returncode == 0, done.stderr[-800:]
        if not reverse:
            assert 'finished=3' in done.stdout, done.stdout[-1000:]
        counts = Counter()
        seen = set()
        sides = set()
        with trace.open() as data:
            for row in csv.reader(data):
                frame,car = map(int,row[:2])
                prev = float(row[6])
                split,laps,node,half = map(int,row[8:12])
                curr,lateral = map(float,row[13:15])
                lap = int(row[18])
                direction = 'forward' if curr>prev else 'reverse' if curr<prev else 'stationary'
                counts['updates']+=1
                key = (car,direction,node,half)
                sector = int(curr*5/ref.nodes)!=split
                if frame%173==0 or lap or sector or key not in seen:
                    seen.add(key)
                    ref.compare(row)
                    counts['compared']+=1
                    counts[direction]+=1
                    counts['backward_wraps']+=int(lap<0)
                    counts['forward_wraps']+=int(lap>0)
                    counts['sector_calls']+=int(sector)
                    sides.add((lateral>0)-(lateral<0))
        if reverse:
            assert counts['backward_wraps'] and counts['forward_wraps'], counts
        assert counts['compared'] and sides.issuperset({-1,1}), counts
    return dict(track=track,manual=reverse,**counts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','assets','data','output'):
        parser.add_argument('--'+arg,type=Path,required=True)
    parser.add_argument('--pilot',action='store_true')
    args = parser.parse_args()
    result = {}
    for name in profiles:
        if name=='s2':
            continue
        ref = Tracker(name)
        for backend in (('metal','opengl') if name=='rally-3dfx' else ('metal',)):
            cases = [(1,False),(1,True)] if args.pilot else [(t,False) for t in range(1,8)]+[(1,True)]
            rows = [route(ref,args,name,backend,t,r) for t,r in cases]
            result[name+'-'+backend] = rows
            print(name,backend,rows[-1],flush=True)
        if args.pilot:
            break
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
                                          routes=result),indent=2)+'\n')


if __name__=='__main__':
    main()
