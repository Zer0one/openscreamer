#!/usr/bin/env python3
"""Validate cached terrain triangles against the original cell-normal builder."""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import ExitStack
import hashlib
import json
import math
from pathlib import Path
import struct

from s4x4_cod import CodArchive, CodError, CodOverlay
from s4x4_terrain import TerrainSettings, analyze_terrain, f32

CELL = struct.Struct('<3fII3fII')


def cell_triangles(row: int, column: int, settings: TerrainSettings) -> tuple[tuple[int, ...], ...]:
    """The two normals in 0x416aa0 use the NW-SE diagonal and wrap each axis."""
    width, depth = settings.width, settings.depth
    northwest = row * width + column
    northeast = row * width + (column + 1) % width
    southwest = ((row + 1) % depth) * width + column
    southeast = ((row + 1) % depth) * width + (column + 1) % width
    return (northwest, southeast, southwest), (northwest, northeast, southeast)


def face_normal(points: list[tuple[float, float, float]], triangle: tuple[int, ...]) -> tuple[float, ...]:
    a, b, c = (points[index] for index in triangle)
    u = tuple(b[k] - a[k] for k in range(3))
    v = tuple(c[k] - a[k] for k in range(3))
    normal = (f32(u[1]*v[2] - u[2]*v[1]), f32(u[2]*v[0] - u[0]*v[2]),
              f32(u[0]*v[1] - u[1]*v[0]))
    length = math.sqrt(sum(value*value for value in normal))
    if not length:
        raise CodError('degenerate cell triangle')
    return tuple(f32(value / length) for value in normal)


def validate_cells(data: bytes, points: list[tuple[float, float, float]],
                   settings: TerrainSettings) -> dict:
    settings.validate()
    count = settings.width * settings.depth
    if len(data) != count * CELL.size or len(points) != count:
        raise CodError('cell or vertex count does not match the terrain dimensions')
    if settings.width < 2 or settings.depth < 2:
        raise CodError('terrain triangles require at least two rows and columns')
    if any(not all(math.isfinite(value) for value in point) for point in points):
        raise CodError('non-finite terrain position')
    mismatches = 0
    maximum_error = 0.0
    examples = []
    materials, flags = Counter(), Counter()
    for index, record in enumerate(CELL.iter_unpack(data)):
        row, column = divmod(index, settings.width)
        for side, triangle in enumerate(cell_triangles(row, column, settings)):
            offset = side * 5
            actual = record[offset:offset+3]
            expected = face_normal(points, triangle)
            if not all(math.isfinite(value) for value in actual):
                raise CodError('non-finite cached cell normal')
            error = max(abs(a-b) for a, b in zip(actual, expected))
            maximum_error = max(maximum_error, error)
            materials[record[offset+3]] += 1
            flags[record[offset+4]] += 1
            if error > 0.000001:
                mismatches += 1
                if len(examples) < 8:
                    examples.append(dict(cell=index, row=row, column=column, side=side,
                                         triangle=triangle, expected=expected, actual=actual, error=error))
    return dict(cells=count, triangles_checked=count*2, normal_mismatches=mismatches,
                maximum_normal_error=maximum_error, materials=dict(materials), flags=dict(flags),
                examples=examples, verified=mismatches == 0)


def write_mesh(path: Path, points: list[tuple[float, float, float]], settings: TerrainSettings) -> None:
    faces = 2 * (settings.width-1) * (settings.depth-1)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w') as stream:
        stream.write(f'ply\nformat ascii 1.0\nelement vertex {len(points)}\n')
        stream.write('property float x\nproperty float y\nproperty float z\n')
        stream.write(f'element face {faces}\nproperty list uchar uint vertex_indices\nend_header\n')
        for x, y, z in points:
            stream.write(f'{x:.9g} {y:.9g} {z:.9g}\n')
        for row in range(settings.depth-1):
            for column in range(settings.width-1):
                for a, b, c in cell_triangles(row, column, settings):
                    stream.write(f'3 {a} {b} {c}\n')


def fixtures() -> list[str]:
    settings = TerrainSettings(2, 2, 3, 0.5)
    points = [(0.,0.,0.), (3.,0.5,0.), (0.,1.5,3.), (3.,2.,3.)]
    assert cell_triangles(0,0,settings) == ((0,3,2),(0,1,3))
    assert cell_triangles(1,1,settings) == ((3,0,1),(3,2,0))
    records = []
    for row in range(2):
        for column in range(2):
            left, right = (face_normal(points,t) for t in cell_triangles(row,column,settings))
            records.append(CELL.pack(*left,27,0,*right,28,0))
    raw = b''.join(records)
    assert validate_cells(raw,points,settings)['verified']
    corrupted = bytearray(raw)
    struct.pack_into('<f',corrupted,0,0.99)
    assert validate_cells(corrupted,points,settings)['normal_mismatches'] == 1
    for payload in (raw[:-1], raw+b'\0', struct.pack('<f',math.nan)+raw[4:]):
        try:
            validate_cells(payload,points,settings)
        except CodError:
            continue
        raise AssertionError('malformed cell fixture accepted')
    return ['NW-SE diagonal', 'axis wrap including final cell', 'normal and material layout',
            'incorrect normal detection', 'truncated, trailing and non-finite cell rejection']


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives',nargs='+',type=Path,help='low-to-high archive precedence')
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--ply',type=Path,help='export the first verified interior terrain mesh')
    args = parser.parse_args()
    results = []
    exported = False
    with ExitStack() as stack:
        archives = [stack.enter_context(CodArchive(p)) for p in args.archives]
        resources = CodOverlay(archives)
        names = sorted({name for archive in archives for name in archive.entries
                        if name.startswith('terrain/') and name.endswith('/demo1.height')})
        for name in names:
            metadata, points = analyze_terrain(resources,name)
            settings = TerrainSettings(**metadata['settings'])
            relative = name[len('terrain/'):-len('/demo1.height')]
            cell_name = f'cache/{relative}/demo1.cell'
            data = resources.read(cell_name)
            result = validate_cells(data,points,settings)
            result.update(terrain=relative,cell_resource=cell_name,
                          cell_sha256=hashlib.sha256(data).hexdigest(),
                          cache_sha256=metadata['cache_sha256'])
            if result['verified'] and args.ply and not exported:
                write_mesh(args.ply,points,settings)
                result['mesh_export'] = str(args.ply.resolve())
                exported = True
            results.append(result)
    report = dict(fixtures=fixtures(), original_builders=['0x416aa0','0x416890'],
                  terrains=results, verified=bool(results) and all(r['verified'] for r in results))
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(dict(verified=report['verified'],terrains=len(results),
                         mismatches=sum(r['normal_mismatches'] for r in results))))
    if not report['verified']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
