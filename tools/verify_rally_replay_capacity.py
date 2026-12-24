"""Compare the DOS recorder at capacity and race to a qualifying score with limited storage."""
import argparse
import ctypes as C
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

from rally_f0_page_routes import stack
from rally_f0_replays import Original, indexed, match, u32
from verify_rally_dos_profile_routes import crypt, rows
from verify_rally_recorded_race import race_profile
from verify_rally_spring_reach import link_probes, source_copy

BRIDGE = """
#include "screamerrally/sr_replay_dos.h"
void fill(unsigned char *storage, unsigned available, int attack, unsigned *out) {
    unsigned slots = rally_dos_slots(available);
    rally_dos_recording record = rally_dos_begin(storage, slots, attack);
    out[0] = slots;
    out[1] = record.limit;
    for (unsigned i=0; i<record.limit+3; ++i) {
        rally_dos_sample sample={.clock={.03125f, .0625f}};
        for(int j=0; j<6; ++j)sample.controls[j]=(int)(6*i+j)-600;
        rally_dos_append(&record,&sample);
    }
    out[2] = record.count;
    out[3] = record.active;
}
"""

def boundary(lib, edition, baseline):
    original=Original(edition)
    fields={}
    record=match(original,baseline,0x3dd28,fields)
    uc=original.machine
    base=stack+0x1000
    pilot=stack+0x5100
    slots=200
    cases=[]
    for attack in (False,True):
        player=int(attack)
        limit=slots//2 if attack else slots
        def put(address,value):
            uc.mem_write(fields[address],u32(value))
        def get(address):
            return struct.unpack('<I',uc.mem_read(fields[address],4))[0]
        for pc,value in [(0x132a28,4 if attack else 1),(0x1207f8,player),
                         (0x135a14,base),(0x135a18,base+slots*16),(0x135a24,slots),
                         (0x135a1c,1),(0x135a38,1),(0x135a34,0),(0x135a2c,0)]:
            put(pc,value)
        uc.mem_write(fields[0x119120]+0xcc8*player,u32(pilot))
        uc.mem_write(base-32,b'\xa5'*(slots*32+64))
        for i in range(limit+3):
            uc.mem_write(fields[0x135d10],struct.pack('<2f',.03125,.0625))
            uc.mem_write(pilot+168,struct.pack('<6i',*(6*i+j-600 for j in range(6))))
            original.run(record,0,0)
            assert get(0x135a2c)==get(0x135a34)==min(i+1,limit-1)
            assert get(0x135a38)==int(i+1<limit)
        storage=C.create_string_buffer(b'\xa5'*(slots*32+64))
        result=(C.c_uint*4)()
        lib.fill(C.byref(storage,32),6400,attack,result)
        assert list(result)==[slots,limit,limit-1,0]
        assert storage.raw[:slots*32+64]==bytes(uc.mem_read(base-32,slots*32+64))
        cases.append(dict(pilot=player,capacity=limit,published=limit-1,last_slot_matches=True))
    return cases


