"""Verify the original inactivity route from the name page through the next demo."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

def run(binary, data, res, color, backend):
    # The script advances the menu clock by two DOS ticks per frame.
    # A navigation event just before expiry opens the question. Closing it
    # rearms the timer. A typed letter just before the next expiry does not.
    keys = 'E' + '.'*1480 + 'X' + '.'*1510 + 'X' + '.'*1480 + 'a' + '.'*28 + 'EQ'
    with tempfile.TemporaryDirectory() as home:
        cmd = [binary,'-game','3','-home',home,'-data',data,'-res',res,'-backend',backend]
        cmd += ['-renderer','3dfx'] if color=='3dfx' else ['-colors',color]
        env = dict(os.environ, SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                   OS_NOINTRO='1', OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_MENU_SCRIPT=keys)
        proc = subprocess.run(cmd,env=env,text=True,capture_output=True,check=True,timeout=240)
    tracks = re.findall(r'Rally attract: track=(\d+) frame=(\d+).*?skip=1 end=1',proc.stdout)
    states = re.findall(r'Rally name route: page=17 .*?quit=(\d+)',proc.stdout)
    assert [track for track,_ in tracks]==['3','4'] and 1<int(tracks[1][1])<18,(tracks,states,proc.stdout[-700:])
    assert states==['0','1','0','0'],states
    return dict(configuration=[res,color,backend],demos=tracks,modal_states=states)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for flag in ('binary','data','output'):p.add_argument('--'+flag,type=Path,required=True)
    args=p.parse_args()
    results=[]
    for color,res,backend in [(c,r,'metal') for c in ('256','65k') for r in ('low','high')]+[('3dfx','high',b) for b in ('metal','opengl')]:
        row=run(args.binary.resolve(),args.data.resolve(),res,color,backend)
        results.append(row)
        print(row,flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(results,indent=2)+'\n')
