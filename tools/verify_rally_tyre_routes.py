"""Compare the four consecutive wheel calls, skid, grip, orientation and published geometry in a real field."""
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
from verify_rally_spring_reach import link_probe, source_copy

SIZE=0xcc8
RECORD=struct.Struct(f'<Iif400s2304s{SIZE}s{SIZE}s')


def collect(args,tmp):
    source_copy(tmp)
    src=Path('port/src/screamerrally/sr_sim_drive.c').read_text()
    bridge=Path('port/tests/rally_reference_bridge.c').read_text()
    export=bridge[bridge.index('void export_record('):bridge.index('void *read_snapshot(')]
    at=src.index('int rally_drive_stage_sampled(')
    src=src[:at]+export+src[at:]
    marker=' if(stage==0) {\n r.previous_speed'
    assert src.count(marker)==1
    src=src.replace(marker,'''
 static FILE *log;
 unsigned char record[0xcc8];
 int selected=stage==0 && (r.frames%47==0 || r.frames>=2658);
 if(selected){
  if(!log)log=fopen(getenv("RALLY_TYRE_CAPTURE"),"wb");
  if(!log)abort();
  unsigned char roads[64*36];export_roads(&r,roads);
  fwrite(&r.frames,4,1,log);fwrite(&r.ai_driver,4,1,log);fwrite(&step,4,1,log);
  fwrite(ease,sizeof ease,1,log);fwrite(roads,sizeof roads,1,log);
  export_record(&r,record);fwrite(record,sizeof record,1,log);
 }
'''+marker)
    marker=' if(stage==1) {'
    src=src.replace(marker,' if(selected){export_record(&r,record);fwrite(record,sizeof record,1,log);}\n'+marker)
    path=tmp/'screamerrally/sr_sim_drive.c';path.write_text(src)
    binary=link_probe(args.build.resolve(),tmp,'screamerrally/sr_sim_drive',path)
    env=dict(os.environ,OS_ONETHREAD='1',SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
             OS_RALLY_RACE='1',OS_RALLY_ENTRANTS='6',OS_CAR='4',OS_COND='0',OS_DIFF='0',
             OS_RALLY_RUN=str(args.frames),RALLY_TYRE_CAPTURE=str(tmp/'capture.bin'))
    run=subprocess.run([binary,'-game','3','-data',args.data.resolve(),'-home',tmp,'-colors','65k','-res','high',
                        f'build/dec/MAP{args.track}',str(args.track),'--shot',tmp/'screen.ppm','10','850','0'],
                       env=env,capture_output=True,text=True,timeout=120)
    assert run.returncode==0 and f'frames={args.frames} ' in run.stdout,run.stderr[-600:]
    return (tmp/'capture.bin').read_bytes()


def compare(name,raw):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    catalog=SimpleNamespace(functions=indexed(name))
    base=indexed('rally');fields={}
    pc=match(catalog,base,0x19630,fields)
    for fn in (0x185a4,0x1a624,0x3e64c):match(catalog,base,fn,fields)
    # Suppress the particle service and stop after the geometry update.
    # The road-service caller then stores the returned map heading (F3.05).
    smoke=match(catalog,base,0x1cd84,{})
    dos=Original(image);dos.CAR=0x280000;dos.u.mem_write(smoke,b'\xc3')
    ints=[0x4d8,0x4e0]+[0x574+j*0x70+off for j in range(4) for off in (0x2c,0x34,0x60)]
    floats=[0xc38,0xc0c,0xc14,0x4e4,0x4e8,0x4ec]+list(range(0x514,0x544,4))
    errors={};worst={};skids=0
    for frame,ai,step,ease,roads,before,after in RECORD.iter_unpack(raw):
        dos.u.mem_write(dos.CAR,before);dos.i(dos.CAR+0xb4,0 if ai else 0x190000)
        dos.u.mem_write(fields[0x11e518]-4,roads);dos.i(fields[0x1207f0],-1)
        dos.i(fields[0x12584c],0x260000);dos.u.mem_write(0x260000,ease);dos.f(fields[0x135d10],step)
        dos.run(pc,pc+0x19b46-0x19630)
        result=bytes(dos.u.mem_read(dos.CAR,SIZE))
        skids+=sum(struct.unpack_from('<i',after,0x5d4+j*0x70)[0]!=0 for j in range(4))
        for off in ints+floats:
            fmt='<i' if off in ints else '<f'
            actual=struct.unpack_from(fmt,after,off)[0];expected=struct.unpack_from(fmt,result,off)[0]
            if actual==expected:continue
            key=hex(off);d=abs(actual-expected);worst[key]=max(worst.get(key,0),d)
            if off in ints or not math.isclose(actual,expected,rel_tol=1.e-6,abs_tol=.002):
                errors.setdefault(key,[frame,actual,expected])
    return dict(samples=len(raw)//RECORD.size,skidding_wheels=skids,first_differences=errors,maximum_errors=worst)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','data','output'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--frames',default=2698,type=int)
    p.add_argument('--track',type=int,choices=range(1,8),default=2)
    p.add_argument('--startl-only',action='store_true')
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as temp:raw=collect(args,Path(temp))
    names=['rally'] if args.startl_only else [n for n in profiles if n!='s2']
    results={name:compare(name,raw) for name in names}
    args.output.write_text(json.dumps(results,indent=2)+'\n')
    for name,r in results.items():print(name,r['samples'],r['skidding_wheels'],r['first_differences'])
    assert not any(r['first_differences'] for r in results.values())
