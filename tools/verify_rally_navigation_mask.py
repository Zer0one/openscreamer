"""Compare the complete 0x302e0 menu input dispatcher to the native command latch."""
import ctypes as C
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_replays import Original, indexed, match, u32

SCANS=(1,28,80,72,75,77,14)
KEYS=(32,16,2,1,4,8,64)


def verify(name, native, baseline):
    original=Original(name)
    fields={}
    pc=match(original,baseline,0x302e0,fields)
    callee, = original.functions[pc]['calls']
    ref=baseline[0x3045c]['relocated_operands']
    translated=original.functions[int(callee,16)]['relocated_operands']
    for src,dst in zip(ref,translated,strict=True):
        assert src['at']==dst['at']
        before,after=int(src['target'],16),int(dst['target'],16)
        assert fields.setdefault(before,after)==after
    uc=original.machine
    uc.mem_write(fields[0x120a24],u32(1))
    held=C.c_int()
    bank=bytearray(168)
    words=(C.c_int32*6)()
    count=events=0
    def check(keys,accelerate):
        nonlocal count,events
        for key,scan in zip(KEYS,SCANS):
            uc.mem_write(fields[0x100003]-1+scan,bytes([bool(keys&key)]))
        uc.mem_write(fields[0x128f24]-8,bytes(bank))
        uc.mem_write(fields[0x128fc4],bytes(words))
        uc.mem_write(fields[0x134378],u32(held.value))
        actual=native(bytes(bank),words,keys,accelerate,C.byref(held))
        changed=original.run(pc,accelerate,0)
        expected=struct.unpack('<I',uc.mem_read(fields[0x134378],4))[0]
        assert (actual,held.value)==(expected if changed else 0,expected),(name,count,actual,held.value,expected)
        count+=1
        events+=bool(actual)
    for keys,allow in itertools.product(range(128),range(2)):
        check(keys,allow)
        check(keys,allow)
    for slot,axis,kind,polarity,sensitivity in itertools.product(range(6),range(2),range(3),(-1,1),(0,5,15)):
        bank[:]=bytes(168)
        struct.pack_into('<7i',bank,28*slot,1,axis,kind,0,0,polarity,sensitivity)
        # Multiple assignments active below the selected input ensure that
        # lower-priority slots and simultaneous keyboard events are exercised.
        if slot<5:
            struct.pack_into('<7i',bank,28*(slot+1),1,0,2,0,0,1,1)
        for i in range(6):words[i]=0
        if slot<5:words[slot+1]=1023
        for value in (0,-1153,-769,-768,-767,-385,384,385,767,768,769,1153):
            words[slot]=value
            for allow in (0,1):
                check(0,allow)
                check(48,allow)
                check(48,allow)
    return dict(entry=hex(pc),binding_reader=callee,polls=count,new_commands=events)


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/'navigation.dylib'
        src='#include "common/series/control_sampler.h"\nint nav(const rally_binding *b,const int32_t *v,unsigned keys,int gas,int *held){return rally_navigation_mask(b,v,keys,gas,held);}'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src','-x','c','-','-o',path],text=True,input=src,check=True)
        nav=C.CDLL(str(path)).nav
        nav.argtypes=[C.c_char_p,C.POINTER(C.c_int32),C.c_uint,C.c_int,C.POINTER(C.c_int)]
        base=indexed('rally')
        report={name:verify(name,nav,base) for name in ('rally','STARTH','START65L','START65H','rally-3dfx')}
    out=Path('build/verification/rally-f5/controls/navigation.json')
    out.parent.mkdir(exist_ok=True,parents=True)
    out.write_text(json.dumps(report,indent=2)+'\n')
    print(report)
