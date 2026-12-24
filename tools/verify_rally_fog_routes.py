"""Compare fog state submitted in three Rally races with the original 3Dfx program."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zlib

from unicorn.x86_const import UC_X86_REG_EDI, UC_X86_REG_ESI, UC_X86_REG_EBP, UC_X86_REG_EBX
from rally_glide_oracle import GlideImage
from verify_rally_battle_camera_keys import keyboard_shim
from verify_rally_spring_reach import link_probe


def original(dos, condition, view):
    # Original Arcade and High Scores traces enter the weather loader
    # before the camera programs its range. A cache hit retains the table.
    dos.i(0x1435c4, condition)
    # Resume after the loader has read the weather asset.
    if condition == 0:
        dos.u.reg_write(UC_X86_REG_EBP, 1)
        dos.u.reg_write(UC_X86_REG_EDI, 0)
        dos.execute(0x37fe4, 0x37fff)
    elif condition == 1:
        dos.u.reg_write(UC_X86_REG_EBX, 1)
        dos.execute(0x38017, 0x38032)
    else:
        dos.execute(0x38045, 0x38066)
    colour = dict(dos.calls)['_GRFOGCOLORVALUE@4'][0]
    dos.u.reg_write(UC_X86_REG_ESI, dos.geti(0x123738))
    dos.u.reg_write(UC_X86_REG_EDI, dos.geti(0x123734))
    dos.u.reg_write(UC_X86_REG_EBP, view)
    dos.execute(0x23b4f, 0x23b75)
    far, near = -dos.geti(0x174000), -dos.geti(0x174004)
    table = bytes(dos.u.mem_read(0x173f3c, 64))
    return near, far, colour, table, dos.geti(0x12373c)


def instrument(build, root):
    path = Path('port/src/common/glide/render_3dfx.c')
    source = path.read_text()
    marker = '    return os_glide_gpu_draw(r->gpu, &s, out, 3, 0);'
    assert source.count(marker) == 1
    observer = r"""
    if(r->profile==OS_3DFX_PROFILE_RALLY) {
        static FILE *file;
        if(!file)file=fopen(getenv("RALLY_FOG_TRACE"),"ab");
        unsigned slot=s.p[GS_TEXTURE];
        unsigned record[]={m->type,slot?r->cache[slot-1].brighten:0,
                           s.p[GS_FOG_MODE],s.p[GS_FOG_COLOR],(unsigned)near,(unsigned)far};
        unsigned char table[64];
        for(int i=0;i<64;i++)table[i]=(unsigned char)s.f[8+i];
        if(!file || fwrite(record,sizeof record,1,file)!=1 ||
           fwrite(table,sizeof table,1,file)!=1 || fflush(file)!=0)abort();
    }
