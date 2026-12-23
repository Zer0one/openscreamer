"""Check the installed Arcade HUD against the submissions recorded from the five original races."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_clock_pixels import reference


def verify(args, edition, backend):
    name={'STARTL':'rally','STRT3FX':'rally-3dfx'}.get(edition,edition)
    original=json.loads((args.reference/edition/'text.json').read_text())
    scale=1 if edition in ('STARTL','START65L') else 2
    indexed=edition in ('STARTL','STARTH')
    glide=edition=='STRT3FX'
    flags=['-renderer','3dfx'] if glide else ['-colors','256' if indexed else '65k']
    root=args.output.parent/(edition+'-'+backend)
    root.mkdir(exist_ok=True,parents=True)
    capture=root/'arcade.ppm'
    with tempfile.TemporaryDirectory() as home:
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                 OS_RALLY_MENU_SCRIPT='abcEEEEEQ',OS_RALLY_FRAMES='1',OS_RALLY_RACE_CAPTURE=str(capture.resolve()))
        cmd=[args.binary.resolve(),'-game','3','-home',home,'-data',args.data.resolve(),
             '-backend',backend,'-res','low' if scale==1 else 'high',*flags]
        log=subprocess.run(cmd,env=env,capture_output=True,check=True,timeout=90)
        (root/'run.log').write_bytes(log.stdout+log.stderr)
    raw=capture.read_bytes().split(b'\n',3)[3]
    results=[]
    for group in (original[:2],original[2:5],original[5:9],original[9:]):
        lines=[(r['x'],r['y'],r['text'].encode('latin1'),r['face'],r['colour'],r['gap']) for r in group]
        pixels=reference(name,scale,not indexed,glide,False,race_lines=lines)
        assert len(pixels)>100
        differences=[i for i,rgb in pixels if rgb!=raw[i*3:i*3+3]]
        colours=Counter(tuple(rgb) for _,rgb in pixels)
        results.append(dict(field=group[0]['text'],pixels=len(pixels),differences=len(differences),
                            first_differences=differences[:3],most_frequent=colours.most_common(4)))
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app/Contents/MacOS/openscreamer'))
    p.add_argument('--data',type=Path,default=Path('/Users/andrea/Retro/Apps/OpenScreamer/screamerrally'))
    p.add_argument('--reference',type=Path,default=Path('build/verification/rally-f2/solo-race-text/original'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f2/solo-race-text/installed/fields.json'))
    p.add_argument('--edition',action='append')
    args=p.parse_args()
    rows={}
    for edition in args.edition or ('STARTL','STARTH','START65L','START65H','STRT3FX'):
        for backend in ('metal','opengl') if edition=='STRT3FX' else ('metal',):
            result=verify(args,edition,backend)
            rows[edition+'-'+backend]=result
            print(edition,backend,[(r['field'],r['differences'],r['pixels']) for r in result],flush=True)
    args.output.write_text(json.dumps(rows,indent=2)+'\n')
    assert all(r['differences']==0 for group in rows.values() for r in group)
