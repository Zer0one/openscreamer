"""Read tyre smoke positions while changing the replay camera in an original Rally race."""
import json
from pathlib import Path
import struct
import tempfile

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run
from verify_rally_collision_sweep import collision_profiles
from verify_rally_fog_sequence import fixtures


def capture(args, output, tmp, base, cmd, arm, wait, read, word, fetch, index, roster):
    name = {'STRT3FX': 'rally-3dfx'}.get(args.exe, args.exe)
    image = Path('build/assessment/rally-re/rally-fixed.bin')
    entries = (0x1cd84, 0x1cf74, 0x157c4, 0x3f40c)
    _, _, addresses = list(collision_profiles(image, [] if name == 'STARTL' else [name], entries))[-1]
    absolute = lambda pc: base + addresses.get(pc, pc)
    # DOS/4GW relocates data separately from the executable code segment.
    emit, advance = absolute(0x1cd84), absolute(0x1cf74)
    camera = word(word(emit + 0x1ce97 - 0x1cd84))
    timer = word(emit + 0x1ce74 - 0x1cd84)
    object_bank = word(advance + 0x1d00a - 0x1cf74)
    events = {0: ('F4',1), 74: ('F4',0), 82: ('F3',1), 96: ('F3',0),
              98: ('F4',1), 110: ('F4',0), 113: ('F11',1), 121: ('F11',0)}
    samples = []
    objects = {}
    reply = cmd(f'EXEC REFSMOKE {emit+0x1ce72-0x1cd84:x} {absolute(0x157c4):x} {index:x} {timer:x}')
    assert 'Smoke observer ready' in reply, reply
    for frame in range(129):
        if frame in events:
            key, down = events[frame]
            reply=cmd(f'EXEC REFKEY {key} {down}')
            assert 'not recognized' not in reply, (key,reply)
        if frame >= 75:
            assert word(index) == frame
            followed = word(word(camera + 0xadc))
            view = word(camera + 0xae4)
            cars = read(roster, 6 * 0xcc8)
            if not objects:
                for c in (0,1):
                    for i in range(16):
                        obj, = struct.unpack_from('<I',cars,c*0xcc8+0x228+40*i)
                        objects[obj] = word(object_bank + obj*28)
            begin, end = min(objects.values()), max(objects.values()) + 36
            actors = read(begin, end - begin) if end-begin < 0x10000 else None
            occupants = []
            for car in (0,1):
                record = memoryview(cars)[car * 0xcc8:(car + 1) * 0xcc8]
                puffs = []
                for i in range(16):
                    offset = 0x228 + 40 * i
                    if struct.unpack_from('<I',record,offset+8)[0]:
                        obj = struct.unpack_from('<I',record,offset)[0]
                        address = objects[obj] + 8
                        published = (actors[address-begin:address-begin+28] if actors is not None
                                     else read(address,28))
                        puffs.append(dict(slot=i, stored=struct.unpack_from('<3i',record,offset+24),
                                          position=struct.unpack_from('<3i',published), phase=struct.unpack_from('<I',published,24)[0]))
                pose_offset = struct.unpack_from('<I',record,0x990)[0] - (roster + car*0xcc8)
                assert pose_offset in (0x4d8,0x994), (car,pose_offset)
                pose = record[pose_offset:]
                occupants.append(dict(car=car, pose_offset=pose_offset,
                                      pose=struct.unpack_from('<3i2f',pose),
                                      world=[struct.unpack_from('<3i',pose,0x138+wheel*0xe0) for wheel in range(2)],
                                      relative=[struct.unpack_from('<3i',pose,0x144+wheel*0xe0) for wheel in range(2)],
                                      body=struct.unpack_from('<3i',record,0x4d8),
                                      angle=struct.unpack_from('<2f',record,0x4e4), puffs=puffs))
            samples.append(dict(frame=frame, followed=followed, view=view, timer=word(timer), cars=occupants))
        if frame < 128:
            arm(fetch)
            wait([fetch])
    assert 'Smoke observer closed' in cmd('EXEC REFSMOKE')
    (output/'events.csv').write_bytes((tmp/'SMOKE.CSV').read_bytes())
    assert any(c['puffs'] for s in samples for c in s['cars'])
    (output/'smoke-views.json').write_text(json.dumps(samples)+'\n')
    print(args.exe,[(s['frame'],s['view'],s['followed']) for s in samples],flush=True)
    assert len({(s['view'],s['followed']) for s in samples}) >= 3


if __name__ == '__main__':
    parser = arguments()
    for arg in ('choice','recording'):
        parser.add_argument('--'+arg,type=Path,required=True)
    parser.set_defaults(pro_track=None,profile=None,menu_team=None,ghost=False,traffic=False,observe=False,timeout=70)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        choice, files = fixtures(Path(temp),args.choice,args.recording,(0,),records=144)
        args.replay = files[0]
        run(args,choice=choice,sample=lambda *data:capture(args,*data))
