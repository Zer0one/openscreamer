#!/usr/bin/env python3
"""Decode 4x4 terrain positions from REA-confirmed height/cache contracts.

This exports a point cloud, with no inferred cell topology or texture mapping.
The decoding functions accept bytes and explicit settings independently of I/O.
"""
from __future__ import annotations

import argparse
from contextlib import ExitStack
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import re
import struct

from s4x4_cod import CodArchive, CodError, CodOverlay

VERTEX_STRIDE = 64
POSITION_OFFSET = 8


def f32(value: float) -> float:
    return struct.unpack('<f', struct.pack('<f', value))[0]


@dataclass(frozen=True)
class TerrainSettings:
    width: int = 256
    depth: int = 256
    spacing: int = 72
    height_scale: float = 5.25

    def validate(self) -> None:
        # The original initializer's coordinate arrays have 257 elements each.
        if not (1 <= self.width <= 257 and 1 <= self.depth <= 257):
            raise CodError('terrain dimensions exceed the original coordinate arrays')
        if self.spacing <= 0 or not math.isfinite(self.height_scale) or self.height_scale <= 0:
            raise CodError('terrain scales must be positive and finite')
        if self.spacing * max(self.width, self.depth) > 0x7fffffff:
            raise CodError('terrain coordinate multiplication exceeds signed 32-bit range')


def parse_settings(text: str) -> tuple[TerrainSettings, dict]:
    defaults = {'xsize': 256, 'ysize': 256, 'multiply1': 72.0, 'multiply2': 5.25}
    values = dict(defaults)
    occurrences = {name: [] for name in defaults}
    for line in text.splitlines():
        content = line.split(';', 1)[0].strip()
        match = re.fullmatch(r'([A-Za-z0-9_]+)\s*=\s*(.*?)\s*', content)
        if not match or match[1].lower() not in defaults:
            continue
        key = match[1].lower()
        value = float(match[2])
        if not math.isfinite(value):
            raise CodError(f'non-finite terrain setting {key}')
        occurrences[key].append(value)
        if len(set(occurrences[key])) > 1:
            raise CodError(f'ambiguous duplicate terrain setting {key}')
        values[key] = value
    for key in ['xsize', 'ysize']:
        if values[key] != int(values[key]):
            raise CodError(f'non-integer terrain dimension {key}')
    # Multiply1 is fetched as float and converted by the original __ftol.
    result = TerrainSettings(int(values['xsize']), int(values['ysize']),
                             int(f32(values['multiply1'])), f32(values['multiply2']))
    result.validate()
    metadata = dict(raw_values=values,
                    defaulted_keys=[name for name, seen in occurrences.items() if not seen],
                    duplicate_identical_keys=[name for name, seen in occurrences.items() if len(seen) > 1])
    return result, metadata


def height_positions(data: bytes, settings: TerrainSettings) -> list[tuple[float, float, float]]:
    settings.validate()
    if len(data) != settings.width * settings.depth:
        raise CodError('height byte count does not match Xsize times Ysize')
    x_center = settings.width * settings.spacing // 2
    z_center = settings.depth * settings.spacing // 2
    return [(f32(column * settings.spacing - x_center),
             f32(min(data[row * settings.width + column], 254) * settings.height_scale),
             f32(row * settings.spacing - z_center))
            for row in range(settings.depth) for column in range(settings.width)]


def cache_positions(data: bytes, settings: TerrainSettings) -> list[tuple[float, float, float]]:
    settings.validate()
    if len(data) != settings.width * settings.depth * VERTEX_STRIDE:
        raise CodError('cached vertex byte count does not match dimensions times stride 64')
    return [struct.unpack_from('<3f', data, start + POSITION_OFFSET)
            for start in range(0, len(data), VERTEX_STRIDE)]


def bounds(positions: list[tuple[float, float, float]]) -> dict:
    finite = [p for p in positions if all(math.isfinite(v) for v in p)]
    return dict(finite_vertices=len(finite), nonfinite_vertices=len(positions) - len(finite),
                minimum=[min(p[axis] for p in finite) for axis in range(3)] if finite else None,
                maximum=[max(p[axis] for p in finite) for axis in range(3)] if finite else None)


