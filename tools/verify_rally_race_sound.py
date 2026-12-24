"""Compare road and landing voice requests with each of the five Rally executables."""
import argparse
import ctypes
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI
from rally_f0_page_routes import profiles, decode
from verify_rally_car import Original


class Cue(ctypes.Structure):
    _fields_ = [('sample', ctypes.c_int), ('volume', ctypes.c_int)]


class Road:
    def __init__(self, name):
        image = Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest() == profiles[name]['image_sha256']
        self.dos = dos = Original(image)
        # 0x19912 tests the airborne word. The caller has just pushed x87 zero.
        signature = bytes.fromhex('d89810050000dfe09e0f8391000000')
        assert image.count(signature) == 1
        self.delta = image.index(signature) - 0x19912
        self.begin = 0x300000
        target = 0x19912 + self.delta
        dos.u.mem_write(self.begin, b'\xd9\xee\xe9' + struct.pack('<i', target-self.begin-7))
        self.operands = {}
        self.events = []
        ops = decode.disasm(image[target:target+0x204], target)
        for op in ops:
            site = op.address-self.delta
            self.operands[site] = op
            if site not in (0x1993f, 0x199ad, 0x19a25, 0x19a35, 0x19a77, 0x19b00, 0x19b11):
                continue
            assert op.mnemonic == 'call'
            addr = op.operands[0].imm
            if site in (0x199ad, 0x19a77, 0x19b00):
                continue  # second call to the same service
            if site == 0x1993f:
                dos.u.mem_write(addr, b'\xc3')  # smoke has separate numeric and in-race coverage
            else:
                def capture(cpu, pc, size, data, kind=site):
                    self.events.append((kind, cpu.reg_read(UC_X86_REG_EBX), cpu.reg_read(UC_X86_REG_EDX)))
                dos.u.hook_add(UC_HOOK_CODE, capture, begin=addr, end=addr)
                dos.u.mem_write(addr, b'\xc2\x04\x00' if site==0x19a25 else b'\xc3')
        self.surface = self.operands[0x19a55].operands[1].mem.disp
        assert self.operands[0x19a0a].operands[1].mem.disp == self.surface+4
        self.mode = self.operands[0x199c0].operands[0].mem.disp
        self.listener = self.operands[0x199b6].operands[1].mem.disp
        signature = bytes.fromhex('f7c3ffffff7f7539f78610050000ffffff7f742d8b')
        assert image.count(signature) == 1
        self.landing = image.index(signature)
        call = next(op for op in decode.disasm(image[self.landing:self.landing+0x41],self.landing)
                    if op.mnemonic=='call')
        addr=call.operands[0].imm
        def impact(cpu, pc, size, data):
            self.events.append(('hit',cpu.reg_read(UC_X86_REG_EBX),cpu.reg_read(UC_X86_REG_EDX)))
        dos.u.hook_add(UC_HOOK_CODE,impact,begin=addr,end=addr)
        dos.u.mem_write(addr,b'\xc2\x08\x00')

    def request(self, grip, grounded, speed, rolling, skid, mode, entrant):
        dos=self.dos
        dos.i(self.mode,mode)
        dos.i(self.listener,0)
        dos.i(dos.CAR,entrant)
        dos.i(dos.CAR+0x6b0,3)
        dos.i(self.surface+3*36,rolling)
        dos.i(self.surface+3*36+4,skid)
        dos.f(dos.CAR+0xc38,grip)
        dos.f(dos.CAR+0x510,grounded)
        dos.f(dos.CAR+0x500,speed)
        dos.i(dos.STACK+0x28,dos.CAR)
        dos.i(dos.STACK+0x24,0)
        dos.u.reg_write(UC_X86_REG_EDI,0)
        self.events.clear()
        dos.run(self.begin,self.delta+0x19b16)
        return list(self.events)

    def land(self, before, after, mode, entrant):
        dos=self.dos
        dos.i(self.mode,mode)
        dos.i(self.listener,0)
        dos.i(dos.CAR,entrant)
        dos.f(dos.CAR+0x510,after)
        dos.u.reg_write(UC_X86_REG_ESI,dos.CAR)
        dos.u.reg_write(UC_X86_REG_EBX,struct.unpack('<I',struct.pack('<f',before))[0])
        self.events.clear()
        dos.run(self.landing,self.landing+0x41)
        return list(self.events)


def compare(ref,native):
    count=0
    for ground,grip,speed,(rolling,skid),(mode,driver) in itertools.product(
            (0.,.5,1.),(.55,.83,.88,.92999,.93,.97), (0.,9.25,49.99,50.,112.),
            ((0,0),(0,1),(3,0),(1,2),(3,3),(5,4)),
            ((0,0),(0,1),(64,0),(64,1),(64,5),(128,0))):
        events=ref.request(grip,ground,speed,rolling,skid,mode,driver)
        cue=native(grip,ground,speed,rolling,skid)
        slot=7+(driver if mode&64 else 0)
        expected=[]
        if mode&64 or (driver==0 and not mode&128):
            if cue.sample:
                expected=[(0x19a25,slot,cue.sample),(0x19a35,cue.volume,slot)]
            else:
                assert len(events)==1 and events[0][0]==0x19b11 and events[0][2]==slot,events
                count+=1
                continue
        assert events==expected,(ground,grip,speed,rolling,skid,mode,driver,events,expected)
        count+=1
    landings=0
    for before,after,mode,driver in itertools.product((0.,.25,1.),(0.,.25,1.),(0,64,128),range(6)):
        expected=[('hit',6,18)] if before==0 and after!=0 and driver==0 and not mode&128 else []
        assert ref.land(before,after,mode,driver)==expected
        landings+=1
    return dict(road_requests=count,landing_cases=landings)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        lib=Path(temp)/'road.dylib'
        source='''#include "screamerrally/sr_sim_drive.h"
rally_tyre_sound cue(float grip,float ground,float speed,int rolling,int skid){
 rally_surface surface={.rolling_sound=rolling,.skid_sound=skid};
 return rally_tyre_cue(grip,ground,speed,&surface);
}'''
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',lib],input=source,text=True,check=True)
        native=ctypes.CDLL(str(lib)).cue
        native.argtypes=[ctypes.c_float]*3+[ctypes.c_int]*2
        native.restype=Cue
        results={name:compare(Road(name),native) for name in profiles if name!='s2'}
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(results,indent=2)+'\n')
    print(results)


if __name__=='__main__':
    main()
