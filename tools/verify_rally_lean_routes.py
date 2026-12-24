"""Verify the load-transfer routine on race inputs and its visible effect on body meshes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from types import SimpleNamespace
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_ESI

from rally_f0_page_routes import profiles
from rally_f0_replays import indexed, match
from verify_rally_car import Original
from verify_rally_spring_reach import link_probe, source_copy


def collect_probe(build,tmp):
    source_copy(tmp)
    src=Path('port/src/screamerrally/sr_sim_drive.c').read_text()
    marker=next(line for line in src.splitlines() if 'if(!rally_lean_step(&r.lean' in line)
    capture='''
 if(r.frames%13==0) {
  const float params[]={b->speed,r.previous_speed,b->slip,step,r.collision_time,
                        (float)b->width,(float)b->length,(float)r.contact_hit,(float)r.wall.touching};
  static FILE *trace;
  if(!trace)trace=fopen(getenv("RALLY_LEAN_TRACE"),"wb");
  if(!trace || fwrite(params,sizeof params,1,trace)!=1 || fwrite(&before,sizeof before,1,trace)!=1 ||
     fwrite(&r.lean,sizeof r.lean,1,trace)!=1 || fwrite(ease,sizeof ease,1,trace)!=1)abort();
  for(int i=0;i<4;i++){
   float wheel[]={r.suspension.wheel[i].rest,r.suspension.wheel[i].travel};
   if(fwrite(wheel,sizeof wheel,1,trace)!=1)abort();
  }
  unsigned angles[]={rally_model_angle_index(r.lean.pitch),rally_model_angle_index(r.lean.roll)};
  if(fwrite(angles,sizeof angles,1,trace)!=1)abort();
 }
'''
    probe=tmp/'screamerrally/sr_sim_drive.c'
    probe.write_text(src.replace(marker,'rally_lean before=r.lean;\n'+marker+capture))
    return link_probe(build,tmp,'screamerrally/sr_sim_drive',probe)


def render_probe(build,tmp):
    src=Path('port/src/main.c').read_text()
    # Change only the two body angles handed to the block matrix.
    # Physics, camera, wheel transforms, drop, shadow and animation advance normally.
    for angle in ('body_pitch','body_roll'):
        site=f'rally_turn_index(object->pose->{angle});'
        assert src.count(site)==1
        src=src.replace(site,f'getenv("RALLY_NEUTRAL_BODY")?0:{site}')
    probe=tmp/'main.c'
    probe.write_text(src)
    return link_probe(build,tmp,'main',probe)


def compare(name,records):
    blob=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest()==profiles[name]['image_sha256']
    dos=Original(blob)
    base=dos.CAR=0x280000
    fields={}
    candidate=SimpleNamespace(functions=indexed(name))
    baseline=indexed('rally')
    pc=match(candidate,baseline,0x1a394,fields)
    match(candidate,baseline,0x3e64c,fields)
    dos.i(fields[0x12584c],0x260000)
    worst=0.
    outputs=[0x590+0x70*j for j in range(4)]+[0xc18,0xc20]
    flags={'accelerating':0,'cornering':0,'wall':0,'pair':0}
    publish=match(candidate,baseline,0x157c4,{})
    blocks,world,pose=0x270000,0x276000,0x277000
    dos.i(base+0x990,world)
    for idx,off in enumerate((0x208,0x200,0x1f8,0xbf4)):
        dos.i(base+off,idx)
    for row in struct.iter_unpack('<129f2I',records):
        speed,previous,slip,step,clock,width,length,pair,wall=row[:9]
        for addr,val in [(0x500,speed),(0x75c,previous),(0x4d4,slip),(0x30,clock)]:
            dos.f(base+addr,val)
        dos.i(base+0x4c8,int(width));dos.i(base+0x4d0,int(length))
        dos.i(base+0x150,int(wall));dos.i(base+0x4c,8*int(pair))
        dos.f(fields[0x135d10],step)
        for off,v in zip(outputs,row[9:15],strict=True):
            dos.f(base+off,v)
        dos.u.mem_write(0x260000,struct.pack('<100f',*row[21:121]))
        for w in range(4):
            dos.f(base+0x58c+0x70*w,row[121+2*w])
            dos.f(base+0x594+0x70*w,row[122+2*w])
        dos.run(pc)
        for off,value in zip(outputs,row[15:21],strict=True):
            error=abs(value-dos.getf(base+off));worst=max(error,worst)
            assert error<.0001,(name,hex(off),value,dos.getf(base+off))
        dos.i(dos.STACK+0x28,pose)
        for reg,val in [(UC_X86_REG_EBX,base),(UC_X86_REG_ECX,blocks),(UC_X86_REG_ESI,pose)]:
            dos.u.reg_write(reg,val)
        # Enter before both x87 scale constants are pushed and stop after the fourth block.
        dos.run(publish+(0x15aca-0x157c4),publish+(0x15bff-0x157c4))
        for idx in range(4):
            assert tuple(dos.geti(blocks+32*idx+off) for off in (8,16))==row[-2:]
        flags['accelerating']+=int(speed>previous and not wall and not pair)
        flags['cornering']+=int(abs(slip)>.05 and not wall and not pair)
        flags['wall']+=int(wall);flags['pair']+=int(pair)
    assert all(flags.values()),flags
    return dict(calls=len(records)//524,events=flags,maximum_absolute_error=worst)


def race(binary,home,data,options,frames,neutral_body=False):
    shot=home/'race.ppm'
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_RACE='1',
             OS_CAR='3',OS_COND='0',OS_RALLY_ENTRANTS='6',OS_RALLY_RUN=str(frames),OS_RALLY_STATE=str(home/'state'),
             OS_RALLY_SHOT_CAMERA='0.5,550,1650',RALLY_LEAN_TRACE=str(home/'lean.bin'))
    if neutral_body:env['RALLY_NEUTRAL_BODY']='1'
    run=subprocess.run([binary,'-game','3','-data',data,'-home',home,*options,'build/dec/MAP7','7','--shot',shot,'10','850','0'],
                       env=env,capture_output=True,text=True,timeout=150)
    assert run.returncode==0 and f'frames={frames}' in run.stdout,run.stderr[-600:]
    return shot.read_bytes(),hashlib.sha256((home/'state').read_bytes()).hexdigest()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','binary','data','output'):
        p.add_argument('--'+key,required=True,type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as t:
        root=Path(t)
        home=root/'home';home.mkdir()
        probe=root/'physics';probe.mkdir()
        source=collect_probe(args.build.resolve(),probe)
        race(source,home,args.data.resolve(),['-res','high','-colors','65k'],1200)
        records=(home/'lean.bin').read_bytes()
        parsed={n:compare(n,records) for n in profiles if n!='s2'}
        alt=root/'render';alt.mkdir();disabled=render_probe(args.build.resolve(),alt)
        rendered={}
        for res,depth,backend in [('low','256','metal'),('high','256','metal'),('low','65k','metal'),
                                  ('high','65k','metal'),('high','3dfx','metal'),('high','3dfx','opengl')]:
            opts=['-res',res,'-backend',backend,'-renderer' if depth=='3dfx' else '-colors',depth]
            normal,state=race(args.binary.resolve(),home,args.data.resolve(),opts,450)
            control,control_state=race(disabled,home,args.data.resolve(),opts,450)
            assert normal==control and state==control_state
            neutral,altered=race(disabled,home,args.data.resolve(),opts,450,neutral_body=True)
            assert state==altered
            header,dimensions,limit,pixels=normal.split(b'\n',3)
            hdr,dims,maximum,flat=neutral.split(b'\n',3)
            assert (header,dimensions,limit)==(hdr,dims,maximum)
            assert header==b'P6' and limit==b'255' and len(flat)==len(pixels)
            changed=sum(flat[i:i+3]!=pixels[i:i+3] for i in range(0,len(flat),3))
            assert changed,(res,depth,backend)
            rendered['-'.join((res,depth,backend))]=dict(changed_pixels=changed,dimensions=dimensions.decode(),
                state_sha256=state,normal_sha256=hashlib.sha256(normal).hexdigest(),neutral_sha256=hashlib.sha256(neutral).hexdigest())
        result=dict(original=parsed,rendered=rendered,binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest())
        args.output.write_text(json.dumps(result,indent=2)+'\n')
        print(parsed,rendered)


if __name__=='__main__':
    main()
