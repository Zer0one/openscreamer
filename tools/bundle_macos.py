#!/usr/bin/env python3
"""Bundle an existing native build and its SDL runtime; never copy game data."""
import argparse
import os
from pathlib import Path
import plistlib
import shutil
import subprocess
import tempfile


def run(*args):
    return subprocess.check_output(args, text=True).strip()


def dependencies(path):
    identity = run('otool', '-D', str(path)).splitlines()[1:]
    return [line.strip().split(' (')[0] for line in run('otool', '-L', str(path)).splitlines()[1:]
            if line.strip().split(' (')[0] not in identity]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build/macos-arm64'))
    parser.add_argument('--output', type=Path)
    parser.add_argument('--s4x4-build', type=Path, help='Directory containing gog/startup and cd/startup')
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    binary = args.build.resolve() / 'openscreamer'
    app = (args.output or args.build / 'OpenScreamer.app').resolve()
    if not binary.is_file():
        parser.error('build openscreamer first')
    if 'arm64' not in run('lipo', '-archs', str(binary)).split():
        parser.error('the input executable must contain arm64')
    app.parent.mkdir(parents=True,exist_ok=True)
    final_app=app
    staging=tempfile.TemporaryDirectory(prefix='.openscreamer-bundle-',dir=app.parent)
    app=Path(staging.name)/final_app.name
    contents = app / 'Contents'
    macos, frameworks, resources = [contents / name for name in ('MacOS', 'Frameworks', 'Resources')]
    for folder in (macos, frameworks, resources / 'licenses'):
        folder.mkdir(parents=True, exist_ok=True)
    executable = macos / 'openscreamer'
    shutil.copy2(binary, executable)
    pending = [(executable, binary)]
    programs=[executable]
    helper=None
    if args.s4x4_build:
        helper=contents/'Helpers'/'Screamer4x4.app'
        helper_macos=helper/'Contents'/'MacOS'
        helper_macos.mkdir(parents=True)
        with (helper/'Contents'/'Info.plist').open('wb') as out:
            plistlib.dump({'CFBundleExecutable':'screamer4x4-gog',
                'CFBundleIdentifier':'net.zer0one.openscreamer.4x4',
                'CFBundleName':'Screamer 4x4','CFBundleDisplayName':'Screamer 4x4',
                'CFBundlePackageType':'APPL','CFBundleVersion':'1',
                'NSHighResolutionCapable':True},out)
        for edition in ('gog','cd'):
            original=(args.s4x4_build/edition/'startup').resolve(strict=True)
            if 'arm64' not in run('lipo','-archs',str(original)).split():
                parser.error('4x4 runtime must contain arm64')
            target=helper_macos/('screamer4x4-'+edition)
            shutil.copy2(original,target)
            pending.append((target,original))
            programs.append(target)
    copied = {}
    while pending:
        destination, original = pending.pop()
        for dependency in dependencies(original):
            if dependency.startswith(('/usr/lib/', '/System/Library/')):
                continue
            resolved=dependency.replace('@loader_path',str(original.parent)).replace('@executable_path',str(binary.parent))
            if dependency.startswith('@rpath/'):
                lines=run('otool','-l',str(original)).splitlines()
                roots=[line.strip().split('path ',1)[1].split(' (offset')[0]
                       for i,line in enumerate(lines) if line.strip().startswith('path ') and
                       i>=2 and 'LC_RPATH' in lines[i-2]]
                candidates=[Path(root.replace('@loader_path',str(original.parent)))/dependency[7:] for root in roots]
                resolved=str(next((path for path in candidates if path.is_file()),''))
            if not resolved or not Path(resolved).is_file():
                raise RuntimeError(f'unresolved dependency: {dependency} in {original}')
            source = Path(resolved).resolve()
            name = Path(dependency).name
            if name not in copied:
                copied[name] = source
                target = frameworks / name
                shutil.copy2(source, target)
                os.chmod(target, 0o755)
                subprocess.run(['install_name_tool', '-id', '@loader_path/' + name, str(target)], check=True)
                pending.append((target, source))
            elif copied[name] != source:
                raise RuntimeError(f'conflicting runtime libraries named {name}')
            replacement = '@loader_path/' + os.path.relpath(frameworks/name,destination.parent)
            subprocess.run(['install_name_tool', '-change', dependency, replacement, str(destination)], check=True)
        # SDL2-compat loads SDL3 at runtime, so otool cannot discover this edge.
        if b'@loader_path/libSDL3.dylib' in original.read_bytes() and 'libSDL3.dylib' not in copied:
            source = Path(run('pkg-config', '--variable=libdir', 'sdl3')) / 'libSDL3.dylib'
            source = source.resolve(strict=True)
            copied['libSDL3.dylib'] = source
            target = frameworks / 'libSDL3.dylib'
            shutil.copy2(source, target)
            os.chmod(target, 0o755)
            subprocess.run(['install_name_tool', '-id', '@loader_path/libSDL3.dylib', str(target)], check=True)
            pending.append((target, source))
    version = run('sh', str(root / 'tools/version.sh'))
    with (contents / 'Info.plist').open('wb') as out:
        plistlib.dump({'CFBundleExecutable': 'openscreamer', 'CFBundleIdentifier': 'net.zer0one.openscreamer',
                      'CFBundleName': 'OpenScreamer', 'CFBundleDisplayName': 'OpenScreamer',
                      'CFBundlePackageType': 'APPL', 'CFBundleShortVersionString': version.rstrip('b'),
                      'CFBundleVersion': version.rstrip('b'), 'NSHighResolutionCapable': True}, out)
    shutil.copy2(root / 'port/src/third_party/pod_glide/LICENSE', resources / 'licenses' / 'POD-Glide-MIT.txt')
    shutil.copy2(root / 'LICENSE', resources / 'licenses' / 'OpenScreamer-GPL-3.0.txt')
    shutil.copy2(root / 'port/src/nuked/opl3.h', resources / 'licenses' / 'Nuked-OPL3.txt')
    for package, name in [('sdl2', 'libSDL2-2.0.0.dylib'), ('sdl3', 'libSDL3.dylib')]:
        if name not in copied:
            continue
        licence = copied[name].parent.parent / 'LICENSE.txt'
        if not licence.is_file():
            raise RuntimeError(f'cannot find runtime licence: {licence}')
        shutil.copy2(licence, resources / 'licenses' / (package + '-LICENSE.txt'))
    for library in frameworks.glob('*.dylib'):
        subprocess.run(['codesign', '--force', '--sign', '-', str(library)], check=True)
    for program in programs:
        subprocess.run(['codesign', '--force', '--sign', '-', str(program)], check=True)
    if helper:
        subprocess.run(['codesign','--force','--sign','-',str(helper)],check=True)
    subprocess.run(['codesign', '--force', '--sign', '-', str(app)], check=True)
    subprocess.run(['codesign', '--verify', '--deep', '--strict', str(app)], check=True)
    if final_app.exists():
        final_app.rename(Path(staging.name)/'previous.app')
    app.rename(final_app)
    staging.cleanup()
    print(final_app)


if __name__ == '__main__':
    main()