def write_ply(path: Path, positions: list[tuple[float, float, float]]) -> None:
    if any(not all(math.isfinite(v) for v in point) for point in positions):
        raise CodError('cannot export non-finite point positions')
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w') as stream:
        stream.write('ply\nformat ascii 1.0\ncomment 4x4 cached terrain positions, no faces inferred\n')
        stream.write(f'element vertex {len(positions)}\n')
        stream.write('property float x\nproperty float y\nproperty float z\nend_header\n')
        for x, y, z in positions:
            stream.write(f'{x:.9g} {y:.9g} {z:.9g}\n')


def self_test() -> list[str]:
    settings = TerrainSettings(2, 2, 3, 0.5)
    expected = [(-3.0, 0.0, -3.0), (0.0, 0.5, -3.0),
                (-3.0, 127.0, 0.0), (0.0, 127.0, 0.0)]
    assert height_positions(bytes([0, 1, 254, 255]), settings) == expected
    odd = height_positions(b'\0' * 9, TerrainSettings(3, 3, 3, 1.0))
    assert odd[0] == (-4.0, 0.0, -4.0) and odd[-1] == (2.0, 0.0, 2.0)
    raw = bytearray(4 * VERTEX_STRIDE)
    for index, point in enumerate(expected):
        struct.pack_into('<3f', raw, index * VERTEX_STRIDE + POSITION_OFFSET, *point)
    assert cache_positions(raw, settings) == expected
    defaults, metadata = parse_settings('; empty config')
    assert defaults == TerrainSettings() and len(metadata['defaulted_keys']) == 4
    explicit, metadata = parse_settings('Xsize=2\nYsize=2\nMultiply1=3.9\nMultiply2=0.5 ;comment')
    assert explicit == settings and not metadata['defaulted_keys']
    bad_calls = [lambda: height_positions(b'\0', settings),
                 lambda: cache_positions(b'\0' * 255, settings),
                 lambda: parse_settings('Xsize=258'),
                 lambda: parse_settings('Xsize=2.5'),
                 lambda: parse_settings('Multiply2=nan'),
                 lambda: parse_settings('Xsize=2\nXsize=3')]
    for call in bad_calls:
        try:
            call()
        except CodError:
            pass
        else:
            raise AssertionError('malformed fixture accepted')
    return ['corner coordinates with even and odd integer centering', '255 height clamped to 254',
            '64-byte cache record and position offsets 8/12/16', 'original config defaults',
            'explicit config, float32 scales and Multiply1 truncation',
            f'{len(bad_calls)} invalid length/config fixtures']


def analyze_terrain(resources: CodOverlay, height_name: str) -> tuple[dict, list[tuple[float, float, float]]]:
    relative = height_name[len('terrain/'): -len('/demo1.height')]
    config_name = f'terrain/{relative}/Config.cfg'
    vertex_name = f'cache/{relative}/demo1.vert'
    config_archive, _ = resources.resolve(config_name)
    config_data = resources.read(config_name)
    settings, config_metadata = parse_settings(config_data.decode('latin1'))
    height_archive, height_entry = resources.resolve(height_name)
    vertex_archive, vertex_entry = resources.resolve(vertex_name)
    height = height_archive.read(height_entry.name)
    cache = vertex_archive.read(vertex_entry.name)
    expected = height_positions(height, settings)
    actual = cache_positions(cache, settings)
    maximum = [0.0, 0.0, 0.0]
    mismatches = [0, 0, 0]
    examples = []
    for index, (left, right) in enumerate(zip(expected, actual)):
        differs = False
        for axis in range(3):
            difference = abs(left[axis] - right[axis])
            if not math.isfinite(right[axis]) or difference != 0:
                mismatches[axis] += 1
                differs = True
                if math.isfinite(difference):
                    maximum[axis] = max(maximum[axis], difference)
        if differs and len(examples) < 8:
            examples.append(dict(index=index, row=index // settings.width, column=index % settings.width,
                                 generated=list(left), cached=[v if math.isfinite(v) else str(v) for v in right]))
    raw_height_mismatches = sum(cache[i * VERTEX_STRIDE + 0x38] != value
                                for i, value in enumerate(height))
    unclamped_y_mismatches = sum(actual[i][1] != f32(value * settings.height_scale)
                                  for i, value in enumerate(height))
    cached_height_mismatches = sum(cache[i * VERTEX_STRIDE + 0x38] != min(value, 254)
                                   for i, value in enumerate(height))
    result = dict(terrain=relative, status='match' if not any(mismatches) else 'positions_differ',
                  settings=vars(settings), configuration=config_metadata,
                  config_resource=config_name, config_archive=str(config_archive.path),
                  config_sha256=hashlib.sha256(config_data).hexdigest(),
                  height_resource=height_name, height_bytes=len(height),
                  height_sha256=hashlib.sha256(height).hexdigest(),
                  cache_resource=vertex_name, cache_bytes=len(cache),
                  cache_sha256=hashlib.sha256(cache).hexdigest(), vertices=len(actual),
                  height_255_count=height.count(255), cached_height_byte_mismatches=cached_height_mismatches,
                  cached_vs_raw_height_byte_mismatches=raw_height_mismatches,
                  cached_vs_unclamped_y_mismatches=unclamped_y_mismatches,
                  difference_classification=('cache preserves raw 255 while the height generation branch clamps it to 254'
                                             if mismatches == [0, height.count(255), 0] and height.count(255)
                                             and not raw_height_mismatches and not unclamped_y_mismatches else None),
                  axis_mismatches=mismatches, maximum_absolute_axis_error=maximum,
                  cached_bounds=bounds(actual), generated_bounds=bounds(expected), examples=examples)
    return result, actual


