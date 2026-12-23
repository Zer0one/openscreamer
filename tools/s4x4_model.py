#!/usr/bin/env python3
"""Decode Screamer 4x4 render-part geometry using the observed original loader.

The byte decoders have no file or graphics ownership. Positions are reordered
from file X,Z,Y to native X,Y,Z. Stored channels remain available unchanged;
face_uvs applies the corner order of the original body and wheel loaders.
"""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import ExitStack
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import struct

from s4x4_cod import CodArchive, CodError, CodOverlay


@dataclass(frozen=True)
class ModelPart:
    positions: tuple[tuple[float, float, float], ...]
    faces: tuple[tuple[int, int, int], ...]
    uv_file_order: tuple[tuple[float, ...], ...] | None = None
    material_ids: tuple[int, ...] | None = None
    corner_normals_file_order: tuple[tuple[float, ...], ...] | None = None
    face_normals_file_order: tuple[tuple[float, ...], ...] | None = None


def face_uvs(part: ModelPart, face: int) -> tuple[tuple[float, float], ...]:
    """UVs for face indices, before any joint winding reversal.

    GOG 0x4aedc0 and 0x4b1740 read the first pair into corner 2, the second
    into corner 1 and the third into corner 0 of their 48-byte face records.
    """
    if part.uv_file_order is None:
        raise CodError('render part has no UV channel')
    raw = part.uv_file_order[face]
    return (raw[4:6], raw[2:4], raw[0:2])


def gl_face_uvs(part: ModelPart, face: int) -> tuple[tuple[float, float], ...]:
    """Original GL submitters 0x401430/0x401820 invert V after face binding."""
    return tuple((u, 1.0-v) for u, v in face_uvs(part, face))


def counted_records(data: bytes, record_format: str) -> tuple[tuple, ...]:
    if len(data) < 2:
        raise CodError('render part is missing its u16 count')
    count = struct.unpack_from('<H', data)[0]
    record = struct.Struct(record_format)
    if len(data) != 2 + count * record.size:
        raise CodError('render part length differs from its declared count and stride')
    return tuple(record.iter_unpack(data[2:]))


def float_records(data: bytes | None, count: int, components: int) -> tuple[tuple[float, ...], ...] | None:
    if data is None:
        return None
    if len(data) != count * components * 4:
        raise CodError('float channel length differs from its associated face count')
    result = tuple(struct.iter_unpack('<' + 'f' * components, data))
    if any(not math.isfinite(value) for row in result for value in row):
        raise CodError('render channel contains non-finite floats')
    return result


def decode_part(vertices: bytes, faces: bytes, *, uv: bytes | None = None,
                materials: bytes | None = None, normals: bytes | None = None,
                face_normals: bytes | None = None) -> ModelPart:
    raw_positions = counted_records(vertices, '<3f')
    if any(not math.isfinite(value) for row in raw_positions for value in row):
        raise CodError('vertex positions contain non-finite floats')
    positions = tuple((x, y, z) for x, z, y in raw_positions)
    triangles = counted_records(faces, '<3H')
    if any(index >= len(positions) for triangle in triangles for index in triangle):
        raise CodError('face index is outside the vertex array')
    count = len(triangles)
    material_ids = None
    if materials is not None:
        if len(materials) != count * 2:
            raise CodError('material index length differs from face count times u16')
        material_ids = tuple(row[0] for row in struct.iter_unpack('<H', materials))
    return ModelPart(positions, triangles, float_records(uv, count, 6), material_ids,
                     float_records(normals, count, 9), float_records(face_normals, count, 3))


def channel_summary(part: ModelPart) -> dict:
    lengths = [math.sqrt(sum(value * value for value in normal))
               for row in part.corner_normals_file_order or ()
               for normal in [row[:3], row[3:6], row[6:9]]]
    face_lengths = [math.sqrt(sum(value * value for value in row))
                    for row in part.face_normals_file_order or ()]
    return dict(vertices=len(part.positions), triangles=len(part.faces),
                minimum=[min(row[axis] for row in part.positions) for axis in range(3)] if part.positions else None,
                maximum=[max(row[axis] for row in part.positions) for axis in range(3)] if part.positions else None,
                minimum_index=min((index for row in part.faces for index in row), default=None),
                maximum_index=max((index for row in part.faces for index in row), default=None),
                material_ids=dict(sorted(Counter(part.material_ids or ()).items())),
                uv_minimum=[min(row[component] for row in part.uv_file_order)
                            for component in range(6)] if part.uv_file_order else None,
                uv_maximum=[max(row[component] for row in part.uv_file_order)
                            for component in range(6)] if part.uv_file_order else None,
                corner_normal_length_range=[min(lengths), max(lengths)] if lengths else None,
                face_normal_length_range=[min(face_lengths), max(face_lengths)] if face_lengths else None,
                zero_corner_normals=sum(value == 0 for value in lengths),
                zero_face_normals=sum(value == 0 for value in face_lengths))


