"""Use reassigned SDL buttons to exit the four original race result screens."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time

from verify_rally_gameport_menu import SRC, bindings, prepare

ROUTES={
    'Battle':('XERRREEEEEEEEE','Rally Battle finish:',1,21),
    'Time Attack':('abcEDDEEEEE','Rally result table:',1,1),
    'Championship':('abcEDEEEEE','Rally result table:',1,6),
    'Arcade':('abcEEEEE','Rally result table:',2,8),
}

def route(cmd,env,folder,mode):
    keys,table,steps,page=ROUTES[mode]
    buttons=folder/'buttons'
    buttons.write_bytes(bytes(1))
    env=dict(env,RALLY_BUTTON_STATE=str(buttons),OS_RALLY_MENU_SCRIPT=keys,
             OS_RALLY_RACE_CAPTURE=str(folder/'race.ppm'))
    if mode=='Battle':
        env.update(OS_RALLY_BATTLE_CAPTURE=str(folder/'battle.ppm'),OS_RALLY_ATTRACT_TRACE='1')
    log=folder/'game.log'
    with log.open('wb') as stream:
        process=subprocess.Popen([*cmd,'-home',folder],env=env,stdout=stream,stderr=subprocess.STDOUT)
        def wait(pattern,count=1):
            limit=time.monotonic()+80
            while time.monotonic()<limit:
                message=log.read_text(errors='replace')
                if message.count(pattern)>=count:return
                if process.poll() is not None:break
                time.sleep(.025)
            raise AssertionError((mode,pattern,message[-1600:]))
        def hold(value,n):
            bits=value
            buttons.write_bytes(bytes([bits]))
            wait(f'Virtual buttons {bits}\n',n+(1 if value==0 else 0))
            time.sleep(.1)
        try:
            wait(table)
            limit=time.monotonic()+15
            levels=[]
            while time.monotonic()<limit:
                changes=[line.split()[-3:] for line in log.read_text(errors='replace').splitlines()
                         if line.startswith('Rally result FX:')]
                if changes and changes[-1][-1]=='0':
                    levels=changes
                    break
                time.sleep(.025)
            assert levels and int(levels[0][0])==24575,(mode,changes)
            previous=24575
            for before,dt,after in levels:
                assert int(before)==previous
                previous=max(0,previous-int(16383*float.fromhex(dt)))
                assert int(after)==previous
            for i in range(steps):
                hold(4,i+1)
                hold(0,i+1)
            hold(8,1)
            wait(f'Rally {mode} result: exit_flags=3')
            wait(f'page={page} player=0',2 if f'page={page} player=0' in log.read_text().split(table)[0] else 1)
            message=log.read_text().split(f'Rally {mode} result: exit_flags=3')[-1]
            assert f'page={page} player=0' in message
            return dict(fx_updates=len(levels),final_fx_gain=previous,right=steps,confirm=1,exit_flags=3,returned_to_page=page)
        finally:
            if process.poll() is None:process.terminate()
            process.wait(timeout=10)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('binary','data','output'):p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--profiles',nargs='+')
    a=p.parse_args()
    binary=a.binary.resolve()
    data=a.data.resolve()
    a.output.mkdir(parents=True,exist_ok=True)
    report={}
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        lib=prepare(tmp,binary,SRC)
        media=tmp/'media';media.mkdir()
        for f in data.iterdir():
            if f.name.upper()!='CONFIG':(media/f.name).symlink_to(f)
        config=media/'CONFIG';config.mkdir()
        for f in (data/'CONFIG').iterdir():
            if f.name.upper() not in ('CONTROLS.CFG','SETUP.CFG'):(config/f.name).symlink_to(f)
        raw=bytearray(bindings(0,10,0))
        for i in range(6):
            struct.pack_into('<7i',raw,28*i,int(i in (0,3)),0,2,0,0,1,8 if not i else 4)
        (config/'CONTROLS.CFG').write_bytes(raw)
        (config/'SETUP.CFG').write_bytes(bytes(152)+struct.pack('<2I',1,0))
        env=dict(os.environ,DYLD_INSERT_LIBRARIES=str(lib),SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                 SDL_JOYSTICK_HIDAPI='0',SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS='1',OS_RALLY_FAST_RACE='1',
                 OS_RALLY_NAME_TRACE='1',OS_RALLY_RESULT_MIX_TRACE='1',OS_NOINTRO='1',OS_ONETHREAD='1')
        for tag,flags in [('256-low',['-colors','256','-res','low']),('256-high',['-colors','256','-res','high']),
                          ('65k-low',['-colors','65k','-res','low']),('65k-high',['-colors','65k','-res','high']),
                          ('metal',['-renderer','3dfx','-backend','metal']),('opengl',['-renderer','3dfx','-backend','opengl'])]:
            if a.profiles and tag not in a.profiles:continue
            for mode in ROUTES:
                case=f'{tag}-{mode}'.replace(' ','-')
                home=tmp/case;home.mkdir()
                try:report[case]=route([binary,'-game','3','-data',media,*flags],env,home,mode)
                finally:(a.output/(case+'.log')).write_bytes((home/'game.log').read_bytes())
                print(case,report[case],flush=True)
    (a.output/'result.json').write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':main()
