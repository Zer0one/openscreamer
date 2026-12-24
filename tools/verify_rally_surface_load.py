"""Replay the steering grip supplied to the wheels during real six-car races."""
import argparse
import ctypes as C
import hashlib
import json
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


def collect(build, data, tmp):
    source_copy(tmp)
    src = Path('port/src/screamerrally/sr_sim_drive.c').read_text()
    marker = 'const int order[4]={2,0,3,1};'
    assert src.count(marker) == 1
    probe = tmp/'screamerrally/sr_sim_drive.c'
    probe.write_text(src.replace(marker, '''
 if (r.frames%19==0) {
  static FILE *log;
  if(!log)log=fopen(getenv("RALLY_TYRE_TRACE"),"wb");
  float row[18]={(float)r.ai_driver,r.tuning.spring_average,b->slip,r.steering.requested,
                 r.tuning.spec.max_steer,r.suspension.grounded,b->speed,r.tuning.spec.top_speed,
                 r.tuning.spec.alignment,lateral};
  for(int j=0;j<4;j++){
   const rally_surface *s=&r.track.surface[r.contact[j].kind];
   row[10+j]=s->grip[r.tuning.tyre];row[14+j]=(float)s->roughness;
  }
  if(!log || fwrite(row,sizeof row,1,log)!=1)abort();
 }
 '''+marker))
    binary = link_probe(build,tmp,'screamerrally/sr_sim_drive',probe)
    samples = []
    for track in range(1,8):
        trace = tmp/'sample.bin'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
                   OS_RALLY_ENTRANTS='6', OS_RALLY_RUN='1200', OS_RALLY_RACE='1', RALLY_TYRE_TRACE=str(trace))
        run = subprocess.run([binary,'-game','3','-data',data,'-home',tmp,'-colors','65k',
                              '-res','high',f'build/dec/MAP{track}',str(track),'--shot',tmp/'screen.ppm','10','850','0'],
                             env=env,text=True,capture_output=True,timeout=120)
        assert run.returncode==0 and 'frames=1200' in run.stdout,run.stderr[-600:]
        samples.extend(struct.iter_unpack('<18f',trace.read_bytes()))
    return samples


def compare(name,samples):
    raw=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(raw).hexdigest()==profiles[name]['image_sha256']
    dos=Original(raw)
    dos.CAR=0x280000
    fields={}
    pc=match(SimpleNamespace(functions=indexed(name)),indexed('rally'),0x19630,fields)
    active=[0,0]
    maximum=0
    for row in samples:
        ai=int(row[0])
        dos.i(dos.CAR+0xb4,0 if ai else 0x300000)
        for offset,value in zip((0x2c,0x4d4,0x660,0x6c,0x510,0x500,0x5c,0x98),row[1:9],strict=True):
            dos.f(dos.CAR+offset,value)
        for j in range(4):
            dos.i(dos.CAR+0x5d0+0x70*j,j)
            dos.f(fields[0x11e518]+0x24*j,row[10+j])
            dos.i(fields[0x11e524]+0x24*j,int(row[14+j]))
        dos.run(pc,pc+0x19866-0x19630)
        expected=dos.getf(dos.CAR+0xc0)
        error=abs(expected-row[9])
        maximum=max(maximum,error)
        assert error<1.e-6,(name,ai,expected,row)
        active[ai]+=int(expected!=0)
    assert all(active)
    return dict(samples=len(samples),active_player=active[0],active_opponents=active[1],maximum_absolute_error=maximum)


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('build','data','output'):
        parser.add_argument('--'+arg,type=Path,required=True)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        samples=collect(args.build.resolve(),args.data.resolve(),Path(folder))
    rows={n:compare(n,samples) for n in profiles if n!='s2'}
    args.output.write_text(json.dumps(rows,indent=2)+'\n')
    print(rows)
