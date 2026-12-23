"""Check Championship league locks and entrants through the installed menu."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib

from verify_rally_champ_roster import MENU_CASES


def verify(binary, data, output, resolution, colors, backend, expected):
    output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        home = Path(temp)
        profile = home/'openscreamer.rally.profile'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   OS_RALLY_NAME_TRACE='1', OS_RALLY_GRID_TRACE='1', OS_NOINTRO='1',
                   OS_ONETHREAD='1', OS_RALLY_FRAMES='2', OS_RALLY_RACE_CAPTURE=str(home/'capture.ppm'))
        env.pop('OS_RALLY_FAST_RACE',None)
        render = ['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
        command = [binary,'-game','3','-data',data,'-home',home,
                   '-res',resolution,'-backend',backend,*render]

        def run(case, keys):
            log = output/f'{case}.log'
            with log.open('w') as file:
                subprocess.run(command,env=dict(env,OS_RALLY_MENU_SCRIPT=keys),
                               stdout=file,stderr=subprocess.STDOUT,check=True,timeout=110)
            return log.read_text()

        run('new','abcEQ')
        initial = profile.read_bytes()
        for level in (1,2,3):
            trace = run(f'locked-{level+1}','DE'+'R'*level+'EQ')
            assert 'page=10 player=0' in trace and 'Rally grid:' not in trace
            assert profile.read_bytes()==initial
        actual = {}
        for name,(level,selected,unlocked) in MENU_CASES.items():
            body = bytearray(initial)
            struct.pack_into('<3I',body,92,level,min(level+3,6),unlocked)
            struct.pack_into('<I',body,len(body)-4,zlib.crc32(body[:-4]))
            profile.write_bytes(body)
            keys = 'DE'+'R'*level+('EELE' if selected==4 else 'EEEE')
            trace = run(name,keys)
            rows = re.findall(r'Rally grid: track=3 mode=2 entrant=(\d+) ghost=0 .* model=(\d+)',trace)
            assert len(rows)==6 and [int(entrant) for entrant,_ in rows]==list(range(6)), (name,trace[-1300:])
            actual[name] = [int(model) for _,model in rows]
            assert actual[name]==expected[name], (name,actual[name],expected[name])
            assert struct.unpack_from('<3I',profile.read_bytes(),116)==(1,level,0)
    return dict(locked=3,rosters=actual)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','reference','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args()
    binary, data, output = args.binary.resolve(), args.data.resolve(), args.output.resolve()
    references=json.loads(args.reference.read_text())
    configurations = [('low','256','metal','rally'),('high','256','metal','STARTH'),
                      ('low','65k','metal','START65L'),('high','65k','metal','START65H'),
                      ('high','3dfx','metal','rally-3dfx'),('high','3dfx','opengl','rally-3dfx')]
    results = {}
    for res,colors,backend,original in configurations:
        name='-'.join((res,colors,backend))
        results[name]=verify(binary,data,output/name,res,colors,backend,references[original]['live_rosters'])
        print(name,results[name],flush=True)
    (output/'results.json').write_text(json.dumps(dict(binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                                                     profiles=results),indent=2)+'\n')


if __name__=='__main__':
    main()