def evidence_provenance(directory: Path) -> list[dict]:
    sources = []
    for stem in ['terrain-grid-init', 'terrain-file-loader', 'terrain-cache-loader']:
        path = directory / (stem + '.json')
        raw = path.read_bytes()
        envelope = json.loads(raw)
        for block in envelope['response']['result']['content']:
            if block['type'] != 'text':
                continue
            evidence = json.loads(block['text'])
            sources.append(dict(path=str(path.resolve()), sha256=hashlib.sha256(raw).hexdigest(),
                                evidence_id=evidence['evidence_id'],
                                original_request=envelope['params'],
                                subject=evidence.get('subject')))
    return sources


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives', nargs='+', type=Path, help='explicit low-to-high archive precedence')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--ply', type=Path, help='export the first verified finite cached point cloud')
    parser.add_argument('--evidence-dir', type=Path, help='retain identities of the owning REA observations')
    args = parser.parse_args()
    results = []
    exported = False
    with ExitStack() as stack:
        archives = [stack.enter_context(CodArchive(path)) for path in args.archives]
        resources = CodOverlay(archives)
        height_names = sorted({entry.name for archive in archives for entry in archive.entries.values()
                               if entry.name.lower().startswith('terrain/') and entry.name.lower().endswith('/demo1.height')})
        for name in height_names:
            try:
                result, positions = analyze_terrain(resources, name)
                if args.ply and not exported and result['cached_bounds']['nonfinite_vertices'] == 0:
                    write_ply(args.ply, positions)
                    result['exported_point_cloud'] = str(args.ply.resolve())
                    exported = True
            except (CodError, KeyError, ValueError, OverflowError) as error:
                result = dict(height_resource=name, status='error', error=str(error))
            results.append(result)
    report = dict(scope='REA-confirmed terrain positions and offline asset consistency; no target execution or cell topology',
                  evidence={'FUN_00412080': 'integer coordinate arrays and centering',
                            'FUN_00413720': 'Config.cfg parameters, u8 height and 255 to 254 clamp, position writes',
                            'FUN_00416660': 'raw cached vertex read, dimensions times 64'},
                  self_tests=self_test(), cases=results,
                  summary=dict(terrains=len(results), matching_positions=sum(r['status'] == 'match' for r in results),
                               differing_positions=sum(r['status'] == 'positions_differ' for r in results),
                               errors=sum(r['status'] == 'error' for r in results)),
                  unknowns=['Cell topology, vertex attributes other than position/height byte, materials, and textures',
                            'Runtime weather and dynamic terrain changes', 'Whole-scene rendering parity'])
    if args.evidence_dir:
        report['source_evidence'] = evidence_provenance(args.evidence_dir)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2, allow_nan=False) + '\n')
    print(json.dumps(report['summary']))


if __name__ == '__main__':
    main()
