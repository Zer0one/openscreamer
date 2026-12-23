#!/usr/bin/env python3
"""Index packed SR race and graphics resources and identify the attract sprites."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from dat_container import read_container
from lzw import lzw_decode


def digest(data):
    return hashlib.sha256(data).hexdigest()


def attract_sprites(raw, highcolor):
    count = int.from_bytes(raw[:4], 'little')
    if highcolor:
        palettes, size = struct.unpack_from('<II', raw, 4)
        head, stride = 12, 24
    else:
        size, = struct.unpack_from('<I', raw, 4)
        head, stride, palettes = 8, 20, 0
    start = head + stride * count + 512 * palettes
    if start + size != len(raw):
        raise ValueError('Invalid attract sprite payload size')
    indexed = []
    for idx in range(count):
        offset = head + idx * stride
        _, _, w, h, at = struct.unpack_from('<iiIII', raw, offset)
        if at + w*h > size:
            raise ValueError('Sprite outside image')
        sprite = dict(index=idx, width=w, height=h,
                      indexed_sha256=digest(raw[start+at:start+at+w*h]))
        if highcolor:
            pal, = struct.unpack_from('<I', raw, offset+20)
            if pal >= palettes:
                raise ValueError('Invalid palette index')
            sprite['palette'] = pal
        indexed.append(sprite)
    return indexed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--content', type=Path, default=Path('build/assessment/series/rally-cd'))
    parser.add_argument('--output', type=Path, default=Path('build/verification/rally-f0/asset-index.json'))
    args = parser.parse_args()
    pins = json.loads((args.output.parent/'content-pins.json').read_text())
    pinned = {item['path'].upper(): item['sha256'] for item in pins['files']}
    archives = {}
    sprites = {}
    for folder in ['DATA', 'GFX']:
        for path in sorted((args.content/folder).glob('*.DAT')):
            data, entries = read_container(path)
            end = len(data)-4-struct.unpack_from('<I', data, len(data)-4)[0]
            key = path.relative_to(args.content).as_posix()
            sha = digest(data)
            if sha != pinned.get(key.upper()):
                raise ValueError(f'Content does not match pinned installation: {key}')
            for e in entries:
                off, size = e['offset'], e['stored']
                if off+size > end:
                    raise ValueError(f'Out-of-bounds asset: {key} {e["name"]}')
                packed = data[off:off+size]
                e['stored_sha256'] = digest(packed)
                if e['name'] in ['ATTRACTL.SPR','ATTRACTH.SPR'] or key == 'DATA/LOCAL.DAT':
                    raw = lzw_decode(packed, expected=e['uncompressed']) if e['method'] else packed
                    if len(raw) != e['uncompressed']:
                        raise ValueError(f'Invalid decoded size: {key} {e["name"]}')
                    e['decoded_sha256'] = digest(raw)
                    if e['name'].endswith('.SPR'):
                        sprites[key+'/'+e['name']] = attract_sprites(raw, key=='GFX/GAME2.DAT')
                    elif e['name'] == 'STRINGS.TXT':
                        question = b'USCIRE DA SCREAMER RALLY?'
                        if raw.count(question) != 1:
                            raise ValueError('Expected one original exit question')
                        e['exit_prompt_offset'] = raw.index(question)
            archives[key] = dict(sha256=sha, entries=entries)
    expected = {k for k in pinned if k.startswith(('DATA/', 'GFX/')) and k.endswith('.DAT')}
    if {k.upper() for k in archives} != expected:
        raise ValueError('Archive set differs from the pinned installation')
    result = dict(archives=archives, attract_banks=sprites,
                  scope='Packed directory extents and stored hashes. Bank indices identify artwork, not display order.')
    args.output.write_text(json.dumps(result, indent=2)+'\n')
    print(len(archives), 'archives,', sum(len(v['entries']) for v in archives.values()),
          'directory entries,', sum(map(len,sprites.values())), 'attract sprites')


if __name__ == '__main__':
    main()
