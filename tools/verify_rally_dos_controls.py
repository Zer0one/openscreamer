"""Compare the signed controls stored in DOS replays against the consumers in all five Rally builds."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
                               UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)
from rally_f0_page_routes import profiles,stack
from rally_f0_replays import Original,indexed,match

BRIDGE="""
#include "screamerrally/sr_replay_dos.h"
int encode(const unsigned char *banks,int pilot,float gas,float brake,float steer,
           int analog,int left,int right,int up,int down,int *words) {
    rally_car_input input={gas,brake,up,down};
    return rally_dos_encode_controls(words,banks+168*pilot,&input,steer,analog,left,right);
}
void decode(const unsigned char *binding,const int *raw,float *result) {
    rally_dos_playback replay={0};
    memcpy(replay.header+8,binding,168);
    replay.steering_kind=rally_dos_word(binding+64);
    rally_dos_sample sample={0};
    memcpy(sample.controls,raw,sizeof sample.controls);
    rally_car_input input;
    rally_dos_controls(&replay,&sample,&input,result+2);
    result[0]=input.accelerator;result[1]=input.brake;
    result[3]=input.gear_up?1:input.gear_down?-1:0;
}
"""

def check_recording(lib):
    from itertools import product
    lib.encode.argtypes=[C.c_char_p,C.c_int,*([C.c_float]*3),*([C.c_int]*5),C.POINTER(C.c_int32)]
    total=0
    for pilot,kind,signs in product(range(2),range(3),product((-1,1),repeat=4)):
        banks=bytearray(336)
        for i,sign in zip((0,1,4,5),signs):
            struct.pack_into('<i',banks,168*pilot+28*i+20,sign)
        struct.pack_into('<i',banks,168*pilot+64,kind)
        axis=kind==0
        steering=[(n/1024,0,0) for n in (-1024,-719,-15,0,1,465,1024)] if axis else [
            (left-right,left,right) for left,right in product(range(2),repeat=2)]
        for (steer,left,right),(up,down) in product(steering,product(range(2),repeat=2)):
            words=(C.c_int32*6)()
            assert lib.encode(bytes(banks),pilot,.625,.125,steer,axis,left,right,up,down,words)
            first=-int(steer*1023) if axis else (left if kind==1 else right-left)*1023
            second=right*1023 if kind==1 else 0
            assert list(words)==[639*signs[0],128*signs[1],first,second,
                                 up*1023*signs[2],down*1023*signs[3]]
            total+=1
        # The DOS reader uses a fixed control kind and needs usable polarity
        # for every pressed action. Such a mismatch must select the fallback.
        assert not lib.encode(bytes(banks),pilot,0,0,0,not axis,0,0,0,0,words)
        struct.pack_into('<i',banks,168*pilot+20,0)
        assert not lib.encode(bytes(banks),pilot,1,0,0,axis,0,0,0,0,words)
    return total

def compare(edition,lib,baseline):
    original=Original(edition)
    uc=original.machine
    pcs={pc:match(original,baseline,pc,{}) for pc in (0x15628,0x16320,0x17f38,0x1c304,0x1c298)}
    car,bank,sp=stack+0x1000,stack+0x2300,stack+0x5000
    def integer(address,value):
        uc.mem_write(address,struct.pack('<i',value))
    integer(car+0xb4,bank)
    uc.mem_write(car+0x9c,bytes(4))
    def section(base,start,end,regs):
        for reg,v in regs:
            uc.reg_write(reg,v)
        uc.reg_write(UC_X86_REG_ESP,sp)
        stop=pcs[base]+end-base
        uc.emu_start(pcs[base]+start-base,stop,count=100)
        assert uc.reg_read(UC_X86_REG_EIP)==stop
    def floating(address):
        return struct.unpack('<f',uc.mem_read(address,4))[0]
    changes=[]
    # Observe the signed gear request at the common shift helper.
    uc.mem_write(pcs[0x1c298],b'\xc3')
    uc.hook_add(UC_HOOK_CODE,lambda u,a,s,c:changes.append(C.c_int32(u.reg_read(UC_X86_REG_EDX)).value),
                begin=pcs[0x1c298],end=pcs[0x1c298])
    cases=0
    for kind in (0,1,2):
        for sign in (-1,1):
            config=bytearray(168)
            for i in range(6):
                struct.pack_into('<i',config,i*28+20,sign)
            struct.pack_into('<i',config,64,kind)
            uc.mem_write(bank,bytes(config))
            for value in (-1023,-723,-15,0,1,315,1023):
                for right in (0,1023):
                    for up,down in [(value,0),(0,value),(value,value)]:
                        raw=(C.c_int32*6)(value,-value,value,right,up,down)
                        uc.mem_write(bank+168,bytes(raw))
                        section(0x15628,0x156e8,0x15731,[(UC_X86_REG_EDX,bank),(UC_X86_REG_ECX,car)])
                        gas=floating(car+0x1ec)
                        original.run(pcs[0x16320],car,0)
                        brake=floating(car+0x1e8)
                        section(0x17f38,0x17f64,0x17fa0,[(UC_X86_REG_EBX,bank)])
                        steer=floating(sp+0x38)
                        changes.clear()
                        section(0x1c304,0x1c36a,0x1c4bb,[(UC_X86_REG_ECX,bank),(UC_X86_REG_ESI,car)])
                        result=(C.c_float*4)()
                        lib.decode(bytes(config),raw,result)
                        # The physical stage applies the original binary32 scale
                        # after converting normalized host pedals back to words.
                        scale=C.c_float(1/1023).value
                        pedals=[C.c_float(round(v*1023)*scale).value for v in result[:2]]
                        assert pedals==[gas,brake] and result[3]==(changes or [0])[0]
                        # Digital steering uses the sign of the two-key sum.
                        # Both other kinds use the exact continuous signed value.
                        if kind==1:
                            assert (result[2]>0)-(result[2]<0)==(steer>0)-(steer<0)
                        else:
                            assert result[2]==steer
                        cases+=1
    return cases

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as temp:
        root=Path(temp)
        source=root/'controls.c'
        source.write_text(BRIDGE)
        lib=root/'controls.dylib'
        subprocess.run(['cc','-shared','-O2','-Iport/src',str(source),'-o',str(lib)],check=True)
        native=C.CDLL(str(lib))
        base=indexed('rally')
        report={name:compare(name,native,base) for name in profiles if name!='s2'}
        report['native_recording_cases']=check_recording(native)
    destination=Path('build/verification/rally-f4/control-polarity.json')
    destination.write_text(json.dumps(report,indent=2)+'\n')
    print(report)
