"""Replay samples from installed Rally race terrain and wall queries in each matching DOS executable."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_replays import Original, indexed, match
from rally_f0_page_routes import profiles
from verify_rally_world import MMP, UNR, TABLE, relocate_track, word


def sample_trace(path):
    counts = Counter()
    samples = {}
    previous_road = previous_wall = None
    with path.open() as trace:
        for line in trace:
            row = line.rstrip().split(',')
            frame, service, mode, x, z, hit = map(int, row[:6])
            material = int(row[10]) if service == 1 and hit else 0
            branch = (service, mode, hit, material)
            counts[branch] += 1
            bucket = samples.setdefault((frame // 100, branch), {})
            if len(bucket) < 3 and (x,z) not in bucket:
                bucket[x,z] = (row, previous_road, previous_wall)
            if (service, mode, hit) == (2, 0, 1):
                previous_road = (x, z)
            elif (service, mode, hit) == (2, 1, 1):
                previous_wall = (x, z)
    return counts, [pair for bucket in samples.values() for pair in bucket.values()]


def compare(original, fields, pcs, stem, samples):
    uc = original.machine
    data = [stem.with_suffix(ext).read_bytes() for ext in ('.MMP','.UNR')]
    mmp, table, _ = relocate_track(*data)
    blocks = [(MMP, bytes(mmp)), (UNR, data[1]), (TABLE, table)]
    for ptr, block in blocks:
        uc.mem_map(ptr, (len(block)+4095)&~4095)
        uc.mem_write(ptr, block)

    def put(key, val):
        uc.mem_write(fields[key], word(val))

    def get(key, fmt):
        return struct.unpack(fmt, uc.mem_read(fields[key], struct.calcsize(fmt)))

    def query(service, mode, x, z):
        put(0x11e4f4, x)
        put(0x11e4fc, z)
        return original.run(pcs[service-1], mode, 0)

    put(0x1134c8, MMP)
    put(0x1371d0, TABLE)
    put(0x132a48, 0)
    hits = Counter()
    for row, prev, prev_wall in samples:
        frame, service, mode, x, z, hit = map(int, row[:6])
        detail = (stem.name, frame, service, mode, x, z)
        put(0x11e510, 0)
        if prev and service == 2:
            assert query(2, 0, *prev) == 1, (detail, prev)
        put(0x11e500, 0)
        if prev_wall and service == 2 and mode:
            assert query(2, 1, *prev_wall) == 1, (detail, prev_wall)
        retained = get(0x11e510, '<I')
        assert query(service, mode, x, z) == hit, detail
        if service == 1 and hit and not mode:
            expected = (*get(0x3fe6c,'<i'), *get(0x3fe74,'<3i'), *get(0x3fec0,'<i'))
            actual = tuple(map(int, row[6:11]))
            assert expected == actual, (detail, expected, actual)
        if service == 2:
            if mode:
                assert get(0x11e510, '<I') == retained, detail
                if hit or prev_wall:
                    ptr, = get(0x11e500, '<I')
                    expected = struct.unpack('<f6i', uc.mem_read(ptr, 28))
                else:
                    expected = ()
            elif hit or prev:
                expected = (*get(0x11e504,'<f'), *get(0x11e508,'<ii'))
            else:
                expected = ()
            for ref, val in zip(expected, row[11:]):
                assert struct.pack('<f',ref) == struct.pack('<f',float(val)), (detail,ref,val)
        hits[f'{service}/{mode}/{hit}'] += 1
    for ptr, block in blocks:
        uc.mem_unmap(ptr, (len(block)+4095)&~4095)
    return dict(hits), [hashlib.sha256(b).hexdigest() for b in data]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary', 'data', 'assets', 'output'):
        parser.add_argument('--'+arg, required=True, type=Path)
    parser.add_argument('--frames', type=int, default=420)
    parser.add_argument('--wall-misses', action='store_true',
                        help='Follow the MAP2 damage-on field until it leaves the nearest wall cells.')
    args = parser.parse_args()
    if args.wall_misses:
        args.frames=2699
    baseline = indexed('rally')
    results = []
    for profile, res, colors, backend in [
            ('rally','low','256','metal'), ('STARTH','high','256','metal'),
            ('START65L','low','65k','metal'), ('START65H','high','65k','metal'),
            ('rally-3dfx','high','3dfx','metal'), ('rally-3dfx','high','3dfx','opengl')]:
        original = Original(profile)
        fields = {}
        pcs = [match(original,baseline,pc,fields) for pc in (0x21b00,0x22bfc,0x21b98,0x21d2c)]
        options = ['-renderer','3dfx'] if colors == '3dfx' else ['-colors',colors]
        for track in ((2,) if args.wall_misses else range(1,8)):
            for detail in (('H',) if args.wall_misses else ('L','H')):
                with tempfile.TemporaryDirectory() as tmp:
                    path = Path(tmp)/'world.csv'
                    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
                               OS_RALLY_RACE='1', OS_RALLY_ENTRANTS='6', OS_COND='0', OS_CAR='3',
                               OS_RALLY_RUN=str(args.frames), OS_RALLY_WORLDLOG=str(path),
                               OS_DETAIL='0' if detail=='L' else '2')
                    if args.wall_misses:
                        env.update(OS_CAR='4',OS_DIFF='0',OS_RALLY_LAPS='3')
                    cmd = [args.binary.resolve(), '-game','3','-home',tmp,'-data',args.data.resolve(),
                           '-res',res,'-backend',backend,*options, f'build/dec/MAP{track}',str(track),
                           '--shot',Path(tmp)/'race.ppm','10','850','0']
                    msg = subprocess.run(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                         text=True, timeout=120)
                    assert msg.returncode == 0, msg.stdout[-800:]
                    stem = f'MAP{track}{detail}'
                    assert f'geometry={stem} ' in msg.stdout, msg.stdout[:700]
                    counts, samples = sample_trace(path)
                    assert samples and max(int(row[0]) for row, prev, prev_wall in samples) >= args.frames-100
                    if args.wall_misses:
                        samples=[(row,road,wall) for row,road,wall in samples
                                 if int(row[1])==2 and int(row[5])==0]
                        assert any(int(row[2])==1 and wall for row,road,wall in samples), (profile,'no wall miss')
                        assert any(int(row[2])==0 and road for row,road,wall in samples), (profile,'no road miss')
                fullpath = args.assets/f'MAP{track}{1 if colors=="256" else 2}'/stem
                matched, digests = compare(original, fields, pcs, fullpath, samples)
                results.append(dict(profile=profile, backend=backend, geometry=stem,
                                    image_sha256=profiles[profile]['image_sha256'], assets_sha256=digests,
                                    calls={'/'.join(map(str,k)):v for k,v in counts.items()}, compared=matched))
            print(profile, backend, track, 'verified', flush=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(),
                                           frames=args.frames, routes=results),indent=2)+'\n')


if __name__ == '__main__':
    main()
