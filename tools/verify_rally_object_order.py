"""Compare the ordered objects submitted by a ranked replay with a DOSBox-X scene capture."""
import argparse
from collections import Counter
import hashlib
import zlib
import json
import math
import os
from pathlib import Path
import subprocess
import struct
import tempfile

from verify_rally_fog_sequence import MENU, fixtures, replay_media
from verify_rally_spring_reach import link_probe


def instrument(build, work, coverage=False):
    source = Path('port/src/main.c').read_text()
    marker = '        draw_object(so,id,0,cam);'
    assert source.count(marker) == 1
    source = source.replace(marker, '''
        static FILE *audit;
        if (!audit) audit=fopen(getenv("RALLY_SCENE_TRACE"),"w");
        if (!audit) abort();
        if (i==0) fprintf(audit,"view %d %d %d %d\\n",(int)cam->x,(int)cam->z,(int)cam->y,count);
        scene_object audited_shadow;
        const scene_object *actual=so;
        if (so->shadow_owner && place_scene_shadow(&audited_shadow,so,cam)) actual=&audited_shadow;
        fprintf(audit,"%d %d %d %d %d %d %d\\n",entries[i].weight,dynamic?-1:so->v,
                (int)actual->x,(int)actual->z,(int)actual->y,so->m->rally_scene_bias,so->m->rally_scene_radius);
''' + marker)
    marker = 'static void render_scene(const camera *cam, const sky *s)\n{'
    assert source.count(marker)==1
    source = source.replace(marker, marker + """
    const char *target=getenv("RALLY_REFERENCE_EYE");
    static int near_views;
    const char *selected=getenv("RALLY_CAPTURE_VIEW");
    int v[6];
    if (target && sscanf(target,"%d,%d,%d,%d,%d,%d",v,v+1,v+2,v+3,v+4,v+5)==6 &&
        fabs(cam->x-v[0])+fabs(cam->z-v[1])+fabs(cam->y-v[2])<180 && (!selected || near_views++==atoi(selected))) {
        audit_camera=*cam; audit_camera.x=v[0];audit_camera.z=v[1];audit_camera.y=v[2];
        audit_camera.pitch=v[3]*((float)M_PI/1024);audit_camera.yaw=(v[4]-512)*((float)M_PI/1024);
        audit_camera.roll=-v[5]*((float)M_PI/1024);cam=&audit_camera;
    }
""")
    source=source.replace('static void rally_draw_world(const camera *cam)','static camera audit_camera;\nstatic void rally_draw_world(const camera *cam)',1)
    marker='            rally_block_view_axes(q_m[bi],dos_matrix,local_eye,so,blk,role,&actor_axes,&view_axes,relative);'
    assert source.count(marker)==1
    source=source.replace(marker,marker+"""
            if(fixed_scenery && getenv("RALLY_BLOCK_TRACE")){
                static FILE *blocks;
                if(!blocks)blocks=fopen(getenv("RALLY_BLOCK_TRACE"),"w");
                if(!blocks)abort();
                fprintf(blocks,"%d %d %d %d %d %d %d %d %d %d %d",
                        (int)cam->x,(int)cam->z,(int)cam->y,rally_turn_index(cam->pitch),
                        rally_turn_index(cam->yaw+(float)M_PI*.5f),rally_turn_index(-cam->roll),
                        so->v,(int)so->x,(int)so->z,(int)so->y,bi);
                for(int k=0;k<12;k++)fprintf(blocks," %d",dos_matrix[k]);
                fprintf(blocks," %d %d %d\\n",local_eye[0],local_eye[1],local_eye[2]);
            }""")
    if coverage:
        marker='static camera audit_camera;'
        source=source.replace(marker, marker+'\nstatic void audit_puffs(const char *file);')
        marker='    for (int id = 0; id < g_scene->count + g_ncar; id++) {'
        assert source.count(marker)==1
        source=source.replace(marker, '    if(cam==&audit_camera && getenv("RALLY_PUFF_FILE"))audit_puffs(getenv("RALLY_PUFF_FILE"));\n'+marker)
        source+="""
static void audit_puffs(const char *path)
{
    FILE *file=fopen(path,"r");
    if(!file)abort();
    for(int i=0;i<RALLY_ENTRANTS*RALLY_SMOKE_PER_CAR;i++)rally_smoke_objects[i]->m=NULL;
    int driver,slot,x,y,z,phase;
    while(fscanf(file,"%d%d%d%d%d%d",&driver,&slot,&x,&y,&z,&phase)==6){
        if((unsigned)driver>=RALLY_ENTRANTS || (unsigned)slot>=RALLY_SMOKE_PER_CAR)abort();
        scene_object *puff=rally_smoke_objects[driver*RALLY_SMOKE_PER_CAR+slot];
        puff->m=rally_smoke_mesh+(slot>=8);
        puff->x=x;puff->z=y;puff->y=z;puff->phase=phase;
    }
    if(!feof(file))abort();
    fclose(file);
    const char *body_path=getenv("RALLY_BODY_FILE");
    if(!body_path)return;
    file=fopen(body_path,"r");
    if(!file)abort();
    for(int i=0;i<6;i++){
        int radius,ground;
        if(fscanf(file,"%d%d%d%d%d",&radius,&x,&y,&z,&ground)!=5)abort();
        scene_object *body=&g_car[i], *shadow=rally_shadow[i];
        if(!shadow || body->m->rally_scene_radius!=radius ||
           fabs(body->x-x)+fabs(body->y-z)>800)abort();
        body->x=shadow->x=x;
        body->y=shadow->y=z;
        body->z=y;
        shadow->z=ground+6;
    }
    fclose(file);
}
"""
        anchor='    for (int i = 0; i < count; ++i) {\n        int id = entries[i].id;'
        assert source.count(anchor)==1
        source=source.replace(anchor,r'''    static int captured;
    static os_pixel prior[640*480];
    static unsigned char under[640*480];
    unsigned pairs[4][4]={{0}};
    int layer_capture=cam==&audit_camera && !captured && !g_mirror_pass && getenv("RALLY_OWNER_FILE");
    int separate=layer_capture && getenv("RALLY_SPLIT_DRAWS");
    if(layer_capture && (FB_W!=640 || FB_H!=480))abort();
    if(separate){raster_flush();memcpy(prior,fb,sizeof prior);}
'''+anchor)
        anchor='        draw_object(so,id,0,cam);\n    }\n    g_ground_now = 0;'
        assert source.count(anchor)==1
        source=source.replace(anchor,r'''        draw_object(so,id,0,cam);
        if(separate){
            unsigned kind=!dynamic?0:so->shadow_owner?1:so->pose?2:3;
            raster_flush();
            for(size_t j=0;j<640*480;j++)if(prior[j]!=fb[j]){
                pairs[under[j]][kind]++;
                under[j]=(unsigned char)kind;
                prior[j]=fb[j];
            }
        }
    }
    if(layer_capture){
        raster_flush();
        FILE *file=fopen(getenv("RALLY_OWNER_FILE"),"wb");
        if(!file || fwrite(fb,sizeof *fb,640*480,file)!=640*480)abort();
        if(separate){
            if(fwrite(under,1,sizeof under,file)!=sizeof under)abort();
            if(fwrite(pairs,1,sizeof pairs,file)!=sizeof pairs)abort();
        }
        fclose(file);captured=1;
    }
    g_ground_now = 0;''')
    path = work/'main.c'
    path.write_text(source)
    return link_probe(build.resolve(),work,'main',path)


