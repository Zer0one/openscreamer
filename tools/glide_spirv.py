#!/usr/bin/env python3
"""
glide_spirv.py - the 3Dfx shaders for Vulkan: glide.vert and glide.frag, the ones OpenGL compiles as it
runs, made into SPIR-V words in port/src/common/glide/glide_vk_shaders.h.

  tools/glide_spirv.py    make the header again (needs glslc, of Google's shaderc)

The header is in the repository, so that building needs no shader compiler.  Run this after a change to
glide.vert, glide.frag, glide_rgb565.inc or glide_state_layout.h; the build stops if it was not.
"""
import hashlib
import re
import struct
import subprocess
import tempfile
from pathlib import Path

G = Path(__file__).resolve().parent.parent / 'port/src/common/glide'
NAMES = ('glide_state_layout.h', 'glide_rgb565.inc', 'glide.vert', 'glide.frag')


def source(name):
    """the shader with what port/CMakeLists.txt puts before it for OpenGL"""
    layout = (G / 'glide_state_layout.h').read_text()
    enum = re.search(r'enum [{][^}]+[}]', layout).group(0)
    head = ['#version 450 core', '#define GS_FLOAT_COUNT ' + re.search(r'GS_FLOAT_COUNT *= *(\d+)', layout).group(1)]
    head += re.findall(r'#define GS_[A-Z0-9_]+ [0-9]+', layout)
    head += ['#define %s %d' % (n, i) for i, n in enumerate(re.findall(r'GS_[A-Z_]+', enum))]
    return '\n'.join(head) + '\n' + (G / name).read_text().replace('#include "common/glide/glide_rgb565.inc"', (G / 'glide_rgb565.inc').read_text())


def main():
    key = hashlib.sha256(b''.join((G / n).read_bytes() for n in NAMES)).hexdigest()
    out = ['/* Made by tools/glide_spirv.py from glide.vert and glide.frag; not to be edited.', ' * sources: %s */' % key]
    with tempfile.TemporaryDirectory() as d:
        for stage in ('vert', 'frag'):
            a, b = Path(d) / ('glide.' + stage), Path(d) / stage
            a.write_text(source('glide.' + stage))
            subprocess.run(['glslc', '--target-env=vulkan1.0', '-O', '-fauto-map-locations', '-o', b, a], check=True)
            data = b.read_bytes()
            words = struct.unpack('<%dI' % (len(data) // 4), data)
            out.append('static const uint32_t os_glide_vk_%s[] = {' % {'vert': 'vertex', 'frag': 'fragment'}[stage])
            out += ['  ' + ','.join('0x%x' % w for w in words[i:i + 12]) + ',' for i in range(0, len(words), 12)]
            out.append('};')
    (G / 'glide_vk_shaders.h').write_text('\n'.join(out) + '\n')


main()
