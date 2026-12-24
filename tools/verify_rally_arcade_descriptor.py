"""Compare solo DOS race descriptors against the native ranked recorder."""
import argparse
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_replays import Original, indexed
from verify_rally_battle_grid import entries
from verify_rally_dos_profile_routes import crypt

BRIDGE="""
#include "screamerrally/sr_replay_dos.h"
#include "screamerrally/sr_sim_grid.h"
int describe(const unsigned char *disk,const unsigned char *bank,unsigned char *header, int category, int round, int slot,const unsigned char *prior) {
    rally_profile p;
    if(!rally_profile_from_dos(&p,disk,RALLY_CHOICE_DISK_BYTES))return 0;
    rally_choice race=p.choice;
    if(category>=3){
        rally_battle_start battle;
        if(!rally_profile_setup_select(&p,slot))return 0;
        race=p.choice;
        int models[6];
        if(category==3){
            if(!rally_battle_prepare(&p,&battle))return 0;
            memcpy(models,battle.models,sizeof models);
        }else if(!rally_roster_models(models,race.car,2,p.open_league,p.fifth[race.team],2-race.difficulty))return 0;
        memcpy(header+360,prior+16,264);
        rally_dos_unrecorded_rows(header+360,&p,&race,models,category==3?battle.count:1,0,category==3?&battle:NULL);
        return 1;
    }
    if(category==1)race.automatic=!p.manual[0];
    else if(category==2) {
        if(!rally_profile_setup_select(&p,slot))return 0;
        race=p.choice;race.mode=RALLY_TIME_ATTACK;race.laps=3;
        race.difficulty=rally_dos_word(prior+0x15c);
    }else {
        if(!rally_profile_setup_select(&p,slot) || !rally_championship_start(&p,p.open_league,17))return 0;
        p.championship.round=round;
        if(!rally_championship_next(&p,&race))return 0;
    }
    int models[6];
    if(!rally_roster_models(models,race.car,category,p.open_league,p.fifth[race.team],category==2?2-p.choice.difficulty:2-race.difficulty))return 0;
    int length=rally_lap_slot(p.choice.laps);
    rally_score_row total,lap;
    if(!rally_score_read(&p.scores,rally_score_length_group(category,race.track-1,length),0,&total) ||
       !rally_score_read(&p.scores,rally_score_group(category,race.track-1,length,1),0,&lap))return 0;
    if(category==2){
        float splits[5];memcpy(splits,prior+0x12c,sizeof splits);
        rally_dos_attack_header(header,bank,&p,&race,models,total.time,lap.time,splits,prior,NULL);
    }else rally_dos_ranked_header(header,bank,&p,&race,models,total.time,lap.time,prior);
    return 1;
}
"""

