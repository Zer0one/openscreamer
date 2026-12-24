"""Compare the UVs actually consumed by visible car faces with matching DOS publications."""
import argparse
import json
import os
from pathlib import Path
import tempfile
import subprocess
from types import SimpleNamespace
import shutil

from verify_rally_ranked_glass import run
from verify_rally_spring_reach import link_probe, source_copy


def instrument(build,work):
    source_copy(work)
    src=Path('port/src/main.c').read_text()
    view=Path('port/src/screamerrally/sr_race.h').read_text()
    menu=Path('port/src/screamerrally/sr_menu_scene_host.h').read_text()
    mark='        g_hide=drive_mode'
    assert view.count(mark)==1
    view=view.replace(mark,'        reflection_observer_record=rally_ranked_cursor.index;\n'+mark)
    mark='rally_draw_menu_objects(objects,count,&cam);'
    assert menu.count(mark)==1
    menu=menu.replace(mark,'''if(page==12 && choice->car==2 && objects[0].x==0 && objects[0].y==0 && objects[0].z==0 &&
     getenv("DOS_MENU_YAW") && !reflection_menu_done){
     /* Feed the published input angle into the real geometry and face submission. */
     int saved=objects[0].a[1];
     objects[0].a[1]=atoi(getenv("DOS_MENU_YAW"));
     reflection_menu_done=reflection_menu_active=1;
     rally_draw_menu_objects(objects,count,&cam);
     reflection_menu_active=0;objects[0].a[1]=saved;
  }else '''+mark)
    mark='static int          g_ncar;'
    assert src.count(mark)==1
    src=src.replace(mark,'static int reflection_observer_record,reflection_menu_active,reflection_menu_done;\n'+mark)
    mark='rally_reflected_vertex(v->x,v->y,v->z,normal,M,q_ref[vi]);'
    assert src.count(mark)==1
    src=src.replace(mark,mark+r'''
                                if(reflection_menu_active || (reflection_observer_record==75 && so==g_car && !g_mirror_pass)){
                                    int i=vi-blk->vbase;
                                    printf("UV %d %d %d %d %d %d %d %d\n",i,
                                      -(int)lrintf(v->x),(int)lrintf(v->y),-(int)lrintf(v->z),
                                      (int)os_reflection_texel(q_ref[vi][0],env_u,128,OS_REFLECTION_RALLY_SOFTWARE),
                                      (int)os_reflection_texel(q_ref[vi][1],env_v,128,OS_REFLECTION_RALLY_SOFTWARE),
                                      (int)env_u,(int)env_v);
                                }''')
    for name,value in [('main.c',src),('screamerrally/sr_race.h',view),('screamerrally/sr_menu_scene_host.h',menu)]:
        (work/name).write_text(value)
    shutil.copyfile('port/src/screamerrally/sr_menu.h',work/'screamerrally/sr_menu.h')
    return link_probe(build.resolve(),work,'main',work/'main.c')


def parse(text):
    rows={}
    for line in text.splitlines():
        if line.startswith('UV '):
            i,*values=map(int,line.split()[1:])
            assert i not in rows or rows[i]==values
            rows[i]=values
    assert len(rows)>=12,len(rows)
    return rows


def compare(rows,samples):
    comparisons=[]
    for ref in samples:
        xyz=sum(v[:3]==ref['points'][i] for i,v in rows.items())
        uv=sum(v[3:5]==ref['uv'][i] for i,v in rows.items())
        slide=sum(v[5:]==ref['scroll'] for v in rows.values())
        comparisons.append(dict(record=ref.get('record'),vertices=len(rows),same_xyz=xyz,same_uv=uv,same_slide=slide))
    best=max(comparisons,key=lambda r:(r['same_xyz'],r['same_uv'],-abs((r['record'] or 75)-75)))
    assert best['vertices']==best['same_xyz']==best['same_uv']==best['same_slide'],best
    return best


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('build','menus','stationary','choice','data','output'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('editions',nargs='+')
    opts=p.parse_args()
    base=opts.output.resolve()
    base.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp)
        app=instrument(opts.build,root)
        for ed in opts.editions:
            ref=json.loads((opts.menus/ed/'original-uv.json').read_text())
            yaw=ref[0]['actor'][6]
            for backend in (('metal','opengl') if ed=='STRT3FX' else ('metal',)):
                out=base/ed/backend
                out.mkdir(parents=True,exist_ok=True)
                cmd=[app,'-game','3','-data',opts.data.resolve(),'-res','low' if ed.endswith('L') else 'high',
                     '-backend',backend]+(['-renderer','3dfx'] if ed=='STRT3FX' else ['-colors','65k' if '65' in ed else '256'])
                with tempfile.TemporaryDirectory() as home:
                    env=dict(os.environ,SDL_AUDIODRIVER='dummy',SDL_VIDEODRIVER='dummy',OS_ONETHREAD='1',OS_NOINTRO='1',
                             OS_RALLY_MENU_SCRIPT='abcEEE.DD..............Q',DOS_MENU_YAW=str(yaw))
                    result=subprocess.run([*cmd,'-home',home],env=env,capture_output=True,text=True,check=True)
                menu=compare(parse(result.stdout),ref)
                (out/'menu.json').write_text(json.dumps(menu,indent=2)+'\n')
                print(ed,backend,'menu',menu,flush=True)
            out=base/ed
            run(SimpleNamespace(exe=ed,condition=0,camera_delay=2,vertex_record=75,choice=opts.choice,recording=opts.stationary/'no-input.rpl',
                                data=opts.data,binary=app,output=out,reuse_dos=True))
            samples=json.loads((opts.stationary/ed/'poses/original-uv.json').read_text())
            for log in out.glob('*.log'):
                race=compare(parse(log.read_text()),samples)
                (out/log.stem/'race.json').write_text(json.dumps(race,indent=2)+'\n')
                print(ed,log.stem,'race',race,flush=True)


if __name__=='__main__':main()
