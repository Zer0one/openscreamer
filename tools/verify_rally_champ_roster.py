"""Compare the native entrant roster against the five original DOS selectors."""
import argparse
import ctypes as C
import hashlib
from itertools import product
import json
from pathlib import Path
import re
import subprocess
import tempfile

from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_OP_REG
from rally_f0_page_routes import decode, profiles
from verify_rally_car import Original


START = 0x2b0b1
LENGTH = 0x2b1f7-START
EXIT = 0x2c76c
SIGNATURE = rb'\x83\x3d....\x00\x75\x5b\x83\x3d....\x03\x75\x52\x8b\x15....'
ROSTER, MODE, LEAGUE, TEAM, UNLOCK, SKILL = 0x13291c, 0x134954, 0x12a3a8, 0x12a388, 0x12a450, 0x12a3cc
MENU_CASES = {'league_1': (0,0,0), 'league_2': (1,0,0), 'league_3': (2,0,0),
              'league_4': (3,0,0), 'fifth_car': (3,4,1)}


def locate(image, reference):
    [start] = [match.start() for match in re.finditer(SIGNATURE,image,re.S)]
    ops = list(decode.disasm(image[start:start+LENGTH],start))
    fields = {}
    exits = set()
    for a,b in zip(reference,ops,strict=True):
        assert (a.mnemonic,a.size,a.address-START) == (b.mnemonic,b.size,b.address-start)
        for left,right in zip(a.operands,b.operands,strict=True):
            assert left.type == right.type
            if left.type == X86_OP_MEM:
                assert (left.mem.base,left.mem.index,left.mem.scale) == (right.mem.base,right.mem.index,right.mem.scale)
                assert fields.setdefault(left.mem.disp,right.mem.disp) == right.mem.disp
            if left.type == X86_OP_REG:
                assert left.reg == right.reg
            if left.type == X86_OP_IMM:
                if a.mnemonic.startswith('j') and left.imm==EXIT:
                    exits.add(right.imm)
                elif a.mnemonic.startswith('j'):
                    assert left.imm-START == right.imm-start
                else:
                    assert left.imm == right.imm
    [exit_address] = exits
    return start, exit_address, fields


def check(original, reference, native):
    start, stop, fields = locate(original,reference)
    machine = Original(original)
    out = (C.c_int*6)()
    cases = 0
    live_rosters = {}
    for selected,mode,league,team,unlocked,skill in product(range(5),range(3),range(4),range(4),range(2),range(3)):
        for field,value in ((ROSTER,selected),(MODE,mode),(LEAGUE,league),(TEAM,team),(SKILL,skill)):
            machine.i(fields[field],value)
        for candidate in range(4):
            machine.i(fields[UNLOCK]+candidate*392,unlocked if candidate==team else 1-unlocked)
        machine.run(start,stop)
        assert native(out,selected,mode,league,unlocked,skill)
        expected = [machine.geti(fields[ROSTER]+index*44) for index in range(6)]
        assert list(out)==expected,(selected,mode,league,team,unlocked,skill,list(out),expected)
        if mode==0 and team==0 and skill==0:
            for case, fixture in MENU_CASES.items():
                if (league,selected,unlocked)==fixture:
                    live_rosters[case] = expected
        cases += 1
    assert live_rosters.keys()==MENU_CASES.keys()
    return dict(start=hex(start),stop=hex(stop),cases=cases,live_rosters=live_rosters)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args = parser.parse_args()
    baseline = Path(profiles['rally']['image']).read_bytes()
    ref = list(decode.disasm(baseline[START:START+LENGTH],START))
    result = {}
    with tempfile.TemporaryDirectory() as tmp:
        library = Path(tmp)/'grid.dylib'
        subprocess.run(['cc','-Iport/src','-dynamiclib','-O2','port/src/screamerrally/sr_sim_grid.c','-o',library],check=True)
        lib = C.CDLL(str(library))
        native = lib.rally_roster_models
        native.argtypes = [C.POINTER(C.c_int)]+[C.c_int]*5
        for name,p in profiles.items():
            if name=='s2':
                continue
            image = Path(p['image']).read_bytes()
            digest = hashlib.sha256(image).hexdigest()
            assert digest==p['image_sha256']
            result[name] = dict(image_sha256=digest,**check(image,ref,native))
            print(name,result[name],flush=True)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    main()
