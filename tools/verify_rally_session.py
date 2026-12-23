#!/usr/bin/env python3
"""Full native Rally race/restart/input-replay checks on user-supplied content.
Autopilot drives physical cars; these checks do not certify original AI parity,
original collision timing, physical gamepads or subjective audio/visual quality.
"""
import argparse,hashlib,json,os,re,subprocess
from pathlib import Path
from rally_image_compare import compare_rgb565
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--data',type=Path,required=True);a.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));a.add_argument('--output',type=Path,default=Path('build/verification/rally-session-final'));a.add_argument('--gpu',action='store_true');a.add_argument('--extended',action='store_true');a.add_argument('--entrants',type=int,choices=[1,4,6],default=6);a=a.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
results=[]
def run(track,laps,tag,mode='65k',condition=0,replay=None,frames=None,record=False,car=0):
 folder=(a.output/tag).resolve();folder.mkdir(exist_ok=True)
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_RACE='1',OS_RALLY_ENTRANTS=str(a.entrants),OS_RALLY_LAPS=str(laps),OS_RALLY_RUN=str(frames or 30000),OS_RALLY_UNTIL_FINISH='1',OS_RALLY_STATE=str(folder/'state.bin'),OS_COND=str(condition),OS_CAR=str(car))
 for key in ['OS_RALLY_STEER','OS_RALLY_BRAKE','OS_RALLY_AUTOPILOT','OS_SNDWAV','OS_RALLY_RECORD','OS_RALLY_REPLAY','OS_RALLY_SESSION_TRACE','OS_RALLY_TRACE']:env.pop(key,None)
 env['OS_RALLY_COMPETITION_TRACE']=str(folder/'competition.csv')
 if record:env['OS_RALLY_RECORD']=str(folder/'inputs.csv')
 if replay:env['OS_RALLY_REPLAY']=str(replay)
 args=['-renderer','3dfx','-backend',mode] if mode in ['metal','opengl'] else ['-colors',mode]
 with (folder/'run.log').open('w') as log:subprocess.run([str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(folder/'home'),'-res','high',*args,f'build/dec/MAP{track}',str(track),'--shot',str(folder/'scene.ppm'),'10','850','0'],env=env,stdout=log,stderr=subprocess.STDOUT,timeout=180,check=True)
 text=(folder/'run.log').read_text();assert 'rejected' not in text and 'failed' not in text.lower(),tag
 entrants=re.findall(r'Rally entrant (\d+): lap=(-?\d+) finished=(\d+) frames=(\d+) speed=([0-9.]+)',text);assert len(entrants)==a.entrants,(tag,text[-1500:])
 assert all(int(e[1])==laps and int(e[2])&1 and int(e[3])>1000 for e in entrants),(tag,entrants)
 frame=int(re.search(r'Rally race: frames=(\d+)',text)[1]);race_time=float(re.search(r'finished=\d+ time=([0-9.]+)',text)[1]);assert race_time>40*laps,(tag,'implausibly short race',race_time)
 ppm=(folder/'scene.ppm').read_bytes();assert ppm.startswith(b'P6\n') and len(ppm)>100000
 record={'tag':tag,'track':track,'laps':laps,'mode':mode,'condition':condition,'frames':frame,'player_time':race_time,'entrants':entrants,'state_sha256':digest(folder/'state.bin'),'image_sha256':digest(folder/'scene.ppm')};results.append(record);print('PASS',tag,frame,'frames',race_time,'seconds',flush=True);return record,folder
for track in range(1,8):
 baseline,folder=run(track,3,f't{track}-race',record=True)
 repeat,_=run(track,3,f't{track}-restart');assert repeat['state_sha256']==baseline['state_sha256'] and repeat['image_sha256']==baseline['image_sha256'],(track,'restart differs')
 replay,_=run(track,3,f't{track}-replay',replay=folder/'inputs.csv');assert replay['state_sha256']==baseline['state_sha256'] and replay['image_sha256']==baseline['image_sha256'],(track,'input replay differs')
if a.extended:
 for track in range(1,8):
  for car in range(1,5):run(track,1,f't{track}-car{car+1}',car=car)
if a.gpu:
 for track in range(1,8):
  metal,_=run(track,1,f't{track}-metal','metal');gl,_=run(track,1,f't{track}-opengl','opengl');assert metal['state_sha256']==gl['state_sha256'],(track,'GPU state discrepancy');gl['gpu_comparison']=compare_rgb565(a.output/f't{track}-metal/scene.ppm',a.output/f't{track}-opengl/scene.ppm')
 for track in range(1,8):
  for cond in [1,2]:
   metal,_=run(track,1,f't{track}-look{cond}-metal','metal',cond);gl,_=run(track,1,f't{track}-look{cond}-opengl','opengl',cond);assert metal['state_sha256']==gl['state_sha256'],(track,cond,'condition GPU state discrepancy');gl['gpu_comparison']=compare_rgb565(a.output/f't{track}-look{cond}-metal/scene.ppm',a.output/f't{track}-look{cond}-opengl/scene.ppm')
(a.output/'results.json').write_text(json.dumps({'passed':True,'binary_sha256':digest(a.binary),'cases':results,'scope':'physical autopilot, all tracks; restart and recorded-input replay; no original full-race fidelity claim'},indent=2)+'\n');print('PASS',len(results),'native race cases')
