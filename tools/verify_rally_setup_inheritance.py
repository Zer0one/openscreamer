"""Play a ranked replay and start a Championship in the installed application, without restarting it."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from verify_rally_fog_sequence import fixtures
from verify_rally_dos_profile_routes import MENU


def run(args,root):
    expected=json.loads(args.reference.read_bytes())
    media=root/'media'
    media.mkdir()
    for child in args.data.resolve().iterdir():
        if child.name.upper() not in ('CONFIG','REPLAYS'):
            (media/child.name).symlink_to(child)
    config=media/'CONFIG'
    config.mkdir()
    for child in (args.data/'CONFIG').resolve().iterdir():
        if child.name.upper()!='CHOICE.DAT':(config/child.name).symlink_to(child)
    replays=media/'replays'
    replays.mkdir()
    choice,_=fixtures(replays,args.choice,args.recording,(0,))
    (config/'CHOICE.DAT').write_bytes(choice)
    result={}
    opts=[(r,c,'metal') for c in ('256','65k') for r in ('low','high')]
    opts += [('high','3dfx',b) for b in ('metal','opengl')]
    for res,col,backend in opts:
        ident=f'{res}-{col}-{backend}'
        routes={}
        for custom in (True,False):
            dest=args.output/ident
            dest.mkdir(parents=True,exist_ok=True)
            home=root/(ident+str(custom))
            home.mkdir()
            keys=MENU+'RRRREXXUUUEEEE'+('DEE' if custom else 'E')+'Q'
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                     OS_RALLY_NAME_TRACE='1',OS_RALLY_GRID_TRACE='1',OS_RALLY_FAST_RACE='1',OS_RALLY_MENU_SCRIPT=keys)
            flags=['-renderer','3dfx'] if col=='3dfx' else ['-colors',col]
            log=dest/('custom.log' if custom else 'standard.log')
            with log.open('w') as stream:
                subprocess.run([args.binary.resolve(),'-game','3','-data',media,'-home',home,
                                '-res',res,'-backend',backend,*flags],env=env,stdout=stream,
                               stderr=subprocess.STDOUT,timeout=140,check=True)
            text=log.read_text()
            draws=re.findall(r'Rally constructor: mode=(\d+) entrant=(\d+) automatic=(\d+) setup=([0-9,-]+)',text)
            assert 'consumed=95 records=96' in text and len(draws)>=12,(ident,log,draws)
            current=draws[-6:]
            assert [int(r[1]) for r in current]==list(range(6))
            setup=[list(map(int,r[3].split(','))) for r in current]
            expected_rows=expected['initialized'] if custom else [[2,2,-1,2,2,2]]*6
            assert setup==expected_rows,(ident,log,setup,expected_rows)
            assert all(int(r[2])==1 for r in current[1:])
            routes['custom' if custom else 'standard']=setup
        result[ident]=routes
        print(ident,'both six-car grids matched',flush=True)
    (args.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for opt in ('data','choice','recording','reference','output','binary'):
        p.add_argument('--'+opt,type=Path,required=True)
    with tempfile.TemporaryDirectory() as tmp:
        run(p.parse_args(),Path(tmp))
