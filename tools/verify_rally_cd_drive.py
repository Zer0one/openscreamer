"""Check the pause menu and CD transport with audio, data-only and absent drives."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_cd_player import PROFILES
from verify_rally_spring_reach import link_probe, source_copy


def instrument(build,tmp):
    source_copy(tmp)
    source=Path('port/src/main.c').read_text()
    viewer=Path('port/src/screamerrally/sr_race.h').read_text()
    marker='        if(pause_screen.active)rally_pause_paint'
    assert viewer.count(marker)==1
    viewer=viewer.replace(marker,'''        if(pause_screen.active){
            const rally_pause_screen *p=&pause_screen;
            printf("TRANSPORT %d %d %d %d %d %d %d %d %d\\n",frames,rally_ui->cd_toc.enabled,
                   p->first_track,p->last_track,p->tray_open,p->menu.count,p->player,p->track,snd_cd_track());
        }
'''+marker)
    (tmp/'main.c').write_text(source)
    (tmp/'screamerrally/sr_race.h').write_text(viewer)
    return link_probe(build.resolve(),tmp,'main',tmp/'main.c')


def fixture(original,root,kind):
    data=root/kind
    data.mkdir()
    for entry in original.iterdir():
        if entry.name.lower()!='music':
            (data/entry.name).symlink_to(entry.resolve(),target_is_directory=entry.is_dir())
    if kind=='audio':
        (data/'music').symlink_to((original/'music').resolve(),target_is_directory=True)
    elif kind!='absent':
        music=data/'music'
        music.mkdir()
        if kind=='damaged':
            (music/'track_02.wav').write_bytes(b'invalid WAV')
            (music/'track_03.mp3').symlink_to((original/'music/track_03.mp3').resolve())
    return data


def verify(args,root):
    measured=instrument(args.build,root)
    fixtures={k:fixture(args.data,root,k) for k in ('absent','data','audio','damaged')}
    results={}
    for res,colors,backend in PROFILES:
        exe='STRT3FX' if colors=='3dfx' else ('START65' if colors=='65k' else 'START')+('H' if res=='high' else 'L')
        name=f'{res}-{colors}-{backend}'
        cases=results[name]={}
        for kind,data in fixtures.items():
            reference=json.loads((args.original/exe/('audio' if kind=='damaged' else kind)/'drive.json').read_text())
            script='...X' if kind=='absent' else '...XDDE'
            if kind=='damaged':script+='ERRRE'
            if kind=='data':script+='RE'
            images=[]
            for tag,binary in [('probe',measured),('release',args.binary.resolve())]:
                home=root/(name+'-'+kind+'-'+tag)
                home.mkdir()
                image=home/'frame.ppm'
                env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                         OS_NOINTRO='1',OS_ONETHREAD='1',OS_RALLY_MENU_SCRIPT='abcEEDDEEEDEQ',
                         OS_RALLY_FRAMES=str(len(script)),OS_RALLY_RACE_KEYS=script,
                         OS_RALLY_RACE_CAPTURE=str(image))
                opts=['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
                p=subprocess.run([binary,'-game','3','-data',data,'-home',home,'-res',res,
                                  '-backend',backend,*opts],env=env,capture_output=True,timeout=60)
                assert p.returncode==0 and image.is_file(),(name,kind,p.stdout[-800:],p.stderr[-800:])
                images.append(hashlib.sha256(image.read_bytes()).hexdigest())
                if tag=='release':continue
                rows=[list(map(int,l.split()[1:])) for l in p.stdout.splitlines() if l.startswith(b'TRANSPORT ')]
                assert rows,(kind,p.stdout[-800:])
                _,enabled,first,last,tray,menu,player,selected,playing=rows[-1]
                assert (enabled,first,last,tray)==(reference['enabled'],reference['first'],
                        3 if kind=='damaged' else reference['last'],reference['tray']),(kind,rows)
                assert menu==3+enabled and player==enabled,(kind,rows)
                if kind=='damaged':
                    assert b'cannot be read' in p.stderr and playing==0 and selected==3,(kind,rows,p.stderr[-500:])
                elif kind!='audio':assert playing==0
                cases[kind]=dict(enabled=enabled,first=first,last=last,tray=tray,selected=selected,playing=playing)
            assert images[0]==images[1]
            cases[kind]['frame_sha256']=images[0]
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','binary','data','original','output'):p.add_argument('--'+key,type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        result=verify(args,Path(d))
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print({k:len(v) for k,v in result.items()})