def write_ply(path: Path, part: ModelPart) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w') as stream:
        stream.write('ply\nformat ascii 1.0\ncomment Original render-part positions reordered XZY to XYZ\n')
        stream.write('comment Raw file-local material IDs, no texture mapping inferred\n')
        stream.write(f'element vertex {len(part.positions)}\n')
        stream.write('property float x\nproperty float y\nproperty float z\n')
        stream.write(f'element face {len(part.faces)}\nproperty list uchar uint vertex_indices\n')
        if part.material_ids is not None:
            stream.write('property ushort raw_material_id\n')
        stream.write('end_header\n')
        for position in part.positions:
            stream.write(' '.join(f'{value:.9g}' for value in position) + '\n')
        for index, face in enumerate(part.faces):
            line = '3 ' + ' '.join(str(vertex) for vertex in face)
            if part.material_ids is not None:
                line += ' ' + str(part.material_ids[index])
            stream.write(line + '\n')


def self_test() -> list[str]:
    vertices = struct.pack('<H9f', 3, 1, 2, 3, 4, 5, 6, 7, 8, 9)
    faces = struct.pack('<H3H', 1, 0, 1, 2)
    uv = struct.pack('<6f', 0, 0, 1, 0, 0, 1)
    materials = struct.pack('<H', 3)
    normals = struct.pack('<9f', 0, 0, 1, 0, 0, 1, 0, 0, 1)
    face_normals = struct.pack('<3f', 0, 0, 1)
    part = decode_part(vertices, faces, uv=uv, materials=materials,
                       normals=normals, face_normals=face_normals)
    assert part.positions == ((1, 3, 2), (4, 6, 5), (7, 9, 8))
    assert part.faces == ((0, 1, 2),) and part.material_ids == (3,)
    assert part.uv_file_order == ((0, 0, 1, 0, 0, 1),)
    assert len(part.corner_normals_file_order[0]) == 9
    assert part.face_normals_file_order == ((0, 0, 1),)
    empty = decode_part(b'\0\0', b'\0\0')
    assert empty.positions == () and empty.faces == ()
    bad_vertex = bytearray(vertices)
    struct.pack_into('<f', bad_vertex, 2, float('nan'))
    calls = [lambda: decode_part(b'\0', faces),
             lambda: decode_part(vertices + b'\0', faces),
             lambda: decode_part(vertices, faces[:-1]),
             lambda: decode_part(vertices, struct.pack('<H3H', 1, 0, 1, 3)),
             lambda: decode_part(bad_vertex, faces),
             lambda: decode_part(vertices, faces, uv=uv[:-1]),
             lambda: decode_part(vertices, faces, uv=struct.pack('<6f', 0, 0, 0, 0, 0, float('inf'))),
             lambda: decode_part(vertices, faces, materials=b'\0'),
             lambda: decode_part(vertices, faces, normals=normals[:-1]),
             lambda: decode_part(vertices, faces, face_normals=face_normals[:-1])]
    for call in calls:
        try:
            call()
        except CodError:
            pass
        else:
            raise AssertionError('malformed render-part fixture accepted')
    return ['u16 counts and exact lengths', 'file XZY to native XYZ coordinate order',
            'zero-based bounded triangle indices', 'raw face-local materials and UV order',
            'three corner normals and one face normal per triangle', 'empty part',
            f'{len(calls)} invalid count/length/index/nonfinite channel fixtures']


