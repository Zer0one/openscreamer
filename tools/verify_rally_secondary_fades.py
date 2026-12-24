"""Feed original per-frame clocks to the real standalone callbacks on an eight-transition route."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_spring_reach import link_probes, source_copy

PROFILES=[('STARTL','low','256','metal'),('STARTH','high','256','metal'),
          ('START65L','low','65k','metal'),('START65H','high','65k','metal'),
          ('STRT3FX','high','3dfx','metal'),('STRT3FX','high','3dfx','opengl')]
PAGES={'0x30610':0,'0x36994':8,'0x37528':20,'0x37944':4,'0x314f8':21,'0x382d8':10,'0x33f4c':11,'0x31ff4':1,'0x34658':9,'0x333dc':2,'0x35b14':12}
ROUTE=[('0x30610',8),('0x36994',0),('open-options',20),('open-records',4),
       ('leave-records',20),('leave-options',0),('open-multiplayer',21),('leave-multiplayer',0)]
SELECTORS={
    'championship':(['open-leagues','league-preview','league-garage','back-to-preview'],
                    [10,11,1,11],'abcEDEEEXQ'),
    'attack':(['open-attack','attack-garage','back-to-attack','leave-attack'],
              [9,1,9,0],'abcEDDEEXXQ'),
    'editor':(['open-attack','attack-garage','configure','leave-editor'],
              [9,1,2,1],'abcEDDEEEDERREXEQ'),
    'battle':(['open-multiplayer','enter-names','second-car','battle-circuit'],
              [21,17,12,8],'abcE'+'RRRE'+'EEE'+'EE'+'EE'+'Q'),
}


def instrument(build,root):
    source_copy(root)
    src=Path('port/src')
    (root/'main.c').write_bytes((src/'main.c').read_bytes())
    menu=(src/'screamerrally/sr_menu.h').read_text()
    point='   float shade=rally_menu_fade_step(&exit_opacity,menu_step,rate,'
    assert menu.count(point)==1
    menu=menu.replace(point,'''   static FILE *audit_clock;
   float required_shade=0;int required_done=0;
   const char *clock_path=getenv("RALLY_AUDIT_CLOCK");
   if(clock_path){
    if(!audit_clock)audit_clock=fopen(clock_path,"r");
    int from,to;
    if(!audit_clock || fscanf(audit_clock,"%d %d %a %a %d",&from,&to,&menu_step,&required_shade,&required_done)!=5
       || from!=scene || to!=next_scene){fprintf(stderr,"Unexpected fade %d -> %d\\n",scene,next_scene);abort();}
   }
'''+point)
    point='   if(immediate)exit_opacity=1.f;'
    assert menu.count(point)==1
    menu=menu.replace(point,point+'''
   if(clock_path){
    if(shade!=required_shade || (exit_opacity>=1)!=required_done){
     fprintf(stderr,"Fade %d -> %d got %a/%d expected %a/%d\\n",scene,next_scene,shade,exit_opacity>=1,required_shade,required_done);
     abort();
    }
    puts("MATCHED DOS FADE");
   }''')
    (root/'screamerrally/sr_menu.h').write_text(menu)
    return link_probes(build.resolve(),root,{'main':root/'main.c'})


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','build','data','reference','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--edition',nargs='+')
    parser.add_argument('--selectors',choices=SELECTORS)
    args=parser.parse_args()
    report={}
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        probe=instrument(args.build,root)
        for exe,res,col,gpu in PROFILES:
            if args.edition and exe not in args.edition:continue
            ref=args.reference/exe
            if args.selectors:
                inputs=json.loads((ref/(args.selectors+'.json')).read_text())
                keys,destinations,script=SELECTORS[args.selectors]
                itinerary=list(zip(keys,destinations,strict=True))
            else:
                inputs=json.loads((ref/'arcade.json').read_text())
                inputs.update(json.loads((ref/'secondary.json').read_text()))
                itinerary=ROUTE
                script='abcEEXLEDDDDDDDDEXXLEXQ'
            lines=[]
            for key,to in itinerary:
                route=inputs[key]
                for i,(dt,shade) in enumerate(zip(route['steps'],route['shades'],strict=True)):
                    lines.append(f"{PAGES[route['role']]} {to} {dt.hex()} {shade.hex()} {int(i+1==len(route['steps']))}")
            clock=root/'schedule'
            clock.write_text('\n'.join(lines)+'\n')
            tag=f'{exe}-{gpu}'
            flags=['-renderer','3dfx'] if col=='3dfx' else ['-colors',col]
            for attempt,app in enumerate((args.binary.resolve(),probe,probe)):
                home=root/f'{tag}-{attempt}';home.mkdir()
                wav=home/'menu.wav'
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                         OS_ONETHREAD='1',OS_SNDWAV=str(wav),OS_RALLY_MENU_SCRIPT=script)
                if attempt==2:env['RALLY_AUDIT_CLOCK']=str(clock)
                run=subprocess.run([app,'-game','3','-data',args.data.resolve(),'-home',home,
                                    '-res',res,'-backend',gpu,*flags],env=env,capture_output=True,text=True,timeout=90)
                assert run.returncode==0,(tag,run.stderr[-900:])
                if attempt==0:release=hashlib.sha256(wav.read_bytes()).hexdigest()
                elif attempt==1:assert hashlib.sha256(wav.read_bytes()).hexdigest()==release
                else:assert run.stdout.count('MATCHED DOS FADE')==len(lines),(tag,len(lines),run.stdout[-600:])
            report[tag]=dict(transitions=len(itinerary),matched_frames=len(lines),release_pcm=release)
            print(tag,report[tag],flush=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
