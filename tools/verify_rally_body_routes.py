"""Replay live 0x19b68 inputs and compare suspension, motion, anchors and wall responses."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from types import SimpleNamespace

from rally_f0_page_routes import profiles
from rally_f0_replays import indexed, match
from verify_rally_car import Original
from verify_rally_spring_reach import link_probes

CAR_SIZE=0xcc8
RECORD=struct.Struct(f'<Iff4i800s{CAR_SIZE}s{CAR_SIZE}s')


def probe(build,tmp,clock_source=None):
    src=Path('port/src/screamerrally/sr_sim_drive.c').read_text()
    bridge=Path('port/tests/rally_reference_bridge.c').read_text()
    export=bridge[bridge.index('void export_record('):bridge.index('void export_roads(')]
    at=export.index('#undef I')
    export=export[:at]+'''
 I(0x4c,r->contact_hit?8:0); F(0x75c,r->previous_speed);F(0x30,r->collision_time);
 F(0xc18,r->lean.pitch);F(0xc20,r->lean.roll);
 I(0x4f4,r->suspension.mean_length);I(0x4f8,r->suspension.mean_ground);
 for(int j=0;j<4;j++)F(0x590+0x70*j,r->lean.goal[j]);
'''+export[at:]
    marker=' if(stage==2) {'
    capture='''
 static FILE *file;
 unsigned char before[0xcc8];
 int selected=stage==2 && (r.frames%47==0 || r.frames>=2658);
 if(selected){
  if(!file)file=fopen(getenv("RALLY_BODY_CAPTURE"),"wb");
  if(!file)abort();
  float tables[200];memcpy(tables,ease,sizeof ease);suspension_easing_tail(&r.track,rate,tables+100);
  fwrite(&r.frames,4,1,file);fwrite(&step,4,1,file);fwrite(&frame->elapsed,4,1,file);
  for(int i=0;i<4;i++){int kind=r.track.surface[r.contact[i].kind].roughness;fwrite(&kind,4,1,file);}
  fwrite(tables,sizeof tables,1,file);export_record(&r,before);
  for(int i=0;i<4;i++){
   memcpy(before+0x574+0x70*i,r.wall.vertical_speed+i,4);
   memcpy(before+0x7d8+0x70*i,frame->previous_contact+i,4);
  }
  memcpy(before+0x4c4,&r.road_heading,4);
  fwrite(before,sizeof before,1,file);
 }
'''
    if clock_source is not None:
        capture=capture.replace('(r.frames%47==0 || r.frames>=2658)',
            '(r.frames >= capture_begin && r.frames < capture_end)')
        capture=capture.replace(' static FILE *file;', ''' static FILE *file;
 static unsigned capture_begin, capture_end;
 if(!capture_end){
   capture_begin=(unsigned)atoi(getenv("RALLY_BODY_BEGIN"));
   capture_end=(unsigned)atoi(getenv("RALLY_BODY_END"));
 }''')
    assert src.count(marker)==1
    src=src.replace(marker,capture+marker)
    marker=' if(stage==3 || stage==4) {'
    src=src.replace(marker,' if(selected){export_record(&r,before);fwrite(before,sizeof before,1,file);}\n'+marker)
    at=src.index('int rally_drive_stage_sampled(')
    path=tmp/'driver.c';path.write_text(src[:at]+export+'\n'+src[at:])
    sources={'screamerrally/sr_sim_drive':path}
    if clock_source is not None:
        sources['main']=clock_source
    return link_probes(build,tmp,sources)


def collect(args,tmp):
    binary=probe(args.build.resolve(),tmp)
    env=dict(os.environ,OS_ONETHREAD='1',SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
             OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_CAR='4',OS_COND='0',OS_DIFF='0',
             OS_RALLY_RUN=str(args.frames),RALLY_BODY_CAPTURE=str(tmp/'calls.bin'))
    run=subprocess.run([binary,'-game','3','-home',tmp,'-data',args.data.resolve(),'-colors','65k','-res','high',
                        f'build/dec/MAP{args.track}',str(args.track),'--shot',tmp/'frame.ppm','10','850','0'],
                       env=env,capture_output=True,text=True,timeout=120)
    assert run.returncode==0 and f'frames={args.frames} ' in run.stdout,run.stderr[-600:]
    return (tmp/'calls.bin').read_bytes()


def compare(name,data):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    catalog=SimpleNamespace(functions=indexed(name))
    fields={};base=indexed('rally')
    for pc in [0x19b68,0x19ed4,0x3e64c,0x1a394,0x1b6c0]:
        mapped=match(catalog,base,pc,fields)
        if pc==0x19b68:entry=mapped
    dos=Original(image);dos.CAR=0x280000
    # Absolute offsets in the original record, only for outputs of this stage.
    ints={0x4d8,0x4dc,0x4e0,0x4f4,0x4f8,0x58}
    floats={0x34,0x44,0x4d4,0x4e4,0x4e8,0x4ec,0x500,0x508,0x50c,0x510,0x1f0,0xc18,0xc20}
    floats.update(range(0x514,0x574,4))
    for j in range(4):
        w=0x574+0x70*j
        ints.update(w+i for i in (4,0x2c,0x30,0x34,0x48))
        floats.update(w+i for i in (0,0x14,0x1c))
    worst={};misses={};branches={'wall':0,'contact':0,'exception':0,'overflow_motion':0}
    for frame,step,elapsed,*tail in RECORD.iter_unpack(data):
        roughness=tail[:4];tables,before,after=tail[4:]
        dos.u.mem_write(dos.CAR,before)
        for j,level in enumerate(roughness):
            material=struct.unpack_from('<i',before,0x5d0+0x70*j)[0]
            dos.i(fields[0x11e524]+36*material,level)
        dos.i(fields[0x12584c],0x260000);dos.u.mem_write(0x260000,tables)
        dos.f(fields[0x135d10],step);dos.f(fields[0x135d14],elapsed)
        dos.i(fields[0x1207f0],-1)
        dos.run(entry)
        result=bytes(dos.u.mem_read(dos.CAR,CAR_SIZE))
        branches['wall']+=struct.unpack_from('<i',before,0x150)[0]!=0
        branches['contact']+=bool(before[0x4c]&8)
        branches['exception']+=any(struct.unpack_from('<i',after,0x5a4+j*0x70)[0]==-2147483648 for j in range(4))
        branches['overflow_motion']+=struct.unpack_from('<f',after,0x500)[0]>100000
        for off in ints|floats:
            fmt='<i' if off in ints else '<f'
            actual=struct.unpack_from(fmt,after,off)[0];expected=struct.unpack_from(fmt,result,off)[0]
            if actual==expected or (math.isnan(actual) and math.isnan(expected)):continue
            diff=abs(actual-expected)
            key=hex(off)
            if diff>worst.get(key,0):worst[key]=diff
            if (off in ints or not math.isclose(actual,expected,rel_tol=1e-6,abs_tol=.001)):
                if key not in misses:misses[key]=[frame,actual,expected]
    return dict(samples=len(data)//RECORD.size,branches=branches,first_differences=misses,maximum_errors=worst)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','data','output'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--frames',default=2698,type=int)
    p.add_argument('--track',type=int,choices=range(1,8),default=2)
    p.add_argument('--startl-only',action='store_true')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        raw=collect(args,Path(temp))
    names=['rally'] if args.startl_only else [n for n in profiles if n!='s2']
    results={name:compare(name,raw) for name in names}
    args.output.write_text(json.dumps(results,indent=2)+'\n')
    for name,result in results.items():print(name,result['branches'],result['first_differences'],flush=True)
    assert not any(r['first_differences'] for r in results.values())


if __name__=='__main__':
    main()
