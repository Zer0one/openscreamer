#!/usr/bin/env python3
"""Bind stored 4x4 face channels and decode the sampled original GL texels.

No guest execution or graphics ownership. Native snapshots are optional
validation inputs taken before the original HUD renders a clean Defender.
"""
from __future__ import annotations

import argparse
from contextlib import ExitStack
import hashlib
import json
import math
from pathlib import Path
import struct

from s4x4_cod import CodArchive, CodError, CodOverlay
from s4x4_model import analyze_part, face_uvs, gl_face_uvs, ModelPart
from s4x4_texture import describe_texture

# GL calls only: 0x4b22c0 also loads a distinct software texture list.
def defender_materials(colour: str, driver: str, codriver: str) -> dict[int, str]:
    prefix = 'car/Land_Rover_Defender/Single/txt/'
    return {0: prefix+'t1.tex', 1: prefix+colour+'/t9.tex',
            2: prefix+colour+'/t10.tex', 3: prefix+'t4.tex',
            4: driver, 5: codriver}


def gl_texels(data: bytes, fmt: int) -> bytes:
    """Normal-colour expansion used by GOG 0x403a20 (not Glide expansion).

    In particular format 8 has alpha >> 1 and unreplicated channel bits.
    Format 12 has a separate, unusual original routine and is not inferred.
    """
    result = bytearray()
    if fmt == 2:
        for alpha in data:
            result.extend((255, 255, 255, alpha))
        return bytes(result)
    if fmt not in (8, 10, 11) or len(data) % 2:
        raise CodError('unsupported GL texel format or incomplete u16 texel')
    for value, in struct.iter_unpack('<H', data):
        if fmt == 8:
            low, high = value & 255, value >> 8
            rgba = (low & 0xe0, (low & 0xfc) << 3 & 255,
                    low << 6 & 255, high >> 1)
        elif fmt == 10:
            rgba = (value >> 8 & 0xf8, value >> 5 << 2 & 255,
                    value << 3 & 255, 255)
        else:
            rgba = (value >> 10 << 3 & 255, value >> 5 << 3 & 255,
                    value << 3 & 255, 255 if value & 0x8000 else 0)
        result.extend(rgba)
    return bytes(result)


def decode_gl_base(data: bytes) -> tuple[int, int, bytes]:
    description = describe_texture(data)
    if description['status'] != 'valid_tight_mips':
        raise CodError('texture does not have bounded tight mip ranges')
    mip = description['mips'][0]
    pixels = gl_texels(data[mip['file_offset']:mip['file_offset']+mip['bytes']],
                       description['header']['format'])
    return mip['width'], mip['height'], pixels


def validate_native_part(part: ModelPart, vertices: bytes, faces: bytes,
                         scale: float, centroid: tuple[float, ...],
                         translation: tuple[float, ...], texture_base: int) -> dict:
    if len(vertices) != len(part.positions)*52 or len(faces) != len(part.faces)*48:
        raise CodError('native body snapshot count or stride differs from the decoded part')
    if part.material_ids is None:
        raise CodError('native validation requires material IDs')
    if not all(math.isfinite(v) for v in (scale, *centroid, *translation)):
        raise CodError('non-finite native model transform')
    vertex_error = 0.0
    for i, position in enumerate(part.positions):
        actual = struct.unpack_from('<3f', vertices, i*52+4)
        if not all(math.isfinite(v) for v in actual):
            raise CodError('non-finite native vertex')
        expected = tuple((position[k]-centroid[k])*scale+translation[k] for k in range(3))
        vertex_error = max(vertex_error, max(abs(a-b) for a, b in zip(actual, expected)))
    bad_uv, bad_indices, bad_material, swaps = [], [], [], 0
    for i, triangle in enumerate(part.faces):
        record = struct.unpack_from('<2I3I6fI', faces, i*48)
        indices, us, vs, material = record[2:5], record[5:8], record[8:11], record[11]
        if not all(math.isfinite(v) for v in (*us, *vs)):
            raise CodError('non-finite native UV')
        if indices == triangle:
            order = (0, 1, 2)
        elif indices == (triangle[0], triangle[2], triangle[1]):
            order = (0, 2, 1)
            swaps += 1
        else:
            bad_indices.append(i)
            continue
        uv = face_uvs(part, i)
        if any(abs(actual-expected) > 1e-6 for j, k in enumerate(order)
               for actual, expected in zip((us[j], vs[j]), uv[k])):
            bad_uv.append(i)
        expected_material = part.material_ids[i]+texture_base
        if part.material_ids[i] == 3:
            expected_material |= 0x1000
        if material != expected_material:
            bad_material.append(i)
    return dict(vertices=len(part.positions), faces=len(part.faces), winding_swaps=swaps,
                maximum_position_error=vertex_error, position_tolerance=1e-4,
                bad_indices=bad_indices, bad_uv=bad_uv, bad_material=bad_material,
                texture_base=texture_base,
                verified=not (bad_indices or bad_uv or bad_material) and vertex_error <= 1e-4)


