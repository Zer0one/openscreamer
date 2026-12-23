#!/usr/bin/env python3
"""Exercise original Time Attack recording and playback on distinct control records."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

from verify_rally_car import Original

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--image', required=True, type=Path)
parser.add_argument('--output', required=True, type=Path)
args = parser.parse_args()
image = args.image.read_bytes()
digest = hashlib.sha256(image).hexdigest()
assert digest == '87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
o = Original(image)
record_buffer, playback_buffer = 0x190000, 0x191000
player, ghost = 0x1a0000, 0x1a1000
frames = 96
for address, value in [
    (0x132a28,4), (0x135a14,playback_buffer), (0x135a18,record_buffer),
    (0x135a1c,1), (0x135a2c,0), (0x135a24,2*(frames+1)), (0x1207f8,0),
    (0x1207f4,1), (0x119120,player), (0x119120+0xcc8,ghost),
]:
    o.i(address,value)
for frame in range(frames):
    dt, elapsed = (.04,.04) if frame%2==0 else (.02,.035)
    controls = struct.pack('<6i', *(frame*17-k for k in range(6)))
    o.f(0x135d10,dt)
    o.f(0x135d14,elapsed)
    o.u.mem_write(player+0xa8, controls)
    o.run(0x3dd28)
    assert bytes(o.u.mem_read(record_buffer+32*frame,32)) == struct.pack('<2f',dt,elapsed)+controls
assert bytes(o.u.mem_read(playback_buffer,32*frames)) == bytes(32*frames)
o.u.mem_write(playback_buffer,bytes(o.u.mem_read(record_buffer,frames*32)))
o.i(0x135a28,0)
o.i(0x135a30,frames+1)
player_bytes = bytes(o.u.mem_read(player+0xa8,24))
for frame in range(frames):
    o.run(0x3dc60)
    assert bytes(o.u.mem_read(0x135d10,8))+bytes(o.u.mem_read(ghost+0xa8,24)) == bytes(o.u.mem_read(record_buffer+frame*32,32))
    assert bytes(o.u.mem_read(player+0xa8,24)) == player_bytes
o.run(0x3dc60)
assert bytes(o.u.mem_read(ghost+0xa8,24)) == bytes(24)
assert o.geti(0x1190b8+0xcc8)&1
assert not o.geti(0x1190b8)&1
args.output.mkdir(parents=True,exist_ok=True)
(args.output/'results.json').write_text(json.dumps(dict(passed=True,frames=frames,original_sha256=digest,scope=__doc__),indent=2)+'\n')
print('PASS original ghost recording, playback, separate controls, time values and end marker')
