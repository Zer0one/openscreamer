#!/usr/bin/env python3
"""Offline PCM from the actual Rally race mixer; no subjective listening claim."""
import argparse,array,hashlib,json,math,os,subprocess,wave
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data',type=Path,required=True);p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));p.add_argument('--output',type=Path,default=Path('build/verification/rally-systematic-audio'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);(a.output/'results.json').unlink(missing_ok=True);cases=[]
for track in [1,3,7]:
 folder=(a.output/f't{track}').resolve();folder.mkdir(exist_ok=True);wav=folder/'race.wav'
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_RALLY_LAPS='3',OS_RALLY_RUN='750',OS_SNDWAV=str(wav),OS_CAR='0',OS_COND='0')
 for key in ['OS_RALLY_MENU_SCRIPT','OS_RALLY_REPLAY','OS_RALLY_RECORD','OS_NOCARS','OS_RALLY_FREE']:env.pop(key,None)
 with (folder/'run.log').open('w') as log:subprocess.run([str(a.binary.resolve()),'-game','3','-data',str(a.data.resolve()),'-home',str(folder/'home'),'-res','high','-colors','65k',f'build/dec/MAP{track}',str(track),'--shot',str(folder/'scene.ppm'),'10','850','0'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=90)
 with wave.open(str(wav)) as w:
  assert w.getsampwidth()==2;channels=w.getnchannels();rate=w.getframerate();frames=w.getnframes();pcm=array.array('h',w.readframes(frames))
 assert channels==2 and abs(frames/rate-30)<.1
 rms=lambda x:math.sqrt(sum(v*v for v in x)/len(x))
 level=rms(pcm);peak=max(abs(v) for v in pcm);clipped=sum(abs(v)>=32767 for v in pcm);assert level>10
 windows=[rms(pcm[i*rate*channels:(i+1)*rate*channels]) for i in range(30)];assert min(windows)>0 and max(windows)-min(windows)>100
 # Saturation occurs in the original SB16 DMA mix. Detect stuck channels
 # without imposing an unrelated mastering threshold on a six-car race.
 for side in (0,1):
  for second in range(30):
   chunk=pcm[second*rate*2+side:(second+1)*rate*2:2]
   assert min(chunk)<0<max(chunk) and len(set(chunk))>100,(track,second,side)
 text=(folder/'run.log').read_text();assert 'unsupported or malformed' not in text and 'physics: rejected' not in text
 cases.append(dict(track=track,seconds=frames/rate,rate=rate,channels=channels,rms=level,peak=peak,clipped_samples=clipped,clipped_fraction=clipped/len(pcm),rms_per_second=windows,sha256=hashlib.sha256(wav.read_bytes()).hexdigest()));print('PASS PCM',track,level,peak,clipped,flush=True)
(a.output/'results.json').write_text(json.dumps(dict(passed=True,binary_sha256=hashlib.sha256(a.binary.read_bytes()).hexdigest(),cases=cases,scope=__doc__),indent=2)+'\n')
