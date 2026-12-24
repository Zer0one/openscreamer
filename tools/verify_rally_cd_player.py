"""Verify the pause CD controls, gain, transport, resume and re-entry in a real Arcade race."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import pty
import select
import subprocess
import tempfile
import time

from verify_rally_spring_reach import link_probes, source_copy

PROFILES = [(r,c,'metal') for c in ('256','65k') for r in ('low','high')]
PROFILES += [('high','3dfx',b) for b in ('metal','opengl')]


def instrument(build,root):
    source_copy(root)
    src=Path('port/src')
    (root/'main.c').write_bytes((src/'main.c').read_bytes())
    viewer=(src/'screamerrally/sr_race.h').read_text()
    marker='        if(pause_screen.active)rally_pause_paint'
    assert viewer.count(marker)==1
    viewer=viewer.replace(marker,'''        if(rally_session_on && !demo){
          const rally_pause_screen *p=&pause_screen;
          printf("CDTEST %d %u %d %d %d %d %d %d %d %d %d %d %d %d %d\\n",frames,rally_race_session.frames,
             p->active,p->player,p->button,p->channel,p->last_track,p->track,p->tray_open,
             snd_cd_track(),snd_cd_paused(),rally_ui->volume[0],rally_ui->volume[1],rally_fx_master,(int)(32767.*rally_race_session.time.step));
        }
'''+marker)
    (root/'screamerrally/sr_race.h').write_text(viewer)
    return link_probes(build.resolve(),root,{'main':root/'main.c'})


def verify_restart(command, env):
    """Observe two Arcade restarts. The scripted input repeats from frame zero in each race."""
    reader, writer = pty.openpty()
    try:
        with subprocess.Popen(command, env=dict(env, OS_RALLY_RACE_KEYS='...XDE'),
                              stdout=writer, stderr=writer) as game:
            os.close(writer)
            writer = -1
            output = bytearray()
            deadline = time.monotonic() + 30
            try:
                while output.count(b'Rally driving: track=5 ') < 3 and time.monotonic() < deadline:
                    if select.select([reader], [], [], 1)[0]:
                        chunk = os.read(reader, 8192)
                        if not chunk:
                            break
                        output.extend(chunk)
            finally:
                game.terminate()
        starts = [line for line in output.decode(errors='replace').splitlines()
                  if line.startswith('Rally driving:')]
        assert len(starts) == 3 and len(set(starts)) == 1, starts
        return starts
    finally:
        os.close(reader)
        if writer >= 0:
            os.close(writer)


def verify(args,root):
    measured=instrument(args.build,root)
    script='...X'+'.'*45+'DDE'                 # Arcade pause -> CD player
    marks={'open':len(script)-1}
    def add(name,keys):
        nonlocal script
        script+=keys
        marks[name]=len(script)-1
    add('pause','E');add('play','E')
    add('next','RRRE');add('previous','LE');add('next_again','RE')
    add('lower','RE');add('held','...')
    add('raise','RE');add('fx','RE');add('lower_fx','LLE')
    add('eject','LLLE');add('resume','X..')
    add('reopen','XDDE');add('load','RE');add('play_first','LE')
    report={}
    for res,colors,backend in PROFILES:
        name=f'{res}-{colors}-{backend}'
        path=args.output/name
        path.mkdir(parents=True,exist_ok=True)
        for tag,binary in [('probe',measured),('release',args.binary.resolve())]:
            home=root/(name+'-'+tag)
            home.mkdir()
            image=path/(tag+'.ppm')
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                     OS_ONETHREAD='1',OS_RALLY_MENU_SCRIPT='abcEEDDEEEDEQ',
                     OS_RALLY_FRAMES=str(len(script)),OS_RALLY_RACE_KEYS=script,
                     OS_RALLY_RACE_CAPTURE=str(image),OS_MUSICLOG='1')
            opts=['-renderer','3dfx'] if colors=='3dfx' else ['-colors',colors]
            command=[binary,'-game','3','-data',args.data.resolve(),'-home',home,
                     '-res',res,'-backend',backend,*opts]
            run=subprocess.run(command,env=env,capture_output=True,
                               text=True,check=True,timeout=90)
            (path/(tag+'.log')).write_text(run.stdout+run.stderr)
            frame=hashlib.sha256(image.read_bytes()).hexdigest()
            if tag=='release':
                assert frame==measured_hash
                restart_home=root/(name+'-restart')
                restart_home.mkdir()
                command[command.index('-home')+1]=restart_home
                starts=verify_restart(command,env)
                continue
            measured_hash=frame
            fields='race active player button channel last track tray playing paused cd fx applied decrement'.split()
            rows={}
            for line in run.stdout.splitlines():
                if line.startswith('CDTEST '):
                    index,*values=map(int,line.split()[1:])
                    rows[index]=dict(zip(fields,values,strict=True))
            data={label:rows[pos] for label,pos in marks.items()}
            previous=24575
            for index in range(script.index('X'),marks['open']):
                row=rows[index]
                assert row['active'] and not row['player'] and row['decrement']>0
                previous=max(0,previous-row['decrement'])
                assert row['applied']==previous,(index,row,previous)
            assert previous==0
            assert all(rows[i]['applied']==0 for i in range(marks['open'],marks['eject']+1))
            start=data['open']
            assert start['active'] and start['player'] and start['last']==10, start
            assert (start['cd'],start['fx'])==(32767,24575),start
            assert data['pause']['paused'] and not data['play']['paused'],data
            assert data['next']['track']==data['next']['playing']==start['track']+1,data
            assert data['previous']['track']==data['previous']['playing']==start['track'],data
            assert data['next_again']['track']==data['next_again']['playing']==start['track']+1,data
            assert data['lower']['cd']==max(0,start['cd']-4*480)
            assert data['held']['cd']==data['lower']['cd'] and data['raise']['cd']==start['cd']
            assert data['fx']['channel']==1 and data['lower_fx']['fx']==max(0,start['fx']-4*480)
            assert data['lower_fx']['cd']==start['cd']
            assert data['eject']['tray'] and not data['eject']['playing']
            assert data['eject']['race']==start['race'] and data['resume']['race']>start['race']
            assert not data['resume']['active'] and data['reopen']['tray'] and data['reopen']['player']
            assert not data['load']['tray'] and data['play_first']['playing']==2
        report[name]=dict(states=data,release_frame_sha256=frame,arcade_starts=starts)
        print(name,frame,flush=True)
    (args.output/'comparison.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','build','data','output'):
        parser.add_argument('--'+key,type=Path,required=True)
    with tempfile.TemporaryDirectory() as work:
        verify(parser.parse_args(),Path(work))
