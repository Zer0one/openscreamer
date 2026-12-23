"""Drive a championship finish in each standalone race profile and inspect saved progress."""
import argparse
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib

from verify_rally_time_attack_finish import finish_delay_frames, finish_handoff, replay_endpoint, scores

def verify_later_leagues(boot, temporary, template):
    tracks = [3, 4, 5, 6, 2, 1, 7]
    result = {}
    for league in range(1, 4):
        home = temporary/f'league-{league+1}'
        home.mkdir()
        fixture = bytearray(template)
        struct.pack_into('<2I',fixture,92,3,6)
        struct.pack_into('<I',fixture,len(fixture)-4,zlib.crc32(fixture[:-4]))
        profile = home/'openscreamer.rally.profile'
        profile.write_bytes(fixture)
        rounds = league+4
        menu = 'DE'+'R'*league+'EEEE'
        log = boot(f'league-{league+1}-finish',home,menu+'RE'+('EEEERE'*(rounds-1))+'EEQ')
        arrivals = re.findall(r'Rally frontend: results track=(\d+) mode=1 frames=\d+ championship=\d+ round=(\d+)',log)
        assert [(int(track),int(round_no)) for track,round_no in arrivals]==list(zip(tracks[:rounds],range(rounds)))
        assert log.count('Rally Championship result: exit_flags=3')==rounds
        saved = profile.read_bytes()
        assert struct.unpack_from('<3I',saved,116)==(0,league,rounds)
        points = list(struct.unpack_from('<4I',saved,148))+list(struct.unpack_from('<2I',saved,2240))
        assert sum(points)==20*rounds
        weather = []
        for track in tracks[:rounds]:
            replay = (home/f'openscreamer.rally.replay{track}.osr').read_bytes()
            condition, laps, skill = struct.unpack_from('<3I',replay,28)
            assert condition in (0,1,2) and laps==3 and skill==int(league==1)
            weather.append(condition)
        assert struct.unpack_from('<I',saved,136)[0]==league-sum(value!=0 for value in weather)
        boot(f'league-{league+1}-restart',home,'Q')
        assert profile.read_bytes()==saved
        result[league+1] = dict(tracks=tracks[:rounds],weather=weather,points=points)
    return result


def run(binary,data,dest,res,col,backend,all_leagues=False):
    dest.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as tmp:
        def boot(tag,home,keys,frames=None):
            home.mkdir(exist_ok=True)
            env=dict(os.environ,OS_RALLY_FAST_RACE='1',OS_RALLY_NAME_TRACE='1',
                     OS_ONETHREAD='1',SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                     OS_NOINTRO='1',OS_RALLY_MENU_SCRIPT=keys)
            if frames:env.update(OS_RALLY_FRAMES=str(frames),OS_RALLY_RACE_CAPTURE=str(dest/(tag+'.ppm')))
            cmd=[binary,'-game','3','-home',home,'-data',data,'-res',res,'-backend',backend,
                 *(['-renderer',col] if col=='3dfx' else ['-colors',col])]
            with (dest/(tag+'.log')).open('w') as f:subprocess.run(cmd,env=env,stdout=f,stderr=subprocess.STDOUT,check=True,timeout=160)
            return (dest/(tag+'.log')).read_text()
        menu='abcEDEEEEE'
        table=Path(tmp)/'table';table_log=boot('table',table,menu+'.'*32,106)
        camera, finish, board = finish_handoff(table_log)
        saved = replay_endpoint(table/'openscreamer.rally.replay3.osr')
        assert camera==finish==saved['frame'] and board-finish==finish_delay_frames(),(camera,finish,board,saved)
        f=table/'openscreamer.rally.profile'
        assert scores(f,0,2,False)[0][1]=='ABC'
        assert struct.unpack_from('<I',f.read_bytes(),124)==(0,)
        home=Path(tmp)/'complete'
        log=boot('replay-continue',home,menu+'EREQ')
        assert log.count('Rally frontend: results')==1 and log.count('Rally replay: verified=1')==1
        original, playback = log.split('Rally Championship result: exit_flags=1', 1)
        replay = re.search(r'Rally replay: verified=1 frames=(\d+) crc=([0-9a-f]+)', playback)
        assert replay and (int(replay[1]), int(replay[2],16)) == (finish, saved['checksum'])
        assert finish_handoff(original)==(camera, finish, board)
        assert 'Rally result table:' not in playback
        assert log.count('Rally league: championship=1 round=1')==1
        assert 'Rally Championship result: exit_flags=3' in log and 'page=6 player=0' in log
        f=home/'openscreamer.rally.profile';profile=f.read_bytes()
        assert struct.unpack_from('<I',profile,124)==(1,)
        points=list(struct.unpack_from('<4I',profile,148))+list(struct.unpack_from('<2I',profile,2240))
        assert sorted(points)==[0,0,1,3,6,10],points
        rows=scores(f,0,2,False)
        assert rows[0][1]=='ABC' and rows[1][0]>3599
        boot('restart',home,'Q')
        assert f.read_bytes()==profile
        league=Path(tmp)/'league'
        history=boot('full-league',league,menu+'RE'+('EEEE'+'RE')*3+'EEQ')
        final=(league/'openscreamer.rally.profile').read_bytes()
        active,_,rounds=struct.unpack_from('<3I',final,116)
        assert (active,rounds)==(0,4),(active,rounds)
        assert struct.unpack_from('<I',final,136)==(0,)
        for track in (3,4,5,6):
            replay=(league/f'openscreamer.rally.replay{track}.osr').read_bytes()
            assert struct.unpack_from('<3I',replay,28)==(0,3,2)
        totals=list(struct.unpack_from('<4I',final,148))+list(struct.unpack_from('<2I',final,2240))
        assert sum(totals)==80 and history.count('Rally Championship result: exit_flags=3')==4
        winner=totals.index(max(totals))
        assert f'page={18 if winner==0 else 19} player=0' in history and 'page=10 player=0' in history
        later = verify_later_leagues(boot,Path(tmp),final) if all_leagues else {}
        return dict(round=1,points=points,league_points=totals,league_winner=winner,player=rows[0],later_leagues=later,
                    finish_frame=finish,table_frame=board,replay_crc_matches=True,profile_survives_restart=True)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('binary','data','output'):parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--all-leagues',action='store_true')
    a=parser.parse_args();result={}
    for res,col,backend in [(r,c,'metal') for c in ('256','65k') for r in ('low','high')]+[('high','3dfx',v) for v in ('metal','opengl')]:
        name=f'{res}-{col}-{backend}'
        result[name]=run(a.binary.resolve(),a.data.resolve(),a.output.resolve()/name,res,col,backend,a.all_leagues)
        print(name,result[name]['points'],flush=True)
    (a.output/'routes.json').write_text(json.dumps(result,indent=2)+'\n')