def snapshots(trace):
    frames = []
    for line in trace.read_text().splitlines():
        if line.startswith('view '):
            x,y,z,count = map(int,line.split()[1:])
            rows = []
            frames.append(([x,y,z],count,rows))
        else:
            rows.append(list(map(int,line.split())))
    assert all(len(rows)==count for _,count,rows in frames)
    return frames


def compare(args):
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        app = instrument(args.build,root,args.coverage or args.original_smoke)
        records=max(96,max(json.loads((args.reference/ed/"result.json").read_text())["records"] for ed in args.edition))
        choice,files = fixtures(root,args.choice,args.recording,(0,),records)
        media = replay_media(root,args.data,choice,files)
        report = {}
        for profile in args.edition:
            ref = json.loads((args.reference/profile/'order.json').read_text())
            expected = [[o['key']>>16,-1 if o['dynamic'] else o['model'],*o['world'],o['bias'],o['radius']]
                        for o in ref['objects']]
            for backend in (('metal','opengl') if profile=='STRT3FX' else ('metal',)):
                run = root/(profile+'-'+backend)
                run.mkdir()
                trace = run/'objects'
                cmd = [app,'-game','3','-home',run,'-data',media,'-backend',backend,
                       '-res','low' if profile.endswith('L') else 'high']
                cmd += ['-renderer','3dfx'] if profile=='STRT3FX' else ['-colors','65k' if '65' in profile else '256']
                env = dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_NOINTRO='1',
                           OS_ONETHREAD='1',RALLY_SCENE_TRACE=str(trace))
                subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'XQ'),check=True,capture_output=True,timeout=90)
                def play(extra):
                    proc=subprocess.run(cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'RRRREQ',OS_RALLY_RACE_KEYS='..4',
                                        OS_RALLY_RACE_CAPTURE=str(run/'race.ppm'),OS_RALLY_FRAMES=str(records-2),**extra),
                                        capture_output=True,timeout=90)
                    assert proc.returncode==0,(proc.stderr[-1800:],proc.stdout[-1200:])
                    return snapshots(trace)
                if args.blocks:env['RALLY_BLOCK_TRACE']=str(run/'blocks')
                frames=play({})
                release_frame=None
                if args.binary:
                    home=run/'release'
                    home.mkdir()
                    release_cmd=list(cmd)
                    release_cmd[0]=args.binary.resolve()
                    release_cmd[release_cmd.index('-home')+1]=home
                    shot=home/'race.ppm'
                    subprocess.run(release_cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'XQ'),
                                   check=True,capture_output=True,timeout=90)
                    subprocess.run(release_cmd,env=dict(env,OS_RALLY_MENU_SCRIPT=MENU+'RRRREQ',
                                   OS_RALLY_RACE_KEYS='..4',OS_RALLY_RACE_CAPTURE=str(shot),OS_RALLY_FRAMES=str(records-2)),
                                   check=True,capture_output=True,timeout=90)
                    assert shot.read_bytes()==(run/'race.ppm').read_bytes()
                    release_frame=hashlib.sha256(shot.read_bytes()).hexdigest()
                eye=ref['eye']
                closest=min(frames,key=lambda f:sum(abs(a-b) for a,b in zip(f[0],eye)))
                compared=expected
                if args.align_camera:
                    a=ref['axes']
                    angles=[math.atan2(-a[5],math.hypot(a[2],a[8])),math.atan2(-a[2],a[8]),math.atan2(a[3],a[4])]
                    turns=[round(v*1024/math.pi) for v in angles]
                    aligned={'RALLY_REFERENCE_EYE':','.join(map(str,eye+turns))}
                    if args.coverage or args.original_smoke:
                        # During the countdown several frames share the same eye. Match the
                        # six bodies first, without using the output pixels or particle list.
                        near=[f for f in frames if sum(abs(v-w) for v,w in zip(f[0],eye))<180]
                        assert near,(profile,eye,closest[0])
                        bodies=[r for r in expected if r[1]<0 and r[-1]>500]
                        def pose_error(frame):
                            rows=frame[2]
                            return sum(min((math.dist(r[2:5],n[2:5]) for n in rows
                                           if n[1]<0 and n[-1]==r[-1]),default=1e6) for r in bodies)
                        selected=min(range(len(near)),key=lambda i:pose_error(near[i]))
                        frame_index=next(i for i,f in enumerate(frames) if f is near[selected])
                        aligned['RALLY_CAPTURE_VIEW']=str(selected)
                    if args.original_smoke:
                        particles=[o for o in ref['objects'] if 'smoke_slot' in o]
                        assert particles
                        puff_file=run/'puffs'
                        puff_file.write_text(''.join(' '.join(map(str,(*o['smoke_slot'],*o['world'],o['phase'])))+'\n' for o in particles))
                        aligned['RALLY_PUFF_FILE']=str(puff_file)
                    if args.original_cars:
                        assert args.original_smoke
                        shadow_radius=struct.unpack_from('<i',(args.meshes/'ASHADOW.3DX').read_bytes())[0]
                        dynamic=[o for o in ref['objects'] if o['dynamic'] and 'smoke_slot' not in o]
                        shadows=[o for o in dynamic if o['radius']==shadow_radius]
                        cars=sorted((o for o in dynamic if o['radius']!=shadow_radius),key=lambda o:o['model'])
                        assert len(cars)==len(shadows)==6 and len({o['model'] for o in cars})==6
                        poses=[]
                        for o in cars:
                            shadow,=[v for v in shadows if math.dist(o['world'],v['world'])<40]
                            poses.append([o['radius'],*o['world'],shadow['world'][1]])
                        body_file=run/'bodies'
                        body_file.write_text(''.join(' '.join(map(str,row))+'\n' for row in poses))
                        aligned['RALLY_BODY_FILE']=str(body_file)
                    frames=play(aligned)
                    if args.coverage:
                        assert profile=='STRT3FX'
                        frame=run/'packet'
                        play(dict(aligned,RALLY_OWNER_FILE=str(frame)))
                        batch=frame.read_bytes()
                        play(dict(aligned,RALLY_OWNER_FILE=str(frame),RALLY_SPLIT_DRAWS='1'))
                        split=frame.read_bytes()
                        assert split[:len(batch)]==batch,(backend,'readback perturbed the framebuffer')
                        # Real packed-pixel changes only. Class zero also includes the background.
                        masks=split[len(batch):len(batch)+640*480]
                        pairs=struct.unpack('<16I',split[len(batch)+len(masks):])
                        path=args.reference/profile
                        image=json.loads((path/'coverage.json').read_text())
                        meshes=args.meshes
                        def radius(name):
                            return struct.unpack_from('<i',(meshes/(name+'.3DX')).read_bytes())[0]
                        shadow=radius('ASHADOW')
                        effects={radius(n) for n in ('ASMOKE','A2SMOKE','AZTRI','AZ1TRI')}
                        assert shadow not in effects
                        def category(radius):
                            return 1 if radius==shadow else 3 if radius in effects else 2
                        types=[0]+[category(o['radius']) if o['dynamic'] else 0 for o in ref['objects']]
                        assert types.count(1)==types.count(2)==6
                        original_dynamic=[r for r in expected if r[1]<0]
                        assert frames[frame_index][0]==eye,(frame_index,frames[frame_index][0],eye)
                        captured_rows=frames[frame_index][2]
                        native_dynamic=[r for r in captured_rows if r[1]<0]
                        distances={}
                        for kind in (1,2,3):
                            original=[r for r in original_dynamic if category(r[-1])==kind]
                            native=[r for r in native_dynamic if category(r[-1])==kind]
                            nearest=[min((math.dist(r[2:5],n[2:5]) for n in native if n[-1]==r[-1]),default=None) for r in original]
                            distances[kind]=dict(dos=len(original),native=len(native),nearest_dos_to_native=nearest)

                        dos=zlib.decompress((path/'owner-masks.zlib').read_bytes())[640*480:]
                        classes=bytes(types[v] for v in dos)
                        assert len(classes)==len(masks)==640*480
                        original_pairs=Counter()
                        for under,over,pixels in image['overlaps']:
                            original_pairs[types[under],types[over]]+=pixels
                        seen=Counter(zip(classes,masks))
                        coverage=dict(original_car_positions=args.original_cars,replay_presentation=frame_index,original_smoke=args.original_smoke,actor_distances=distances,frame=hashlib.sha256(batch).hexdigest(),
                                      class_counts=[[seen[i,j] for j in range(4)] for i in range(4)],
                                      dos_writes=[[original_pairs[i,j] for j in range(4)] for i in range(4)],
                                      port_writes=[list(pairs[i:i+4]) for i in range(0,16,4)])
                        if args.original_cars:
                            coverage['original_order_matches']=sum(x==y for x,y in zip(captured_rows,expected))
                            coverage['order_differences']=[(i,x,y) for i,(x,y) in enumerate(zip(captured_rows,expected)) if x!=y]
                            coverage['unmatched_dos']=list((Counter(map(tuple,expected))-Counter(map(tuple,captured_rows))).elements())
                            coverage['unmatched_native']=list((Counter(map(tuple,captured_rows))-Counter(map(tuple,expected))).elements())
                        if args.original_smoke:
                            assert sorted(tuple(r[2:]) for r in original_dynamic if category(r[-1])==3)==sorted(tuple(r[2:]) for r in native_dynamic if category(r[-1])==3)
                        assert pairs[1*4+2]>0 and original_pairs[1,2]>0,(backend,'missing shadow under car',coverage)

                    compared=[r for r in expected if r[1]>=0]
                matches=[rows for pos,count,rows in frames if pos==eye]
                assert matches,(profile,eye,closest[0])
                if args.align_camera:
                    candidates=[[r for r in rows if r[1]>=0] for rows in matches]
                else:
                    # Several presentations can have a stationary eye while other cars move.
                    # Synchronize by unordered dynamic positions, independently of sort keys.
                    def roster(rows):
                        return sorted(tuple(r[2:5]) for r in rows if r[1]<0)
                    original_roster=roster(expected)
                    candidates=[rows for rows in matches if roster(rows)==original_roster]
                assert candidates,(profile,'no matching actor positions',len(matches))
                observed=candidates[0]
                name=profile+'-'+backend
                report[name]=dict(objects=len(observed),expected=len(compared),matched_presentations=len(candidates),
                                  exact_order=all(rows==compared for rows in candidates),
                                  original_eye=eye,nearest_free_running_eye=closest[0],aligned_scenery=args.align_camera,
                                  missing=[r for r in compared if r not in observed],extra=[r for r in observed if r not in compared])
                if args.blocks:
                    blocks=json.loads((args.reference/profile/'scenery-blocks.json').read_text())
                    got={tuple(map(int,l.split())) for l in (run/'blocks').read_text().splitlines()}
                    matched=0
                    omitted=[]
                    for row in blocks:
                        a=row['actor']
                        snap=(*row['eye'][3:],*(v&2047 for v in row['eye'][:3]),a[0],*a[2:5],row['block'])
                        expected_row=(*snap,*row['matrix'],*row['inverse'][9:])
                        if expected_row in got:matched+=1
                        else:omitted.append(dict(key=snap,expected=expected_row[11:],
                            observed=[v[11:] for v in got if v[:11]==snap][:1]))
                    report[name].update(original_blocks=len(blocks),matched_blocks=matched,omitted_blocks=omitted)
                if args.original_cars:
                    rows=frames[frame_index][2]
                    report[name]['matched_actor_list']=rows==expected
                    report[name]['total_actors']=len(expected)
                if release_frame:report[name]['release_frame']=release_frame
                if args.coverage:report[name]['coverage']=coverage
                if observed!=compared:
                    report[name]['first_different']=next(((i,a,b) for i,(a,b) in enumerate(zip(observed,compared)) if a!=b),None)
                print(name,{k:v for k,v in report[name].items() if k!='omitted_blocks'},flush=True)
        args.output.write_text(json.dumps(report,indent=2)+'\n')
        assert all(r['exact_order'] for r in report.values())
        if args.blocks:assert all(not r['omitted_blocks'] for r in report.values()),args.output
        if args.original_cars:assert all(r['matched_actor_list'] for r in report.values()),args.output


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('build','choice','recording','data','reference','output'):
        p.add_argument('--'+name,required=True,type=Path)
    p.add_argument('--binary',type=Path,help='verify the normal unaligned replay frame against the installed release')
    p.add_argument('--align-camera',action='store_true',help='Use the recorded eye and orientation to compare moving scenery, excluding dynamic actors')
    p.add_argument('--coverage',action='store_true',help='compare moving object coverage with original Voodoo readbacks at the matched eye')
    p.add_argument('--original-cars',action='store_true',help='also match original world positions for all six vehicles and shadow elevations')
    p.add_argument('--original-smoke',action='store_true',help='control smoke position, bank and animation with the captured DOS slots for this frame')
    p.add_argument('--meshes',type=Path,default=Path('build/assessment/series/rally-dec/MAP31'),help='decoded track effect meshes for the captured replay')
    p.add_argument('--blocks',action='store_true',help='Check the actual matrices of submitted scenery against captured DOS blocks')
    p.add_argument('--edition',nargs='+',default=['STARTL','STARTH','START65L','START65H','STRT3FX'])
    compare(p.parse_args())
