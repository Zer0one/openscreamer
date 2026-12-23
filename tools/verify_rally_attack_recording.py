"""Drive both Time Attack seats from the menu and check the original-compatible winner after restart."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from verify_rally_ranked_replay import original_file


def describe(raw, pilot, reference, controls):
    count, seat = struct.unpack_from('<II', raw)
    assert count > 2 and seat == pilot and len(raw) == 724+count*32
    different = [hex(i) for i in range(4,724) if raw[i] != reference[i]]
    assert not different, (seat, different)
    lower,upper,max_elapsed=struct.unpack('<3f',struct.pack('<3f',.02,.2,.3))
    with controls.open() as inputs:
        for at in range(count):
            frame,gas,brake,steer,analog,up,down,ai = map(float,inputs.readline().split(','))
            assert frame == at and not analog and not ai
            step, elapsed, *buttons = struct.unpack_from('<2f6i',raw,724+32*at)
            assert lower <= step <= upper and 0 < elapsed <= max_elapsed
            assert buttons == [round(1023*gas),round(1023*brake),1023*(steer>.3),
                               1023*(steer<-.3),1023*up,1023*down], (seat,at,buttons)
    return dict(records=count, sha256=hashlib.sha256(raw).hexdigest(), pilot=seat)


def main(args):
    references = [path.read_bytes() for path in args.reference]
    outputs = []
    routes = {}
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        media = root/'game'
        media.mkdir()
        for child in args.data.resolve().iterdir():
            if child.name.upper() not in ('REPLAYS','CONFIG'):
                (media/child.name).symlink_to(child)
        config = media/'CONFIG'
        config.mkdir()
        for child in (args.data/'CONFIG').resolve().iterdir():
            if child.name.upper()!='CHOICE.DAT':
                (config/child.name).symlink_to(child)
        imports = media/'REPLAYS'
        imports.mkdir()
        for res,colors,backend in [(r,c,'metal') for r in ('low','high') for c in ('256','65k')]+[('high','3dfx',b) for b in ('metal','opengl')]:
            name = f'{res}-{colors}-{backend}'
            command = [args.binary,'-game','3','-data',media,'-res',res,'-backend',backend,
                       '-renderer' if colors=='3dfx' else '-colors',colors]
            def drive(home, keys, controls):
                env = dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                           OS_ONETHREAD='1',OS_RALLY_FAST_RACE='1',OS_RALLY_NAME_TRACE='1',
                           OS_RALLY_MENU_SCRIPT=keys,OS_RALLY_REPLAY=str(controls.resolve()))
                proc = subprocess.run(command+['-home',home],env=env,capture_output=True,text=True,timeout=150)
                assert proc.returncode == 0 and 'Rally Time Attack result: exit_flags=3' in proc.stdout,proc.stderr[-600:]+proc.stdout[-1400:]
                return proc.stdout
            pair = []
            imported = imports/'ATTACK2.RPL'
            for seat in (0,1):
                home = root/f'{name}-{seat}'
                home.mkdir()
                log = drive(home,'milEDDEEEEEREQ',args.controls[seat])
                assert f'pilot={seat} records=' in log
                path = home/'openscreamer.rally.replays/ATTACK2.RPL'
                raw = path.read_bytes()
                pair.append(describe(raw,seat,references[seat],args.controls[seat]))
                if name=='low-256-metal':
                    outputs.append(raw)
                if seat==0:
                    imported.write_bytes(raw)
                else:
                    assert hashlib.sha256(imported.read_bytes()).hexdigest()==pair[0]['sha256']
                    # Seat zero's slower input is now played against the saved seat one.
                    loss = drive(home,'DDEEEEEREQ',args.controls[0])
                    assert 'Rally DOS ghost: loaded ATTACK2.RPL pilot=1' in loss
                    assert 'Rally DOS ghost: saved' not in loss and raw == path.read_bytes()
            imported.unlink()
            routes[name] = pair
            print(name,pair,flush=True)
        assert all(pair==next(iter(routes.values())) for pair in routes.values())
        editions = ('rally','STARTH','START65L','START65H','rally-3dfx')
        for data in outputs:
            for edition in editions:
                assert original_file(edition,data)==data
        edges=check_sources(root,media,args,outputs)
        args.output.write_text(json.dumps(dict(routes=routes,original_readers_writers=editions,
                                               losing_run_preserves_winner=True,sources=edges),indent=2)+'\n')


def check_sources(root,media,args,outputs):
    import zlib
    source=media/'REPLAYS/ATTACK2.RPL'
    def run(home,keys,controls=None):
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',OS_NOINTRO='1',
                 OS_ONETHREAD='1',OS_RALLY_FAST_RACE='1',OS_RALLY_NAME_TRACE='1',OS_RALLY_MENU_SCRIPT=keys)
        if controls:env['OS_RALLY_REPLAY']=str(controls.resolve())
        proc=subprocess.run([args.binary,'-game','3','-data',media,'-home',home],env=env,
                            capture_output=True,text=True,timeout=120,check=True)
        return proc.stdout
    home=root/'mixed';home.mkdir()
    source.write_bytes(outputs[0])
    initial=run(home,'milEDDEEEEEREQ')
    assert 'loaded ATTACK2.RPL pilot=0' in initial and 'Rally ghost: kept' in initial
    assert (home/'openscreamer.rally.ghost3.winner').is_file() and source.read_bytes()==outputs[0]
    repeated=run(home,'DDEEEEEREQ')
    assert 'Rally ghost: loaded track=3' in repeated and 'loaded ATTACK2.RPL' not in repeated
    source.write_bytes(outputs[1])
    replaced=run(home,'DDEEEEEREQ')
    assert 'loaded ATTACK2.RPL pilot=1' in replaced
    # Disabled playback still reads the original descriptor, alternates the
    # live driver's side, and needs no body to do so.
    home=root/'hidden';home.mkdir()
    run(home,'milEQ')
    profile=home/'openscreamer.rally.profile'
    buf=bytearray(profile.read_bytes());buf[32+8*4]|=16
    struct.pack_into('<I',buf,len(buf)-4,zlib.crc32(buf[:-4]));profile.write_bytes(buf)
    source.write_bytes(outputs[0][:724])
    hidden=run(home,'DDEEEEEREQ',args.controls[1])
    assert 'loaded ATTACK2.RPL' not in hidden and 'saved track=3 pilot=1' in hidden
    saved=(home/'openscreamer.rally.replays/ATTACK2.RPL').read_bytes()
    assert struct.unpack_from('<I',saved,344+0x160)[0]==0 and source.read_bytes()==outputs[0][:724]
    source.unlink()
    for kind in ('truncated','invalid_clock'):
        home=root/kind;home.mkdir()
        dest=home/'openscreamer.rally.replays/ATTACK2.RPL';dest.parent.mkdir()
        damaged=bytearray(outputs[0][:725] if kind=='truncated' else outputs[0])
        if kind=='invalid_clock':struct.pack_into('<f',damaged,724,float('nan'))
        dest.write_bytes(damaged)
        log=run(home,'milEDDEEEEEREQ',args.controls[0])
        assert 'loaded ATTACK2.RPL' not in log and 'Rally ghost: kept' in log
        assert dest.read_bytes()==damaged and 'Rally DOS ghost: saved' not in log
    # Replay the same driving sequence with a button binding and inverted
    # pedal/shift polarity. Change only the disposable install's configuration.
    controls=media/'CONFIG/CONTROLS.CFG'
    default=controls if controls.exists() else media/'CONFIG/DEFCTRL.CFG'
    bindings=bytearray(default.read_bytes())
    struct.pack_into('<i',bindings,64,2)
    for action in (0,1,4,5):struct.pack_into('<i',bindings,28*action+20,-1)
    controls.unlink(missing_ok=True)
    controls.write_bytes(bindings)
    home=root/'buttons';home.mkdir()
    run(home,'milEDDEEEEEREQ',args.controls[0])
    actual=(home/'openscreamer.rally.replays/ATTACK2.RPL').read_bytes()
    expected=bytearray(outputs[0])
    for start in (8,176):expected[start:start+168]=bindings[:168]
    for at in range(724,len(expected),32):
        gas,brake,left,right,up,down=struct.unpack_from('<6i',expected,at+8)
        struct.pack_into('<6i',expected,at+8,-gas,-brake,right-left,0,-up,-down)
    assert actual==expected
    for edition in ('rally','STARTH','START65L','START65H','rally-3dfx'):
        assert original_file(edition,actual)==actual
    if args.button_sample:
        args.button_sample.parent.mkdir(parents=True,exist_ok=True)
        args.button_sample.write_bytes(actual)
    return dict(native_winner_after_restart=True,changed_original_selected=True,
                disabled_header_only=True,truncated_preserved=True,invalid_clock_preserved=True,
                button_binding_records=(len(actual)-724)//32)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('data','binary','output'):
        p.add_argument('--'+key,type=Path,required=True)
    for key in ('controls','reference'):
        p.add_argument('--'+key,type=Path,nargs=2,required=True,metavar=('FIRST','SECOND'))
    p.add_argument('--button-sample',type=Path,help='Retain the button-bound winner for DOSBox-X playback')
    main(p.parse_args())