def race(args,root):
    source_copy(root)
    src=Path('port/src')
    for name in ('main.c','screamerrally/sr_race.h','screamerrally/sr_race_host.h'):
        shutil.copyfile(src/name,root/name)
    host=(src/'screamerrally/sr_save_host.h').read_text()
    needle='rally_dos_slots(3000000)'
    allocation='malloc((size_t)slots*RALLY_DOS_FRAME)'
    assert host.count(needle)==host.count(allocation)==1
    host=host.replace(needle,'rally_dos_slots(atoi(getenv("TEST_HEAP_BYTES")))')
    host=host.replace(allocation,'(getenv("TEST_RESERVE_FAIL")?NULL:'+allocation+')')
    host=host.replace('if(rally_record_storage)rally_storage_slots=slots;',
                      'if(rally_record_storage){puts("reserve DOS buffer");rally_storage_slots=slots;}')
    release=(root/'screamerrally/sr_race_host.h').read_text()
    assert release.count('free(rally_record_storage);')==1
    (root/'screamerrally/sr_race_host.h').write_text(release.replace('free(rally_record_storage);',
                                    'if(rally_record_storage)puts("release DOS buffer");free(rally_record_storage);'))
    (root/'screamerrally/sr_save_host.h').write_text(host)
    binary=link_probes(args.build.resolve(),root,{'main':root/'main.c'})
    game=root/'game';game.mkdir()
    for child in args.data.resolve().iterdir():
        if child.name.upper() not in ('CONFIG','REPLAYS'):
            (game/child.name).symlink_to(child)
    replays=game/'REPLAYS';replays.mkdir()
    config=game/'CONFIG';config.mkdir()
    for child in (args.data/'CONFIG').resolve().iterdir():
        if child.name.upper()!='CHOICE.DAT':
            (config/child.name).symlink_to(child)
    attack=args.mode=='attack'
    champ=args.mode=='championship'
    media=race_profile(args.choice.read_bytes(),championship=champ)
    if not attack:(config/'CHOICE.DAT').write_bytes(media)
    route='milEDDEEEEEREQ' if attack else 'DEEEEEQ' if champ else 'EEEERREQ'
    result={}
    for label,available,fail in [('below_minimum',6399,False),('exhausted',6400,False),
                                  ('allocation_failure',3000000,True),('full_race',3000000,False)]:
        home=root/label;home.mkdir()
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                 OS_RALLY_FAST_RACE='1',OS_ONETHREAD='1',OS_RALLY_MENU_SCRIPT=route,
                 OS_RALLY_NAME_TRACE='1',OS_RALLY_REPLAY=str(args.controls.resolve()),
                 TEST_HEAP_BYTES=str(available))
        if fail:env['TEST_RESERVE_FAIL']='1'
        proc=subprocess.run([binary,'-game','3','-data',game,'-home',home],env=env,
                            capture_output=True,text=True,timeout=120,check=True)
        profile=(home/'openscreamer.rally.profile').read_bytes()
        best=rows(crypt(profile[6140:-4],False),65 if attack else 8 if champ else 36)[0]
        assert best[0]<(900 if attack else 350) and best[1][:3]==b'MIL',(label,best)
        saved=list(home.rglob('*.RPL'))
        allocations=int(not fail and available>=6400)
        assert proc.stdout.count('reserve DOS buffer')==proc.stdout.count('release DOS buffer')==allocations
        assert len(saved)==int(label=='full_race') and best[2]==(0 if attack else len(saved)),(label,best,saved)
        assert bool(saved)==(('Rally DOS ghost: saved' if attack else 'Rally DOS recording:') in proc.stdout)
        if not attack:assert (config/'CHOICE.DAT').read_bytes()==media
        result[label]=dict(available=available,rank=1,time=best[0],replay_id=best[2],released=allocations)
    assert len({v['time'] for v in result.values()})==1
    if attack and args.ghost:
        imported=replays/'ATTACK2.RPL'
        imported.symlink_to(args.ghost.resolve())
        original=imported.read_bytes()
        for label,available,fail in [('existing_no_buffer',3000000,True),('existing_half_full',6400,False)]:
            home=root/label;home.mkdir()
            env.update(TEST_HEAP_BYTES=str(available),OS_RALLY_MENU_SCRIPT='milEDDEEEEEQ' if fail else route)
            if fail:env['TEST_RESERVE_FAIL']='1'
            else:env.pop('TEST_RESERVE_FAIL',None)
            run=subprocess.run([binary,'-game','3','-data',game,'-home',home],env=env,
                               capture_output=True,text=True,timeout=120,check=True)
            assert 'Rally DOS ghost: loaded' not in run.stdout
            assert original==imported.read_bytes() and not list(home.rglob('*.RPL'))
            if fail:
                assert 'initialization failed' in run.stderr and 'page=1 ' in run.stdout.split('Rally driving:')[-1]
            else:
                assert 'Rally Time Attack result: exit_flags=3' in run.stdout
            result[label]=dict(available=available,returned_to_garage=True,original_preserved=True)
        imported.unlink()
    home=root/'abandon';home.mkdir()
    env.update(TEST_HEAP_BYTES='3000000',OS_RALLY_RACE_KEYS='.'*15+'XUE',
               OS_RALLY_MENU_SCRIPT=('milEDDEEEEE' if attack else 'DEEEEE' if champ else 'EEEE')+'Q',
               OS_RALLY_RACE_CAPTURE=str(home/'pause.ppm'),OS_RALLY_FRAMES='50')
    for key in ('TEST_RESERVE_FAIL','OS_RALLY_REPLAY','OS_RALLY_FAST_RACE'):env.pop(key,None)
    proc=subprocess.run([binary,'-game','3','-data',game,'-home',home],env=env,
                        capture_output=True,text=True,timeout=120,check=True)
    assert proc.stdout.count('reserve DOS buffer')==proc.stdout.count('release DOS buffer')==1
    assert 'Rally frontend: results' not in proc.stdout and not list(home.rglob('*.RPL'))
    assert 'Rally name route: page=' in proc.stdout.split('Rally driving:')[-1],proc.stdout[-2000:]
    result['abandoned']=dict(released=1)
    if attack:
        home=root/'retry';home.mkdir()
        env.pop('OS_RALLY_RACE_CAPTURE');env.pop('OS_RALLY_FRAMES');env.pop('OS_RALLY_RACE_KEYS')
        env.update(OS_RALLY_FAST_RACE='1',OS_RALLY_MENU_SCRIPT='milEDDEEEEEEREQ')
        proc=subprocess.run([binary,'-game','3','-data',game,'-home',home],env=env,
                            capture_output=True,text=True,timeout=120,check=True)
        assert proc.stdout.count('Rally frontend: results')==2
        assert proc.stdout.count('reserve DOS buffer')==proc.stdout.count('release DOS buffer')==2
        result['retry_then_exit']=dict(released=2)
    return result

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('build','data','choice','controls','output'):
        parser.add_argument('--'+name,type=Path,required=True)
    parser.add_argument('--mode',choices=('arcade','championship','attack'),default='arcade')
    parser.add_argument('--ghost',type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        source=root/'bridge.c';source.write_text(BRIDGE)
        libpath=root/'bridge.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',libpath],check=True)
        lib=C.CDLL(str(libpath))
        lib.fill.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.POINTER(C.c_uint)]
        baseline=indexed('rally')
        editions={name:boundary(lib,name,baseline) for name in
                  ('rally','STARTH','START65L','START65H','rally-3dfx')}
        result=dict(originals=editions,races=race(args,root))
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
