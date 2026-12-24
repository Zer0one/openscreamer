#!/usr/bin/env python3
"""Run the local Battle initializer to its return and compare the race description."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

from rally_f0_replays import Original, indexed

entries={'rally':0x2af24,'STARTH':0x2b018,'START65L':0x2bd54,'START65H':0x2be48,'rally-3dfx':0x3bfd8}
class Grid(C.Structure):
    _fields_=[(n,C.c_int) for n in ('count','mode','track','laps','detail','damage','music')]
    _fields_ += [('models',C.c_int*6),('automatic',C.c_int*2),('names',C.c_char*8),('setup',C.c_int*6)]


def verify(name,pc,lib,base):
    original=Original(name)
    machine=original.machine
    fn=original.functions[pc]
    fields={}
    for src,dst in zip(base['relocated_operands'],fn['relocated_operands'],strict=True):
        assert src['at']==dst['at']
        old,new=int(src['target'],16),int(dst['target'],16)
        assert fields.setdefault(old,new)==new
    def put(addr,value):
        machine.mem_write(addr,struct.pack('<I',value))
    def word(addr):
        return struct.unpack('<I',machine.mem_read(addr,4))[0]
    # The opening call loads a menu resource. All roster loops, copies,
    # switch dispatch, control-block assignments and the epilogue execute.
    machine.mem_write(int(fn['calls'][0],16),b'\xc3')
    put(fields[0x134954],3)
    put(fields[0x13495c],0)
    cfg=fields[0x12a388]
    target=fields[0x132908]
    buf=C.create_string_buffer(65536)
    disk=C.create_string_buffer(6144+34048)
    lib.rally_profile_init(buf)
    assert lib.rally_profile_encode(buf,disk,len(disk))
    pristine=disk.raw
    names=b'ONE\0TWO\0'
    machine.mem_write(cfg+4,names)
    controls=bytes((i*13+1)%256 for i in range(168)),bytes((i*7+3)%256 for i in range(168))
    for addr,data in zip((0x128d9c,0x128e5c),controls):
        machine.mem_write(fields[addr],data)
    total=0
    for cpu in range(2):
        for gears in range(4):
            for circuit in range(7):
                for model in range(5):
                    team=(model+circuit)%4
                    fifth=int(model==4 or circuit%2==0)
                    p1=(model+1)%(4+fifth)
                    p2=(model+2)%(4+fifth)
                    lap=(model+gears)%4
                    difficulty=(gears+circuit)%3
                    detail=model%3
                    music=circuit%2
                    damage=gears%2
                    for offset,value in [(0,team),(12,gears&1),(16,gears>>1),(20,p1),(24,p2),(28,circuit),
                                         (0xc4+team*392,model),(0xc8+team*392,fifth),(60,detail),(64,lap),
                                         (68,difficulty),(72,cpu),(80,damage),(84,1-music)]:
                        put(cfg+offset,value)
                    machine.mem_write(target,b'\0'*384)
                    original.run(pc,0,0)
                    state=bytearray(pristine)
                    state[16:20]=names[:4]
                    state[2248:2252]=names[4:]
                    struct.pack_into('<6I',state,2252,gears&1,gears>>1,p1,p2,circuit,cpu)
                    for at,value in [(40,model),(44,team),(52,(1,3,5,10)[lap]),(56,2-difficulty),
                                     (64,music|((2-detail)<<1)|((1-damage)<<3)),(96,7),(100+team*4,fifth)]:
                        struct.pack_into('<I',state,at,value)
                    struct.pack_into('<I',state,len(state)-4,zlib.crc32(state[:-4]))
                    assert lib.rally_profile_decode(buf,bytes(state),len(state))
                    result=Grid()
                    assert lib.rally_battle_prepare(buf,C.byref(result))
                    header=[word(target+i) for i in (0,0x120,4,0x158,12,0x164,0x174)]
                    actual=[result.count,result.mode,result.track,result.laps,result.detail,result.damage,result.music]
                    assert actual==header,(name,actual,header)
                    for i in range(6):
                        row=target+16+44*i
                        assert word(row)==0 and result.models[i]==word(row+4)
                        assert tuple(result.setup)==struct.unpack('<6i',machine.mem_read(row+20,24))
                        if i<2:
                            assert result.automatic[i]==word(row+12)
                            assert C.string_at(C.addressof(result)+Grid.names.offset+i*4,4)==bytes(machine.mem_read(row+8,4))
                    for addr,data in zip((0x128f1c,0x128fdc),controls):
                        assert bytes(machine.mem_read(fields[addr],168))==data
                    total+=1
    return dict(entry=hex(pc),cases=total)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        dylib=Path(tmp)/'battle.dylib'
        subprocess.run(['cc','-Iport/src','-shared','-O2','port/src/screamerrally/sr_sim_grid.c','port/src/screamerrally/sr_race_battle.c',
                        'port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','-o',str(dylib)],check=True)
        lib=C.CDLL(str(dylib))
        base=indexed('rally')[entries['rally']]
        report={}
        for name,pc in entries.items():
            report[name]=verify(name,pc,lib,base)
            print(name,report[name]['cases'],flush=True)
    dest=Path('build/verification/rally-f2/battle-grid')
    dest.mkdir(parents=True,exist_ok=True)
    (dest/'results.json').write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':
    main()
