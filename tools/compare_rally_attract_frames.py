#!/usr/bin/env python3
"""Compare attract artwork in installed-port PPMs with original DOSBox-X PNGs.

Compare foreground pixels, excluding the moving 3D scene behind the title.
Report the nearest captured reference, without treating it as a passing test.
Run after verify_rally_attract_routes.py and capture_rally_attract_reference.py.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def original_pixels(path, variant, size):
    with Image.open(path) as image:
        rgb = image.convert('RGB')
        if variant == 'START65L' and rgb.size == (640, 480):
            # The low VESA image occupies the top 200 scanlines of this capture.
            rgb = rgb.crop((0, 0, 640, 200))
        return np.asarray(rgb.resize(size, Image.Resampling.NEAREST), dtype=np.int16)


def artwork_mask(pixels, sprite):
    if sprite != 3:
        return np.any(pixels > 24, axis=2)
    height, width = pixels.shape[:2]
    scale = width // 320
    red, green, blue = pixels.transpose(2, 0, 1)
    mask = (red > 220) & (green > 35) & (green < 200) & (blue < 75)
    top = (height - 200 * scale) // 2
    mask[:top] = False
    mask[top + 32 * scale:] = False
    return mask


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path('build/verification/rally-f1'))
    parser.add_argument('--native-root', type=Path, help='Installed route capture directory')
    args = parser.parse_args()
    root = args.root
    profiles = [('STARTL', '5-low-metal'), ('STARTH', '5-high-metal'),
                ('START65L', '6-low-metal'), ('START65H', '6-high-metal'),
                ('STRT3FX', '7-high-metal'), ('STRT3FX', '7-high-opengl')]
    report = {}
    for variant, profile in profiles:
        native = (args.native_root or root / 'installed') / profile
        original = root / 'dosbox' / variant
        references = sorted(original.rglob('*.png'))
        references.extend(sorted((root / 'indexed').glob(f'{variant}-*/*.png')))
        if not references:
            raise FileNotFoundError(original)
        report[profile] = {}
        for sprite in (0, 1, 3, 2):
            capture = next(iter(sorted(native.glob(f'map3-*-sprite{sprite}.ppm'))), None)
            if capture is None:
                raise ValueError(f'Missing sprite {sprite} in {native}')
            with Image.open(capture) as frame:
                size = frame.size
                pixels = np.asarray(frame.convert('RGB'), dtype=np.int16)
            mask = artwork_mask(pixels, sprite)
            if not mask.any():
                raise ValueError(f'No artwork pixels in {capture}')
            best = None
            for path in references:
                reference = original_pixels(path, variant, size)
                difference = np.abs(pixels[mask] - reference[mask])
                error = float(difference.mean())
                if best is None or error < best['mean_absolute_rgb_error']:
                    best = dict(reference=str(path.relative_to(root)),
                                mean_absolute_rgb_error=error,
                                fraction_within_8_per_channel=float((difference.max(axis=1) <= 8).mean()))
            report[profile][sprite] = dict(native=capture.name, pixels=int(mask.sum()), **best)
    (root / 'dosbox-comparison.json').write_text(json.dumps(report, indent=2) + '\n')


if __name__ == '__main__':
    main()
