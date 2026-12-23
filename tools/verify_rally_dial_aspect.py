"""Measure stationary Rally 3Dfx dashboard placement in native and DOSBox-X frames."""
import argparse
import json
from pathlib import Path
import struct
import subprocess


def samples(asset):
    raw=asset.read_bytes()
    count,banks=struct.unpack_from('<II',raw)
    ox,oy,width,height,offset,bank=struct.unpack_from('<ii4I',raw,12+24*22)
    palettes=12+24*count
    bitmap=palettes+512*banks+offset
    out=[]
    scaled_height=int(height*1.2+.499)
    step=((height-1)<<16)//scaled_height
    for y in range(0,scaled_height,3):
        source_y=((y+1)*step)>>16
        for x in range(0,width,3):
            index=raw[bitmap+source_y*width+x]
            pixel=struct.unpack_from('<H',raw,palettes+512*bank+2*index)[0]
            r,g,b=pixel>>11,(pixel>>5)&63,pixel&31
            rgb=((r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2))
            if index and max(rgb)>46:out.append((476+ox+x,int(oy*1.2+.499)+y,oy+source_y,rgb))
    return out


def compare(file,anchors,points):
    rgb=subprocess.check_output(['ffmpeg','-v','error','-i',str(file),'-f','rawvideo','-pix_fmt','rgb24','-'])
    assert len(rgb)==640*480*3
    result=[]
    for anchor,alternate in anchors:
        scores=[]
        for mapped in (True,False):
            hit=0
            for x,y,unscaled_y,color in points:
                row=int(anchor*1.2+.499)+y if mapped else anchor+unscaled_y+alternate
                pos=3*(640*row+x)
                hit+=max(abs(a-b) for a,b in zip(rgb[pos:pos+3],color))<=20
            scores.append(hit)
        assert scores[0]>.76*len(points) and scores[0]>scores[1]+80,(file,scores)
        result.append(dict(mapped=scores[0],unscaled=scores[1],samples=len(points)))
    return result


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root',type=Path,default=Path('build/verification'))
    args=parser.parse_args()
    root=args.root
    points=samples(Path('build/assessment/series/rally-dec/GAME2/GAMEH.SPR'))
    solo=[(264,80)]
    split=[(70,0),(270,40)]
    files=[(root/'rally-player-cameras/original/captures/strt3fx_009.png',solo),
           (root/'rally-f2/battle-views/dosbox-3dfx/strt3fx_002.png',split)]
    for n,backend in [(1,'metal'),(2,'opengl')]:
        files.append((root/f'rally-f2/solo-installed/high-3dfx-{backend}/dial.ppm',solo))
        files.append((root/f'rally-f2/battle-driving/installed/7-1-{n}/race-two.ppm',split))
    report={str(p.relative_to(root)):compare(p,anchors,points) for p,anchors in files}
    (root/'rally-f2/battle-window/dial-aspect.json').write_text(json.dumps(report,indent=2)+'\n')
    for name,v in report.items():print(name,v)
