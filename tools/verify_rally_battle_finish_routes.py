"""Drive local Battle races to the original two-player choices in the installed port."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile


def lasting(raw):
    """Profile without CHOICE word 0x68 and the CRC: each demo selects the next circuit."""
    return raw[:6244]+raw[6248:-4]


def route(binary,out,game,resolution,backend):
    case=out/f'{game}-{resolution}-{backend}'
    case.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        home=Path(tmp)
        (home/'openscreamer.cfg').write_text(f'game={game}\n')
        (home/'launcher.cfg').write_text(f'resolution={resolution}\ncolors={int(game!=5)}\nrenderer={int(game==7)}\nbackend={backend}\n')
        env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',
                 OS_MENU_KEYS='E',OS_NOINTRO='1',OS_ONETHREAD='1',OS_RALLY_ATTRACT_TRACE='1',
                 OS_RALLY_NAME_TRACE='1',OS_RALLY_FAST_RACE='1',
                 OS_RALLY_BATTLE_CAPTURE=str(case/'result.ppm'),OS_RALLY_FRAMES='2')
        def run(keys):
            result=subprocess.run([binary,'-home',home],env=dict(env,OS_RALLY_MENU_SCRIPT=keys),
                                  capture_output=True,text=True,timeout=180)
            if result.returncode:
                (case/"failed.log").write_text(result.stdout+result.stderr)
                raise RuntimeError((result.stdout+result.stderr)[-1700:])
            return result.stdout+result.stderr
        # Take the genuine result after both local entrants have
        # driven the course. The capture frame limit ends this process there.
        menu='XERRREEEEEEEEE'
        capture=run(menu)
        (case/'finish.log').write_text(capture)
        assert (case/'result.ppm').is_file() and 'Rally Battle finish:' in capture,capture[-1500:]
        saved=(home/'openscreamer.rally.profile').read_bytes()
        # Play again goes directly to a fresh race. Exit after the second
        # finish returns to Multiplayer. Leave it with Q on that page.
        env.pop('OS_RALLY_FRAMES')
        trace=run(menu+'.E.REQ')
        (case/'choices.log').write_text(trace)
        groups=re.findall(r'Rally Battle finish: entrants=(\d+) places=(\d+),(\d+) seconds=([\d.]+),([\d.]+) frames=(\d+)',trace)
        assert trace.count("views=1,1 targets=0,1")==2
        assert len(groups)==2 and all(set(v[1:3])=={'1','2'} and float(v[3])>0 and float(v[4])>0 for v in groups),trace[-1800:]
        for leg, group in zip(trace.split('Rally Battle finish:')[:2], groups, strict=True):
            cameras=re.findall(r'Rally finish camera: frame=(\d+) player=(\d+) view=1 target=(\d+)',leg)
            assert sorted((player,target) for _,player,target in cameras)==[('0','0'),('1','1')]
            assert max(int(frame) for frame,_,_ in cameras)==int(group[-1])
        assert re.findall(r'Rally Battle result: exit_flags=(\d+)',trace)==['1','3']
        assert 'page=21' in trace.split('Rally Battle result: exit_flags=3')[-1]
        assert lasting(saved)==lasting((home/'openscreamer.rally.profile').read_bytes())
        assert not list(home.glob('*.rpl')) and 'Rally frontend: results' not in trace
        return dict(profile=case.name,finishes=groups,exit_flags=[1,3],return_page='Multiplayer')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    results=[]
    for case in [(g,r,1) for g in (5,6) for r in (0,1)]+[(7,1,1),(7,1,2)]:
        results.append(route(args.binary.resolve(),out,*case))
        print(case,flush=True)
    (out/'results.json').write_text(json.dumps(results,indent=2)+'\n')
