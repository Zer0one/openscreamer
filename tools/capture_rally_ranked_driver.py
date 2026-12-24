"""Capture the native player's DOS-layout physics fields during normal ranked replay playback."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from verify_rally_spring_reach import link_probes, source_copy

def stage_probe(source):
    """Observe the same boundaries as the STARTL reference debugger."""
    trace=r'''
#include <stdio.h>
#include <stdlib.h>
extern void export_record(void *,unsigned char *);
static void sample_stage(const rally_drive *cars,int count,unsigned site,float fraction){
    unsigned tick=cars[0].frames+1;
    if(count!=6 || tick<(unsigned)atoi(getenv("RALLY_STAGE_FIRST")) ||
       tick>(unsigned)atoi(getenv("RALLY_STAGE_LAST")))return;
    static FILE *f;
    if(!f)f=fopen(getenv("RALLY_STAGE_FILE"),"wb");
    unsigned header[3]={tick,site,0};
    memcpy(header+2,&fraction,4);
    if(!f || fwrite(header,sizeof header,1,f)!=1)abort();
    for(int j=0;j<count;j++){
        unsigned char body[0xcc8];
        export_record((void*)(cars+j),body);
        if(fwrite(body,sizeof body,1,f)!=1)abort();
    }
}
'''
    inserts=[
        ('static void wall_event',trace+'\nstatic void wall_event'),
        ('for(int stage=0;stage<3;stage++)for(int i=0;i<count;i++)',
         'sample_stage(next,count,0x24116,0);\n for(int stage=0;stage<3;stage++){for(int i=0;i<count;i++)'),
        (' result.walls_before_sweep=', ' sample_stage(next,count,(unsigned[]){0x2418e,0x241b3,0x241d8}[stage],0);}\n result.walls_before_sweep='),
        (' if(result.impact.fraction<2)', ' sample_stage(next,count,0x241ea,result.impact.fraction);\n if(result.impact.fraction<2)'),
        (' if(!rally_collision_separate',' sample_stage(next,count,0x2425e,0);\n if(!rally_collision_separate'),
        (' memcpy(cars,next',' sample_stage(next,count,0x24263,0);\n memcpy(cars,next')]
    for before,after in inserts:
        assert source.count(before)==1,before
        source=source.replace(before,after)
    return source

def main(args):
    src=Path('port/src')
    with tempfile.TemporaryDirectory() as work:
        root=Path(work)
        bridge=Path('port/tests/rally_reference_bridge.c').read_text()
        adapter=bridge[bridge.index('void export_record('):bridge.index('void export_roads(')]
        source_copy(root)
        host=(src/'screamerrally/sr_race_host.h').read_text()
        if args.ai_trace:
            sampling='rally_race_session.frames%25'
            assert host.count(sampling)==1
            host=host.replace(sampling,'input->id!=atoi(getenv("RALLY_TRACE_DRIVER"))')
        site='static int rally_host_tick('
        assert host.count(site)==1
        host=host.replace(site,adapter+'\n'+site)
        site=' if(trace)fprintf(trace,'
        assert host.count(site)==1
        host=host.replace(site,''' if(rally_ui && rally_ui->dos_replay.count &&
    drive->frames<=(unsigned)atoi(getenv("RALLY_TRACE_LENGTH"))){
  static FILE *body_file;
  if(!body_file)body_file=fopen(getenv("RALLY_TRACE_FILE"),"wb");
  unsigned char body[0xcc8];export_record(&rally_race_session.car[atoi(getenv("RALLY_TRACE_DRIVER"))],body);
  if(!body_file || fwrite(body,sizeof body,1,body_file)!=1)abort();
  if(getenv("RALLY_TRACE_TRAFFIC")){
   static FILE *traffic;
   if(!traffic)traffic=fopen(getenv("RALLY_TRACE_TRAFFIC"),"wb");
   if(!traffic || rally_race_session.count!=6)abort();
   for(int i=0;i<6;i++){
    const rally_drive *d=rally_race_session.car+i;
    float inputs[]={d->steering.requested,d->steering.angle,d->engine.accelerator,
                    d->engine.front_brake,d->engine.rear_brake};
    if(fwrite(inputs,sizeof inputs,1,traffic)!=1 || fwrite(&d->engine.gear,4,1,traffic)!=1 ||
       fwrite(&d->engine.rpm,4,1,traffic)!=1)abort();
   }
  }
  if(getenv("RALLY_TRACE_FIELD")){
   static FILE *field;
   if(!field)field=fopen(getenv("RALLY_TRACE_FIELD"),"wb");
   for(int i=0;i<rally_race_session.count;i++){
    rally_drive *d=rally_race_session.car+i;
    rally_race_car *timing=rally_race_session.timing+i;
    int32_t state[8];
    memcpy(state,d->body.position,12);memcpy(state+3,&d->body.angle[1],4);
    memcpy(state+4,&d->body.speed,4);state[5]=timing->flags;state[6]=timing->laps;
    memcpy(state+7,&timing->race_time,4);
    if(!field || fwrite(state,sizeof state,1,field)!=1)abort();
   }
  }
 }
'''+site)
        if args.ghost:
            attack=(src/'screamerrally/sr_race_attack.h').read_text()
            site='  return rally_session_replay_tick(s,world,&input,frame.clock,dos->steering_kind);'
            assert attack.count(site)==1
            attack=attack.replace(site,'''  int ok=rally_session_replay_tick(s,world,&input,frame.clock,dos->steering_kind);
  if(ok && s==&rally_attack.session && s->frames<=(unsigned)atoi(getenv("RALLY_TRACE_LENGTH"))){
   static FILE *stream;
   if(!stream)stream=fopen(getenv("RALLY_TRACE_FILE"),"wb");
   unsigned char record[0xcc8];export_record(s->car,record);
   if(!stream || fwrite(record,sizeof record,1,stream)!=1)abort();
  }
  return ok;''')
            if args.tail:
                # Replay the DOS observer's four post-input clock pairs with
                # the same vehicle reached by the normal, unmodified reader.
                # Debugger stops alter the live DOS clock between these samples.
                import json
                states=json.loads((args.tail/'result.json').read_text())['terminal_updates']
                clocks=','.join('{'+','.join(float(v).hex()+'f' for v in state['clock'])+'}' for state in states)
                site='   if(!rally_session_replay_tick(s,w,&neutral,clock,rally_ui->dos_ghost.steering_kind))return 0;'
                assert attack.count(site)==1
                attack=attack.replace(site,'''   static unsigned tail_at;
   static const rally_clock_sample observed[]={'''+clocks+'''};
   if(tail_at<sizeof observed/sizeof *observed)clock=observed[tail_at];
'''+site+'''
   if(tail_at<sizeof observed/sizeof *observed){
    FILE *tail=fopen(getenv("RALLY_TRACE_TAIL"),tail_at?"ab":"wb");
    unsigned char raw[0xcc8];
    export_record(s->car,raw);
    memcpy(raw+0x4c,&s->timing[0].flags,4);
    memcpy(raw+4,&s->timing[0].finish_delay,4);
    if(!tail || fwrite(raw,sizeof raw,1,tail)!=1 || fclose(tail))abort();
    tail_at++;
   }''')
            (root/'screamerrally/sr_race_attack.h').write_text(attack)
            host=host.replace(adapter+'\n','').replace('#include "screamerrally/sr_race_attack.h"',adapter+'\n#include "screamerrally/sr_race_attack.h"')
        (root/'screamerrally/sr_race_host.h').write_text(host)
        for name in ('main.c','screamerrally/sr_race.h'):
            shutil.copyfile(src/name,root/name)
        probes={'main':root/'main.c'}
        if args.stage_window:
            first,last=args.stage_window
            if not 1<=first<=last<=args.count:
                raise ValueError('Stage window is outside the requested capture')
            probes['screamerrally/sr_sim_frame']=root/'screamerrally/sr_sim_frame.c'
            probes['screamerrally/sr_sim_frame'].write_text(stage_probe((src/'screamerrally/sr_sim_frame.c').read_text()))
        binary=link_probes(args.build.resolve(),root,probes)
        home=root/'home'
        home.mkdir()
        if args.profile:
            shutil.copyfile(args.profile,home/'openscreamer.rally.profile')
        # A private install supplies the selected file. Use imported data for
        # everything else, including CONFIG and the original game assets.
        data=root/'game'
        data.mkdir()
        for child in args.data.resolve().iterdir():
            if child.name.upper()!='REPLAYS':
                (data/child.name).symlink_to(child)
        (data/'REPLAYS').mkdir()
        (data/'REPLAYS'/args.replay.name).symlink_to(args.replay.resolve())
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                 OS_RALLY_FAST_RACE='1',OS_NOINTRO='1',OS_ONETHREAD='1',
                 OS_RALLY_NAME_TRACE='1')
        from verify_rally_dos_profile_routes import MENU
        keys=(('' if args.profile else 'abcE')+'DDEEEEEQ') if args.ghost else MENU+'RRRREQ'
        env.update(OS_RALLY_MENU_SCRIPT=keys,RALLY_TRACE_LENGTH=str(args.count),
                   RALLY_TRACE_DRIVER=str(args.driver),RALLY_TRACE_FILE=str(args.output.resolve()))
        if args.traffic:
            env['RALLY_TRACE_TRAFFIC']=str(args.traffic.resolve())
        if args.field:
            env['RALLY_TRACE_FIELD']=str(args.field.resolve())
        if args.ai_trace:
            env['OS_RALLY_AI_TRACE']=str(args.ai_trace.resolve())
        if args.stage_window:
            env.update(RALLY_STAGE_FIRST=str(first),RALLY_STAGE_LAST=str(last),
                       RALLY_STAGE_FILE=str(args.output.with_suffix('.stages').resolve()))
        if args.tail:
            env['RALLY_TRACE_TAIL']=str(args.output.with_suffix('.tail').resolve())
        if args.ghost:
            # Let the ghost reach its terminal input even when the live
            # demonstration driver would normally finish first.
            replay=args.replay.read_bytes()
            duration=sum(frame[1] for frame in struct.iter_unpack('<2f6i',replay[724:]))
            stationary=int(duration/.04)+300
            controls=root/'live.csv'
            with controls.open('w') as stream:
                for i in range(stationary+20000):
                    stream.write(f'{i},0,0,0,0,0,0,{int(i>=stationary)}\n')
            env['OS_RALLY_REPLAY']=str(controls)
        result=subprocess.run([binary,'-game','3','-data',data,'-home',home],env=env,
                              capture_output=True,text=True,timeout=120)
        records=struct.unpack_from('<I',args.replay.read_bytes())[0]
        marker=f'Rally ghost: verified=1 frames={records}' if args.ghost else f'consumed={records-1}'
        assert result.returncode==0 and marker in result.stdout,result.stderr+result.stdout[-1600:]
        assert args.output.stat().st_size==min(args.count,records-1)*0xcc8
        if args.tail:
            from compare_rally_ranked_driver import FIELDS
            tail=args.output.with_suffix('.tail').read_bytes()
            assert len(tail)==0xcc8*len(states)
            for i,state in enumerate(states):
                dos=(args.tail/f'tail-{i}.dat').read_bytes()
                raw=tail[0xcc8*i:0xcc8*(i+1)]
                for name,offset,fmt in FIELDS:
                    if offset is not None:
                        assert raw[offset:offset+4]==dos[offset:offset+4],(i,name)
                assert raw[4:8]==dos[4:8] and (raw[0x4c]&3)==(dos[0x4c]&3)
                assert state['controls']==[0]*6 and state['index']==records-1
            print('Matched',len(states),'terminal physics updates.')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('build','data','replay','output'):
        p.add_argument('--'+arg,type=Path,required=True)
    p.add_argument('--profile',type=Path)
    p.add_argument('--ghost',action='store_true')
    p.add_argument('--tail',type=Path,help='Compare post-input physics using the clock pairs observed in this DOS capture')
    p.add_argument('--driver',type=int,choices=range(6),default=0)
    p.add_argument('--ai-trace',type=Path,help='Capture each AI call of the selected driver for the original-code comparison')
    p.add_argument('--stage-window',nargs=2,type=int,metavar=('FIRST','LAST'),
                   help='Capture all six vehicle records at the STARTL physics boundaries')
    p.add_argument('--field',type=Path)
    p.add_argument('--traffic',type=Path,help='Save all six drivers’ steering, pedals, gear and RPM')
    p.add_argument('--count',type=int,required=True)
    main(p.parse_args())
