"""Measure pre-table VIS reads in all candidate models on the China circuit."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

from source_tree import SourceTree

def inject(build,tmp,candidates):
    tree=SourceTree(tmp)
    declared='''extern int vis_survey,vis_id,vis_set,vis_unresolved,vis_poses[2];
extern unsigned vis_count[2][2048][5];
int vis_candidate(int v);
'''
    drawing='        draw_object(so,id,0,cam);'
    tree.append(drawing,'''
int vis_survey,vis_id,vis_set,vis_unresolved,vis_poses[2];
unsigned vis_count[2][2048][5];
int vis_candidate(int v){switch(v){'''+''.join(f'case {v}:' for v in candidates)+'''return 1;default:return 0;}}
''')
    tree.enter_function('emit_face','\n    if(vis_survey){vis_count[vis_set][vis_id][4]+=vis_unresolved;return;}')
    mark='    return rally_visibility_decision(rally_vis_table,radius,point)==0;'
    tree.replace(mark,'''    int result=rally_visibility_decision(rally_vis_table,radius,point);
    if(vis_survey){
        unsigned *stat=vis_count[vis_set][vis_id];
        int outside=0;
        for(int i=0;i<4;i++)if((int64_t)point[i][2]-radius < -RALLY_VIS_ORIGIN)outside=1;
        stat[0]++;
        vis_unresolved=result<0;
        if(outside){
            stat[1]++;
            if(result<0){
                stat[2]++;
                printf("UNRESOLVED %d %d %d",vis_set,vis_id,radius);
                for(int i=0;i<4;i++)for(int j=0;j<3;j++)printf(" %d",point[i][j]);
                puts("");
            }
        }
        stat[3]+=result==0;
    }
    return result==0;''')
    mark='int nc = mm->ncorner[fi];'
    tree.replace(mark,mark+' vis_unresolved=0;',every=True)
    mark='        if (!dynamic) {\n            int x = so->cell'
    tree.replace(mark,'        if(vis_survey && (dynamic || !vis_candidate(so->v)))continue;\n'+mark)
    mark='        draw_object(so,id,0,cam);'
    tree.replace(mark,'        vis_id=so->v;\n'+mark)
    mark='        if(shot){write_ppm(shot);'
    tree.replace(mark,'''        if(shot && getenv("RALLY_VIS_SURVEY")){
            camera survey={0};
            void rally_draw_world(const camera *cam);
            g_rally_race_projection=original_projection;
            g_vh=FB_H;g_cy=130*g_s;
            vis_survey=g_rally_paint_world=1;
            for(int i=0;i<route.count;i++){
                for(int mode=0;mode<4;mode++){
                    path_at(&route,(float)i,mode%2?850:250,&survey);
                    survey.yaw+=mode>=2?M_PI:0;
                    survey.pitch=mode%2?-.15f:0;
                    view_setup(&survey);rally_draw_world(&survey);vis_poses[0]++;
                }
            }
            vis_set=1;
            for(int i=0;i<g_scene->count;i++){
                const scene_object *obj=g_scene->obj+i;
                if(!vis_candidate(obj->v))continue;
                for(int heading=0;heading<32;heading++){
                    float a=heading*(M_PI/16);
                    for(int distance=4000;distance<=24000;distance+=2000){
                        for(int h=-1;h<=1;h++){
                            survey.x=obj->x-cosf(a)*distance;survey.y=obj->y-sinf(a)*distance;
                            survey.z=obj->z+h*6000;survey.yaw=a;
                            survey.pitch=atan2f(obj->z-survey.z,distance);
                            view_setup(&survey);rally_draw_world(&survey);vis_poses[1]++;
                        }
                    }
                }
            }
            for(int set=0;set<2;set++){
                printf("POSES %d %d\\n",set,vis_poses[set]);
                for(int v=0;v<2048;v++)if(vis_candidate(v)){
                    unsigned *s=vis_count[set][v];
                    printf("CANDIDATE %d %d %u %u %u %u %u\\n",set,v,s[0],s[1],s[2],s[3],s[4]);
                }
            }
            vis_survey=g_rally_paint_world=0;
        }
'''+mark)
    for name in {tree.function('emit_face')[0]} | {name for place in (
                                                  '    int result=rally_visibility_decision(rally_vis_table,radius,point);',
                                                  'int nc = mm->ncorner[fi]; vis_unresolved=0;',drawing,mark) for name in tree.files(place)}:
        tree.write(name,declared+tree.text[name])
    return tree.link(build)

def run(a,tmp):
    rows=json.loads(a.bounds.read_text())['exceptions']
    assert all(r['file'].startswith(('MAP31/MAP3','MAP32/MAP3')) for r in rows)
    candidates=sorted({r['object'] for r in rows})
    binary=inject(a.build.resolve(),tmp,candidates)
    out={}
    for detail in (0,2):
        env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_DETAIL=str(detail),
                 OS_NOINTRO='1',OS_ONETHREAD='1',OS_RALLY_RUN='1',RALLY_VIS_SURVEY='1')
        cmd=[binary,'-game','3','-data',a.data.resolve(),'-home',tmp,'-res','high','-colors','65k',
             'build/dec/MAP3','3','--shot',tmp/'shot.ppm','10']
        p=subprocess.run(cmd,env=env,capture_output=True,text=True,check=True,timeout=240)
        sets=[{},{}];poses=[0,0];unresolved=[]
        for line in p.stdout.splitlines():
            if line.startswith('CANDIDATE '):
                s,v,*n=map(int,line.split()[1:])
                sets[s][v]=dict(zip(('tested','any_corner_outside','unresolved','discarded','unresolved_at_emitter'),n,strict=True))
            if line.startswith('POSES '):
                s,n=map(int,line.split()[1:]);poses[s]=n
            if line.startswith('UNRESOLVED '):unresolved.append(list(map(int,line.split()[1:])))
        assert all(poses) and all(sets) and all(sum(v['tested'] for v in s.values()) for s in sets),(poses,sets,p.stdout[-1500:])
        out[detail]=dict(poses=poses,road=sets[0],directed=sets[1],unresolved_examples=unresolved)
        print(detail,poses,[sum(v['unresolved'] for v in s.values()) for s in sets],flush=True)
    return out

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('build','data','bounds','output'):p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args()
    with tempfile.TemporaryDirectory() as d:r=run(a,Path(d))
    a.output.parent.mkdir(exist_ok=True,parents=True)
    a.output.write_text(json.dumps(r,indent=2)+'\n')
