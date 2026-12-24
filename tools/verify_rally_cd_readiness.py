"""Measure file-backed CD retries at startup and when closing the tray in a race."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from verify_rally_cd_drive import fixture
from verify_rally_cd_player import PROFILES
from verify_rally_spring_reach import link_probe, source_copy


def instrument(build, root):
    source_copy(root)
    source=Path('port/src/common/cdaudio.c').read_text()
    marker='    rally_cd_toc toc;\n    /* STARTL'
    assert source.count(marker)==1
    source=source.replace(marker,'''    const char *fault=getenv("CD_TEST_FAULT");
    int failures=atoi(getenv("CD_TEST_FAILURES"));
    int target=(previous.enabled!=0)==atoi(getenv("CD_TEST_WARM"));
    if(target && symlink("track_20.wav",fault))abort();
    rally_cd_toc toc;
    /* STARTL''')
    marker='        if (toc.status!=RALLY_CD_NOT_READY) return toc;'
    assert source.count(marker)==1
    source=source.replace(marker,'''        if(target) {
            printf("CD_SCAN %d %d %d %d\\n",attempt+1,toc.status,toc.first,toc.last);
            if(attempt+1==failures && failures<3 && unlink(fault))abort();
        }
'''+marker)
    marker='    toc.last=previous.last;'
    source=source.replace(marker,marker+'\n    printf("CD_RETAIN %d %d\\n",toc.first,toc.last);')
    path=root/'common/cdaudio.c'
    path.write_text('#include <unistd.h>\n'+source)
    return link_probe(build.resolve(),root,'common/cdaudio',path)


def verify(args,root):
    measured=instrument(args.build,root)
    data=fixture(args.data,root,'data')
    music=data/'music'
    for track in (args.data/'music').glob('track_*.mp3'):
        (music/track.name).symlink_to(track.resolve())
    fault=music/'track_20.wav'
    report={}
    for res,colors,backend in PROFILES:
        edition='STRT3FX' if colors=='3dfx' else ('START65' if colors=='65k' else 'START')+('H' if res=='high' else 'L')
        name=f'{res}-{colors}-{backend}'
        cases=report[name]={}
        for warm in (False,True):
            for failures in (1,2,3):
                refdir='cold-retry3' if not warm and failures==3 else 'retry'+str(failures)
                ref=json.loads((args.original/edition/refdir/'drive.json').read_text())
                home=root/f'{name}-{warm}-{failures}'
                home.mkdir()
                script='...XDDE' + ('RE.E' if warm else '')
                cmd=['-game','3','-data',data,'-res',res,'-backend',backend]
                cmd+=['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
                last=None
                for tag,exe in [('probe',measured),('release',args.binary.resolve())]:
                    if fault.is_symlink():fault.unlink()
                    # A persistent startup fault is also reproducible in the unmodified app.
                    # When the cached ready TOC survives, the visible result is the ready disc.
                    if tag=='release' and failures==3 and not warm:fault.symlink_to(fault.name)
                    d=home/tag
                    d.mkdir()
                    shot=d/'frame.ppm'
                    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                             OS_ONETHREAD='1',OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT='abcEEDDEEEDEQ',
                             OS_RALLY_FRAMES=str(len(script)),OS_RALLY_RACE_KEYS=script,
                             OS_RALLY_RACE_CAPTURE=str(shot),CD_TEST_FAULT=str(fault),
                             CD_TEST_FAILURES=str(failures),CD_TEST_WARM='1' if warm else '0')
                    p=subprocess.run([exe,*cmd,'-home',d],env=env,capture_output=True,text=True,timeout=60)
                    assert p.returncode==0 and shot.exists(),(name,p.stderr[-800:])
                    digest=hashlib.sha256(shot.read_bytes()).hexdigest()
                    if tag=='release':
                        assert digest==last,(name,warm,failures)
                        continue
                    scans=[list(map(int,l.split()[1:])) for l in p.stdout.splitlines() if l.startswith('CD_SCAN ')]
                    assert [s[1] for s in scans]==[2]*failures+([0] if failures<3 else []),(name,warm,scans,p.stdout[-2800:])
                    if failures<3:
                        _,status,first,end=scans[-1]
                    else:
                        status=2
                        retained,=[l.split() for l in p.stdout.splitlines() if l.startswith('CD_RETAIN ')]
                        first,end=map(int,retained[1:])
                    assert (status,first,end)==(ref['status'],ref['first'],ref['last']),(name,warm,ref,scans)
                    last=digest
                    cases[f'{"cached" if warm else "startup"}-{failures}']=dict(
                        attempts=len(scans),status=status,first=first,last=end,frame=digest)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('build','binary','data','original','output'):p.add_argument('--'+key,type=Path,required=True)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        result=verify(args,Path(d))
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print({k:len(v) for k,v in result.items()})
