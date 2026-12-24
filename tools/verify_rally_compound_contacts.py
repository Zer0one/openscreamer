"""Check both wall/pair mixer orders during six-car races in each Rally profile."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import wave


def route(binary, data, map_path, res, colors, backend, car, level, frame, sequence):
    expected = {frame: sequence}
    length = frame+10
    events = {frame: [] for frame in expected}
    options = ['-renderer', '3dfx'] if colors == '3dfx' else ['-colors', colors]
    with tempfile.TemporaryDirectory() as tmp:
        wav = Path(tmp) / 'race.wav'
        cmd = [binary, '-game', '3', '-home', tmp, '-data', data, '-res', res, '-backend', backend,
               *options, map_path, '7', '--shot', Path(tmp) / 'race.ppm', '10', '850', '0']
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
                   OS_RALLY_RACE='1', OS_RALLY_ENTRANTS='6', OS_CAR=str(car), OS_COND='0', OS_DIFF=str(level), OS_RALLY_LAPS='3',
                   OS_RALLY_RUN=str(length), OS_RALLY_CONTACT_TRACE='1', OS_SNDWAV=str(wav))
        msg = subprocess.check_output(cmd, env=env, stderr=subprocess.STDOUT, text=True, timeout=180)
        setup = next(line for line in msg.splitlines() if line.startswith('Rally driving:'))
        for frame, stage, sample, voice in re.findall(
                r'Rally mixer contact: frame=(\d+) stage=([\w-]+) sample=(\d+) voice=(-?\d+)', msg):
            if int(frame) in expected:
                events[int(frame)].append((stage, int(sample), int(voice)))
        for frame, pair in events.items():
            assert [(stage, sample) for stage, sample, voice in pair] == expected[frame], (setup, frame, pair)
            voices = [voice for stage, sample, voice in pair]
            assert min(voices) >= 0 and voices[0] != voices[1], (setup, frame, voices)
        total = int(re.search(rf'Rally race: frames={length} .*collisions=(\d+)', msg)[1])
        swept = len(re.findall(r'^Rally contact: frame=',msg,re.MULTILINE))
        assert total > swept > 0, (setup,total,swept)
        with wave.open(str(wav), 'rb') as stream:
            frames = stream.getnframes()
            pcm = stream.readframes(frames)
            assert frames > 0 and any(pcm), setup
        return dict(setup=setup, events=events, swept=swept, separations=total-swept, pcm_frames=frames, pcm_sha256=hashlib.sha256(pcm).hexdigest())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('binary', 'data', 'map', 'output'):
        parser.add_argument('--'+arg, required=True, type=Path)
    args = parser.parse_args()
    profiles = {}
    for res, colors, backend in ([(r,c,'metal') for c in ('256','65k') for r in ('low','high')]
                                + [('high','3dfx',b) for b in ('metal','opengl')]):
        key = f'{res}-{colors}-{backend}'
        cases=[(1,0,859,[('pair',15),('retry-wall',14)]),(1,1,525,[('wall',12),('pair',15)])]
        profiles[key] = [route(args.binary.resolve(), args.data.resolve(), args.map.resolve(), res, colors, backend,
                              car,level,frame,sequence) for car,level,frame,sequence in cases]
        print(key, profiles[key], flush=True)
    report = dict(binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest(), profiles=profiles)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2)+'\n')
