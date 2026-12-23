"""Finish Time Attack and Arcade in one process, then replay the Arcade result after restart."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time

from verify_rally_recorded_race import race_profile
from verify_rally_dos_profile_routes import MENU


def check(args, resolution, colors, backend):
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        media=root/'game'
        media.mkdir()
        for child in args.data.resolve().iterdir():
            if child.name.upper() not in ('CONFIG','REPLAYS'):
                (media/child.name).symlink_to(child)
        (media/'REPLAYS').mkdir()
        cfg=media/'CONFIG'
        cfg.mkdir()
        for child in (args.data/'CONFIG').resolve().iterdir():
            if child.name.upper()!='CHOICE.DAT':
                (cfg/child.name).symlink_to(child)
        (cfg/'CHOICE.DAT').write_bytes(race_profile(args.choice.read_bytes()))
        home=root/'home'
        home.mkdir()
        input_file=root/'controls.csv'
        input_file.symlink_to(args.attack.resolve())
        command=[args.binary,'-game','3','-home',home,'-data',media,'-res',resolution,
                 '-backend',backend,'-renderer' if colors=='3dfx' else '-colors',colors]
        base=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',
                  OS_RALLY_FAST_RACE='1',OS_RALLY_NAME_TRACE='1',OS_ONETHREAD='1',OS_NOINTRO='1')
        trace=root/'race.log'
        with trace.open('w') as log:
            with subprocess.Popen(command,stdout=log,stderr=log,env=dict(base,
                      OS_RALLY_REPLAY=str(input_file),OS_RALLY_MENU_SCRIPT='DDEEEEEREXXEEEERREQ')) as proc:
                try:
                    # Once the first race has recorded inputs it owns an open fd.
                    # Its successor opens the new path on entry, like a second driver.
                    private=home/f'openscreamer.rally.replay3.tmp.{proc.pid}'
                    deadline=time.monotonic()+30
                    while not (private.exists() and private.stat().st_size>8192):
                        if proc.poll() is not None or time.monotonic()>deadline:
                            raise RuntimeError(trace.read_text()[-3000:])
                        time.sleep(.005)
                    switch=root/'arcade.csv'
                    switch.symlink_to(args.arcade.resolve())
                    switch.replace(input_file)
                    assert proc.wait(timeout=120)==0,trace.read_text()[-3000:]
                finally:
                    if proc.poll() is None:proc.kill()
        log=trace.read_text()
        assert 'Rally Time Attack result: exit_flags=3' in log and 'Rally Arcade result: exit_flags=3' in log,log[-2200:]
        [saved]=(home/'openscreamer.rally.replays').glob('*/REP012B.RPL')
        raw=saved.read_bytes()
        slots=[struct.unpack_from('<I',raw,344+32+44*i)[0] for i in range(6)]
        original=args.header.read_bytes()
        assert len(original)==2*168+380
        original_slots=[struct.unpack_from('<I',original,336+32+44*i)[0] for i in range(6)]
        assert slots==original_slots==[1,0,3,2,1,0],slots
        # Match the bytes carried between the two modes. DOS left the first
        # race from the pause page while the native driver crossed the finish.
        for start,end in [(0x12c,0x158),(0x160,0x164)]:
            assert raw[344+start:344+end]==original[336+start:336+end],hex(start)
        count=struct.unpack_from('<I',raw)[0]
        replay=subprocess.run(command,env=dict(base,OS_RALLY_MENU_SCRIPT=MENU+'RRRREQ',
                              OS_RALLY_GRID_TRACE='1'),capture_output=True,text=True,check=True,timeout=120)
        assert f'consumed={count-1}' in replay.stdout,replay.stdout[-2000:]
        after=replay.stdout.split(f'consumed={count-1}',1)[1]
        assert 'page=4 player=0' in after,after[-1600:]
        entrants=[line for line in replay.stdout.splitlines() if line.startswith('Rally grid:')]
        assert len(entrants)==6,entrants
        positions=[tuple(int(next(field.split('=')[1] for field in line.split() if field.startswith(key+'=')))
                         for key in ('x','z')) for line in entrants]
        reference=(args.reference/'field.dat').read_bytes()
        expected=[struct.unpack_from('<3i',reference,32*i)[::2] for i in range(6)]
        assert positions==expected,(positions,expected)
        return dict(records=count,header_slots=slots,replayed_positions=positions,
                    inherited_fields_match=True,returned_to_high_scores=True,original=args.reference.name)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('binary','data','choice','attack','arcade','reference','header','output'):
        parser.add_argument('--'+arg,type=Path,required=True)
    args=parser.parse_args()
    variants=[(r,c,'metal') for r in ('low','high') for c in ('256','65k')]
    variants.extend(('high','3dfx',backend) for backend in ('metal','opengl'))
    result={'-'.join(v):check(args,*v) for v in variants}
    args.output.write_text(json.dumps(result,indent=2)+'\n')
    print(result)
