"""Run the original Rally camera validation and selection for each executable."""
import ctypes
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EDX
from rally_f0_page_routes import profiles
from verify_rally_camera_variants import PROFILES
from verify_rally_car import Original


def compare(name, library):
    image=Path(profiles[name]['image']).read_bytes()
    digest=hashlib.sha256(image).hexdigest()
    assert digest==profiles[name]['image_sha256']
    sig=bytes.fromhex('f6c780750ef6c7047510')
    assert image.count(sig)==1
    selector=image.index(sig)-6
    value=lambda at:struct.unpack_from('<I',image,at)[0]
    mode=value(selector+2)
    saved=value(selector+0x22)
    valid=b'\xa1'+struct.pack('<I',saved)+bytes.fromhex('83f8020f82')
    assert image.count(valid)==1
    start=image.index(valid)
    battle=b'\xf6\x05'+struct.pack('<I',mode)+b'\x40\x74'
    split=image.rindex(battle,start,selector)
    machine=Original(image)
    count=0
    for flags, view in itertools.product((1,2,4,0x40,0x80,0x101,0x102,0x104,0x140,0x184,0x180),
                                         (-1,0,1,2,3,4,5,6,7,0x7fffffff)):
        machine.i(mode,flags)
        machine.i(saved,view)
        machine.run(start,start+0x1c)
        if flags&0x40:
            machine.run(split,split+0x1c)
            original=machine.geti(saved)
        else:
            machine.run(selector,selector+0x2b)
            original=machine.u.reg_read(UC_X86_REG_EDX)
        assert original==library.view(flags,view),(name,flags,view,original,library.view(flags,view))
        count+=1
    clear_key=bytes.fromhex('b857000000e8')
    assert image.count(clear_key)==1
    entry=image.index(clear_key)-0x5a
    assert image[entry:entry+2]==b'\x80\x3d'
    key=value(entry+2)
    mode_high=value(entry+11)
    pilot=value(entry+0x14)
    flags_address=value(entry+0x1e)
    cameras=value(entry+0x27)
    roster=value(entry+0x51)
    drivers=value(entry+0x36)
    active=value(entry+0x43)
    follow_cases=0
    machine.i(cameras,machine.CAR)
    machine.i(pilot,0)
    for entrants in (1,2,6):
        machine.i(drivers,entrants)
        for attached,flags,blocked,pressed in itertools.product(range(entrants),(1,4,0x101,0x104),(0,1),(0,1)):
            for idx in range(entrants):
                machine.i(roster+idx*0xcc8,idx)
            machine.i(active,attached)
            machine.i(machine.CAR+0xadc,roster+attached*0xcc8)
            machine.i(machine.CAR+0x24,12)
            machine.i(mode_high-1,flags)
            machine.u.mem_write(key,bytes([pressed]))
            machine.u.mem_write(flags_address,bytes([blocked]))
            machine.run(entry,entry+0x64)
            next_target=library.follow(flags,blocked,attached,entrants) if pressed else -1
            expected=attached if next_target<0 else next_target
            assert machine.geti(active)==expected and machine.geti(machine.CAR+0xadc)==roster+expected*0xcc8
            assert machine.geti(machine.CAR+0x24)==(12 if next_target<0 else -1)
            follow_cases+=1
    request=entry-(0x255bd-0x25562)
    assert image[request:request+2]==b'\xf6\x05' and value(request+2)==mode
    machine=Original(image)
    machine.i(cameras,machine.CAR)
    clock_addr=value(request+0xb)
    elapsed_addr=value(request+0x32)
    timer_cases=0
    for mode_flags,second,delta in itertools.product((1,0x80),(0,10,20,60,120),(.0000001,.01,.04,.3)):
        for offset in (-.001,0,.001,delta,.999,1.001):
            clock=ctypes.c_float(second+offset).value
            elapsed=ctypes.c_float(delta).value
            machine.i(mode,mode_flags)
            machine.f(clock_addr,clock)
            machine.f(elapsed_addr,elapsed)
            machine.i(machine.CAR+0xae8,0)
            machine.run(request,entry)
            assert machine.geti(machine.CAR+0xae8)==bool(mode_flags&0x80 and library.request(clock,elapsed)),(name,clock,elapsed)
            timer_cases+=1
    return dict(validation=hex(start),battle=hex(split),selection=hex(selector),cases=count,follow_entry=hex(entry),
                follow_cases=follow_cases,timer_cases=timer_cases,image_sha256=digest)


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        library=Path(tmp)/'initial.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',library],check=True,
                       input='#include "screamerrally/sr_race_camera.h"\n#include "screamerrally/sr_race_trackside.h"\nint request(float c,float e){return rally_trackside_request(c,e);}\nint view(unsigned m,int s){return rally_camera_initial_view(m,s);}\nint follow(unsigned m,unsigned f,int c,int n){return rally_camera_replay_target(m,f,c,n);}',text=True)
        native=ctypes.CDLL(str(library))
        native.request.argtypes=[ctypes.c_float,ctypes.c_float]
        rows={name:compare(name,native) for name,*_ in PROFILES}
    output=Path('build/verification/rally-f2/camera-initial.json')
    output.parent.mkdir(exist_ok=True,parents=True)
    output.write_text(json.dumps(rows,indent=2)+'\n')
    print({name:row['cases'] for name,row in rows.items()})
