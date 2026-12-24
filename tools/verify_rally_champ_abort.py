"""Check Championship non-finisher scoring against the original report branch."""
import argparse
import ctypes as C
import hashlib
from itertools import permutations
import json
from pathlib import Path
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBX
from rally_f0_page_routes import decode, profiles, read
from verify_rally_car import Original


# Offsets from the resolved league-report callback and its DNF branch.
DNF_BRANCH = 0x3e
SPAN = 0x15f
SHIM = '''
#include "screamerrally/sr_menu_state.h"
int abandon(const int places[6], int points[6]) {
    rally_profile profile;
    rally_profile_init(&profile);
    if (!rally_championship_start(&profile, 0, 1) ||
        rally_championship_abandon(&profile, places) != 1) return 0;
    for (int i=0; i<6; ++i) points[i]=profile.championship.points[i];
    return profile.championship.round==1;
}
'''


def compare(name, image, abandon):
    callback = int(read('page-catalog/'+name+'-routes')['award_return']['owner'],16)
    start = callback+DNF_BRANCH
    ops = {op.address-start:op for op in decode.disasm(image[start:start+SPAN],start)}

    def field(offset, mnemonic, register, size=4):
        instruction=ops[offset]
        source=instruction.operands[1 if mnemonic=='mov' else 0]
        assert instruction.mnemonic==mnemonic and source.size==size
        assert source.mem.base==register
        return source.mem.disp

    from capstone.x86 import X86_REG_EAX, X86_REG_EBX, X86_REG_ECX
    count=field(0,'mov',0)
    rank=field(0x10,'mov',X86_REG_EBX)
    time=field(0x1c,'fld',X86_REG_EBX)
    teams=field(0x11a,'mov',X86_REG_ECX)
    points=field(0x103,'mov',X86_REG_EAX)
    original = Original(image)
    original.i(count,6)
    tested = 0
    for ranks in permutations(range(1,7)):
        for car,place in enumerate(ranks):
            original.i(rank+0xcc8*car,place)
            original.f(time+0xcc8*car,10.0*place)
            original.i(teams+44*car,0)
            original.i(teams+44*car+8,0)
            original.i(points+12*car,0)
        original.u.reg_write(UC_X86_REG_EBX,0)
        original.run(start,start+SPAN)
        expected = [original.geti(points+12*car) for car in range(6)]
        result = (C.c_int*6)()
        assert abandon((C.c_int*6)(*ranks),result)
        assert list(result)==expected and result[0]==0,(ranks,list(result),expected)
        tested += 1
    return dict(report_branch=hex(start),cases=tested)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    reports={}
    with tempfile.TemporaryDirectory() as tmp:
        source=Path(tmp)/'abandon.c'
        source.write_text(SHIM)
        library=Path(tmp)/'abandon.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'port/src/screamerrally/sr_menu_state.c',
                        'port/src/screamerrally/sr_save_choice.c','-o',library],check=True)
        native=C.CDLL(str(library))
        native.abandon.argtypes=[C.POINTER(C.c_int)]*2
        for name,profile in profiles.items():
            if name=='s2':
                continue
            image=Path(profile['image']).read_bytes()
            digest=hashlib.sha256(image).hexdigest()
            assert digest==profile['image_sha256']
            reports[name]=dict(image_sha256=digest,**compare(name,image,native.abandon))
            print(name,reports[name],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(reports,indent=2)+'\n')


if __name__=='__main__':
    main()
