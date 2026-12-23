"""Capture the same daylight and fog race starts in both RGB565 resolutions."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


def capture(binary, data, game, track, res, condition):
    with tempfile.TemporaryDirectory() as home:
        output = Path(home)/'frame.ppm'
        env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
                   OS_COND=str(condition), OS_CAR='2', OS_RALLY_RACE='1', OS_RALLY_ENTRANTS='6',
                   OS_RALLY_RUN='100', OS_S2RUN='20')
        command = [binary,'-game',str(game),'-data',data,'-home',home,'-colors','65k','-res',res,
                   f'build/dec/MAP{track}',str(track),'--shot',output,'1']
        result = subprocess.run(command,env=env,capture_output=True,timeout=55)
        if result.returncode:
            raise RuntimeError(result.stderr.decode(errors='replace')[-1500:])
        magic, sizes, limit, pixels = output.read_bytes().split(b'\n',3)
        width, height = map(int,sizes.split())
        assert magic == b'P6' and limit == b'255' and len(pixels) == width * height * 3
        return pixels, width, height


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary',type=Path)
    parser.add_argument('--previous',type=Path,help='Optional previous executable for pixel differences')
    parser.add_argument('--data',type=Path,required=True,help='Parent of screamer2/ and screamerrally/')
    parser.add_argument('--output',type=Path,required=True)
    args = parser.parse_args()
    rows = []
    for game, name, track in ((3,'screamerrally',3),(2,'screamer2',1)):
        for res in ('low','high'):
            for condition in (0,2):
                params = (args.data/name,game,track,res,condition)
                image, width, height = capture(args.binary.resolve(),*params)
                row = dict(game=game,res=res,condition=condition,width=width,height=height,
                           after=hashlib.sha256(image).hexdigest())
                if args.previous:
                    old, w, h = capture(args.previous.resolve(),*params)
                    assert (width,height) == (w,h)
                    row.update(before=hashlib.sha256(old).hexdigest(),
                               different_pixels=sum(old[i:i+3] != image[i:i+3] for i in range(0,len(image),3)))
                rows.append(row)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(rows,indent=2)+'\n')
    print(f'{len(rows)} 65K race frames recorded in {args.output}')


if __name__ == '__main__':
    main()