def validate_texel_reference(directory: Path) -> list[dict]:
    """Compare every possible u16 value with outputs of the original routines."""
    raw = struct.pack('<65536H', *range(65536))
    results = []
    for fmt in (8, 10, 11):
        expected = gl_texels(raw, fmt)
        if fmt == 10:
            expected = b''.join(expected[i:i+3] for i in range(0, len(expected), 4))
        path = directory / (f'original-{fmt}'+('.rgb' if fmt == 10 else '.rgba'))
        actual = path.read_bytes()
        if actual != expected:
            raise CodError(f'original decoder reference differs for format {fmt}')
        results.append(dict(format=fmt, values=65536, verified=True,
                            original_sha256=hashlib.sha256(actual).hexdigest()))
    return results


def self_test() -> list[str]:
    assert gl_texels(b'\xff\xff', 8) == bytes((224,224,192,127))
    assert gl_texels(b'\xff\xff', 10) == bytes((248,252,248,255))
    assert gl_texels(b'\xff\x7f\xff\xff', 11) == bytes((248,248,248,0,248,248,248,255))
    assert gl_texels(b'\x00\xff', 2) == bytes((255,255,255,0,255,255,255,255))
    p = ModelPart(((0.,0.,0.),(1.,0.,0.),(0.,0.,1.)), ((0,1,2),),
                  ((0.,1.,2.,3.,4.,5.),), (3,))
    assert gl_face_uvs(p, 0) == ((4.,-4.),(2.,-2.),(0.,0.))
    vertices = b''.join(struct.pack('<I3f9I', 0, *v, *([0]*9)) for v in p.positions)
    faces = struct.pack('<5I6fI', 3,0,0,2,1,4,0,2,5,1,3,0x100b)
    good = validate_native_part(p,vertices,faces,1,(0,0,0),(0,0,0),8)
    assert good['verified'] and good['winding_swaps'] == 1
    corrupt = bytearray(faces);struct.pack_into('<f',corrupt,20,9)
    assert not validate_native_part(p,vertices,corrupt,1,(0,0,0),(0,0,0),8)['verified']
    for data, fmt in [(b'\0',10),(b'\0\0',12)]:
        try:
            gl_texels(data,fmt)
        except CodError:
            pass
        else:
            raise AssertionError('invalid texel input accepted')
    return ['original GL channel expansion and alpha', 'joint index/UV winding reversal',
            'glass flag and texture base', 'corrupt UV and invalid texels rejected']


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives', nargs='+', type=Path)
    parser.add_argument('--native', type=Path, required=True)
    parser.add_argument('--part', default='car/Land_Rover_Defender/Single/00/')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--texel-reference', type=Path,
                        help='optional original GOG decoder output from verify_s4x4_assets.py')
    args = parser.parse_args()
    with ExitStack() as stack:
        resources = CodOverlay([stack.enter_context(CodArchive(path)) for path in args.archives])
        metadata, part = analyze_part(resources, args.part)
        if part is None:
            raise CodError(f'cannot decode selected part: {metadata}')
        transform = struct.unpack('<14f',(args.native/'body.transform').read_bytes())
        base, = struct.unpack('<I',(args.native/'texture.base').read_bytes())
        report = validate_native_part(part, (args.native/'body.vertices').read_bytes(),
                                      (args.native/'body.faces').read_bytes(), transform[12],
                                      transform[:3],transform[3:6],base)
        report.update(self_tests=self_test(),part=args.part,sources=metadata['sources'],
                      original_loaders=['GOG 0x4aedc0 body','GOG 0x4b1740 wheel',
                                        'GOG 0x4b22c0 GL material sequence'])
        if args.texel_reference:
            report['original_texel_enumeration'] = validate_texel_reference(args.texel_reference)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({key:report[key] for key in ('verified','faces','winding_swaps','maximum_position_error')}))
    if not report['verified']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
