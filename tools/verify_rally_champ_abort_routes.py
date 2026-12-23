"""Leave a Championship race through the pause menu, then resume after restart."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib


def verify(binary, data, output, resolution, colors, backend):
    output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        home = Path(directory)
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   OS_ONETHREAD='1', OS_NOINTRO='1', OS_RALLY_NAME_TRACE='1',
                   OS_RALLY_RACE_CAPTURE=str(home/'race.ppm'), OS_RALLY_FRAMES='300')
        env.pop('OS_RALLY_FAST_RACE',None)
        render = ['-renderer',colors] if colors=='3dfx' else ['-colors',colors]
        cmd = [binary,'-game','3','-data',data,'-home',home,'-res',resolution,
               '-backend',backend,*render]

        def boot(case, keys, **extra):
            log = output/f'{case}.log'
            with log.open('w') as stream:
                subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=keys,**extra),
                               stdout=stream,stderr=subprocess.STDOUT,check=True,timeout=120)
            return log.read_text()

        boot('profile','abcEQ')
        profile = home/'openscreamer.rally.profile'
        fixture=bytearray(profile.read_bytes())
        # Isolated, unlocked League 2 at round zero. Seed 1 selects wet weather.
        struct.pack_into('<2I',fixture,92,1,4)
        struct.pack_into('<8I',fixture,116,1,1,0,0,0,1,0,1)
        struct.pack_into('<I',fixture,len(fixture)-4,zlib.crc32(fixture[:-4]))
        profile.write_bytes(fixture)
        left=boot('abandon','DDEEEEQ',OS_RALLY_UTILITY_FIXTURE='1',OS_RALLY_RACE_KEYS='.'*120+'XUE')
        assert left.count('Rally Championship abandoned: track=3 round=1 weather_left=0')==1,left[-1800:]
        assert 'page=6 player=0' in left and 'Rally frontend: results' not in left
        assert not list(home.glob('openscreamer.rally.replay*'))
        ended=profile.read_bytes()
        assert struct.unpack_from('<3I',ended,116)==(1,1,1)
        assert struct.unpack_from('<I',ended,136)==(0,)
        points=[*struct.unpack_from('<4I',ended,148),*struct.unpack_from('<2I',ended,2240)]
        assert points[0]==0 and sorted(points)==[0,0,1,3,6,10]
        resumed=boot('resume','DDEEEEQ',OS_RALLY_UTILITY_FIXTURE='1')
        assert 'Rally driving: track=4 ' in resumed,resumed[-1800:]
        restarted=profile.read_bytes()
        assert restarted[116:164]==ended[116:164] and restarted[2240:2248]==ended[2240:2248]
        assert not list(home.glob('openscreamer.rally.replay*'))
        return dict(round=1,weather_left=0,points=points,resumed_track=4)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    args=parser.parse_args()
    binary, data, output = args.binary.resolve(),args.data.resolve(),args.output.resolve()
    profiles=([(r,c,'metal') for c in ('256','65k') for r in ('low','high')] +
              [('high','3dfx',b) for b in ('metal','opengl')])
    results={}
    for profile in profiles:
        name='-'.join(profile)
        results[name]=verify(binary,data,output/name,*profile)
        print(name,results[name],flush=True)
    (output/'results.json').write_text(json.dumps(dict(binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
                                                     profiles=results),indent=2)+'\n')


if __name__=='__main__':
    main()
