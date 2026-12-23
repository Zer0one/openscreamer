"""Feed actual attract-mode camera coordinates to the corresponding DOS look routine."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBX
from rally_f0_page_routes import profiles, read
from verify_rally_car import Original
from verify_rally_cd_player import PROFILES


def check(args):
    with tempfile.TemporaryDirectory() as tmp:
        report = {}
        for res, colors, backend in PROFILES:
            native = args.binary.resolve()
            name = f'{res}-{colors}-{backend}'
            work = Path(tmp) / name
            work.mkdir()
            env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                       OS_ONETHREAD='1', OS_NOINTRO='1', OS_RALLY_CAMERA_LOG='1',
                       OS_RALLY_ATTRACT_TRACE='1', OS_RALLY_MENU_SCRIPT='.'*620+'X'+'.'*18+'Q')
            opts = ['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
            run = subprocess.run([native,'-game','3','-data',args.data.resolve(),'-home',work,
                                  '-res',res,'-backend',backend,*opts], env=env,capture_output=True,text=True,timeout=100)
            assert not run.returncode, (name,run.stderr[-700:])
            profile = ('rally-3dfx' if colors=='3dfx' else
                       {('low','256'):'rally',('high','256'):'STARTH',('low','65k'):'START65L',('high','65k'):'START65H'}[res,colors])
            image = Path(profiles[profile]['image']).read_bytes()
            assert hashlib.sha256(image).hexdigest()==profiles[profile]['image_sha256']
            orig = Original(image)
            entry = int(read('angle-helpers')[profile]['look'],16)
            layouts = args.assets/'MAP3/CAMERAS3.MCM'
            data = layouts.read_bytes()
            cases = different = 0
            maximum = 0.
            seen = set()
            for line in run.stdout.splitlines():
                if not line.startswith('Rally camera: view=1 '):continue
                kv = dict(term.split('=') for term in line.split()[2:])
                index = int(kv['row'])
                assert 0<=index<struct.unpack_from('<I',data)[0]
                x,y,z,pitch,yaw,roll,kind,_ = struct.unpack_from('<iii3fif',data,4+index*32)
                if kind:
                    eye = list(map(int,kv['eye'].split(',')))
                    body = list(map(int,kv['body'].split(',')))
                    orig.u.mem_write(orig.KEYS,struct.pack('<3i',*body))
                    orig.u.mem_write(orig.SETUP,struct.pack('<3i',*eye))
                    orig.u.reg_write(UC_X86_REG_EBX,orig.SETUP)
                    orig.run(entry,edx=orig.KEYS)
                    pitch,yaw,_ = struct.unpack('<3f',orig.u.mem_read(orig.CAR,12))
                    if kind>2:roll=0.
                got = struct.pack('<3f',*map(float,kv['angle'].split(',')))
                expected = struct.pack('<3f',pitch,yaw,roll)
                different += got != expected
                maximum = max(maximum,*(abs(a-b) for a,b in zip(struct.unpack('<3f',got),(pitch,yaw,roll))))
                cases += 1
                seen.add((kind,index))
            assert cases>=600 and len(seen)>=2, (name,cases,seen)
            assert args.baseline or not different, (name,different,maximum)
            report[name]=dict(cases=cases,different=different,max_angle_error=maximum,rows=sorted(seen))
            print(name,cases,different,maximum,flush=True)
        return report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--assets',type=Path,default=Path('build/assessment/series/rally-dec'))
    parser.add_argument('--baseline',action='store_true')
    args=parser.parse_args()
    args.output.write_text(json.dumps(check(args),indent=2)+'\n')
