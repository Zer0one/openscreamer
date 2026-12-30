#!/usr/bin/env python3
"""Complete bounded menu-launched races and capture actual AI calls for the oracle.
Private pre-unlocked profiles only; this does not certify gameplay-earned unlocks.
"""
import argparse,ctypes as C,hashlib,json,os,subprocess,time
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));p.add_argument('--data',type=Path,required=True);p.add_argument('--output',type=Path,default=Path('build/verification/rally-g2-live'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'captures.json').unlink(missing_ok=True)
lib=a.output.resolve()/'profile.dylib';subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','port/tests/rally_profile_bridge.c','-o',str(lib)],check=True);l=C.CDLL(str(lib));l.verification_profile.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int]
order=[3,4,5,6,2,1,7];cases=[];tag=str(time.time_ns())
plans=[(f'arcade-t{t}',0,t,(t-1)%5,(t-1)%3) for t in range(1,8)]+[(f'champ-d{d}',1,3,d,d) for d in range(3)]+[(f'attack-d{d}',2,[1,4,7][d],4-d,d) for d in range(3)]
for name,mode,track,car,difficulty in plans:
 folder=(a.output/name).resolve();folder.mkdir(exist_ok=True);home=folder/f'home-{tag}';home.mkdir();profile=C.create_string_buffer(6144+34048);assert l.verification_profile(profile,car,difficulty,1);(home/'openscreamer.rally.profile').write_bytes(profile.raw)
 # Time Attack's circuit page moves by LEFT and RIGHT, and takes a key only once the map has stopped turning.
 keys=('E'+'D'*order.index(track)+'EEEDEQ') if mode==0 else 'DEEEEEDEQ' if mode==1 else 'DDE'+('R'+'.'*40)*order.index(track)+('EEEDEQ' if car==4 else 'EEEEDEQ')
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_FAST_RACE='1',OS_RALLY_AI_TRACE=str(folder/'ai.bin'))
 for key in ['OS_RALLY_RUN','OS_RALLY_RACE','OS_RALLY_FREE','OS_RALLY_VIEWER','OS_RALLY_REPLAY','OS_RALLY_RECORD','OS_RALLY_AUTOPILOT','OS_NOMENU','OS_SNDWAV']:env.pop(key,None)
 with (folder/'run.log').open('w') as log:subprocess.run([str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(home),'-res','high','-colors','65k'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=180)
 text=(folder/'run.log').read_text();assert f'Rally frontend: results track={track} mode={mode}' in text and 'physics: rejected' not in text,(name,text[-1500:]);assert ('Rally ghost' if mode==2 else 'Rally replay')+': verified=1' in text and 'verified=0' not in text,(name,'replay');assert f'car={car+1} geometry=' in text,(name,'selected model');trace=folder/'ai.bin';assert trace.stat().st_size>24
 cases.append(dict(name=name,mode=mode,track=track,car=car,difficulty=difficulty,trace=str(trace),sha256=hashlib.sha256(trace.read_bytes()).hexdigest()));print('PASS capture',name,trace.stat().st_size,flush=True)
(a.output/'captures.json').write_text(json.dumps(dict(passed=True,binary_sha256=hashlib.sha256(a.binary.read_bytes()).hexdigest(),cases=cases,scope=__doc__),indent=2)+'\n')
