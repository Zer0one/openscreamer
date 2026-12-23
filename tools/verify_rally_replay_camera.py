"""Follow all six entrants in a ranked replay using the installed Rally game."""
import argparse
import itertools
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_fog_sequence import fixtures, replay_media, MENU


def run(args):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        choice,files=fixtures(root,args.choice,args.recording,(0,1))
        media=replay_media(root,args.data,choice,files)
        result={}
        for colours,res,backend in (('256','low','metal'),('256','high','metal'),
                                    ('65k','low','metal'),('65k','high','metal'),
                                    ('3dfx','high','metal'),('3dfx','high','opengl')):
            name='-'.join((colours,res,backend))
            home=root/name
            home.mkdir()
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',OS_ONETHREAD='1')
            renderer=['-renderer','3dfx'] if colours=='3dfx' else ['-colors',colours]
            cmd=[args.binary.resolve(),'-game','3','-home',home,'-data',media,'-res',res,'-backend',backend,*renderer]
            subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'XQ'),capture_output=True,check=True,timeout=90)
            env.update(OS_RALLY_RACE_KEYS='..T.T.T.T.T.T.T.4.T.1.T.',OS_RALLY_CAMERA_LOG='1',
                       OS_RALLY_NAME_TRACE='1',OS_RALLY_MENU_SCRIPT=MENU+'RRRREQ',OS_RALLY_RACE_CAPTURE=str(home/'race.ppm'))
            run=subprocess.run(cmd,env=env,capture_output=True,check=True,text=True,timeout=90)
            assert f'{files[0].name} consumed=95 records=96' in run.stdout
            rows=[dict(v.split('=') for v in line.split()[2:]) for line in run.stdout.splitlines()
                  if line.startswith('Rally camera:')]
            targets=[int(k) for k,_ in itertools.groupby(r['target'] for r in rows)]
            assert targets==[0,1,2,3,4,5,0,1,2,3],(name,targets)
            expected={(3,2),(2,3)}
            assert expected<={(int(row['view']),int(row['target'])) for row in rows}
            result[name]=dict(targets=targets,camera_updates=len(rows),records_consumed=95)
            print(name,targets,flush=True)
        args.output.parent.mkdir(exist_ok=True,parents=True)
        args.output.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','choice','recording','output'):
        p.add_argument('--'+name,required=True,type=Path)
    run(p.parse_args())
