"""Compare the release without loose tables to the same race using the original VIS.TAB."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from types import SimpleNamespace

from verify_rally_ranked_glass import run
from verify_rally_spring_reach import link_probe
from verify_rally_visibility import TABLE


def sample_tracks(probe,media,root,output):
    results=[]
    shot=root/'track.ppm'
    for track in range(1,8):
        for detail in (0,2):
            for position in (10,350,700,1050,1400,1750,2100,2450):
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                         OS_DETAIL=str(detail),OS_RALLY_RUN='1',OS_COND='0')
                cmd=[probe,'-game','3','-data',media,'-home',root,'-colors','65k','-res','high',
                     f'build/dec/MAP{track}',str(track),'--shot',shot,str(position)]
                run=subprocess.run(cmd,env=env,capture_output=True,text=True,check=True,timeout=45)
                lines=run.stdout.splitlines()
                counts=[list(map(int,l.split()[1:])) for l in lines if l.startswith('VIS ')]
                pose=next(l for l in lines if l.startswith('Rally drive:'))
                assert counts and sum(counts[-1])>0,(track,detail,position)
                results.append(dict(track=track,detail=detail,position=position,pose=pose,
                                    outside_table=counts[-1][0],discarded=counts[-1][1],retained=counts[-1][2]))
    (output/'tracks.json').write_text(json.dumps(results,indent=2)+'\n')
    return results


def instrument(build,root):
    src=Path('port/src/main.c').read_text()
    marker='static int32_t *rally_vis_table;'
    assert src.count(marker)==1
    src=src.replace(marker,marker+'\nstatic unsigned vis_decisions[3];')
    marker='    return rally_visibility_decision(rally_vis_table,radius,point)==0;'
    assert src.count(marker)==1
    src=src.replace(marker,'''    int result=rally_visibility_decision(rally_vis_table,radius,point);
    vis_decisions[result+1]++;
    return result==0;''')
    marker='    const uint32_t *const pal = show_palette();'
    offset=src.index(marker,src.index('static void write_ppm_of('))
    src=src[:offset]+'''    if(rally_vis_table)printf("VIS %u %u %u\\n",vis_decisions[0],vis_decisions[1],vis_decisions[2]);
'''+src[offset:]
    path=root/'main.c'
    path.write_text(src)
    return link_probe(build.resolve(),root,'main',path)


def verify(args,root):
    probe=instrument(args.build,root)
    media=root/'with-table'
    media.mkdir()
    for child in args.data.resolve().iterdir():
        if child.name.upper()!='TABS':(media/child.name).symlink_to(child)
    (media/'TABS').mkdir()
    (media/'TABS/VIS.TAB').symlink_to(TABLE.resolve())
    args.output.mkdir(parents=True,exist_ok=True)
    if args.tracks:
        sample_tracks(probe,media,root,args.output)
    summary={}
    for ed in args.editions:
        ref=args.reference/ed
        for label,binary,data in [('observed',probe,media),('release',args.binary,args.data)]:
            out=args.output/ed/label
            out.mkdir(parents=True,exist_ok=True)
            for name in ('dos.png','dos-frame.json'):
                shutil.copyfile(ref/name,out/name)
            run(SimpleNamespace(exe=ed,condition=0,camera_delay=2,choice=args.choice,recording=args.recording,
                                data=data,binary=binary,output=out,reuse_dos=True,check_course=True))
        for backend in ('metal','opengl') if ed=='STRT3FX' else ('metal',):
            observed=args.output/ed/'observed'
            counts=[list(map(int,l.split()[1:])) for l in (observed/(backend+'.log')).read_text().splitlines() if l.startswith('VIS ')]
            assert counts and counts[-1][1]>0 and counts[-1][2]>0,(ed,counts)
            frame=(observed/(backend+'.ppm')).read_bytes()
            assert frame==(args.output/ed/'release'/(backend+'.ppm')).read_bytes()
            summary[ed+'-'+backend]=dict(outside_table=counts[-1][0],discarded=counts[-1][1],retained=counts[-1][2],
                                         release_frame_sha256=hashlib.sha256(frame).hexdigest())
    (args.output/'routes.json').write_text(json.dumps(summary,indent=2)+'\n')
    print(summary)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--tracks',action='store_true',help='also sample eight positions in both geometry sets of every circuit')
    for name in ('data','build','binary','reference','output','choice','recording'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('editions',nargs='+')
    with tempfile.TemporaryDirectory() as d:
        verify(p.parse_args(),Path(d))
