#!/usr/bin/env python3
"""Compare pinned S2/Rally original far cameras on the same recorded inputs.

This verifies camera outputs for the supplied sequence. It does not verify the
dispatcher, input selection, trackside views, world loading or GPU rendering.
Both original math libraries execute; camera, body and easing data are supplied.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from verify_rally_car import Original


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--s2-image', type=Path, required=True)
    parser.add_argument('--rally-image', type=Path, required=True)
    parser.add_argument('--poses', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    pins = {'s2': 'cd437a8a46f150ff828561f12815482e652b8afb92524219d82ae6764904415b',
            'rally': '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'}
    rows = json.loads(args.poses.read_text())
    if not rows or any(row['mode'] != 'far' for row in rows):
        raise ValueError('Expected a nonempty consecutive far-camera sequence')
    outputs = {}
    for name, path, entry, table in [('s2', args.s2_image, 0x13f38, 0x1240c0),
                                      ('rally', args.rally_image, 0x139e0, 0x12584c)]:
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != pins[name]:
            raise ValueError(f'{name}: reference hash mismatch')
        original = Original(data)
        cam, car, body, weights = original.CAR, 0x260000, 0x270000, 0x280000
        original.i(table, weights)
        original.i(cam + 0xadc, car)
        original.i(car + 0x990, body)
        outputs[name] = []
        for row in rows:
            original.u.mem_write(body, struct.pack('<3i', *row['pos']))
            for offset, key in [(0x10, 'heading'), (0x28, 'speed'), (0x30, 'direction')]:
                original.f(body + offset, row[key])
            original.f(car + 0x5c, row['top'])
            original.u.mem_write(weights, struct.pack('<100f', *row['weights']))
            original.i(cam + 0x2c, row['old'])
            original.i(cam + 0xae4, row['kind'])
            original.run(entry)
            pose = struct.unpack('<3i3f', original.u.mem_read(cam + 0x48, 24))
            outputs[name].append(list(pose) + [original.getf(cam + 0x34)])
    recorded = [row['out'] + [row['distance']] for row in rows]
    report = dict(scope=__doc__, frames=len(rows), image_sha256=pins,
                  poses_sha256=hashlib.sha256(args.poses.read_bytes()).hexdigest(),
                  rally_recorded_exact=sum(a == b for a, b in zip(outputs['rally'], recorded)),
                  cross_original_exact=sum(a == b for a, b in zip(outputs['s2'], outputs['rally'])),
                  maximum_absolute_difference=[max(abs(a[i] - b[i]) for a, b in
                                               zip(outputs['s2'], outputs['rally'])) for i in range(7)],
                  fields=['x', 'height', 'z', 'pitch', 'heading', 'roll', 'distance'])
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))
    if report['rally_recorded_exact'] != len(rows):
        raise AssertionError('Original Rally sequence differs from the recorded reference')


if __name__ == '__main__':
    main()
