"""Screen every authored face row and animation frame for a possible VIS.TAB underflow."""
import argparse
from collections import Counter
from functools import lru_cache
import json
import math
from pathlib import Path
import struct


def word(raw, offset):
    return struct.unpack_from('<I', raw, offset)[0]


def models(path):
    raw = path.read_bytes()
    if path.suffix == '.3DX':
        yield raw
        return
    size, count = struct.unpack_from('<2I', raw)
    start = 8 + 4*count
    offsets = (*struct.unpack_from(f'<{count}I',raw,8), size)
    for begin, end in zip(offsets, offsets[1:]):
        if begin < end:
            assert start + end <= len(raw)
            yield raw[start+begin:start+end]
        else:
            assert begin == end
            yield b''


def vertex_reach(raw, block, offset, vertices, frames):
    local=struct.unpack_from('<3h',raw,vertices+offset)
    reach=math.hypot(*local)
    if not frames:return reach
    # The original frame has a Q14 rotation (first 9 shorts) and translation.
    # Include the static block pivot used in the native near-block test.
    pose=word(raw,block+12)
    pivot=struct.unpack_from('<3i',raw,pose+16)
    for m in frames:
        xyz=[sum(m[axis+3*j]*local[j] for j in range(3))/16383 + m[9+axis] - pivot[axis]
             for axis in range(3)]
        reach=max(reach,math.hypot(*xyz))
    return reach


@lru_cache(maxsize=2048)
def blocks(raw, bank):
    found=[]
    total_frames=word(raw,16)
    total_frames=total_frames if 1<total_frames<=4096 else 0
    for index in range(word(raw,20)):
        block = word(raw,24+52*bank+4*index)
        if not block:
            continue
        vertices, face_count = struct.unpack_from('<2I',raw,block+16)
        if not vertices or not face_count:
            continue
        points = word(raw,block+28)
        radius = word(raw,block)
        rows = struct.unpack_from('<16I',raw,block+40)
        faces = set()
        for row in rows:
            if row:
                cursor = block + row
                while (face := struct.unpack_from('<H',raw,cursor)[0]) != 0xffff:
                    faces.add(face)
                    cursor += 2
        assert len(faces) <= face_count
        pose=word(raw,block+12)
        frames=[]
        if total_frames and pose and pose+28+48*total_frames<=len(raw):
            frames=[struct.unpack_from('<12h',raw,pose+28+48*f) for f in range(total_frames)]
        reachable={}
        bound = 0
        for face in faces:
            corners = struct.unpack_from('<H',raw,block+face+6)[0]
            face_radius = word(raw,block+face+32)
            offsets = struct.unpack_from(f'<{corners}H',raw,block+face+8)
            for offset in offsets:
                if offset not in reachable:
                    reachable[offset]=math.ceil(vertex_reach(raw,block,offset,points,frames))
                bound=max(bound,radius+8+face_radius+reachable[offset])
        found.append((index,bound,len(frames),sum(bool(row) for row in rows)))
    return found


def measure(root):
    counts = Counter()
    exceptions = []
    for path in sorted(root.glob('*/*')):
        if path.suffix not in ('.UNR','.3DX'):
            continue
        vehicle = path.parent.name.startswith('CARS')
        for index, model in enumerate(models(path)):
            if not model:
                continue
            for bank in range(3 if vehicle else 1):
                for block, bound, frames, rows in blocks(model,bank):
                    counts['face_rows']+=rows
                    counts['animated_blocks']+=bool(frames)
                    counts['animation_frames']+=frames
                    counts['blocks'] += 1
                    # Screen for candidates with an allowance for fixed-point rotations.
                    if bound*1.01+2 > 40128:
                        exceptions.append(dict(file=str(path.relative_to(root)),object=index,
                                               bank=bank,block=block,bound=bound,frames=frames))
        counts['files'] += 1
    return dict(counts=counts,exceptions=exceptions)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--data',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args = parser.parse_args()
    result = measure(args.data)
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result['counts'],len(result['exceptions']),'blocks for follow-up')
