"""Replay body updates bracketing the first large height change in five unfinished AI runs."""
import argparse
import json
import os
import struct
import tempfile
from pathlib import Path

from verify_rally_body_routes import RECORD, compare, probe, profiles
from verify_rally_race_clock import boot, clock_source


# One-based diagnostic update at which this opponent first exceeded the course
# height range. Cases use the schedules and roster of verify_rally_race_clock.
CASES = [(6, 3, 454, True), (6, 3, 7487, False), (1, 4, 7200, False),
         (5, 1, 325, False), (5, 4, 377, False)]


def collect(binary, data, home, track, frame, steady):
    capture = home/'body.bin'
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1',
               OS_RALLY_RACE='1', OS_RALLY_ENTRANTS='6', OS_RALLY_RUN=str(frame+3),
               OS_RALLY_LAPS='3', OS_CAR='4', OS_COND='0', OS_DIFF='0',
               RALLY_BODY_CAPTURE=str(capture), RALLY_BODY_BEGIN=str(frame-3),
               RALLY_BODY_END=str(frame+3))
    if steady:
        env['RALLY_STEADY'] = '1'
    else:
        env.pop('RALLY_STEADY', None)
    log = boot(binary, data, home, ['-res','high','-colors','65k',f'build/dec/MAP{track}',
                                  str(track),'--shot',home/'race.ppm','10','850','0'], env)
    assert f'Rally race: frames={frame+3} ' in log
    return capture.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ('build','data','output'):
        parser.add_argument('--'+field, type=Path, required=True)
    args = parser.parse_args()
    results = {}
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        binary = probe(args.build.resolve(), tmp, clock_source(tmp))
        for track, driver, frame, steady in CASES:
            records = collect(binary,args.data.resolve(),tmp,track,frame,steady)
            moments = []
            for index,step,_,*fields in RECORD.iter_unpack(records):
                table,before,after = fields[-3:]
                before_y, = struct.unpack_from('<i',before,0x4dc)
                after_y, = struct.unpack_from('<i',after,0x4dc)
                if index!=frame-1 or abs(before_y)>30000 or abs(after_y)<=30000:
                    continue
                wheels=[]
                for wheel in range(4):
                    rate, = struct.unpack_from('<i',before,0x59c+112*wheel)
                    if struct.unpack_from('<i',after,0x5a4+112*wheel)[0]==-2147483648:
                        wheels.append(dict(wheel=wheel,rate=rate,
                            coefficient=struct.unpack_from('<I',table,4*rate)[0]))
                moments.append(dict(step=step,before_y=before_y,after_y=after_y,wheels=wheels))
            checks={name:compare(name,records) for name in profiles if name!='s2'}
            key=f'map{track}-driver{driver}-'+('steady' if steady else 'variable')
            results[key]=dict(frame=frame,transitions=moments,editions=checks)
            print(key,moments,checks['rally']['first_differences'],flush=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(results, indent=2)+'\n')
    assert all(case['transitions'] and all(not check['first_differences']
               for check in case['editions'].values()) for case in results.values())


if __name__=='__main__':
    main()
