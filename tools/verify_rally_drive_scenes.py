#!/usr/bin/env python3
"""Bounded native Rally driving checks on user-supplied content, not game-flow certification."""
import argparse,os,json,subprocess,hashlib,csv,math
from pathlib import Path
ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));ap.add_argument('--data',type=Path,required=True);ap.add_argument('--output',type=Path,default=Path('build/verification/rally-driving-scenes'));ap.add_argument('--gpu',action='store_true');a=ap.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True)
results=[];cases=[(t,c,'65k') for t in range(1,8) for c in range(5)]+[(1,0,'256')]
if a.gpu:cases += [(t,0,mode) for t in range(1,8) for mode in ('metal','opengl')]
for t,c,mode in cases:
 folder=(a.output/f't{t}-car{c+1}-{mode}').resolve();folder.mkdir(exist_ok=True);shot=folder/'scene.ppm';trace=folder/'trace.csv'
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_CAR=str(c),OS_COND='0',OS_RALLY_RUN='600',OS_RALLY_TRACE=str(trace),OS_DETAIL='2')
 for key in ['OS_RALLY_STEER','OS_RALLY_BRAKE','OS_S2FLAT','OS_DIFF']:env.pop(key,None)
 flags=['-renderer','3dfx','-backend',mode] if mode in ('metal','opengl') else ['-colors',mode]
 command=[str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(folder/'home'),'-res','high',*flags,f'build/dec/MAP{t}',str(t),'--shot',str(shot),'10','850','0']
 with (folder/'run.log').open('w') as log:subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=90,check=True)
 with trace.open() as f:rows=list(csv.DictReader(f))
 assert len(rows)==600 and rows[-1]['frame']=='600',(t,c,mode,'trace length')
 for row in rows:
  assert all(math.isfinite(float(v)) for v in row.values()),(t,c,mode,'finite')
  assert 0<=int(row['gear'])<=4 and 0<=float(row['grounded'])<=1,(t,c,mode,'state bounds')
 assert max(float(row['speed']) for row in rows)>20,(t,c,mode,'no acceleration')
 assert len({(row['x'],row['z']) for row in rows})>50,(t,c,mode,'stationary')
 data=shot.read_bytes();magic,dim,maxv,pixels=data.split(b'\n',3);assert magic==b'P6' and maxv==b'255'
 w,h=map(int,dim.split());assert len(pixels)==w*h*3
 assert len(set(zip(pixels[::3],pixels[1::3],pixels[2::3])))>32
 record={'track':t,'car':c+1,'mode':mode,'frames':600,'image_sha256':hashlib.sha256(data).hexdigest(),'trace_sha256':hashlib.sha256(trace.read_bytes()).hexdigest(),'final':rows[-1]}
 if mode!='65k':
  peer=next(r for r in results if r['track']==t and r['car']==c+1 and r['mode']=='65k');assert record['trace_sha256']==peer['trace_sha256'],(t,mode,'renderer affected physics')
 if mode=='opengl':
  peer=next(r for r in results if r['track']==t and r['mode']=='metal');assert record['image_sha256']==peer['image_sha256'],(t,'GPU images differ')
 results.append(record);print('PASS',len(results),t,c+1,mode,flush=True)
(a.output/'results.json').write_text(json.dumps(results,indent=2)+'\n');print('PASS',len(results),'native driving captures; original-code fidelity is tested separately')
