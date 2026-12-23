#!/usr/bin/env python3
"""R4 native menu/race/results/replay/persistence acceptance with private content.
Scripted menu input uses the same navigation handler as SDL keys. Physical
races use the native autopilot; this does not certify human/controller play or
original animated menu/pixel fidelity. --image optionally checks original tables.
"""
import argparse,json,os,subprocess,hashlib,struct,zlib,shutil,time
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data',type=Path,required=True);p.add_argument('--binary',type=Path,default=Path('build/macos-arm64/openscreamer'));p.add_argument('--output',type=Path,default=Path('build/verification/rally-r4-frontend'));p.add_argument('--image',type=Path);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);a.data=a.data.resolve();a.binary=a.binary.resolve()
results=[];session_tag=str(time.time_ns())
def profile(home):
 b=(home/'openscreamer.rally.profile').read_bytes();assert len(b)==6144+34048 and b[:8]==b'OSRALLY4' and struct.unpack_from('<I',b,len(b)-4)[0]==zlib.crc32(b[:-4]);return b

def run(name,keys,home=None,extra=None):
 folder=(a.output/name).resolve();folder.mkdir(exist_ok=True);home=home or folder/f'home-{session_tag}';home.mkdir(exist_ok=True)
 utility=keys.startswith('!')
 if utility:keys=keys[1:]
 env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_ONETHREAD='1',OS_RALLY_MENU_SCRIPT=('abcE' if not (home/'openscreamer.rally.profile').exists() else '')+keys,OS_RALLY_FAST_RACE='1')
 if utility:env['OS_RALLY_UTILITY_FIXTURE']='1'
 for key in ['OS_RALLY_RUN','OS_RALLY_FREE','OS_RALLY_VIEWER','OS_RALLY_REPLAY','OS_RALLY_RECORD','OS_RALLY_MENU_SHOT','OS_RALLY_AUTOPILOT','OS_NOMENU','OS_SNDWAV']:env.pop(key,None)
 if extra:env.update(extra)
 with (folder/'run.log').open('w') as log:subprocess.run([str(a.binary),'-game','3','-data',str(a.data),'-home',str(home),'-res','high','-colors','65k'],env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=120)
 log=(folder/'run.log').read_text();assert 'physics: rejected' not in log and 'verified=0' not in log,name
 results.append({'name':name,'results':log.count('Rally frontend: results'),'verified_replays':log.count('Rally replay: verified=1')});print('PASS',name,flush=True);return home,log

home,log=run('arcade-replay','EEEEERREQ');assert log.count('Rally frontend: results')==1 and 'Rally replay: verified=1' in log and 'Rally CD: track=5 playing=1' in log
_,blocked=run('locked-car','DDEE'+'R'*4+'Q');assert 'Rally simulation:' not in blocked
saved=profile(home);replay=home/'openscreamer.rally.replay3.osr';assert replay.is_file()
# Playback selected again after process restart must not alter records or progress.
_,log=run('replay-after-restart','!DDDEDDEQ',home);assert 'Rally replay: verified=1' in log and profile(home)==saved
# Replay v5 and profile v3 used a plain music flag at the same offset.
# Their default high detail, visible ghost and enabled damage must survive.
legacy=(a.output/f'legacy-{session_tag}').resolve();legacy.mkdir()
old=bytearray(saved[:6144]);struct.pack_into('<I',old,8,3);struct.pack_into('<I',old,len(old)-4,zlib.crc32(old[:-4]))
(legacy/'openscreamer.rally.profile').write_bytes(old)
old_replay=bytearray(replay.read_bytes());struct.pack_into('<I',old_replay,8,5)
struct.pack_into('<I',old_replay,76,zlib.crc32(old_replay[:76]))
(legacy/replay.name).write_bytes(old_replay)
_,log=run('legacy-settings-replay','!DDDEDDEQ',legacy)
assert 'Rally replay: verified=1' in log and (legacy/'openscreamer.rally.profile').read_bytes()==old
# Time attack uses one physical actor, its own record category and replay.
th,log=run('time-attack','DDEEEEEREQ');assert 'mode=2' in log
ghost=th/'openscreamer.rally.ghost3.osr';assert ghost.is_file()
_,log=run('time-attack-ghost','DDEEEEEREQ',th);assert 'Rally ghost: loaded track=3' in log and 'state verification failed' not in log
# A ghost cannot change public replay playback or award progress twice.
prior=profile(th);_,log=run('time-attack-replay-with-ghost','!DDDEDDEQ',th);assert 'Rally replay: verified=1' in log and 'Rally ghost: loaded' not in log and profile(th)==prior
# Championship is reloaded from disk between every race, not just kept in RAM.
ch,log=run('championship-round1','DEEEEEREQ');assert struct.unpack_from('<i',profile(ch),124)[0]==1
before=profile(ch);run('championship-replace-cancel','DEEEEEEQ',ch);assert profile(ch)==before
# Fork the last-round save to exercise both original report branches. Seed
# only valid point totals. The final race and award still run in the game.
for round in range(2,5):
 if round==4: final_round=profile(ch)
 _,log=run(f'championship-round{round}','!DDEEEEREQ',ch);b=profile(ch);assert struct.unpack_from('<i',b,124)[0]==round,(round,log)
