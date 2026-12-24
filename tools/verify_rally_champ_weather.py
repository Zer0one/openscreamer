"""Replay local Championship track, weather and difficulty selection from each DOS image."""
import argparse
from ctypes import CDLL, POINTER, c_int, c_uint32
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_MEM, X86_OP_IMM, X86_OP_REG
from rally_menu_fixups import profiles
from verify_rally_car import Original
from verify_rally_random_stream import generator_layout

signature = rb'\xa1....\x8b\x04\x85....\x8b\x1d....\xa3....\x83\xfb\x01'
quota_signature = rb'\x8b\x94\x24....\xa1....\x39\xd0\x0f\x8f....\x6a\x00\xba\x06\x00\x00\x00\xa3....'
addresses = (0x12a3b4, 0x112f64, 0x13495c, 0x13290c, 0x134944,
             0x12a3bc, 0x12a3a8, 0x132910, 0x112dcc, 0x132a64)
length = 0x2bacc-0x2b94f
start = 0x2b94f
disasm=Cs(CS_ARCH_X86,CS_MODE_32)
disasm.detail=True

def instructions(image, at):
    result = list(disasm.disasm(image[at:at+length],at))
    assert result[-1].address + result[-1].size == at+length
    return result

def translate(base, target):
    fields = {}
    for source, dest in zip(base, target, strict=True):
        assert (source.mnemonic, source.size)==(dest.mnemonic, dest.size), (source,dest)
        for a,b in zip(source.operands, dest.operands, strict=True):
            assert a.type==b.type, (source,dest)
            if a.type==X86_OP_MEM:
                assert (a.mem.base,a.mem.index,a.mem.scale)==(b.mem.base,b.mem.index,b.mem.scale)
                assert fields.setdefault(a.mem.disp,b.mem.disp)==b.mem.disp
            elif a.type==X86_OP_REG:
                assert a.reg==b.reg
            elif a.type==X86_OP_IMM and source.mnemonic[0]=='j':
                assert a.imm-source.address==b.imm-dest.address
            elif a.type==X86_OP_IMM and source.mnemonic!='call':
                assert a.imm==b.imm
    return fields

shim=r'''
#include "screamerrally/sr_menu_state.h"
int initial_quota(int league,int highest_unlocked) {
    rally_profile profile;
    rally_profile_init(&profile);
    profile.open_league=highest_unlocked;
    if(!rally_championship_start(&profile,league,1))return -1;
    return profile.championship.weather_left;
}
int select_weather(unsigned seed,int league,int round,int left,int out[4]){
    rally_profile profile;
    rally_profile_init(&profile);
    profile.open_league=3;
    if(!rally_championship_start(&profile,league,seed))return 0;
    profile.championship.round=round;
    profile.championship.weather_left=left;
    rally_choice choice;
    if(!rally_championship_next(&profile,&choice))return 0;
    out[0]=choice.track-1;
    out[1]=choice.condition;
    out[2]=choice.difficulty;
    uint32_t next;
    if(rally_championship_weather(&profile.championship,&next)!=choice.condition)return 0;
    out[3]=(int32_t)next;
    return profile.championship.weather_left==left;
}
'''
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    images={name:Path(info['image']).read_bytes() for name,info in profiles.items() if name!='s2'}
    original=instructions(images['rally'],start)
    reports={}
    with tempfile.TemporaryDirectory() as directory:
        tmp=Path(directory)
        (tmp/'shim.c').write_text(shim)
        lab=tmp/'weather.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',tmp/'shim.c','port/src/screamerrally/sr_menu_state.c',
                        'port/src/screamerrally/sr_save_choice.c','-o',lab],check=True)
        lib=CDLL(str(lab))
        lib.initial_quota.argtypes=[c_int,c_int]
        lib.select_weather.argtypes=[c_uint32,c_int,c_int,c_int,POINTER(c_int)]
        for name,image in images.items():
            digest=hashlib.sha256(image).hexdigest()
            assert digest==profiles[name]['image_sha256']
            [site]=[m.start() for m in re.finditer(signature,image,re.S)]
            fields=translate(original,instructions(image,site))
            guest=Original(image)
            assert all(a in fields for a in addresses)
            _,_,link,track,seed,damp,league,weather,table,skill=(fields[a] for a in addresses)
            [quota_setup]=re.finditer(quota_signature,image,re.S)
            assert struct.unpack_from('<I',image,quota_setup.start()+8)[0]==league
            assert struct.unpack_from('<I',image,quota_setup.end()-4)[0]==damp
            stack_offset=struct.unpack_from('<I',image,quota_setup.start()+3)[0]
            locked_jump=quota_setup.start()+20+struct.unpack_from('<i',image,quota_setup.start()+16)[0]
            initial=[]
            for highest_unlocked in range(4):
                for level in range(4):
                    guest.i(league,level)
                    guest.i(guest.STACK+stack_offset,highest_unlocked)
                    guest.i(damp,-1)
                    guest.run(quota_setup.start(),locked_jump if level>highest_unlocked else quota_setup.end())
                    original_quota=guest.geti(damp)
                    native_quota=lib.initial_quota(level,highest_unlocked)
                    assert original_quota==native_quota,(name,highest_unlocked,level,original_quota,native_quota)
                    if highest_unlocked==3:
                        initial.append(original_quota)
            _,_,_,seed_slot=generator_layout(image)
            trials=0
            possible=set()
            for i in range(4):
                count=struct.unpack_from('<i',image,table+i*28)[0]
                for round in range(count):
                    for left in range(4):
                        for rnd in (1,2,3,11,19,25,42,123,707,5599,617733,0x7fffffff):
                            for addr,val in ((fields[0x12a3b4],round),(link,0),(damp,left),
                                             (weather,0),(seed,rnd),(league,i)):
                                guest.i(addr,val)
                            guest.run(site,site+length)
                            result=(c_int*4)()
                            assert lib.select_weather(rnd,i,round,left,result)
                            expected=tuple(guest.geti(a) for a in (track,weather,skill))
                            assert (result[3]&0xffffffff)==(guest.geti(seed_slot)&0xffffffff)
                            assert tuple(result[:3])==expected,(name,i,round,left,rnd,tuple(result),expected)
                            assert guest.geti(damp)==left-int(expected[1]!=0)
                            possible.add(expected[1])
                            trials+=1
            reports[name]=dict(address=hex(site),quota_setup=hex(quota_setup.start()),
                               initial_quota=initial,unlock_checks=16,sha256=digest,trials=trials,
                               weather_states=sorted(possible))
            print(name,reports[name],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(reports,indent=2)+'\n')


if __name__=='__main__':
    main()
