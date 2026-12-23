#!/usr/bin/env python3
"""Prepare an English OpenGL installation from the European 4x4 Redump BIN/CUE ZIP."""
import argparse
import hashlib
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZipFile

from s4x4_editions import EU_CD


def sector_payloads(raw, lba, size):
    raw.seek(lba * 2352)
    while size:
        count = min(512, (size + 2047) // 2048)
        sectors = raw.read(count * 2352)
        if len(sectors) != count * 2352:
            raise ValueError('Short Mode 2 track')
        block = b''.join(sectors[i + 24:i + 2072] for i in range(0, len(sectors), 2352))[:size]
        yield block
        size -= len(block)


def extent(record):
    return struct.unpack_from('<I', record, 2)[0], struct.unpack_from('<I', record, 10)[0]


def select_files(raw):
    descriptor = b''.join(sector_payloads(raw, 16, 2048))
    if descriptor[:7] != b'\x01CD001\x01' or descriptor[40:72].rstrip() != b'SCREAMER_4X4':
        raise ValueError('Expected the European Screamer 4x4 ISO9660 volume')
    contents = b''.join(sector_payloads(raw, *extent(descriptor[156:190])))
    # These ISO names are from the primary volume directory. Select the GL
    # PE by the independently verified digest before publishing the install.
    names = {'DATA1.CAB': 'data1.cab', 'DATA1.HDR': 'data1.hdr',
             'SCREAM~2.EXE': 'Screamer4x4_gl.exe', 'IMAGE.TGA': 'image.tga',
             'TEXTS.INI': 'TEXTS.INI', 'MVPLR.DLL': 'mvplr.dll',
             'XAUDIO.DLL': 'xaudio.dll', 'XA_DS~68.DLL': 'xa_dsound_output.dll'}
    selected = []
    i = 0
    while i < len(contents):
        length = contents[i]
        if not length:
            i = (i // 2048 + 1) * 2048
            continue
        record = contents[i:i + length]
        i += length
        name = record[33:33 + record[32]].decode('ascii').split(';')[0]
        if name in names:
            selected.append((*extent(record), names.pop(name)))
    if names:
        raise ValueError(f'Missing disc files: {sorted(names)}')
    return sorted(selected)


def prepare(archive, destination):
    if destination.exists():
        raise FileExistsError(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as work:
        work = Path(work)
        app = work / 'app'
        app.mkdir()
        with ZipFile(archive) as disc:
            cues = [entry for entry in disc.namelist() if entry.lower().endswith('.cue')]
            if len(cues) != 1:
                raise ValueError('Expected one cue sheet')
            sheet = disc.read(cues[0]).decode('utf-8-sig').splitlines()
            match = re.fullmatch(r'FILE "([^"]+)" BINARY', sheet[0].strip()) if sheet else None
            if not match or [line.strip() for line in sheet[1:] if line.strip()] != [
                    'TRACK 01 MODE2/2352', 'INDEX 01 00:00:00']:
                raise ValueError('Expected one MODE2/2352 data track')
            with disc.open(str(Path(cues[0]).parent / match[1])) as raw:
                for lba, size, name in select_files(raw):
                    path = work / name if name in ('data1.cab', 'data1.hdr') else app / name
                    with path.open('wb') as out:
                        for chunk in sector_payloads(raw, lba, size):
                            out.write(chunk)
        if hashlib.sha256((app / 'Screamer4x4_gl.exe').read_bytes()).hexdigest() != EU_CD:
            raise ValueError('Unrecognized CD OpenGL executable')
        files = work / 'files'
        for group in ('data', 'bigtextures', 'l_eng'):
            subprocess.run(['unshield', '-g', group, '-d', str(files), 'x', str(work/'data1.cab')], check=True)
            for item in (files / group).iterdir():
                item.rename(app / item.name)
        # The original writes generated start screens and team data here.
        for directory in ('Res', 'Cfg', 'Saved/Data'):
            (app / directory).mkdir(parents=True, exist_ok=True)
        if destination.exists():
            raise FileExistsError(destination)
        app.rename(destination)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    if not shutil.which('unshield'):
        parser.error('Install unshield to extract the original InstallShield cabinet')
    prepare(args.archive, args.destination.resolve())
