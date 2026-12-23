"""Read actual STARTL replay records during a keyboard-driven race in DOSBox-X."""
import json
from pathlib import Path
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_spring_reference import capture


def sample(output, base, cmd, arm, wait, read, word):
    # Resolve the relocated data operands in the running recording and allocation routines.
    player_id = word(base + 0x3dd30)
    player_array = word(base + 0x3dd7e)
    index = word(base + 0x3dd43)
    clock = word(base + 0x3dd65)
    mode = word(word(base + 0x280e0))
    buffer = word(base + (0x3dd56 if mode == 4 else 0x3dd5d))
    capacity = word(base + 0x3db6a)
    after_record = 0x3ddf4
    arm(after_record)
    wait([after_record])
    samples = {}
    for label, keys in [('idle', ()), ('throttle', ('UP',)), ('brake', ('DOWN',)),
                        ('left', ('LEFT',)), ('right', ('RIGHT',)), ('both', ('UP', 'LEFT'))]:
        cmd('EXEC BPDEL *')
        for key in keys:
            cmd(f'EXEC REFKEY {key} 1')
        cmd('EXEC RUN')
        time.sleep(.6)
        cmd('BREAK')
        arm(after_record)
        wait([after_record])
        count = word(index)
        assert 0 < count < word(capacity) // (2 if mode == 4 else 1)
        raw = read(word(buffer) + (count - 1) * 32, 32)
        pilot = word(player_id)
        controls = read(word(player_array + pilot * 0xcc8) + 0xa8, 24)
        assert raw == read(clock, 8) + controls
        samples[label] = dict(count=count, clocks=struct.unpack('<2f', raw[:8]),
                              controls=struct.unpack('<6I', controls))
        for key in keys:
            cmd(f'EXEC REFKEY {key} 0')
    expected = {'idle': (), 'throttle': (0,), 'brake': (1,), 'left': (2,), 'right': (3,), 'both': (0, 2)}
    for label, pressed in expected.items():
        assert samples[label]['controls'] == tuple(1023 if i in pressed else 0 for i in range(6))
    assert word(capacity) == 93750
    # Capture the exact inputs to the DOS writer (0x29f14), including the complete
    # controller descriptions and the saved race setup selected at race entry.
    header = struct.pack('<II', count, pilot)
    for operand, size in [(0x29f84, 168), (0x29fa8, 168), (0x29f5b, 380)]:
        header += read(word(base + operand), size)
    (output/'recording-buffer.bin').write_bytes(header + read(word(buffer), count * 32))
    result = dict(executable='STARTL', mode=struct.unpack_from('<i',header,344+0x120)[0],
                  capacity=word(capacity), samples=samples)
    (output/'records.json').write_text(json.dumps(result, indent=2)+'\n')
    print(result)


def menu_race(selected,mode,output,tmp,base,cmd,arm,wait,read,word,key,active):
    for _ in range(12):
        if word(active)==selected:
            break
        key('RIGHT')
    assert word(active)==selected
    cmd('BREAK')
    site=0x3ddf4 if mode==4 else 0x23eb9
    arm(site)
    for _ in range(70):
        if f'\n160 {base+site:x}\n' in cmd('EXEC EV CS EIP'):
            break
        key('ENTER')
    wait([site])
    assert word(word(base+0x280e0))==mode
    sample(output,base,cmd,arm,wait,read,word)


if __name__ == '__main__':
    parser = arguments()
    parser.add_argument('--pro-track', type=int, choices=(6, 7), default=6)
    parser.set_defaults(fresh_profile=False)
    parser.add_argument('--championship',action='store_true',help='capture the first round of a fresh league')
    parser.add_argument('--time-attack',action='store_true',help='capture the live driver in the separate Time Attack recording buffer')
    parser.add_argument('--ghost',type=Path,help='mount an ATTACKn.RPL in the isolated DOS replay directory')
    parser.add_argument('--championship-laps', type=int, choices=(1,3,5,10),
                        help='set the Options lap count in an isolated DOS profile before starting the league')
    args=parser.parse_args()
    if args.ghost and not args.time_attack:
        parser.error('--ghost requires --time-attack')
    if args.time_attack and (args.championship or args.championship_laps):
        parser.error('Select one race mode')
    if args.championship or args.championship_laps or args.time_attack:
        from functools import partial
        args.pro_track=None
        choice=None
        if args.championship_laps:
            from verify_rally_dos_profile_routes import crypt
            profile=bytearray(crypt((args.guest/'SR/CONFIG/CHOICE.DAT').read_bytes(),False))
            struct.pack_into('<I',profile,0x40,(1,3,5,10).index(args.championship_laps))
            choice=crypt(profile,True)
        args.fresh_profile=choice is None
        capture(args,main_probe=partial(menu_race,2,4) if args.time_attack else partial(menu_race,1,2),
                choice=choice,replay=args.ghost)
    else:
        capture(args,arcade_probe=sample)
