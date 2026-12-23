#!/usr/bin/env python3
"""Exercise saved launcher variants through the real menu/race handlers.

Requires all three games discoverable beside the standalone binary. Uses only
isolated profiles, dummy presentation/audio and the built-in scripted handlers;
this is not a physical-input or subjective gameplay check.
"""
import argparse,hashlib,json,os,re,subprocess,time
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
p.add_argument('--output',type=Path,default=Path('build/verification/rally-launcher-variants'))
a=p.parse_args();a.binary=a.binary.resolve();a.output.mkdir(parents=True,exist_ok=True)
(a.output/'results.json').unlink(missing_ok=True);cases=[];tag=str(time.time_ns())
for saved,backend,colours,renderer in [(5,'metal','256','software'),(6,'metal','65K','software'),(7,'metal','65K','3Dfx'),(7,'opengl','65K','3Dfx')]:
    folder=(a.output/f'{saved}-{backend}-{tag}').resolve();folder.mkdir();home=folder/'home';home.mkdir()
    config=home/'openscreamer.cfg';config.write_text(f'game={saved}\nbackend={backend}\nresolution=high\n')
    for attempt in range(2):
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',OS_MENU_KEYS='E',OS_RALLY_MENU_SCRIPT=('abcE' if attempt==0 else '')+'EEEEQ',OS_RALLY_FAST_RACE='1')
        for key in ['OPENSCREAMER_GAME','OPENSCREAMER_DATA','OS_GAME_CHOSEN','OS_RALLY_RUN','OS_RALLY_VIEWER','OS_RALLY_FREE','OS_MENU_PAGE','OS_MENU_SHOT','OS_NOMENU']:env.pop(key,None)
        log=folder/f'run{attempt}.log'
        with log.open('w') as f:subprocess.run([str(a.binary),'-home',str(home)],env=env,stdout=f,stderr=subprocess.STDOUT,timeout=180,check=True)
        text=log.read_text();assert 'physics: rejected' not in text
        selected=re.search(r'Rally driving: .*colours=(\w+) renderer=(\w+) backend=(\w+)',text)
        assert selected and selected.groups()==(colours,renderer,backend.capitalize() if backend=='metal' else 'OpenGL'),(saved,backend,selected.groups() if selected else text[-1200:])
        finish=re.search(r'Rally frontend: results .*crc=([0-9a-f]+)',text);assert finish,(saved,backend,'no completed race')
        settings=config.read_text();assert 'game=5\n' in settings and f'backend={backend}\n' in settings
        case=dict(saved_id=saved,backend=backend,restart=attempt==1,colours=colours,renderer=renderer,physical_crc=finish[1],log=str(log))
        if cases:assert case['physical_crc']==cases[0]['physical_crc'],('renderer changed simulation',case,cases[0])
        cases.append(case);print('PASS launcher',saved,backend,'restart',attempt,'CRC',finish[1],flush=True)
(a.output/'results.json').write_text(json.dumps(dict(passed=True,binary_sha256=hashlib.sha256(a.binary.read_bytes()).hexdigest(),cases=cases),indent=2)+'\n')
