#!/usr/bin/env python3
"""In-race native particle/shadow visibility and backend agreement fixtures."""
import argparse,os,subprocess,json,hashlib
from pathlib import Path
from rally_image_compare import compare_rgb565
a=argparse.ArgumentParser(description=__doc__);a.add_argument('--data',type=Path,required=True);a.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));a.add_argument('--output',type=Path,default=Path('build/verification/rally-effects'));a=a.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
results=[]
for frame in [600,900,1500]:
 for mode,hide in [('metal',''),('opengl',''),('metal','smoke'),('metal','shadows')]:
  folder=(a.output/f'f{frame}-{mode}-{hide or "all"}').resolve();folder.mkdir(exist_ok=True)
  env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_SHOT_CAMERA='1.57,5000,2500',OS_RALLY_RACE='1',OS_RALLY_LAPS='3',OS_RALLY_ENTRANTS='4',OS_RALLY_RUN=str(frame),OS_RALLY_METRICS=str(folder/'metrics.json'),OS_RALLY_STATE=str(folder/'state.bin'),OS_CAR='0',OS_COND='0')
  for key in ['OS_RALLY_REPLAY','OS_RALLY_RECORD','OS_NOSMOKE','OS_NOSHADOWS']:env.pop(key,None)
  if hide:env['OS_NOSMOKE' if hide=='smoke' else 'OS_NOSHADOWS']='1'
  with (folder/'run.log').open('w') as log:subprocess.run([str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(folder/'home'),'-res','high','-renderer','3dfx','-backend',mode,'build/dec/MAP1','1','--shot',str(folder/'scene.ppm'),'10','850','0'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=90)
  def digest(name):return hashlib.sha256((folder/name).read_bytes()).hexdigest()
  r={'frame':frame,'backend':mode,'hidden':hide,'metrics':json.loads((folder/'metrics.json').read_text()),'state':digest('state.bin'),'image':digest('scene.ppm')};results.append(r)
  peer=next(v for v in results if v['frame']==frame and v['backend']=='metal' and not v['hidden'])
  assert r['state']==peer['state'],('render flag affected simulation',frame,mode,hide)
  if mode=='opengl':r['gpu_comparison']=compare_rgb565(a.output/f'f{frame}-metal-all/scene.ppm',folder/'scene.ppm')
  print('PASS effect fixture',frame,mode,hide or 'all',r['metrics'],flush=True)
visible=[r['frame'] for r in results if r['hidden']=='smoke' and r['metrics']['active_smoke']+r['metrics']['active_dust']>0 and r['image']!=next(v['image'] for v in results if v['frame']==r['frame'] and v['backend']=='metal' and not v['hidden'])]
assert visible,'no visible particle fixture'
shadows=[r['frame'] for r in results if r['hidden']=='shadows' and r['image']!=next(v['image'] for v in results if v['frame']==r['frame'] and v['backend']=='metal' and not v['hidden'])]
assert shadows,'no visible shadow fixture'
(a.output/'results.json').write_text(json.dumps({'passed':True,'visible_particle_frames':visible,'visible_shadow_frames':shadows,'cases':results,'scope':'native side-view particle/shadow visibility and backend agreement; not original pixel matching'},indent=2)+'\n')
