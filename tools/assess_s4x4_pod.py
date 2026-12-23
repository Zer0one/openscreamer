#!/usr/bin/env python3
"""Compare observed 4x4 imports with POD services and optionally build its GPU probe."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--pod', type=Path, required=True)
parser.add_argument('--evidence', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--gpu', action='store_true')
parser.add_argument('--hle', action='store_true', help='Probe the existing native-glide POD HLE build')
parser.add_argument('--geometry', type=Path, action='append', default=[],
                    help='Render a validated PLY export using POD Metal; requires --gpu')
args = parser.parse_args()
if args.geometry and not args.gpu:
    parser.error('--geometry requires --gpu')
args.output.mkdir(parents=True, exist_ok=True)
portable = args.pod / 'src/portable'
native = args.pod / 'src/macos'
record = json.loads((args.evidence / 'glide-imports.json').read_text())
observation = record['response']['result']['structuredContent']
imports = observation['normalized_result']['imports']
requested = {entry['name'] for dll in imports if dll['name'].lower() == 'glide2x.dll'
             for entry in dll['functions']}
bootstrap = portable / 'glide_bootstrap.c'
registered = set(re.findall(r'\{"([^"]+)",', bootstrap.read_text()))
report = dict(scope='Exact registered import names; matching parameters and game behavior remain unverified',
              evidence_id=observation['evidence_id'], target=observation['subject'],
              matching=sorted(requested & registered), missing=sorted(requested-registered),
              required_count=len(requested), matching_count=len(requested & registered),
              probe=None)
sources = [bootstrap]
if args.gpu:
    sources += [portable / name for name in ['glide_texture.c', 'glide_vertex.c',
               'glide_state_layout.h', 'glide_gpu.h', 'glide_gpu_selftest.c']]
    sources += [native / 'glide_metal.m', native / 'glide_shader.metal']
    shader = (portable / 'glide_state_layout.h').read_text() + '\n' + (native / 'glide_shader.metal').read_text()
    (args.output / 'glide_shaders.h').write_text('static const char *pod_glide_shader =\n' +
                                               json.dumps(shader) + ';\n')
    gpu = args.output / 'glide_metal.o'
    executable = args.output / 'pod_glide_gpu_probe'
    commands = [
        ['clang', '-fno-objc-arc', '-I'+str(portable.resolve()), '-I'+str(args.output.resolve()),
         '-c', str(native / 'glide_metal.m'), '-o', str(gpu)],
        ['clang', '-std=c11', '-I'+str(portable.resolve()),
         str(portable / 'glide_gpu_selftest.c'), str(portable / 'glide_vertex.c'),
         str(portable / 'glide_texture.c'), str(gpu), '-framework', 'Foundation',
         '-framework', 'Metal', '-lm', '-o', str(executable)],
        [str(executable.resolve())],
    ]
    with (args.output / 'gpu-probe.log').open('w') as log:
        for command in commands:
            subprocess.run(command, stdout=log, stderr=subprocess.STDOUT,
                           timeout=120, check=True)
    report['probe'] = dict(passed=True, scope='POD asset-free GPU/texture/vertex fixtures rebuilt from selected source',
                           executable_sha256=hashlib.sha256(executable.read_bytes()).hexdigest())
    for geometry in args.geometry:
        preview = args.output / 's4x4_asset_probe'
        preview_source = Path(__file__).with_name('s4x4_asset_probe.c')
        if preview_source not in sources:
            sources.append(preview_source)
        subprocess.run(['clang', '-std=c11', '-Wall', '-Wextra', '-I'+str(portable.resolve()),
                        str(preview_source), str(gpu), '-framework', 'Foundation', '-framework',
                        'Metal', '-lm', '-o', str(preview)], check=True, timeout=120)
        subprocess.run([str(preview.resolve()), str(geometry.resolve()),
                        str((args.output / (geometry.stem+'.ppm')).resolve())], check=True, timeout=120)
if args.hle:
    build = args.pod / 'build/native-glide'
    runtime = build / 'pcrecomp-runtime/runtime'
    hle_sources = [Path(__file__).with_name('s4x4_hle_probe.c'), portable / 'dinput.c']
    libraries = [build / 'src/portable/libpod_hle.a', build / 'src/portable/libpod_pcm_sdl.a',
                 build / 'sdl-ttf/libSDL2_ttf-2.0d.0.2400.0.dylib',
                 Path('/opt/homebrew/lib/libSDL2.dylib')]
    probe = args.output / 's4x4_hle_probe'
    subprocess.run(['clang', '-std=c11', '-DRECOMP_CPUID_PENTIUM_MMX', '-DRECOMP_RETADDR=0u',
                    '-I'+str(runtime / 'win32hle'), '-I'+str(runtime / 'recomp32'),
                    '-I'+str(portable), '-I/opt/homebrew/include', '-I/opt/homebrew/include/SDL2',
                    *map(str, hle_sources), *map(str, libraries),
                    '-Wl,-rpath,'+str(build / 'sdl-ttf'), '-framework', 'Cocoa',
                    '-o', str(probe)], check=True, timeout=120)
    variants = {}
    for variant in ['gl', 'glide', 'd3d']:
        item = json.loads((args.evidence / (variant+'-imports.json')).read_text())
        native_imports = item['response']['result']['structuredContent']['normalized_result']['imports']
        keys = {f['name'] or dll['name'].lower()+'#'+str(f['ordinal'])
                for dll in native_imports for f in dll['functions']}
        result = subprocess.run([str(probe.resolve())], input='\n'.join(sorted(keys))+'\n',
                                text=True, capture_output=True, check=True, timeout=30)
        resolved = {name: value == '1' for name, value in
                    (line.split('\t') for line in result.stdout.splitlines())}
        variants[variant] = [dict(dll=dll['name'], count=len(dll['functions']),
                                 resolved=sum(resolved[f['name'] or dll['name'].lower()+'#'+str(f['ordinal'])]
                                              for f in dll['functions']),
                                 missing=[f['name'] or dll['name'].lower()+'#'+str(f['ordinal'])
                                          for f in dll['functions']
                                          if not resolved[f['name'] or dll['name'].lower()+'#'+str(f['ordinal'])]])
                             for dll in native_imports]
    report['hle'] = dict(scope='Actual resolver registrations in existing POD HLE plus POD DirectInput; '
                               'no generated stubs, no game execution, no method or behavior validation. '
                               'POD Glide bootstrap coverage is recorded separately.', variants=variants,
                         executable_sha256=hashlib.sha256(probe.read_bytes()).hexdigest())
    sources += hle_sources + libraries
report['sources'] = {str(path): hashlib.sha256(path.read_bytes()).hexdigest() for path in sources}
(args.output / 'results.json').write_text(json.dumps(report, indent=2)+'\n')
print(f"Registered Glide names {report['matching_count']}/{report['required_count']}; GPU probe {report['probe']}")
