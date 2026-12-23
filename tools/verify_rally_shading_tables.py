"""Compare the active Rally race lookup to STARTL and STARTH on every track."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from types import SimpleNamespace

from rally_f0_replays import indexed, match
from rally_f0_page_routes import directory, profiles
from verify_rally_indexed_routes import BUNDLE, DATA, instrument
from verify_s2_redump_shading import generate_tables


def track_inputs(track):
    root = DATA.parent/'rally-dec'
    palette = (root/f'MAP{track}1'/f'MAP{track}.COL').read_bytes()
    text = (root/f'MAP{track}'/f'MAP{track}DAT.DTR').read_text(encoding='latin1')
    block = text.split('TRACK_DATA', 1)[1].split('END_LIST', 1)[0]
    values = [int(x) for line in block.splitlines() if not line.lstrip().startswith('*')
              for x in re.findall(r'\bd(-?\d+)\b', line)]
    assert len(palette) == 768 and len(values) >= 11
    return palette, values[5:8], values[8:11]


def main():
    baseline = indexed('rally')
    results = {}
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        measured = instrument(root)
        for edition, res in [('rally','low'), ('STARTH','high')]:
            image = Path(profiles[edition]['image']).read_bytes()
            assert hashlib.sha256(image).hexdigest() == profiles[edition]['image_sha256']
            funcs = SimpleNamespace(functions=indexed(edition))
            fields = {}
            entries = [match(funcs, baseline, address, fields) for address in (0x43fe6,0x443b2)]
            for track in range(1,8):
                palette, smoke, dust = track_inputs(track)
                expected = generate_tables(image, *entries, palette, smoke, dust)
                if track == 5:
                    assert expected == (directory/'208-dos/race.smg').read_bytes()
                trace, shot = root/'samples.bin', root/'race.ppm'
                env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                           OS_RALLY_RUN='220', OS_RALLY_RACE='1', OS_ONETHREAD='1',
                           OS_COND='0', RALLY_SPAN_SAMPLE=str(trace))
                frames = []
                for binary in (BUNDLE,measured):
                    with tempfile.TemporaryDirectory() as home:
                        command = [binary,'-game','3','-data',DATA,'-home',home,'-res',res,
                                   '-colors','256',f'build/dec/MAP{track}',str(track),
                                   '--shot',shot,'10','850','0']
                        subprocess.run(command, env=env, capture_output=True, timeout=60, check=True)
                    frames.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                actual = trace.read_bytes()[:112*256]
                assert frames[0] == frames[1] and len(actual) == len(expected) == 112*256
                diff = sum(a!=b for a,b in zip(actual, expected))
                results[f'{edition}/{track}'] = dict(bytes=len(expected),different=diff,
                    framebuffer=frames[0], table=hashlib.sha256(actual).hexdigest(), smoke=smoke,dust=dust)
                print(edition, track, diff, flush=True)
    dest = Path('build/verification/rally-f5/indexed-shading.json')
    dest.write_text(json.dumps(results,indent=2)+'\n')
    assert all(r['different']==0 for r in results.values())


if __name__ == '__main__':
    main()
