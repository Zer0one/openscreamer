"""Compare solo Championship setup selection with the five original initializers."""
import argparse
import ctypes
import json
import struct
import subprocess
import tempfile
from pathlib import Path

from rally_f0_replays import Original, indexed
from verify_rally_battle_grid import entries
from verify_rally_dos_profile_routes import crypt

BRIDGE = """
#include "screamerrally/sr_menu_state.h"
int player_setup(const unsigned char *disk, int slot, int out[8])
{
    rally_profile p;
    rally_choice race;
    if (!rally_profile_from_dos(&p, disk, RALLY_CHOICE_DISK_BYTES) ||
        !rally_profile_setup_select(&p, slot) ||
        !rally_championship_start(&p, p.open_league, 1) ||
        !rally_championship_next(&p, &race)) return 0;
    out[0] = race.automatic;
    out[1] = race.difficulty;
    out[2] = race.setup.steering;
    out[3] = race.setup.gearing;
    out[4] = race.setup.tyre;
    out[5] = race.setup.front_spring;
    out[6] = race.setup.rear_spring;
    out[7] = race.setup.brake_balance;
    return 1;
}
"""

STANDARD = (2, 2, -1, 2, 2, 2)


def verify(name, entry, reference, raw, native):
    dos = Original(name)
    fields = {}
    for a, b in zip(reference['relocated_operands'], dos.functions[entry]['relocated_operands'], strict=True):
        assert a['at'] == b['at']
        src, dst = int(a['target'], 16), int(b['target'], 16)
        assert fields.setdefault(src, dst) == dst
    guest = dos.machine
    offset = entry - entries['rally']
    start, end = 0x2ba81 + offset, 0x2bb6b + offset
    assert bytes(guest.mem_read(start, 5)) == bytes.fromhex('ba02000000')
    assert bytes(guest.mem_read(end, 5)) == b'\xbe' + struct.pack('<I', fields[0x12a38c])
    # Stop as the following block begins to copy names. All garage setup,
    # transmission and league-difficulty instructions run unmodified.
    guest.mem_write(end, b'\xc3')
    target = fields[0x132908]
    sentinel = struct.pack('<6i', 4, 3, 1, 0, 3, 1)
    cases = 0
    for team in range(4):
        for model in range(5):
            for manual in range(2):
                disk = bytearray(raw)
                league = (team + model + manual) % 4
                for pos, value in [(0,team), (0x20,league), (0x28,league), (0x30,6), (0x38,manual),
                                   (0xc4 + 392*team,model), (0xc8 + 392*team,1)]:
                    struct.pack_into('<i', disk, pos, value)
                for car in range(4):
                    for k in range(4):
                        n = team + 2*car + k
                        values = tuple((n+i) % (3 if i==2 else 5) for i in range(6))
                        struct.pack_into('<6i',disk,0xcc+team*392+(4*car+k)*24,*values)
                guest.mem_write(fields[0x12a388], bytes(disk))
                encoded = crypt(disk, True)
                for slot in range(1 if model==4 else 5):
                    guest.mem_write(target, bytes(380))
                    for i in range(6):
                        guest.mem_write(target+36+44*i, sentinel)
                    guest.mem_write(target+20, struct.pack('<i',model))
                    guest.mem_write(fields[0x134960], struct.pack('<i',slot-1))
                    dos.run(start,0,0)
                    player = struct.unpack('<6i',guest.mem_read(target+36,24))
                    automatic, = struct.unpack('<i',guest.mem_read(target+28,4))
                    difficulty, = struct.unpack('<i',guest.mem_read(target+0x15c,4))
                    expected = (automatic, difficulty, *player)
                    actual = (ctypes.c_int*8)()
                    assert native(encoded, slot, actual)
                    assert tuple(actual) == expected,(name,team,model,slot,expected,tuple(actual))
                    for i in range(1,6):
                        remaining = bytes(guest.mem_read(target+36+44*i,24))
                        assert remaining == (sentinel if slot else struct.pack('<6i',*STANDARD))
                    cases += 1
    return dict(entry=hex(start), end=hex(end), cases=cases)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--choice',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    raw=crypt(args.choice.read_bytes(),False)
    reference=indexed('rally')[entries['rally']]
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp)
        source=tmp/'setup.c'
        source.write_text(BRIDGE)
        binary=tmp/'setup.dylib'
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src', source, 'port/src/screamerrally/sr_menu_state.c',
                        'port/src/screamerrally/sr_save_choice.c','-o',binary],check=True)
        native=ctypes.CDLL(str(binary)).player_setup
        native.argtypes=[ctypes.c_char_p,ctypes.c_int,ctypes.POINTER(ctypes.c_int)]
        results={name:verify(name,entry,reference,raw,native) for name,entry in entries.items()}
    args.output.write_text(json.dumps(results,indent=2)+'\n')
    print(results)


if __name__=='__main__':
    main()
