"""Edit, cancel and discard setups through the garage, then launch the saved setup after restart."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from verify_rally_dos_profile_routes import crypt, SIZE, OFFSET
from verify_rally_spring_reach import link_probes, source_copy


def measured(build,tmp):
    source_copy(tmp)
    src=Path('port/src')
    host=(src/'screamerrally/sr_race_host.h').read_text()
    anchor=' if(!(ai?rally_car_tune_ai('
    assert host.count(anchor)==1
    host=host.replace(anchor,''' if(!ai && choice)printf("tune %d %d %d %d %d %d\\n",setup.steering,setup.gearing,setup.tyre,setup.front_spring,setup.rear_spring,setup.brake_balance);
'''+anchor)
    (tmp/'screamerrally/sr_race_host.h').write_text(host)
    for f in ('main.c','screamerrally/sr_race.h'):
        (tmp/f).write_bytes((src/f).read_bytes())
    return link_probes(build,tmp,{'main':tmp/'main.c'})


def garage(binary,data,res,colour,backend,home):
    home.mkdir()
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
             OS_RALLY_NAME_TRACE='1')
    cmd=[binary,'-game','3','-data',data,'-home',home,'-res',res,'-backend',backend]
    cmd+=['-renderer','3dfx'] if colour=='3dfx' else ['-colors',colour]
    def run(keys,drive=False):
        params=dict(env,OS_RALLY_MENU_SCRIPT=keys)
        if drive:params.update(OS_RALLY_RACE_CAPTURE=str(home/'road.ppm'),OS_RALLY_FRAMES='8')
        out=subprocess.run(cmd,env=params,text=True,capture_output=True,timeout=120,check=True)
        return out.stdout

    def slot():
        profile=(home/'openscreamer.rally.profile').read_bytes()
        street=struct.unpack_from('<6i',crypt(profile[OFFSET:OFFSET+SIZE],False),0xcc)
        native=list(struct.unpack_from('<6I',profile,2304))
        native[2]-=1
        assert tuple(native)==street
        return street

    wait='.'*8
    arrive='DDEEEDE'     # Time Attack, track, car, custom slot 1
    editor=arrive+'RRE'   # action 2, Configure
    run('abcE'+editor+'Q')
    original=slot()
    moves=['R'*6,'L'*6,'R'*6,'L'*6+'R','R'*6+'L','L'*6]
    # The first Right is during the opening and must be ignored.
    edits=''.join('ER'+wait+keys+'E'+wait+'R' for keys in moves)
    saved=(4,1,2,3,0,0)
    run(editor+edits+'EQ')
    assert slot()==saved,(original,slot(),saved)
    # Enter steering, attempt a change then Esc; Save must retain the old value.
    run(editor+'E'+wait+'LLX'+wait+'DDDEQ')
    assert slot()==saved
    # Commit a different value to the draft, discard the complete editor.
    run(editor+'E'+wait+'LLLLLE'+wait+'XEQ')
    assert slot()==saved
    output=run(arrive+'E',True)
    assert (home/'road.ppm').is_file() and slot()==saved,output[-1000:]
    tune=re.findall(r'^tune ([0-9 -]+)$',output,re.M)
    if tune:assert all(tuple(map(int,t.split()))==saved for t in tune)
    return dict(initial=original,saved=saved,race_tunings=tune,
                frame=hashlib.sha256((home/'road.ppm').read_bytes()).hexdigest())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
    p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/setup-routes.json'))
    args=p.parse_args()
    report={}
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        probe=measured(args.build.resolve(),tmp)
        for colour,res in [(c,r) for c in ('256','65k') for r in ('low','high')]+[('3dfx','high')]:
            for backend in (('metal','opengl') if colour=='3dfx' else ('metal',)):
                tag=f'{res}-{colour}-{backend}'
                data=args.data.resolve()
                live=garage(probe,data,res,colour,backend,tmp/(tag+'-probe'))
                normal=garage(args.binary.resolve(),data,res,colour,backend,tmp/(tag+'-production'))
                assert live['race_tunings'] and live['frame']==normal['frame']
                report[tag]=live
                print(tag,live,flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