def verify(name,entry,base,lib,raw,category,seed):
    original=Original(name)
    fn=original.functions[entry]
    fields={}
    for a,b in zip(base['relocated_operands'],fn['relocated_operands'],strict=True):
        assert a['at']==b['at']
        old,new=int(a['target'],16),int(b['target'],16)
        assert fields.setdefault(old,new)==new
    uc=original.machine
    uc.mem_write(int(fn['calls'][0],16),b'\xc3')
    def put(addr,value):
        uc.mem_write(addr,struct.pack('<I',value))
    put(fields[0x134954],category)
    put(fields[0x13495c],0)
    bank=bytes((i*13+17)%256 for i in range(168))
    uc.mem_write(fields[0x128d9c],bank)
    # DOS startup copies the first local control bank into both race banks.
    uc.mem_write(fields[0x128fdc],bank)
    target=fields[0x132908]
    count=0
    for circuit in range(7):
        for model in range(5):
            for difficulty in range(3):
                disk=bytearray(raw)
                team=(model+circuit)%4
                lap=(model+circuit+difficulty)%4
                for off,value in [(0,team),(0x0c,model%2),(0x1c,circuit),
                                  (0x3c,model%3),(0x40,lap),(0x44,difficulty),
                                  (0x50,circuit%2),(0x54,model%2),(0xc4+392*team,model),
                                  (0xc8+392*team,int(model==4 or circuit%2==1))]:
                    struct.pack_into('<I',disk,off,value)
                league=min(3,max(circuit-3,(team+difficulty)%4))
                slot=0 if model==4 else (circuit+model+difficulty)%5
                if category==0:
                    for off,value in [(0x20,league),(0x28,league),(0x2c,circuit),(0x30,6),
                                      (0x34,league),(0x38,(model+difficulty)%2)]:
                        struct.pack_into('<I',disk,off,value)
                if category!=1:
                    put(fields[0x134960],(slot-1)&0xffffffff)
                    put(fields[0x134944],17)
                    if slot:
                        at=0xcc+392*team+96*model+24*(slot-1)
                        struct.pack_into('<6i',disk,at,1,3,1,4,0,1)
                disk[4:8]=b'A\0\0\0' if difficulty==1 else b'ABC\0'
                if category>=3:
                    struct.pack_into('<I',disk,0x24,4)
                    struct.pack_into('<I',disk,0x48,circuit%2)
                    struct.pack_into('<3I',disk,0x10,model%2,(model+1)%4,(model+2)%4)
                    disk[8:12]=b'TWO\0'
                uc.mem_write(fields[0x12a388],bytes(disk))
                uc.mem_write(target,seed)
                # Exercise the descriptor after earlier races. In particular a
                # two-car mode can leave its reversed slots in the six-row table.
                for i in range(6):
                    row=target+16+44*i
                    put(row,1+i%3)
                    uc.mem_write(row+8,b'OLD\0')
                    put(row+12,i%2)
                    put(row+16,(i+model)%6)
                    uc.mem_write(row+20,struct.pack('<6i',1,3,1,4,0,1))
                if category==2:
                    put(target+0x15c,(difficulty+1)%3)
                    uc.mem_write(target+0x12c,struct.pack('<5f',12,23,34,45,56))
                prior=bytes(uc.mem_read(target,380))
                original.run(entry,0,0)
                expected=bytearray(uc.mem_read(target,380))
                if category==2:
                    # 0x262d3 and 0x261bf run after this initialization boundary.
                    track,=struct.unpack_from('<I',expected,4)
                    expected[0x144:0x14c]=f'attack{track}\0'.encode()
                    music,=struct.unpack_from('<I',expected,0x178)
                    if music not in (2,3,4,6):struct.pack_into('<I',expected,0x178,2)
                header=C.create_string_buffer(724)
                assert lib.describe(crypt(disk,True),bank,header,category,circuit,slot,prior)
                if category>=3:
                    entrants,=struct.unpack_from('<I',expected)
                    for i in range(entrants):struct.pack_into('<I',expected,32+44*i,entrants-i-1)
                    assert header.raw[360:624]==expected[16:280],(name,category,circuit,model,[(i,x,y) for i,(x,y) in enumerate(zip(header.raw[360:624],expected[16:280])) if x!=y])
                    count+=1
                    continue
                assert bytes(uc.mem_read(fields[0x128f1c],168))==header.raw[8:176]
                assert bytes(uc.mem_read(fields[0x128fdc],168))==header.raw[176:344]
                actual=header.raw[344:]
                diff=[(hex(i),expected[i:i+4].hex(),actual[i:i+4].hex()) for i in range(0,380,4)
                      if expected[i:i+4]!=actual[i:i+4]]
                assert not diff,(name,circuit,model,difficulty,diff)
                count+=1
    return dict(entry=hex(entry),cases=count,descriptor_bytes=264 if category>=3 else 380)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--choice',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--previous-replay',type=Path,help='Seed the race descriptor from an earlier DOS recording')
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--championship',action='store_true')
    mode.add_argument('--time-attack',action='store_true')
    mode.add_argument('--battle',action='store_true')
    mode.add_argument('--free',action='store_true')
    args=parser.parse_args()
    category=0 if args.championship else 2 if args.time_attack else 3 if args.battle else 4 if args.free else 1
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp);source=root/'bridge.c';source.write_text(BRIDGE)
        libpath=root/'bridge.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'port/src/screamerrally/sr_menu_state.c',
                        'port/src/screamerrally/sr_save_choice.c','port/src/screamerrally/sr_sim_grid.c','port/src/screamerrally/sr_race_battle.c','-o',libpath],check=True)
        lib=C.CDLL(str(libpath))
        base=indexed('rally')[entries['rally']]
        seed=args.previous_replay.read_bytes()[344:724] if args.previous_replay else bytes(380)
        assert len(seed)==380
        reports={n:verify(n,e,base,lib,crypt(args.choice.read_bytes(),False),category,seed) for n,e in entries.items()}
    args.output.write_text(json.dumps(reports,indent=2)+'\n')
    print(reports)