assert struct.unpack_from('<i',profile(ch),116)[0]==0
for result,leader,page in [('win',0,18),('loss',1,19)]:
 folder=(a.output/f'award-{result}-{session_tag}').resolve();folder.mkdir()
 raw=bytearray(final_round)
 for i,offset in enumerate((148,152,156,160,2240,2244)):
  struct.pack_into('<i',raw,offset,30 if i==leader else 0)
 struct.pack_into('<I',raw,len(raw)-4,zlib.crc32(raw[:-4]))
 (folder/'openscreamer.rally.profile').write_bytes(raw)
 shots=folder/'shots';shots.mkdir()
 _,log=run(f'final-report-{result}','!DDEEEEREE.EQ',folder,
           {'OS_RALLY_MENU_SCREENSHOTS':str(shots),'OS_RALLY_NAME_TRACE':'1'})
 pages=[int(p.stem.split('page')[1]) for p in sorted(shots.glob('*.ppm'))]
 assert pages[-4:]==[6,page,page,10],pages
 assert f'championship={2 if leader==0 else 3} round=4' in log
# The final report/replay cannot award the league's points a second time.
prior=profile(ch);_,log=run('championship-replay','!DDDEDDDDDEQ',ch) # last circuit ARIZONA, track 6
assert profile(ch)==prior and 'Rally replay: verified=1' in log
# Corruption and truncation must be rejected before a race, preserve good data.
corrupt=(a.output/'corrupt-home').resolve();shutil.copytree(home,corrupt,dirs_exist_ok=True);file=corrupt/replay.name;b=bytearray(file.read_bytes());b[100]^=1;file.write_bytes(b)
_,log=run('corrupt-replay','!DDDEDDEQ',corrupt);assert 'Rally simulation:' not in log and profile(corrupt)==saved
bad=(a.output/'bad-profile-home').resolve();bad.mkdir(exist_ok=True);raw=b'broken profile kept for recovery';(bad/'openscreamer.rally.profile').write_bytes(raw)
run('corrupt-profile-preserved','EEEEQ',bad);assert (bad/'openscreamer.rally.profile').read_bytes()==raw
# Setup/music changes survive restart; race metadata and input recording differ.
sh,log=run('setup-options','DEEEE'+'DE'+'RE'+'ERE'+'D'*3+'EEEDEQ');assert 'Rally replay: verified=1' in log and struct.unpack_from('<i',profile(sh),68)[0]==3
run('change-options','!'+'ERDR'+'D'*5+'EQ',sh) # options + changes and return
assert profile(sh)!=profile(home)
# The original 3D name keyboard shares its handler with direct A-Z typing.
nh,log=run('name-keyboard','XabcEQ');assert profile(nh)[16:20]==b'ABC\0'
# Each custom slot belongs to its selected car/profile and is separately encoded.
assert struct.unpack_from('<I',profile(sh),2304)[0]==3
# The fifth main-room icon opens original game settings, with scores at row 9.
settings= 'L'+'E'
before=profile(th)
_,log=run('original-settings',settings+'D'+'E'+'D'*4+'E'+'D'+'E'+'DD'+'E'+'DX'+'XQ',th)
flags=struct.unpack_from('<I',profile(th),64)[0]
assert flags==29 and profile(th)[32:64]==before[32:64],flags
ghost_before=ghost.read_bytes()
_,log=run('options-no-ghost','DDEEEEEREQ',th)
assert log.count('Rally frontend: results')==1 and 'Rally ghost: loaded' not in log
_,log=run('options-ghost-and-replay','!DDDEDDEQ',th)
assert 'Rally replay: verified=1' in log and 'Rally ghost: loaded' not in log
assert ghost.read_bytes()==ghost_before
# Namespace check: existing other-game saves are untouched by Rally flows.
marker=home/'openscreamer.s2champ';marker.write_text('sentinel S2\n');run('namespace','Q',home);assert marker.read_text()=='sentinel S2\n'
if a.image:
 b=a.image.read_bytes();league=struct.unpack_from('<28i',b,0x112dcc);order=struct.unpack_from('<7i',b,0x112f64);points=struct.unpack_from('<6i',b,0x112e9c)
 assert league==(4,1,0,1,2,1,3,5,2,0,2,1,1,2,6,3,0,3,0,1,2,7,4,1,0,0,0,2) and order==(2,3,4,5,1,0,6) and points==(10,6,3,1,0,0)
 results.append(dict(name='original-table-check',image_sha256=hashlib.sha256(b).hexdigest(),league_races=[league[k*7] for k in range(4)],order=order,points=points))
(a.output/'results.json').write_text(json.dumps(dict(passed=True,binary_sha256=hashlib.sha256(a.binary.read_bytes()).hexdigest(),cases=results),indent=2)+'\n');print('PASS R4 frontend acceptance',len(results),'cases')
