"""Drive Time Attack through its results, restart, Play Again and Exit to the garage."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

def scores(profile,mode,circuit,lap):
    data=profile.read_bytes()
    assert len(data)==6144+34048 and struct.unpack_from('<I',data,8)==(7,)
    group=84+mode*7+circuit if lap else (mode*7+circuit)*4+1
    def word(offset):
        index=offset//4
        encoded=struct.unpack_from('<I',data,6140+offset)[0]
        return ((encoded^index)-index*(0x104f1+0x1b))&0xffffffff
    base=0x9f4+group*300
    def read(row):
        time=struct.unpack('<f',struct.pack('<I',word(base+4*row)))[0]
        name=word(base+60+4*row).to_bytes(4,'little').split(b'\0')[0].decode()
        return [time,name]
    return [read(i) for i in range(4)]

def finish_delay_frames():
    # Each generated race frame advances the original 100 Hz counter by four.
    # Reproduce the steady-state filter including its binary32 rounding.
    def f32(x):
        return struct.unpack('<f',struct.pack('<f',x))[0]
    step=0.
    for _ in range(500):
        step=max(f32(.02),min(f32(2*step),f32((9*step+1.1*f32(.04))/10)))
    total=0.
    frames=0
    while total<4:
        total=f32(total+step)
        frames+=1
    return frames


def verify(binary,data,out,res,render,backend,arcade=False):
    out.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as t:
        home=Path(t)
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_RALLY_NAME_TRACE='1',
                 OS_NOINTRO='1',OS_RALLY_FAST_RACE='1',OS_ONETHREAD='1')
        def run(name,keys,frames=0):
            local=dict(env,OS_RALLY_MENU_SCRIPT=keys)
            if frames:local.update(OS_RALLY_FRAMES=str(frames),OS_RALLY_RACE_CAPTURE=str(out/(name+'.ppm')))
            cmd=[binary,'-game','3','-data',data,'-home',home,'-res',res,'-backend',backend,
                 *(['-renderer','3dfx'] if render=='3dfx' else ['-colors',render])]
            result=subprocess.run(cmd,env=local,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=140)
            (out/(name+'.log')).write_text(result.stdout)
            assert result.returncode==0,result.stdout[-700:]
            return result.stdout
        menu='EEEE' if arcade else 'DDEEEEE'
        category=1 if arcade else 2
        run('opening','abcE'+menu,2)
        profile=home/'openscreamer.rally.profile'
        assert scores(profile,category,2,False)[0][0]>3599
        table=run('table',menu+'.'*12,106)
        camera, race, board=finish_handoff(table)
        saved=replay_endpoint(home/'openscreamer.rally.replay3.osr')
        assert camera==race==saved['frame'] and board-race==finish_delay_frames(),(camera,race,board,saved)
        first=scores(profile,category,2,False)
        assert first[0][0]<3599 and first[0][1]=='ABC' and first[1][0]>3599
        log=run('again-exit',menu+('ERERREQ' if arcade else 'EREQ'))
        for key in ('exit_flags=1','exit_flags=3','page=8 player=0' if arcade else 'page=1 player=0'):
            assert key in log.split('Rally frontend: results',1)[-1],key
        assert log.count('Rally frontend: results')==2
        if arcade:assert log.count("Rally replay: verified=1")==1 and "Rally replay: verified=0" not in log
        total=scores(profile,category,2,False);laps=scores(profile,category,2,True)
        for rows in (total,laps):
            assert rows[3][0]>3599 and all(0<t<3599 and n=='ABC' for t,n in rows[:3])
            assert rows==sorted(rows)
        assert first[0] in total
        if not arcade:
            # DOS 0x2ce80 inserts Time Attack times without assigning a
            # ranked file. Ghost files have their own name and lifetime.
            assert not list(home.rglob('REP*.RPL'))
            disk=profile.read_bytes()[6140:-4]
            for group in ((2*7+2)*4+1,84+2*7+2):
                for row in range(3):
                    offset=0x9f4+300*group+120+4*row
                    index=offset//4
                    encoded,=struct.unpack_from('<I',disk,offset)
                    assert ((encoded^index)-index*0x1050c)&0xffffffff==0
        return dict(first=first[0],totals=total,laps=laps,exit_flags=[1,3],
                    finish_frame=race,table_frame=board,return_page='Circuit' if arcade else 'Garage')


def finish_handoff(log):
    patterns = (r'Rally finish camera: frame=(\d+) player=0 view=1 target=0',
                r'Rally frontend: results .*? frames=(\d+)',
                r'Rally result table: frame=(\d+)')
    steps = [list(re.finditer(pattern, log)) for pattern in patterns]
    assert all(len(matches)==1 for matches in steps), log[-2400:]
    camera, race, board = (matches[0] for matches in steps)
    assert camera.start()<race.start()<board.start(), log[-2400:]
    return tuple(int(step[1]) for step in (camera, race, board))


def replay_endpoint(path):
    data = path.read_bytes()
    frame = struct.unpack_from('<I', data, 72)[0]
    assert data.startswith(b'OSRRPL4') and len(data)==80+24*frame+16 and data[-16:-12]==b'END4'
    return dict(frame=frame, checksum=struct.unpack_from('<I', data, len(data)-4)[0])


def compare_capture_batches(binary, data, out):
    out.mkdir(parents=True, exist_ok=True)
    results = []
    for batch in (False, True):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                       OS_NOINTRO='1', OS_ONETHREAD='1', OS_RALLY_NAME_TRACE='1',
                       OS_RALLY_MENU_SCRIPT='abcEDDEEEEE'+'.'*8+'REQ',
                       OS_RALLY_AUTOPILOT='1', OS_RALLY_RACE_CAPTURE=str(out/'finish.ppm'))
            env.pop('OS_RALLY_FAST_RACE', None)
            env.pop('OS_RALLY_CAPTURE_BATCH', None)
            if batch:
                env['OS_RALLY_CAPTURE_BATCH'] = '1'
            cmd = [binary, '-game', '3', '-data', data, '-home', home, '-res', 'low', '-colors', '256', '-backend', 'metal']
            log = out/f'batch-{int(batch)+1}.log'
            with log.open('w') as stream:
                subprocess.run(cmd, env=env, stdout=stream, stderr=subprocess.STDOUT,
                               check=True, timeout=300)
            camera, race, board = finish_handoff(log.read_text())
            saved = replay_endpoint(home/'openscreamer.rally.replay3.osr')
            assert camera==race==saved['frame'] and abs(board-race-finish_delay_frames())<=1, (batch, camera, race, board, saved)
            results.append(dict(ticks_per_draw=int(batch)+1, **saved, table_frame=board))
    assert {r['frame'] for r in results}=={results[0]['frame']}
    assert {r['checksum'] for r in results}=={results[0]['checksum']}
    return results

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for field in ('binary','data','output'):p.add_argument('--'+field,type=Path,required=True)
    route=p.add_mutually_exclusive_group()
    route.add_argument('--arcade',action='store_true')
    route.add_argument('--compare-capture-batches',action='store_true')
    a=p.parse_args();report={}
    if a.compare_capture_batches:
        rows=compare_capture_batches(a.binary.resolve(),a.data.resolve(),a.output.resolve())
        (a.output/'batches.json').write_text(json.dumps(rows,indent=2)+'\n')
        for row in rows:print(row,flush=True)
        raise SystemExit(0)
    for res,render,backend in ([(r,c,'metal') for c in ('256','65k') for r in ('low','high')]+[('high','3dfx',b) for b in ('metal','opengl')]):
        name=f'{res}-{render}-{backend}'
        report[name]=verify(a.binary.resolve(),a.data.resolve(),a.output.resolve()/name,
                            res,render,backend,a.arcade)
        print(name,report[name]['exit_flags'],flush=True)
    (a.output/'routes.json').write_text(json.dumps(report,indent=2)+'\n')
