#!/usr/bin/env python3
"""Capture a local Italian Rally executable with the instrumented DOSBox-X.
REFSCREEN and REFKEY are provided by the project's reference debugger build.
The guest install is mounted read-only; all captures and settings are isolated.
"""
import argparse
from contextlib import contextmanager
import os
from pathlib import Path
import pty
import select
import socket
import subprocess
import tempfile
import threading
import time

def arguments():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('exe',choices=['STARTL','STARTH','START65L','START65H','STRT3FX'])
    ap.add_argument('--dosbox',type=Path,default=Path('build/verification/rally-player-cameras/original/menu-dosbox-x'))
    ap.add_argument('--guest',type=Path,default=Path('build/verification/sr-pose-audit/dos'))
    ap.add_argument('--cd',type=Path,default=Path('build/assessment/rally-dosbox/rally-data.iso'))
    ap.add_argument('--output',type=Path,required=True)
    return ap


@contextmanager
def original_session(a, *, writable=False, choice=None, fresh_choice=False,replay=None):
    dest=a.output.resolve()
    dest.mkdir(parents=True,exist_ok=True)
    if not (a.guest/'SR'/(a.exe+'.EXE')).is_file() or not a.cd.is_file():
        raise FileNotFoundError('Missing guest installation or CD')
    with socket.socket() as server,tempfile.TemporaryDirectory() as tmp:
        server.bind(('127.0.0.1',0));server.listen(1);server.settimeout(15)
        overlay_mount = ''
        setup=getattr(a,'sound_setup',None)
        if writable or choice is not None or fresh_choice or replay is not None or setup is not None:
            overlay = Path(tmp)/'writes'
            overlay.mkdir()
            if choice is not None or fresh_choice:
                config = overlay/'SR'/'CONFIG'
                config.mkdir(parents=True)
                if fresh_choice:
                    assert choice is None
                    (config/'.DBOVERLAY_DEL_CHOICE.DAT').touch()
                else:
                    (config/'CHOICE.DAT').write_bytes(choice)
            if setup is not None:
                config=overlay/'SR'/'CONFIG'
                config.mkdir(parents=True,exist_ok=True)
                (config/'SETUP.CFG').write_bytes(setup)
            if replay is not None:
                target=overlay/'SR/REPLAYS'
                target.mkdir(parents=True)
                (target/replay.name).write_bytes(replay.read_bytes())
            overlay_mount = f'mount c "{overlay}" -t overlay\n'
        data_drive=getattr(a,'data_drive',None)
        mount_disc=(f'mount d "{data_drive.resolve()}" -ro' if data_drive
                    else f'imgmount d "{a.cd.resolve()}" -t iso')
        conf=Path(tmp)/'dosbox.conf'
        conf.write_text(f'''[sdl]
output=surface
fullscreen=false
mapperfile={tmp}/mapper.map
[dosbox]
mcp_server={server.getsockname()[1]}
machine=vesa_oldvbe
memsize=32
captures={dest}
[render]
aspect=false
scaler=none
[cpu]
core=normal
cputype=pentium
cycles={getattr(a, 'cycles', 'max')}
[voodoo]
voodoo_card=software
glide=false
voodoo_maxmem=false
[autoexec]
mount c "{a.guest.resolve()}" -ro
{overlay_mount}{mount_disc}
c:
cd SR
{a.exe}.EXE
''')
        master,slave=pty.openpty()
        cmd=[str(a.dosbox.resolve()),'-conf',str(conf),'-defaultdir',tmp,'-nopromptfolder','-fastlaunch','-log-con']
        env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',TERM='xterm')
        child=subprocess.Popen(cmd,cwd=tmp,env=env,stdin=slave,stdout=slave,stderr=slave)
        os.close(slave)
        stop=threading.Event()
        def drain():
            with (dest/'session.log').open('wb') as log:
                try:
                    while not stop.is_set():
                        if select.select([master],[],[],.2)[0]:
                            block=os.read(master,8192)
                            if not block:break
                            log.write(block)
                except OSError:pass
        pump=threading.Thread(target=drain)
        pump.start()
        try:
            conn,_=server.accept()
            with conn:
                conn.settimeout(10)
                with conn.makefile('rb') as stream:
                    sequence = 0
                    def request(command):
                        nonlocal sequence
                        sequence += 1
                        conn.sendall(f'REQ {sequence} {command}\n'.encode())
                        lines = []
                        while True:
                            line = stream.readline()
                            if not line:
                                raise EOFError('DOSBox-X disconnected')
                            if line == f'END {sequence}\n'.encode():
                                return b''.join(lines).decode(errors='replace')
                            lines.append(line)
                    yield request, Path(tmp)
        finally:
            child.terminate()
            try:child.wait(timeout=2)
            except subprocess.TimeoutExpired:child.kill();child.wait()
            stop.set();pump.join();os.close(master)

def main():
    parser = arguments()
    parser.add_argument('--skip-after', type=float, default=30)
    a = parser.parse_args()
    with original_session(a) as (command, _):
        begin=time.monotonic()
        pressed=released=False
        while time.monotonic()-begin<a.skip_after+3.5:
            t=time.monotonic()-begin
            if t>=a.skip_after and not pressed:
                command('EXEC REFKEY ESC 1');pressed=True
            if t>=a.skip_after+.35 and not released:
                command('EXEC REFKEY ESC 0');released=True
            command('EXEC REFSCREEN')
            time.sleep(.07 if pressed else .7)


if __name__=='__main__':
    main()
