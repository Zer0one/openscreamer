#!/usr/bin/env python3
"""Exercise both Battle car and transmission pages and retain selected frames."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
report = []
for game, high, backend in [(g,r,1) for g in (5,6) for r in (0,1)]+[(7,1,1),(7,1,2)]:
    case = args.output/f'{game}-{high}-{backend}'
    case.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=case) as tmp:
        home = Path(tmp).resolve()
        (home/'openscreamer.cfg').write_text(f'game={game}\n')
        (home/'launcher.cfg').write_text(
            f'resolution={high}\ncolors={int(game!=5)}\nrenderer={int(game==7)}\nbackend={backend}\n')
        keys = 'XERRREEEE'+'DED'+'XEE'
        # After backing out of transmission, Enter must still select manual.
        # Player 2 chooses the third car and the automatic transmission.
        first = keys.index('XEE',1)
        keys = keys[:first]+'.'*53+keys[first:]+'DD'+'.'*53+'EUE'+'DDRE'
        env = dict(os.environ, SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy',
                   OS_ONETHREAD='1', OS_NOINTRO='1', OS_MENU_KEYS='E',
                   OS_RALLY_MENU_SCRIPT=keys, OS_RALLY_ATTRACT_TRACE='1', OS_RALLY_NAME_TRACE='1',
                   OS_RALLY_BATTLE_CAPTURE=str((case/'race-two.ppm').resolve()),OS_RALLY_FRAMES='12')
        shots = home/'captures'
        if game==5 and high==0:
            shots.mkdir()
            env['OS_RALLY_MENU_SCREENSHOTS'] = str(shots)
        log = case/'route.log'
        with log.open('w') as out:
            subprocess.run([str(args.binary.resolve()),'-home',str(home)],env=env,stdout=out,
                           stderr=subprocess.STDOUT,timeout=90,check=True)
        msg=log.read_text()
        assert 'page=8 player=1 cars=1,2 transmissions=1,0' in msg,msg[-1500:]
        assert 'page=12 player=2 cars=1,0 transmissions=1,0' in msg
        if shots.exists():
            shutil.copyfile(shots/f'{first+53:03}-page13.ppm',case/'player1-manual.ppm')
            shutil.copyfile(shots/f'{keys.index("EUE")-1:03}-page12.ppm',case/'player2-car.ppm')
        saved=(home/'openscreamer.rally.profile').read_bytes()
        assert struct.unpack_from('<6I',saved,2252)==(1,0,1,2,2,0),struct.unpack_from('<6I',saved,2252)
        assert struct.unpack_from('<I',saved,8)==(6,)
        # The selector reopens on the team's default car. P1 and P2 keep their
        # distinct transmissions, and Battle and Arcade share the circuit slot.
        env.pop('OS_RALLY_MENU_SCREENSHOTS',None)
        # Toggle the multiplayer opponents on the standard Options page in a
        # fresh process. Both games use the previously selected circuit.
        env['OS_RALLY_MENU_SCRIPT']='XERRRREDDDDEXQ'
        options=subprocess.run([str(args.binary.resolve()),'-home',str(home)],env=env,
                               capture_output=True,text=True,timeout=90,check=True)
        saved=(home/'openscreamer.rally.profile').read_bytes()
        assert struct.unpack_from('<I',saved,2272)==(1,),options.stdout[-1200:]
        env['OS_RALLY_BATTLE_CAPTURE']=str((case/'race-six.ppm').resolve())
        env['OS_RALLY_MENU_SCRIPT']='XERRREEEEEEEEEQ'
        restart=subprocess.run([str(args.binary.resolve()),'-home',str(home)],env=env,
                               capture_output=True,text=True,timeout=90,check=True)
        assert 'page=8 player=1 cars=0,0 transmissions=1,0' in restart.stdout,restart.stdout[-1800:]
        assert 'Rally Battle grid: entrants=2 track=4 cars=1,2 automatic=0,1 mode=40' in msg
        assert 'Rally Battle grid: entrants=6 track=4 cars=0,0 automatic=0,1 mode=40' in restart.stdout
        assert 'Rally circuit: page=8 slot=2 track=5 opponents=1' in restart.stdout
        assert 'player=1 car=1 automatic=0 entrants=2' in msg and 'player=2 car=2 automatic=1 entrants=2' in msg
        assert 'player=1 car=0 automatic=0 entrants=6' in restart.stdout and 'player=2 car=0 automatic=1 entrants=6' in restart.stdout
        assert (case/'race-two.ppm').is_file() and (case/'race-six.ppm').is_file()
        env['OS_RALLY_MENU_SCRIPT']='XEEQ'
        arcade=subprocess.run([str(args.binary.resolve()),'-home',str(home)],env=env,
                              capture_output=True,text=True,timeout=90,check=True)
        assert 'Rally circuit: page=8 slot=2 track=5 opponents=1' in arcade.stdout
        report.append(dict(game=game,high=high,backend=backend,cars=[1,2],transmissions=[1,0],circuit_after_restart=2,battle_opponents=1))
        print(game,high,backend,flush=True)
(args.output/'results.json').write_text(json.dumps(report,indent=2)+'\n')
