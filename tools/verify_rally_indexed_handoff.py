#!/usr/bin/env python3
"""Trace the indexed attract-to-name display handoff on one Italian Rally EXE."""
import hashlib
import json
import re
import time
from pathlib import Path

import numpy as np
from PIL import Image

from capture_rally_attract_reference import arguments, original_session


# Offsets in the relocated images used for the F0 census. Read the relocated
# framebuffer-pointer operand in the guest, as code and data have distinct bases.
PROFILES = {
    'STARTL': dict(profile='rally', width=320, height=200, signature=0x2fb74,
                   fb_operand=0x2fb05, palette_operand=0x2fb13, publish=0x2393f,
                   publisher=(0x2f6ec, 0x2fb66, 0x2fba4),
                   credits=(0x2f982, 0x2fc4f, 0x2fc8b)),
    'STARTH': dict(profile='STARTH', width=640, height=400, signature=0x2fe90,
                   fb_operand=0x2ff3f, palette_operand=0x2ff56, publish=0x23937,
                   publisher=(0x2f980, 0x2fe82, 0x2fedf),
                   credits=(0x2fc64, 0x2ff8a, 0x2ffe3)),
}


def trace(args, spec, image):
    wait_for_key, restored, drawn = spec[args.stage]
    width, height = spec['width'], spec['height']
    with original_session(args) as (cmd, work):
        def read(address, size):
            response = cmd(f'EXEC REFREAD {address:x} {size:x} FRAME.BIN')
            if '0 inaccessible' not in response:
                raise RuntimeError(response)
            data = (work / 'FRAME.BIN').read_bytes()
            assert len(data) == size
            return data

        # Locate executable text before it reaches the first publisher panel.
        signature = spec['signature']
        fragment = image[signature:signature + 19]
        deadline = time.monotonic() + 25
        while time.monotonic() < deadline:
            time.sleep(.35)
            if not re.search(r'^160 ', cmd('EXEC EV CS EIP'), re.M):
                continue
            cmd('BREAK')
            memory = read(0x100000, 0x280000)
            matches = [0x100000 + m.start() - signature
                       for m in re.finditer(re.escape(fragment), memory)]
            bases = [address for address in matches if address % 4096 == 0]
            if len(bases) == 1:
                base = bases[0]
                break
            cmd('EXEC RUN')
        else:
            raise TimeoutError('Could not identify loaded executable')

        def pointer(address):
            return int.from_bytes(read(address, 4), 'little')

        def next_stop(offset, press=False):
            cmd('EXEC BPDEL *')
            cmd(f'EXEC BP 160:{base + offset:x}')
            if press:
                cmd('EXEC REFKEY ESC 1')
            cmd('EXEC RUN')
            until = time.monotonic() + 40
            while time.monotonic() < until:
                state = cmd('EXEC EV CS EIP').lower()
                if f'\n160 {base + offset:x}\n' in state:
                    return
                time.sleep(.05)
            raise TimeoutError(f'Missed {offset:#x} ({state.strip()})')

        next_stop(wait_for_key)
        next_stop(restored, press=True)
        cmd('EXEC REFKEY ESC 0')
        address = pointer(pointer(base + spec['fb_operand']))
        palette_address = pointer(base + spec['palette_operand'])
        assert not any(read(address, width * height))
        dac = bytes.fromhex(''.join(re.findall(r'\b[\da-f]{6}\b', cmd('EXEC VGA DACPAL'))))
        assert len(dac) == 768 and dac == read(palette_address, 768) and max(dac) == 63
        next_stop(drawn)
        indices = read(address, width * height)
        assert len(set(indices)) > 16
        next_stop(spec['publish'])
        assert indices == read(address, width * height)
        next_stop(spec['publish'] + 5)
        if width == 320:
            assert read(0xa0000, width * height) == indices
        # High-resolution VESA uses banked VRAM; the post-copy PNG samples
        # scanout in both modes. The first refresh can contain a split frame.
        before = set(args.output.glob('*.png'))
        cmd('EXEC REFSCREEN')
        cmd('EXEC BPDEL *')
        cmd('EXEC RUN')
        for _ in range(30):
            time.sleep(.10)
            cmd('EXEC REFSCREEN')
        time.sleep(.2)

    palette = np.frombuffer(dac, dtype=np.uint8).reshape(256, 3)
    colors = palette[np.frombuffer(indices, dtype=np.uint8).reshape(height, width)]
    rgb = (colors << 2) | (colors >> 4)
    Image.fromarray(rgb).save(args.output / 'emblem-reference.ppm')
    foreground = rgb.max(axis=2) > 32
    native = np.asarray(Image.open(args.native).convert('RGB'), dtype=int)
    assert native.shape == rgb.shape
    difference = np.abs(native - rgb)
    sequence = []
    for path in sorted(set(args.output.glob('*.png')) - before):
        with Image.open(path) as capture:
            frame = np.asarray(capture.convert('RGB').resize((width, height), Image.Resampling.NEAREST), dtype=int)
        fraction = float((np.abs(frame - rgb).max(axis=2)[foreground] <= 4).mean())
        sequence.append((path.name, fraction, int(frame.max())))
    visible = next(i for i, (_, fraction, _) in enumerate(sequence) if fraction > .10)
    blank = next(i for i, (_, _, peak) in enumerate(sequence) if i > visible and peak == 0)
    menu = next(i for i, (_, _, peak) in enumerate(sequence) if i > blank and peak > 32)
    assert float((difference.max(axis=2) <= 4).mean()) > .999
    return dict(executable=args.exe, interrupt=args.stage, indexed_pixels=width * height,
                outside_four_rgb_levels=int((difference.max(axis=2) > 4).sum()),
                palette_sha256=hashlib.sha256(dac).hexdigest(),
                framebuffer_sha256=hashlib.sha256(indices).hexdigest(),
                native_capture=str(args.native),
                observed_frames=[sequence[i][0] for i in (visible, blank, menu)],
                visible_emblem_fraction_in_sample=sequence[visible][1])


def main():
    parser = arguments()
    parser.add_argument('--stage', choices=['publisher','credits'], required=True)
    parser.add_argument('--native', type=Path, required=True, help='Native capture of sprite 2')
    args = parser.parse_args()
    if args.exe not in PROFILES:
        parser.error('Choose STARTL or STARTH for this indexed-mode trace')
    spec = PROFILES[args.exe]
    census = json.loads(Path('build/verification/rally-f0/census-summary.json').read_text())
    profile = census['profiles'][spec['profile']]
    image = Path(profile['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == profile['image_sha256']
    result = trace(args, spec, image)
    (args.output / 'handoff.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
