#!/usr/bin/env python3
"""Describe original 4x4 texture headers and bounded tight mip ranges.

A preview optionally calls the existing POD Glide texel decoder. That preview
uses Glide format expansion and does not certify the original OpenGL output.
"""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import ExitStack
import ctypes
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import zlib

from s4x4_cod import CodArchive, CodError, CodOverlay

HEADER = struct.Struct('<5I')
SUPPORTED_BPP = {2: 1, 8: 2, 10: 2, 11: 2, 12: 2}
LOD_DIMENSIONS = (256, 128, 64, 32, 16, 8, 4, 2, 1)
ASPECT_WIDTH = (256, 256, 256, 256, 128, 64, 32)
ASPECT_HEIGHT = (32, 64, 128, 256, 256, 256, 256)


def texture_extent(lod: int, aspect: int) -> tuple[int, int]:
    if not 0 <= lod <= 8 or not 0 <= aspect <= 6:
        raise CodError('texture LOD or aspect is outside its observed table')
    scale = LOD_DIMENSIONS[lod]
    return max(1, ASPECT_WIDTH[aspect] * scale // 256), max(1, ASPECT_HEIGHT[aspect] * scale // 256)


def describe_texture(data: bytes, pod: PodTexture | None = None) -> dict:
    if len(data) < HEADER.size:
        raise CodError('texture is missing its five-u32 header')
    small, large, aspect, fmt, declared = HEADER.unpack_from(data)
    if small < large or small > 8 or aspect > 6:
        raise CodError('invalid texture LOD range or aspect')
    width, height = texture_extent(large, aspect)
    payload = len(data) - HEADER.size
    result = dict(header=dict(small_lod=small, large_lod=large, aspect=aspect,
                              format=fmt, declared_payload_bytes=declared),
                  bytes=len(data), payload_bytes=payload,
                  declared_payload_matches=declared == payload,
                  base_width=width, base_height=height,
                  supported_original_decoder_format=fmt in SUPPORTED_BPP)
    if fmt not in SUPPORTED_BPP:
        result.update(status='unsupported_original_decoder_format', mips=None,
                      tight_payload_matches=None, pod_rounded_payload_bytes=None)
        return result
    cursor = HEADER.size
    rounded = 0
    mips = []
    for lod in range(large, small + 1):
        w, h = texture_extent(lod, aspect)
        if pod is not None and pod.extent(lod, aspect) != (w, h):
            raise CodError('POD extent disagrees with the observed LOD/aspect table')
        count = w * h * SUPPORTED_BPP[fmt]
        mips.append(dict(lod=lod, width=w, height=h, file_offset=cursor, bytes=count,
                         fully_present=cursor <= len(data) and count <= len(data) - cursor))
        cursor += count
        rounded += (count + 7) & ~7
    expected = cursor - HEADER.size
    anomalies = []
    if declared != payload:
        anomalies.append('declared payload byte count differs from stored bytes')
    if expected != payload:
        anomalies.append('tight mip byte count differs from stored bytes')
    result.update(status='valid_tight_mips' if not anomalies else 'layout_anomaly',
                  bytes_per_pixel=SUPPORTED_BPP[fmt], mips=mips,
                  expected_tight_payload_bytes=expected, tight_payload_matches=expected == payload,
                  pod_rounded_payload_bytes=rounded,
                  pod_rounding_extra_bytes=rounded - expected, anomalies=anomalies)
    if pod is not None:
        result['pod_size_helper_matches_rounded_description'] = pod.rounded_bytes(small, large, aspect, fmt) == rounded
    return result


class PodTexture:
    """Call the owning POD helper source through a private compiled library."""

    def __init__(self, source: Path, output: Path):
        source = source.resolve()
        header = source.with_suffix('.h')
        license_path = source.parents[2] / 'LICENSE'
        output.mkdir(parents=True, exist_ok=True)
        library = output / ('libpod_texture_preview.dylib' if sys.platform == 'darwin' else 'libpod_texture_preview.so')
        compiler = shutil.which('cc')
        if compiler is None:
            raise RuntimeError('a C compiler is needed for the selected POD helper')
        mode = '-dynamiclib' if sys.platform == 'darwin' else '-shared'
        command = [compiler, mode, '-O2', '-fPIC', '-I', str(source.parent), str(source), '-o', str(library)]
        subprocess.run(command, check=True, capture_output=True, text=True)
        self.library = ctypes.CDLL(str(library.resolve()))
        self.library.pod_glide_texture_extent.argtypes = [ctypes.c_uint, ctypes.c_uint,
                                                        ctypes.POINTER(ctypes.c_uint), ctypes.POINTER(ctypes.c_uint)]
        self.library.pod_glide_texture_extent.restype = ctypes.c_int
        self.library.pod_glide_texture_bytes.argtypes = [ctypes.c_uint] * 4 + [ctypes.POINTER(ctypes.c_uint)]
        self.library.pod_glide_texture_bytes.restype = ctypes.c_int
        self.library.pod_glide_texture_texel.argtypes = [ctypes.c_uint, ctypes.c_uint, ctypes.POINTER(ctypes.c_uint32)]
        self.library.pod_glide_texture_texel.restype = ctypes.c_uint32
        self.provenance = dict(source=str(source), source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                               header=str(header), header_sha256=hashlib.sha256(header.read_bytes()).hexdigest(),
                               license=str(license_path), license_sha256=hashlib.sha256(license_path.read_bytes()).hexdigest(),
                               license_identifier='MIT', library=str(library.resolve()), compiler_command=command)
        # Retain the complete required licence notice with the private artifact.
        shutil.copy2(license_path, output / 'POD-texture-LICENSE.txt')

    def extent(self, lod: int, aspect: int) -> tuple[int, int]:
        width, height = ctypes.c_uint(), ctypes.c_uint()
        if self.library.pod_glide_texture_extent(lod, aspect, ctypes.byref(width), ctypes.byref(height)):
            raise CodError('POD rejected texture extent')
        return width.value, height.value

    def rounded_bytes(self, small: int, large: int, aspect: int, fmt: int) -> int:
        value = ctypes.c_uint()
        if self.library.pod_glide_texture_bytes(small, large, aspect, fmt, ctypes.byref(value)):
            raise CodError('POD rejected texture size parameters')
        return value.value

    def rgba(self, value: int, fmt: int) -> bytes:
        pixel = self.library.pod_glide_texture_texel(value, fmt, None)
        return bytes(((pixel >> 16) & 255, (pixel >> 8) & 255, pixel & 255, pixel >> 24))


def write_preview(path: Path, data: bytes, descriptor: dict, pod: PodTexture) -> dict:
    if descriptor['status'] != 'valid_tight_mips':
        raise CodError('preview requires a supported and complete tight mip chain')
    base = descriptor['mips'][0]
    fmt = descriptor['header']['format']
    bpp = descriptor['bytes_per_pixel']
    pixels = data[base['file_offset']:base['file_offset'] + base['bytes']]
    values = pixels if bpp == 1 else (row[0] for row in struct.iter_unpack('<H', pixels))
    rgba = b''.join(pod.rgba(value, fmt) for value in values)
    width, height = base['width'], base['height']
    rows = b''.join(b'\0' + rgba[row * width * 4:(row + 1) * width * 4] for row in range(height))
    def chunk(kind: bytes, payload: bytes) -> bytes:
        return struct.pack('>I', len(payload)) + kind + payload + struct.pack('>I', zlib.crc32(kind + payload))
    png = b'\x89PNG\r\n\x1a\n'
    png += chunk(b'IHDR', struct.pack('>2I5B', width, height, 8, 6, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)
    return dict(path=str(path.resolve()), width=width, height=height, format=fmt,
                sha256=hashlib.sha256(png).hexdigest(), rgba_sha256=hashlib.sha256(rgba).hexdigest(),
                scope='Base-level POD Glide expansion preview; original OpenGL channel shifts and whole-frame rendering remain unverified')


def self_test() -> list[str]:
    payload = bytes(174762)
    complete = HEADER.pack(8, 0, 3, 10, len(payload)) + payload
    result = describe_texture(complete)
    assert result['status'] == 'valid_tight_mips'
    assert len(result['mips']) == 9 and result['mips'][0]['width'] == 256
    assert result['mips'][-1]['width'] == 1 and result['mips'][-1]['bytes'] == 2
    assert result['pod_rounding_extra_bytes'] == 6
    truncated = describe_texture(complete[:-1])
    assert truncated['status'] == 'layout_anomaly' and not truncated['mips'][-1]['fully_present']
    mismatch = describe_texture(HEADER.pack(0, 0, 3, 2, 5) + bytes(65536))
    assert mismatch['tight_payload_matches'] and not mismatch['declared_payload_matches']
    unsupported = describe_texture(HEADER.pack(0, 0, 3, 3, 65536) + bytes(65536))
    assert unsupported['status'] == 'unsupported_original_decoder_format'
    for data in [b'\0' * 19, HEADER.pack(0, 1, 3, 10, 0),
                 HEADER.pack(9, 0, 3, 10, 0), HEADER.pack(8, 0, 7, 10, 0)]:
        try:
            describe_texture(data)
        except CodError:
            pass
        else:
            raise AssertionError('invalid texture header accepted')
    return ['full 256-to-1 tight RGB16 chain', 'six-byte difference from POD per-level alignment',
            'truncated final mip detected', 'declared payload size checked independently',
            'unsupported original format retained explicitly', 'four invalid header fixtures']


def evidence_provenance(directory: Path) -> list[dict]:
    sources = []
    for stem in ['tex-file-decoder', 'texture-dimension-tables']:
        path = directory / (stem + '.json')
        raw = path.read_bytes()
        envelope = json.loads(raw)
        observations = [json.loads(block['text']) for block in envelope['response']['result']['content']
                        if block['type'] == 'text']
        sources.append(dict(path=str(path.resolve()), sha256=hashlib.sha256(raw).hexdigest(),
                            original_request=envelope['params'],
                            evidence_ids=[e['evidence_id'] for e in observations],
                            subjects=[e.get('subject') for e in observations]))
    return sources


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives', nargs='+', type=Path, help='explicit low-to-high archive precedence')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--evidence-dir', type=Path)
    parser.add_argument('--pod-source', type=Path, help='compile the selected existing POD glide_texture.c')
    parser.add_argument('--preview', type=Path, help='write one PNG using the compiled POD decoder')
    parser.add_argument('--texture', default='car/Jeep_Cj7/Single/Txt/t12.tex', help='resource name for the preview')
    args = parser.parse_args()
    if args.preview and not args.pod_source:
        parser.error('--preview requires --pod-source')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    pod = PodTexture(args.pod_source, args.output.parent / 'pod-texture-helper') if args.pod_source else None
    results = []
    preview = None
    with ExitStack() as stack:
        archives = [stack.enter_context(CodArchive(path)) for path in args.archives]
        resources = CodOverlay(archives)
        names = sorted({entry.name for archive in archives for entry in archive.entries.values()
                        if entry.name.lower().endswith('.tex')})
        for name in names:
            archive, entry = resources.resolve(name)
            data = archive.read(entry.name)
            try:
                descriptor = describe_texture(data, pod)
            except CodError as error:
                descriptor = dict(status='invalid_header', error=str(error))
            result = dict(resource=entry.name, archive=str(archive.path), bytes=len(data),
                          sha256=hashlib.sha256(data).hexdigest())
            result.update(descriptor)
            results.append(result)
            if args.preview and name.casefold() == args.texture.casefold():
                preview = write_preview(args.preview, data, descriptor, pod)
                preview['resource'] = entry.name
        if args.preview and preview is None:
            parser.error(f'preview texture not found: {args.texture!r}')
    report = dict(scope='Original texture header and tight-mip structural validation; optional owning POD helper preview',
                  supported_original_decoder_formats=SUPPORTED_BPP,
                  dimension_tables=dict(lod=LOD_DIMENSIONS, aspect_width=ASPECT_WIDTH, aspect_height=ASPECT_HEIGHT),
                  self_tests=self_test(), cases=results,
                  summary=dict(textures=len(results), statuses=dict(Counter(r['status'] for r in results)),
                               format_counts=dict(Counter(r['header']['format'] for r in results if 'header' in r)),
                               declared_payload_mismatches=sum(not r['declared_payload_matches'] for r in results if 'header' in r),
                               pod_rounding_differences=sum(bool(r.get('pod_rounding_extra_bytes')) for r in results)),
                  preview=preview,
                  limitations=['Only decoder switch formats 2,8,10,11,12 have asserted bytes-per-pixel',
                               'Mip field semantics are inferred from headers, Glide contracts and complete payload agreement',
                               'POD expands colour components to full range; original OpenGL shift expansion differs',
                               'Original OpenGL format12 conversion remains unresolved; no format12 supplied asset is assumed',
                               'No palette, material binding, scene rasterization or original-frame comparison'])
    if pod:
        report['pod_helper'] = pod.provenance
    if args.evidence_dir:
        report['source_evidence'] = evidence_provenance(args.evidence_dir)
    args.output.write_text(json.dumps(report, indent=2, allow_nan=False) + '\n')
    print(json.dumps(report['summary']))


if __name__ == '__main__':
    main()