def analyze_part(resources: CodOverlay, prefix: str) -> tuple[dict, ModelPart | None]:
    blobs = {}
    sources = {}
    missing = []
    for filename in ['verticle.dat', 'faces.dat', 'mapcoord.dat', 'textures.dat', 'norms.dat', 'fnorms.dat']:
        name = prefix + filename
        try:
            archive, entry = resources.resolve(name)
        except KeyError:
            missing.append(filename)
            continue
        data = archive.read(entry.name)
        blobs[filename] = data
        sources[filename] = dict(resource=entry.name, archive=str(archive.path), bytes=len(data),
                                 sha256=hashlib.sha256(data).hexdigest())
    result = dict(part=prefix.rstrip('/'), sources=sources, missing_channels=missing)
    if 'verticle.dat' in missing or 'faces.dat' in missing:
        result['status'] = 'unpaired_geometry'
        return result, None
    try:
        part = decode_part(blobs['verticle.dat'], blobs['faces.dat'], uv=blobs.get('mapcoord.dat'),
                           materials=blobs.get('textures.dat'), normals=blobs.get('norms.dat'),
                           face_normals=blobs.get('fnorms.dat'))
    except CodError as error:
        result.update(status='error', error=str(error))
        return result, None
    result.update(channel_summary(part))
    result['status'] = 'valid_with_missing_channels' if missing else 'valid'
    return result, part


def evidence_provenance(path: Path) -> dict:
    raw = path.read_bytes()
    envelope = json.loads(raw)
    observations = [json.loads(block['text']) for block in envelope['response']['result']['content']
                    if block['type'] == 'text']
    return dict(path=str(path.resolve()), sha256=hashlib.sha256(raw).hexdigest(),
                original_request=envelope['params'],
                evidence_ids=[e['evidence_id'] for e in observations],
                subjects=[e.get('subject') for e in observations])


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives', nargs='+', type=Path, help='explicit low-to-high archive precedence')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--ply', type=Path, help='export the selected render part as actual triangle geometry')
    parser.add_argument('--part', default='car/Jeep_Cj7/Single', help='resource prefix for the PLY export')
    parser.add_argument('--evidence-dir', type=Path, help='retain owning REA observation identity')
    args = parser.parse_args()
    results = []
    with ExitStack() as stack:
        archives = [stack.enter_context(CodArchive(path)) for path in args.archives]
        resources = CodOverlay(archives)
        prefixes = sorted({entry.name[:-len('verticle.dat')] for archive in archives
                           for entry in archive.entries.values() if entry.name.lower().startswith('car/')
                           and entry.name.lower().endswith('/verticle.dat')})
        export_prefix = args.part.strip('/').casefold() + '/'
        exported = None
        for prefix in prefixes:
            result, part = analyze_part(resources, prefix)
            if args.ply and prefix.casefold() == export_prefix and part is not None:
                write_ply(args.ply, part)
                result['exported_geometry'] = str(args.ply.resolve())
                exported = prefix
            results.append(result)
        if args.ply and exported is None:
            parser.error(f'no decodable paired geometry at {args.part!r}')
    report = dict(scope='Original stored render-part geometry and channels; no original game execution or dynamic car assembly',
                  coordinate_order=dict(file='X,Z,Y', decoded='X,Y,Z', transformation='positions reorder (0,2,1) without scale, centering or translation'),
                  uv_order='Three pairs per face retained in file-read order; original loader stores pairs in reverse slot order',
                  normal_order='norms.dat stores three 3f vectors per face; fnorms.dat one 3f vector per face; raw component and corner order retained',
                  material_order='One u16 per face retained before runtime texture-base and special-material transformations',
                  self_tests=self_test(), cases=results,
                  summary=dict(render_parts=len(results),
                               valid=sum(r['status'] == 'valid' for r in results),
                               valid_with_missing_channels=sum(r['status'] == 'valid_with_missing_channels' for r in results),
                               unpaired_geometry=sum(r['status'] == 'unpaired_geometry' for r in results),
                               errors=sum(r['status'] == 'error' for r in results),
                               vertices=sum(r.get('vertices', 0) for r in results),
                               triangles=sum(r.get('triangles', 0) for r in results)),
                  unknowns=['Final UV corner binding and normal coordinate transformation',
                            'Runtime centering, scale, translation and dynamic component assembly',
                            'Texture payload decoding and runtime material selection'])
    if args.evidence_dir:
        report['source_evidence'] = [evidence_provenance(args.evidence_dir / (stem + '.json'))
                                     for stem in ['carvisual-loader3', 'vertex-insert', 'face-insert']
                                     if (args.evidence_dir / (stem + '.json')).is_file()]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2, allow_nan=False) + '\n')
    print(json.dumps(report['summary']))


if __name__ == '__main__':
    main()
