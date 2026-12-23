"""Measure the original pause CD player in an Arcade race with a mixed-mode disc."""
import json
from pathlib import Path
import tempfile
import time

from capture_rally_attract_reference import arguments
from capture_rally_spring_reference import capture


def observe(out,base,cmd,arm,wait,read,word):
    def reg(name):
        return int(cmd('EXEC EV '+name).strip().splitlines()[-1],16)
    def visit(pc):
        arm(pc)
        wait([pc],15)
    def tap(key):
        cmd('EXEC REFKEY '+key+' 1')
        time.sleep(.13)
        cmd('EXEC REFKEY '+key+' 0')
    arm()
    time.sleep(2)
    cmd('BREAK')
    arm(0x3da3c)
    tap('ESC')
    wait([0x3da3c],15)
    sp=reg('ESP')
    rows=[word(sp+0x10+4*i) for i in range(word(sp+0x44))]
    assert rows==[0,1,2,3],rows
    keys=word(base+0x3da3e)-0x1c
    def press(scan):
        reply=cmd(f'EXEC SM 168:{keys+scan:x} 01')
        assert read(keys+scan,1)==b'\1',reply
    for _ in range(2):
        press(0x50)
        visit(0x3da3c)
        visit(0x3da3c)
    assert word(sp+0x48)==2
    press(0x1c)
    visit(0x3d458)
    player=reg('ESP')
    drive=word(base+0x3d3ca)
    volume=word(base+0x3d68e)
    def state():
        return dict(button=word(player+0x20),channel=word(player+0x24),
                    tray=word(drive),first=word(drive+6),last=word(drive+10),
                    track=word(drive+14),paused=word(drive+30),
                    volumes=[word(volume),word(volume-4)])
    report=[('open',state())]
    for label,scan in [('next button',0x4d)]*3+[('next track',0x1c),('volume button',0x4d),
                       ('volume down',0x1c),('release',None),('volume up button',0x4d),
                       ('volume up',0x1c),('channel button',0x4d),('channel',0x1c),
                       ('volume up button',0x4b),('volume down button',0x4b),('FX down',0x1c)]:
        if scan:press(scan)
        delta=None
        if label in ('volume down','FX down','volume up'):
            increase=label=='volume up'
            visit(0x3d6ae if increase else 0x3d657)
            delta=reg('EAX' if increase else 'EDX')
        visit(0x3d458)
        result=state()
        if delta is not None:result['ticks']=delta
        report.append((label,result))
    press(1)
    visit(0x2574c)
    assert reg('EAX')==0
    visit(0x23eb9)
    (out/'cd-player.json').write_text(json.dumps(dict(rows=rows,events=report,resumed=True),indent=2)+'\n')
    print(report,flush=True)


if __name__=='__main__':
    parser=arguments()
    parser.add_argument('--music',type=Path,help='Use installed audio files with the game data ISO in a temporary cue')
    parser.set_defaults(fresh_profile=False,pro_track=None)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        if args.music:
            cue=Path(scratch)/'RALLY.CUE'
            toc=[f'FILE "{args.cd.resolve()}" BINARY',' TRACK 01 MODE1/2048',' INDEX 01 00:00:00']
            for i in range(2,11):
                path=(args.music/f'track_{i:02}.mp3').resolve()
                assert path.is_file(),path
                toc.extend((f'FILE "{path}" MP3',f' TRACK {i:02} AUDIO',' INDEX 01 00:00:00'))
            cue.write_text('\n'.join(toc)+'\n')
            args.cd=cue
        capture(args,arcade_probe=observe)
