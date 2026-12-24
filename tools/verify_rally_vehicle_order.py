"""Check original block keys and the face order reaching the native race and menu rasterizers."""
import argparse
import ctypes
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_spring_reach import link_probe


def original_keys(folder, captured):
    library=folder/'mesh.dylib'
    sdl=subprocess.check_output(['pkg-config','--cflags','sdl2'],text=True).split()
    subprocess.run(['cc','-dynamiclib','-DOS_PORT_IMPL','-Iport/src',*sdl,'port/src/common/mesh.c','-o',library],check=True)
    lib=ctypes.CDLL(str(library))
    count=0
    for sample in json.loads(captured.read_text()):
        weights=[]
        for i,b in enumerate(sample['blocks']):
            center=(ctypes.c_int*3)(*b['center'])
            matrix=(ctypes.c_int*12)(*b['matrix'])
            offset=lib.mesh_rally_block_offset(bytes.fromhex(b['name']))
            weights.append([i,lib.mesh_rally_block_weight(center,matrix,offset)])
        assert sorted(weights,key=lambda item:(item[1],item[0]))==sample['order'],sample
        count+=len(weights)
    return count


def probe(build, root):
    src=Path('port/src/main.c').read_text()
    def insert(marker,new):
        nonlocal src
        assert src.count(marker)==1,marker
        src=src.replace(marker,new)
    end='} tri_job;'
    insert(end,'''    int audit[6];
} tri_job;
static int audit_face[6], audit_batch;
static void audit_raster(const tri_job *job){
    if (!job->audit[0]) return;
    static FILE *audit;
    if(!audit)audit=fopen(getenv("RALLY_ORDER_TRACE"),"ab");
    if(!audit || fwrite(job->audit,sizeof(job->audit),1,audit)!=1)abort();
}
''')
    mark='    int order[MESH_MAX_PARTS], block_count = 0;'
    insert(mark,mark+'\n    if(authored_vehicle) audit_batch++;')
    mark='            int fi = face_order ? face_order[at] : at;'
    insert(mark,mark+'''
            audit_face[0]=audit_batch; audit_face[1]=part->weight; audit_face[2]=bi;
            audit_face[3]=at-begin; audit_face[4]=fi; audit_face[5]=mm->material[fi]/16;
''')
    mark='static void raster_list(const tri_job *j)\n{'
    insert(mark,mark+'''
    tri_job measured=*j;
    if(j->id>=0 && g_obj_painter[j->id].vehicle)memcpy(measured.audit,audit_face,sizeof audit_face);
    else measured.audit[0]=0;
    j=&measured;''')
    mark='const tri_job *j = &g_tri[order[i]];'
    insert(mark,mark+'\n        audit_raster(j);')
    mark='static void raster_job(const tri_job *j, int rows, int counted)      /* rows: bit (y & 7) set = this caller fills row y */\n{'
    insert(mark,mark+'\n    audit_raster(j);')
    path=root/'main.c'
    path.write_text(src)
    return link_probe(build,root,'main',path)


def sequence(trace):
    batches=defaultdict(list)
    for batch,weight,block,slot,face,material in struct.iter_unpack('<6i',trace.read_bytes()):
        batches[batch].append((weight,block,slot))
    assert batches
    for batch,rows in batches.items():
        assert rows==sorted(rows),(batch,[(a,b) for a,b in zip(rows,rows[1:]) if a>b][:3])
    return dict(objects=len(batches),triangles=sum(map(len,batches.values())),
                blocks=sorted({b for r in batches.values() for _,b,_ in r}))


def main(args):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        results={'original_block_keys':original_keys(root,args.original)}
        measured=probe(args.build.resolve(),root)
        for colours,res,backend in (('256','low','metal'),('256','high','metal'),
                                    ('65k','low','metal'),('65k','high','metal'),
                                    ('3dfx','high','metal'),('3dfx','high','opengl')):
            for place in ('race','menu'):
                name='-'.join((place,colours,res,backend))
                work=root/name
                work.mkdir()
                frames=[]
                for tag,app in [('observed',measured),('release',args.binary.resolve())]:
                    home=work/tag
                    home.mkdir()
                    shot=home/'car.ppm'
                    trace=work/'order'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                             OS_ONETHREAD='1',OS_NOINTRO='1',RALLY_ORDER_TRACE=str(trace))
                    flags=['-renderer','3dfx'] if colours=='3dfx' else ['-colors',colours]
                    cmd=[app,'-game','3','-data',args.data.resolve(),'-home',home,'-res',res,'-backend',backend,*flags]
                    if place=='race':
                        env.update(OS_RALLY_RUN='320',OS_RALLY_RACE='1',OS_CAR='2',OS_COND='0')
                        cmd+=['build/dec/MAP3','3','--shot',shot,'10','850','0']
                    else:
                        shots=home/'shots'
                        shots.mkdir()
                        env.update(OS_RALLY_ATTRACT_TRACE='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_MENU_SCRIPT='XERRREEEE'+'DD...Q',OS_RALLY_MENU_SCREENSHOTS=str(shots))
                    proc=subprocess.run(cmd,env=env,capture_output=True,timeout=100)
                    assert proc.returncode==0,(name,proc.stderr[-500:],proc.stdout[-500:])
                    if place=='menu':
                        shots=sorted(shots.glob('*-page12.ppm'))
                        assert shots,(name,proc.stdout[-1500:])
                        shot=shots[-1]
                    frames.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                assert frames[0]==frames[1],name
                results[name]=dict(**sequence(trace),frame_sha256=frames[0])
                print(name,results[name],flush=True)
        args.output.write_text(json.dumps(results,indent=2)+'\n')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('build','binary','data','original','output'):
        p.add_argument('--'+name,required=True,type=Path)
    main(p.parse_args())
