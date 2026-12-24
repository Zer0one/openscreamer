"""Exercise race time, easing, pause and recorded clocks through the Rally frontend."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from verify_rally_spring_reach import link_probe, source_copy


def clock_source(tmp):
    source_copy(tmp)
    src = Path('port/src')
    viewer = (src/'screamerrally/sr_race.h').read_text()
    host = (src/'screamerrally/sr_race_host.h').read_text()
    def replace(source, before, after):
        assert source.count(before) == 1, before
        return source.replace(before, after)
    viewer = replace(viewer, 'Uint64 now=race_ticks+4;',
                     'Uint64 now=race_ticks+(rally_ui && rally_ui->replaying?7:probe_ticks(frames));')
    viewer = replace(viewer, '1,trace,4,0,', '1,trace,probe_ticks(n),0,')
    viewer = replace(viewer,'1,trace,0,0,','1,trace,probe_ticks(rally_race_session.frames),0,')
    viewer = replace(viewer,'if(!demo && rally_ui && rally_ui->from_menu && getenv("OS_RALLY_FAST_RACE")){',
                     'if(!demo && rally_ui && rally_ui->from_menu && !rally_ui->replaying && getenv("OS_RALLY_FAST_RACE")){')
    viewer = replace(viewer,'if(pause_screen.active)rally_pause_paint',
        '''if(getenv("RALLY_CLOCK_DRAW"))printf("draw %d %d %d %u %a %a %a %u %a\\n",
           frames,paused,resumed,ticks,replay_target,rally_race_session.clock,
           rally_race_session.time.step,rally_race_session.frames,rally_attack.session.clock);
        if(pause_screen.active)rally_pause_paint''')
    host = replace(host,'if(trace)fprintf(trace,"%u,%d,%d,%d,%.9g', '''float camera_ease[100];
 rally_easing_coefficients(rally_easing_row(rally_race_session.time.step),camera_ease);
 if(getenv("RALLY_CLOCK_DRAW"))
        printf("tick %u %u %a %a %a %d %a %a %u\\n",rally_race_session.frames,ticks,
          rally_race_session.time.elapsed,rally_race_session.time.step,rally_race_session.clock,
          rally_easing_row(rally_race_session.time.step),camera_ease[50],
          rally_attack.session.clock,rally_attack.session.frames);
 if(trace)fprintf(trace,"%u,%d,%d,%d,%.9g''')
    (tmp/'screamerrally/sr_race_host.h').write_text(host)
    (tmp/'screamerrally/sr_race.h').write_text('''static unsigned probe_ticks(unsigned n){
      static const unsigned pattern[]={1,2,3,4,6,2,5,3,2,1,4};
      if(getenv("RALLY_STEADY"))return 4;
      if(n<5)return 100;
      if(n%313==197)return 31;
      return pattern[n%11];
    }
'''+viewer)
    main = tmp/'main.c'
    main.write_text((src/'main.c').read_text())
    return main


def instrument(build, tmp):
    return link_probe(build,tmp,'main',clock_source(tmp))


def f32(x):
    return struct.unpack('<f',struct.pack('<f',x))[0]


def verify_updates(log):
    counts = set()
    last = 0
    previous = clock = 0.
    for row in re.findall(r'^tick (.*)$',log,re.M):
        frame,ticks,elapsed,step,total,rate,ease,_,_ = row.split()
        frame,ticks,rate = int(frame),int(ticks),int(rate)
        if frame==1:
            previous=clock=0.
            last=0
        assert frame==last+1
        raw=f32(.01*ticks)
        expected=max(f32(.02),min(f32(.2),f32(previous*2),f32((9*previous+1.1*raw)/10)))
        raw=min(f32(.3),raw)
        clock=f32(clock+raw)
        assert (float.fromhex(elapsed),float.fromhex(step),float.fromhex(total))==(raw,expected,clock)
        assert rate==min(49,int(1/expected))
        assert float.fromhex(ease)==f32((.5+50*f32(.005))**(50/(rate+1)))
        counts.add(rate)
        last=frame
        previous=expected
    assert last>=16 and len(counts)>=8,(last,counts)
    return sorted(counts)


def boot(binary, data, home, args, env):
    run=subprocess.run([binary,'-game','3','-home',home,'-data',data,*args],env=env,
                       stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=180)
    if run.returncode:
        raise RuntimeError(run.stdout[-2400:])
    return run.stdout


def pause(binary, data, tmp):
    results={}
    for res,colour,backend in [('low','256','metal'),('high','256','metal'),('low','65k','metal'),
                               ('high','65k','metal'),('high','3dfx','metal'),('high','3dfx','opengl')]:
        home=tmp/f'{res}-{colour}-{backend}'
        home.mkdir()
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
                 OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT='abcEEEEE',OS_RALLY_RACE_KEYS='......X........E',
                 OS_RALLY_FRAMES='53',OS_RALLY_RACE_CAPTURE=str(home/'last.ppm'),RALLY_CLOCK_DRAW='1')
        log=boot(binary,data,home,['-res',res,'-backend',backend,'-renderer' if colour=='3dfx' else '-colors',colour],env)
        rows=[r.split() for r in re.findall(r'^draw (.*)$',log,re.M)]
        assert len(rows)==53
        rates=verify_updates(log)
        paused=[r for r in rows if r[1]=='1']
        resumed=[r for r in rows if r[2]=='1']
        assert [int(r[0]) for r in paused]==list(range(6,15)) and len(resumed)==1
        assert all(r[5:8]==rows[5][5:8] for r in paused+resumed)
        assert int(rows[16][7])==int(rows[5][7])+1
        results[home.name]=dict(rates=rates,draws=len(rows),paused=len(paused),ticks=int(rows[-1][7]),
                                capture_sha256=hashlib.sha256((home/'last.ppm').read_bytes()).hexdigest())
    return results


def playback(binary, data, tmp):
    home=tmp/'replay'
    home.mkdir()
    env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',
             OS_NOINTRO='1',OS_RALLY_FAST_RACE='1',OS_RALLY_NAME_TRACE='1',RALLY_CLOCK_DRAW='1',
             OS_RALLY_MENU_SCRIPT='abcEEEEEERERREQ')
    args=['-res','low','-colors','256','-backend','metal']
    log=boot(binary,data,home,args,env)
    matched=re.findall(r'Rally replay: verified=(\d) frames=(\d+) crc=(\w+) expected=(\w+)',log)
    assert len(matched)==1 and matched[0][0]=='1' and matched[0][2]==matched[0][3],matched
    rates=verify_updates(log)
    # The replay uses 70 ms display frames over a recording with varying intervals.
    # Before each fetch DOS tests replay clock < current wall clock.
    clocks=[0.]
    since_start=log.split('Rally result table:',1)[1]
    start=since_start.index('tick 1 ')
    replay=since_start[start:].split('Rally replay: verified',1)[0]
    for r in re.findall(r'^tick (.*)$',replay,re.M):
        frame,_,_,_,total,*_=r.split()
        assert int(frame)==len(clocks)
        clocks.append(float.fromhex(total))
    assert len(clocks)==int(matched[0][1])+1
    index=0
    increments=set()
    for draw in re.findall(r'^draw (.*)$',replay,re.M):
        _,_,_,ticks,target,clock,_,frame,_=draw.split()
        assert int(ticks)==7
        target=float.fromhex(target)
        before=index
        while index+1<len(clocks) and clocks[index]<target:
            index+=1
        assert int(frame)==index and clocks[index]==float.fromhex(clock)
        increments.add(index-before)
    assert 0 in increments and max(increments)>1,increments
    # Preserve the winning Time Attack recording, then race it at a different rate.
    ghost_home=tmp/'ghost'
    ghost_home.mkdir()
    menu='DDEEEEE'
    env['OS_RALLY_MENU_SCRIPT']='abcE'+menu+'REQ'
    boot(binary,data,ghost_home,args,env)
    ghost=(ghost_home/'openscreamer.rally.ghost3.osr').read_bytes()
    number=struct.unpack_from('<I',ghost,72)[0]
    times=[0.]
    for n in range(number):
        tick=struct.unpack_from('<I',ghost,80+24*n+16)[0]
        times.append(f32(times[-1]+min(f32(.3),f32(.01*tick))))
    env.update(OS_RALLY_MENU_SCRIPT=menu+'REQ',RALLY_STEADY='1')
    log=boot(binary,data,ghost_home,args,env)
    assert 'Rally ghost: validated=1' in log
    index=0
    advances=set()
    for r in re.findall(r'^tick (.*)$',log,re.M):
        f,t,elapsed,step,player,rate,ease,clock,ghost_frame=r.split()
        before=index
        while index<number and times[index]<float.fromhex(player):
            index+=1
        assert int(ghost_frame)==index and times[index]==float.fromhex(clock)
        advances.add(index-before)
    assert index>1000 and 0 in advances and max(advances)>1
    return dict(rates=rates,recorded_frames=matched[0][1],state_crc=matched[0][2],
                playback_steps_per_display=sorted(increments),ghost_matched_frames=index,
                ghost_steps_per_player_frame=sorted(advances))


def tracks(binary,data,tmp):
    results={}
    for steady in (True,False):
        group={}
        for track in range(1,8):
            env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_RACE='1',
                     OS_RALLY_ENTRANTS='6',OS_RALLY_RUN='23000',OS_RALLY_LAPS='3',OS_RALLY_UNTIL_FINISH='1',
                     OS_CAR='4',OS_COND='0',OS_DIFF='0')
            if steady:
                env['RALLY_STEADY']='1'
            log=boot(binary,data,tmp,['-res','high','-colors','65k',f'build/dec/MAP{track}',str(track),
                                      '--shot',tmp/'picture.ppm','10','850','0'],env)
            entrants=re.findall(r'^Rally entrant (\d+): lap=(-?\d+) finished=(\d+)',log,re.M)
            assert [int(i) for i,l,f in entrants]==list(range(6))
            group[track]=dict(finishers=sum(l=='3' and f=='3' for i,l,f in entrants),entrants=entrants)
            print('track',track,'steady',steady,group[track]['finishers'],flush=True)
        results['steady' if steady else 'variable']=group
    return results


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('build','data','output'):
        p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--tracks',action='store_true')
    p.add_argument('--playback',action='store_true')
    a=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        tmp=Path(d)
        binary=instrument(a.build.resolve(),tmp)
        route=tracks if a.tracks else playback if a.playback else pause
        report=route(binary,a.data.resolve(),tmp)
    a.output.parent.mkdir(exist_ok=True,parents=True)
    a.output.write_text(json.dumps(report,indent=2)+'\n')
    print(a.output)