"""
    probe = root / path.name
    probe.write_text('#include <stdio.h>\n' + source.replace(marker, observer + marker))
    return link_probe(build, root, 'common/glide/render_3dfx', probe)


def night_replay(root, args, probe, image):
    home = root / 'night-recording'
    home.mkdir()
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', OS_ONETHREAD='1', OS_NOINTRO='1')
    flags = ['-game', '3', '-data', args.data.resolve(), '-res', 'high', '-renderer', '3dfx']
    app = args.binary.resolve()
    def start(program, user, keys, options, backend):
        proc = subprocess.run([program, *flags, '-home', user, '-backend', backend],
                              env=dict(env, OS_RALLY_MENU_SCRIPT=keys, **options), capture_output=True, timeout=120)
        assert proc.returncode == 0, (keys, proc.stderr[-600:], proc.stdout[-800:])
    start(app, home, 'abcEQ', {}, 'metal')
    profile = home / 'openscreamer.rally.profile'
    contents = bytearray(profile.read_bytes())
    struct.pack_into('<I', contents, 32+4*4, 1)
    struct.pack_into('<I', contents, len(contents)-4, zlib.crc32(contents[:-4]))
    profile.write_bytes(contents)
    start(app, home, 'DDEEEEEREQ', {'OS_RALLY_FAST_RACE':'1'}, 'metal')
    assert (home / 'openscreamer.rally.replay3.osr').is_file()
    spans = {}
    for view in (1,3):
        near, far, _, table, _ = original(GlideImage(image), 1, view)
        spans[near,far] = table
    rows = {}
    for backend in ('metal','opengl'):
        shots = []
        counts = Counter()
        for tag, program in [('probe',probe),('installed',app)]:
            user = root / ('replay-'+backend+'-'+tag)
            shutil.copytree(home, user)
            shim = keyboard_shim(user,program)
            trace = user / 'draws'
            shot = user / 'camera.ppm'
            start(program, user, 'DDDEDDEQ',
                  dict(OS_RALLY_UTILITY_FIXTURE='1', OS_RALLY_FRAMES='12', OS_RALLY_RACE_CAPTURE=str(shot),
                       OS_TEST_HELD_FKEYS='256', DYLD_INSERT_LIBRARIES=str(shim), RALLY_FOG_TRACE=str(trace)), backend)
            shots.append(hashlib.sha256(shot.read_bytes()).hexdigest())
            if tag == 'probe':
                for kind, glow, mode, target, near, far, table in struct.iter_unpack('<6I64s',trace.read_bytes()):
                    if mode:
                        assert (near,far) in spans and table == spans[near,far] and (target & 0xffffff) == 0
                        counts[far] += 1
        assert counts[27000] and shots[0] == shots[1], (backend, counts, shots)
        rows['replay-'+backend] = dict(fogged_by_far_distance=dict(counts),frame_sha256=shots[0])
    return rows


def main(args):
    image = args.image.read_bytes()
    assert hashlib.sha256(image).hexdigest() == 'a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154'
    results = {}
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        probe = instrument(args.build.resolve(), root)
        for condition in range(3):
            near, far, colour, table, enabled = original(GlideImage(image), condition, 3)
            for backend in ('metal', 'opengl'):
                case = f'{condition}-{backend}'
                frames = []
                counts = Counter()
                for tag, program in [('probe', probe), ('installed', args.binary.resolve())]:
                    home = root / (case + tag)
                    home.mkdir()
                    shot = home / 'race.ppm'
                    trace = home / 'draws'
                    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                               OS_ONETHREAD='1', OS_RALLY_RUN='280', OS_RALLY_RACE='1',
                               OS_COND=str(condition), OS_CAR='0', RALLY_FOG_TRACE=str(trace))
                    proc = subprocess.run([program, '-game', '3', '-data', args.data.resolve(), '-home', home,
                                           '-res', 'high', '-renderer', '3dfx', '-backend', backend,
                                           'build/dec/MAP3', '3', '--shot', shot, '10', '850', '0'],
                                          env=env, capture_output=True, timeout=90)
                    assert proc.returncode == 0 and shot.is_file(), (case, proc.stderr[-800:])
                    frames.append(hashlib.sha256(shot.read_bytes()).hexdigest())
                    if tag == 'probe':
                        for kind, glow, mode, target, start, stop, actual in struct.iter_unpack('<6I64s', trace.read_bytes()):
                            if enabled:
                                assert (start, stop) == (near, far), (case, start, stop, near, far)
                            # STRT3FX 0xcc388 suppresses fog on additive glow.
                            assert mode == (3 if enabled and not (kind == 288 and glow) else 0), (case, kind, glow, mode)
                            if mode:
                                assert target & 0xffffff == colour and actual == table, (case, target, colour, actual.hex(), table.hex())
                            counts[mode] += 1
                assert frames[0] == frames[1] and sum(counts.values())
                results[case] = dict(draws=sum(counts.values()), fogged=counts[3], original_near=near, original_far=far,
                                     colour=colour, frame_sha256=frames[0])
                print(case, results[case], flush=True)
        results.update(night_replay(root,args,probe,image))
        pairs = {}
        for first in range(3):
            for second in range(3):
                dos = GlideImage(image)
                original(dos, first, 3)
                near, far, colour, table, enabled = original(dos, second, 3)
                _, _, _, cold, _ = original(GlideImage(image), second, 3)
                pairs[f'{first}-{second}'] = dict(near=near,far=far,colour=colour,enabled=enabled,
                    changed_from_cold=sum(a!=b for a,b in zip(table,cold)), table_sha256=hashlib.sha256(table).hexdigest())
        results['original_weather_transitions'] = pairs
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('data', 'image', 'build', 'binary', 'output'):
        parser.add_argument('--' + key, required=True, type=Path)
    main(parser.parse_args())
