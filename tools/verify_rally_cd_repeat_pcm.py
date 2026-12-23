"""Measure end-of-track silence and restart positions in the installed game mixer."""
from array import array
import argparse
import itertools
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import wave
import zlib

from verify_rally_cd_drive import fixture
from verify_rally_cd_player import PROFILES


def occupied(wav):
    with wave.open(str(wav), 'rb') as audio:
        assert audio.getparams()[:3] == (2, 2, 22050)
        samples = array('h', audio.readframes(audio.getnframes()))
    runs = []
    position = 0
    for on, values in itertools.groupby(samples[::2], key=lambda sample: abs(sample) > 10):
        count = sum(1 for _ in values)
        if on:
            runs.append([position, count])
        position += count
    return runs


def verify(args, work):
    data = fixture(args.data, work, 'short')
    music = data / 'music'
    track_frames = 4410  # one tenth of a second
    for number in range(2, 11):
        with wave.open(str(music / f'track_{number:02}.wav'), 'wb') as audio:
            audio.setparams((2, 2, 44100, 0, 'NONE', 'not compressed'))
            audio.writeframes(struct.pack('<hh', 8000, -8000) * track_frames)
    report = {}
    for res, colors, backend in PROFILES:
        name = f'{res}-{colors}-{backend}'
        opt = ['-renderer', '3dfx'] if colors == '3dfx' else ['-colors', colors]
        home = work / name
        home.mkdir()
        wav = home / 'mix.wav'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                   OS_NOINTRO='1', OS_ONETHREAD='1', OS_SFXVOL='0', OS_CDVOL='1', OS_MUSICLOG='1',
                   OS_SNDWAV=str(wav), OS_RALLY_MENU_SCRIPT='.' * 92 + 'Q')
        cmd = [args.binary.resolve(), '-game', '3', '-data', data, '-home', home,
               '-res', res, '-backend', backend, *opt]
        run = subprocess.run(cmd, env=env, capture_output=True, timeout=60)
        assert run.returncode == 0, (name, run.stdout[-1200:], run.stderr[-1200:])
        assert run.stdout.count(b"cd: track 3 from") == 5, (name, run.stdout[-2000:])
        spans = occupied(wav)
        # Menu updates occur every two ticks; a due poll precedes mixing its frame.
        expected = [[0, 2205]] + [[tick * 22050 // 100 - 441, 2205] for tick in (40, 80, 120, 160)]
        assert spans == expected, (name, spans, expected)
        report[name] = dict(track=3, rate=22050, audible_spans=spans)
        # Read the saved slider through the normal profile loader. These
        # are samples from the CD decoder with the other voices silenced.
        subprocess.run(cmd, env=dict(env, OS_RALLY_MENU_SCRIPT='abcEQ'),
                              capture_output=True, timeout=60, check=True)
        profile = home / 'openscreamer.rally.profile'
        saved = profile.read_bytes()
        gains = {}
        for slider in (0, 127, 128, 16384, 32767):
            changed = bytearray(saved)
            word = 0x6c // 4  # CD slider in the encoded DOS CHOICE block
            encoded = (slider + word * 0x1050c) ^ word
            struct.pack_into('<I', changed, 6140 + word * 4, encoded)
            struct.pack_into('<I', changed, len(changed)-4, zlib.crc32(changed[:-4]))
            profile.write_bytes(changed)
            subprocess.run(cmd, env=dict(env, OS_RALLY_MENU_SCRIPT='.'*8+'Q'),
                           capture_output=True, timeout=60, check=True)
            with wave.open(str(wav),'rb') as audio:
                frame = struct.unpack('<hh', audio.readframes(1))
            level = max(1, slider >> 7)
            expected = int(4000 * level / 255)
            assert all(abs(got-want)<=1 for got,want in zip(frame,(expected,-expected))), (name,slider,frame)
            gains[slider] = frame
        report[name]['slider_stereo_pcm'] = gains
        # Enter Arcade through the name, car and circuit pages. The game's
        # sound device is reopened for the race, so this WAV contains race audio.
        race_home = work / (name + '-race')
        race_home.mkdir()
        cmd[cmd.index(home)] = race_home
        race_wav = race_home / 'mix.wav'
        env.update(OS_SNDWAV=str(race_wav), OS_RALLY_MENU_SCRIPT='abcEEDDEEEDEQ',
                   OS_RALLY_RACE_KEYS='.' * 80, OS_RALLY_FRAMES='80',
                   OS_RALLY_RACE_CAPTURE=str(race_home / 'frame.ppm'))
        run = subprocess.run(cmd, env=env, capture_output=True, timeout=90)
        assert not run.returncode, (name, run.stdout[-1200:], run.stderr[-1200:])
        spans = occupied(race_wav)
        print(name, 'race', spans[:14], flush=True)
        assert len(spans) >= 5 and all(length == 2205 for _, length in spans[:-1]), (name, spans)
        assert all(b[0] - a[0] == 8820 for a,b in zip(spans[1:-1], spans[2:])), (name, spans)
        report[name]['race_audible_spans'] = spans
    return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for key in ('binary', 'data', 'output'):
        p.add_argument('--' + key, type=Path, required=True)
    args = p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        result = verify(args, Path(tmp))
    args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(len(result), 'menu profiles matched the original repeat interval')
