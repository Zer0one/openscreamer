"""Drive the regular SDL polling path, comparing the last demo frame to each DOS executable."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from verify_rally_attract import compare, entries, overlay_library
from verify_rally_spring_reach import link_probes, source_copy


# Invalid inputs are followed by a valid one. Early or unwanted exits therefore
# change the final frame, including on the two stages which implement a fade.
SCENARIOS = {
    'virgin': {1:'U', 4:'T'},
    'milestone': {15:'H', 104:'B'},
    'flash': {94:'R', 182:'X'},
    'credits': {95:'V', 208:'H', 222:'A'},
    'keypad': {1:'V', 35:'K'},
}
KEYS={'U':('UP',1),'R':('RIGHT',8),'V':('BACKSPACE',64),'T':('RETURN',16),'X':('ESCAPE',32),'K':('KP_ENTER',16)}
BUTTONS={'B':('B',32),'A':('A',16),'H':('DPAD_RIGHT',8)}


def input_build(build,tmp):
    source_copy(tmp)
    original=Path('port/src')
    code=(original/'screamerrally/sr_race.h').read_text()
    anchor="skip_demo=ch=='E' || ch=='X';"
    assert code.count(anchor)==1
    cases=[]
    for ch,(name,_) in KEYS.items():
        cases.append(f"case '{ch}': event.type=SDL_KEYDOWN;event.key.keysym.sym=SDLK_{name};break;")
    for ch,(name,_) in BUTTONS.items():
        cases.append(f"case '{ch}': event.type=SDL_CONTROLLERBUTTONDOWN;event.cbutton.button=SDL_CONTROLLER_BUTTON_{name};break;")
    replacement='SDL_Event event={0}; switch(ch){'+'\n'.join(cases)+'''}
            if(event.type) {
                SDL_PushEvent(&event);
                event.type=event.type==SDL_KEYDOWN?SDL_KEYUP:SDL_CONTROLLERBUTTONUP;
                SDL_PushEvent(&event);
            }'''
    (tmp/'screamerrally/sr_race.h').write_text(code.replace(anchor,replacement))
    (tmp/'main.c').write_text((original/'main.c').read_text())
    return link_probes(build,tmp,{'main':tmp/'main.c'})


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
    p.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-cd'))
    p.add_argument('--output',type=Path,default=Path('build/verification/rally-f1/attract-inputs.json'))
    args=p.parse_args()
    args.output.parent.mkdir(parents=True,exist_ok=True)
    profiles=[('rally','low','256'),('STARTH','high','256'),('START65L','low','65k'),
              ('START65H','high','65k'),('rally-3dfx','high','3dfx')]
    numerals={**KEYS,**BUTTONS}
    schedules=[(tag,{i:numerals[ch][1] for i,ch in seq.items()}) for tag,seq in SCENARIOS.items()]
    report={}
    with tempfile.TemporaryDirectory() as folder:
        tmp=Path(folder)
        probe=input_build(args.build.resolve(),tmp)
        overlay=overlay_library(tmp)
        for name,res,colour in profiles:
            expected=compare(name,entries[name],overlay,schedules)
            for backend in (('metal','opengl') if colour=='3dfx' else ('metal',)):
                result={}
                for tag,events in SCENARIOS.items():
                    home=tmp/f'{name}-{backend}-{tag}'
                    home.mkdir()
                    # Script ends in Q on the name page after the demo.
                    keys=''.join(events.get(i,'.') for i in range(expected[tag]))+'Q'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                             OS_NOINTRO='1',OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_MENU_SCRIPT=keys)
                    cmd=[probe,'-home',home,'-game','3','-data',args.data.resolve(),'-res',res,'-backend',backend]
                    cmd+=['-renderer','3dfx'] if colour=='3dfx' else ['-colors',colour]
                    run=subprocess.run(cmd,env=env,text=True,capture_output=True,timeout=90,check=True)
                    matches=re.findall(r'track=3 frame=(\d+) stage=\d+->\d+ sprite=2 skip=\d end=1 entrants=6',run.stdout)
                    assert matches==[str(expected[tag]-1)] and 'page=17 next_demo=1' in run.stdout,(name,tag,matches,expected[tag],run.stdout[-900:])
                    result[tag]=int(matches[0])
                report[f'{name}-{backend}']=result
                print(name,backend,result,flush=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
