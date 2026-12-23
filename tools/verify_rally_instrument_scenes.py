"""Capture the integrated single-player Rally dial and check stationary sprite pixels."""
import argparse,os,subprocess,struct,json,hashlib
from pathlib import Path
from collections import Counter
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'))
parser.add_argument('--data',type=Path,required=True)
parser.add_argument('--assets',type=Path,default=Path('build/assessment/series/rally-dec'))
parser.add_argument('--output',type=Path,default=Path('build/verification/rally-engine-hud'))
args=parser.parse_args()
base=args.output.resolve()
base.mkdir(parents=True,exist_ok=True)
data=args.data.resolve()
binary=args.binary.resolve()
results=[]
for res,render,backend in [('low','256','metal'),('high','256','metal'),('low','65k','metal'),('high','65k','metal'),('high','3dfx','metal'),('high','3dfx','opengl')]:
 folder=base/f'{res}-{render}-{backend}'
 folder.mkdir(exist_ok=True)
 pic=folder/'dial.ppm'
 flags=['-renderer','3dfx'] if render=='3dfx' else ['-colors',render]
 with (folder/'log').open('w') as log:
  subprocess.run([binary,'-game','3','-data',data,'-home',folder/'home','-res',res,'-backend',backend,*flags,'build/dec/MAP1','1','--shot',pic,'10','850','0'],env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_RUN='150',OS_RALLY_RACE='1'),stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
 magic,dim,limit,im=pic.read_bytes().split(b'\n',3)
 w,h=map(int,dim.split());scale=w//320
 bank=1 if render=='256' else 2
 raw=(args.assets/f"GAME{bank}/GAME{'H' if scale==2 else 'L'}.SPR").read_bytes()
 head,stride=(8,20) if bank==1 else (12,24)
 count=struct.unpack_from('<I',raw)[0]
 pal=struct.unpack_from('<I',raw,4)[0] if bank==2 else 0
 ox,oy,sw,sh,at=struct.unpack_from('<iiIII',raw,head+22*stride)
 pal_start=head+count*stride
 content=pal_start+512*pal+at
 x0=238*scale+ox;y0=132*scale+oy
 logical=200*scale
 # Fixed pixels above the digits and outside the swept area of the needle.
 by_index={}
 physical=h==480 and render=="3dfx"
 height=int(sh*1.2+.499) if physical else sh
 step=((sh-1)<<16)//height if physical else 0
 for y in range(height):
  source_y=((y+1)*step)>>16 if physical and height!=sh else y
  for x in range(sw):
   value=raw[content+source_y*sw+x]
   if not value or y0+source_y >=  175*scale:continue
   if (x0+x-271*scale)**2+(y0+source_y-168*scale)**2<=(31*scale+1)**2:continue
   row=int(132*scale*1.2+.499)+int(oy*1.2+.499)+y if physical else y0+y
   ix=3*(row*w+x0+x)
   by_index.setdefault(value,Counter())[im[ix:ix+3]]+=1
 total=sum(sum(v.values()) for v in by_index.values())
 if bank==2:
  palette_id=struct.unpack_from('<I',raw,head+22*stride+20)[0]
  def rgb(idx):
   c=struct.unpack_from('<H',raw,pal_start+512*palette_id+idx*2)[0]
   r,g,b=c>>11,(c>>5)&63,c&31
   return bytes([(r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)])
  matches=sum(v[rgb(c)] for c,v in by_index.items())
 else: matches=sum(v.most_common(1)[0][1] for v in by_index.values())
 print(res,render,backend,w,h,matches,total,flush=True)
 assert matches==total and len(by_index)>4,(matches,total,len(by_index))
 results.append(dict(profile=render,res=res,backend=backend,size=[w,h],dial_pixels=total,binary=hashlib.sha256(binary.read_bytes()).hexdigest(),image=hashlib.sha256(pic.read_bytes()).hexdigest()))
(base/'result.json').write_text(json.dumps(results,indent=2)+'\n')
