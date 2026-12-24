"""Check the pre-existing replay identity across a night race, restart and ghost load."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

from verify_rally_weather_cars import BUNDLE,DATA

assets=Path('build/assessment/series/rally-dec')
out=Path('build/verification/rally-f5/weather-replay.json')
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary',type=Path,default=BUNDLE,help='Read and verify with this build')
parser.add_argument('--writer',type=Path,help='Create the replay with an earlier release')
parser.add_argument('--output',type=Path,default=out)
args=parser.parse_args()
out=args.output
rows={}
profiles = [(res, colors, 'metal') for colors in ('256', '65k') for res in ('low', 'high')]
profiles += [('high', '3dfx', backend) for backend in ('metal', 'opengl')]
for resolution, renderer, backend in profiles:
    colors = 1 if renderer == '256' else 2
    options = ['-renderer', '3dfx'] if renderer == '3dfx' else ['-colors', renderer]
    with tempfile.TemporaryDirectory() as t:
        home=Path(t)
        cmd=[(args.writer or args.binary).resolve(),'-game','3','-home',home,'-data',DATA,'-res',resolution,'-backend',backend,*options]
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1')
        def run(keys,**opts):
            proc=subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=keys,**opts),
                                capture_output=True,text=True,timeout=120,check=True)
            return proc.stdout+proc.stderr
        run('abcEQ')
        profile=home/'openscreamer.rally.profile';buf=bytearray(profile.read_bytes())
        struct.pack_into('<I',buf,32+4*4,1)
        struct.pack_into('<I',buf,len(buf)-4,zlib.crc32(buf[:-4]))
        profile.write_bytes(buf)
        log=run('DDEEEEEREQ',OS_RALLY_FAST_RACE='1')
        ghost=home/'openscreamer.rally.ghost3.osr'
        replay=home/'openscreamer.rally.replay3.osr'
        assert ghost.is_file() and replay.is_file(),log[-1000:]
        header=replay.read_bytes()
        assert ghost.read_bytes()==header
        version,=struct.unpack_from('<I',header,8)
        frames,=struct.unpack_from('<I',header,72)
        assert len(header)==96+frames*24
        # Native regression for this input sequence, distinct from a DOS trace.
        expected_frames={7:6826,9:6864,10:6848,11:6848,12:6848,13:6848}
        assert frames==expected_frames[version],(version,frames)
        # Fixed inputs used by versions 5 to 7 of the standalone container.
        files=['GAME/CARS.DTR','GAME/MISC.DTR','MAP3/MAP3DAT.DTR','MAP3/MAP3OPP.SPL',
               f'MAP3{colors}/MAP3H.UNR',f'MAP3{colors}/MAP3.MLB',f'MAP3{colors}/MAP3H.MMP']
        files += [f'CARS10{colors}/AUTO{i}.3DX' for i in range(1,6)]
        crc=0
        for f in files:crc=zlib.crc32((assets/f).read_bytes(),crc)
        stored=struct.unpack_from('<I',header,len(header)-12)[0]
        assert stored==crc and struct.unpack_from('<I',header,12+4*4)[0]==1,(stored,crc,header[:80])
        cmd[0]=args.binary.resolve()
        log=run('DDDEDDEQ',OS_RALLY_FAST_RACE='1',OS_RALLY_UTILITY_FIXTURE='1')
        assert 'Rally replay: verified=1' in log,log[-2000:]
        log=run('DDEEEEEQ',OS_RALLY_AUTOPILOT='1',OS_RALLY_FRAMES='10',OS_RALLY_RACE_CAPTURE=str(home/'ghost.ppm'))
        assert 'Rally ghost: loaded track=3' in log and 'state verification failed' not in log,log[-2000:]
        log = run('DDEEEEEREQ', OS_RALLY_FAST_RACE='1')
        assert f'Rally ghost: verified=1 frames={frames}\n' in log, log[-3600:]
        key = f'{resolution}-{renderer}-{backend}'
        rows[key] = dict(content_crc=hex(crc),version=version,frames=frames,ghost_verified=True)
        print(key, rows[key], flush=True)
out.write_text(json.dumps(rows,indent=2)+'\n')
