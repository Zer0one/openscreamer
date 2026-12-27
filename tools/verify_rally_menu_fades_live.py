"""Read the actual SDL texture uploads of the standalone name and main menu transitions."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_gameport_race import prepare

OBSERVER=r"""
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
static int nonblack;
static int upload(SDL_Texture *texture,const SDL_Rect *rect,const void *pixels,int pitch){
    int w,h;
    if(!rect && pixels && SDL_QueryTexture(texture,NULL,NULL,&w,&h)==0 && pitch==w*4){
        const uint32_t *p=pixels;
        nonblack=0;
        for(int i=0;i<w*h;i++)nonblack+=!!(p[i]&0xffffff);
        printf("fade-upload %d %d %06x %06x %06x\n",w,h,p[(h/2)*w+w/2]&0xffffff,
               p[(h/4)*w+w/4]&0xffffff,p[(h-1)*w]&0xffffff);
    }
    return SDL_UpdateTexture(texture,rect,pixels,pitch);
}
static void present(SDL_Renderer *ren){
    static SDL_Renderer *configured;
    if(getenv("RALLY_TEST_NO_VSYNC") && ren!=configured){
        if(SDL_RenderSetVSync(ren,0)!=0){fprintf(stderr,"vsync: %s\n",SDL_GetError());abort();}
        puts("test-vsync-disabled");
        configured=ren;
    }
    SDL_RenderPresent(ren);printf("fade-present %d\n",nonblack);
}
__attribute__((used)) static const struct { const void *replacement,*original; } interpose[]
__attribute__((section("__DATA,__interpose")))={{(const void*)upload,(const void*)SDL_UpdateTexture},
{(const void*)present,(const void*)SDL_RenderPresent}};
"""


def black_levels():
    amount=0
    levels=[]
    dt=ctypes.c_float(.02).value
    while amount<1:
        levels.append(int(amount*31))
        amount=ctypes.c_float(amount+3*dt).value
    return levels


def expand(r,g,b):
    return ((r<<3|r>>2)<<16)|((g<<2|g>>4)<<8)|(b<<3|b>>2)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--dos',type=Path)
    parser.add_argument('--terminal',type=Path,help='directory containing per-edition terminal.json original frames')
    parser.add_argument('--reuse-logs',action='store_true',help='check existing completed logs newer than the tested executable')
    args=parser.parse_args()
    args.output.parent.mkdir(exist_ok=True,parents=True)
    report={}
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        lib=prepare(root,args.binary.resolve(),OBSERVER)
        for tag,flags in [('256-low',['-colors','256','-res','low']),('256-high',['-colors','256','-res','high']),
                          ('65k-low',['-colors','65k','-res','low']),('65k-high',['-colors','65k','-res','high']),
                          ('metal',['-renderer','3dfx','-backend','metal']),('opengl',['-renderer','3dfx','-backend','opengl'])]:
            home=root/tag
            home.mkdir()
            env=dict(os.environ,DYLD_INSERT_LIBRARIES=str(lib),OS_ONETHREAD='1',OS_NOINTRO='1',
                     SDL_VIDEODRIVER='cocoa',OS_NOPADS='1',SDL_AUDIODRIVER='dummy',OS_RALLY_NAME_TRACE='1',
                     OS_RALLY_MENU_SCRIPT='abcE.XXLE')
            log=args.output.parent/(tag+'.log')
            if not (args.reuse_logs and log.exists() and log.stat().st_mtime>args.binary.stat().st_mtime):
                pending=log.with_suffix('.partial.log')
                with pending.open('w') as stream:
                    subprocess.run([args.binary.resolve(),'-game','3','-data',args.data.resolve(),'-home',home,*flags],
                                   env=env,stdout=stream,stderr=subprocess.STDOUT,check=True,timeout=120)
                pending.replace(log)
            text=log.read_text()
            def uploads(log):
                return [tuple(int(v,16) for v in line.split()[3:]) for line in log.splitlines()
                        if line.startswith('fade-upload')]
            levels=black_levels()
            parts=text.split('Rally name route: page=0 player=0')
            assert len(parts)==2 and 'quit=1' in parts[1]
            sequences=[]
            terminal_count=2 if tag in ('metal','opengl') else 1
            if args.terminal:
                edition={'256-low':'STARTL','256-high':'STARTH','65k-low':'START65L','65k-high':'START65H'}.get(tag,'STRT3FX')
                original=json.loads((args.terminal/edition/'terminal.json').read_text())['presentations']
                assert len(original)==terminal_count
            for part in parts:
                frames=uploads(part)
                assert frames[-1]==(0,0,0)
                presented=[int(line.split()[1]) for line in part.splitlines() if line.startswith('fade-present ')]
                assert len(presented)==len(frames) and presented[-terminal_count:]==[0]*terminal_count,(tag,presented[-5:])
                seq=frames[-len(levels)-terminal_count:-terminal_count]
                if tag in ('metal','opengl'):
                    assert all(row[2]==0 for row in seq)
                    assert min(seq[0][:2])>0xe0e0e0 and max(seq[-1][:2])==0
                else:
                    for row,level in zip(seq,levels):
                        share=ctypes.c_float((31-level)/31).value
                        colour=expand(int(31*share),int(63*share),int(31*share))
                        assert row==(colour,colour,colour),(tag,level,row,hex(colour))
                sequences.append(seq)
            report[tag]=dict(uploads=len(uploads(text)),decays=sequences,levels=levels,black_presentations_per_handoff=terminal_count,vsync_disabled="test-vsync-disabled" in text)
            if args.dos and tag in ('metal','opengl'):
                dos=json.loads((args.dos/'STRT3FX/name.json').read_text())
                def pack(colour):
                    return ((colour>>19)<<11)|(((colour>>10)&63)<<5)|((colour>>3)&31)
                actual=[[pack(p) for p in row] for row in sequences[0]]
                target=[r['FRONT'] for r in dos['black']]
                assert levels==[r['level'] for r in dos['black']]
                # The alternate surface contains the preceding, independently
                # animated keyboard. Record any residual channel differences.
                def channels(v):return (v>>11,(v>>5)&63,v&31)
                errors=[max(abs(a-b) for a,b in zip(channels(v),channels(w)))
                        for row,ref in zip(actual,target) for v,w in zip(row,ref)]
                report[tag]['original_samples']=len(errors)
                report[tag]['equal_samples']=errors.count(0)
                report[tag]['largest_channel_step']=max(errors)
                assert max(errors)<=2,(tag,actual,target)
            print(tag,report[tag]['uploads'],len(sequences),flush=True)
    assert report['metal']['decays']==report['opengl']['decays']
    args.output.write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    main()
