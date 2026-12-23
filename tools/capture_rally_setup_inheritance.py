"""Follow a ranked DOS replay into a new Championship race and read the entrant setup rows."""
import json
from pathlib import Path
import struct
import tempfile
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import run
from verify_rally_fog_sequence import fixtures


def capture(out,base,cmd,arm,wait,read,word,key,active):
    target=word(base+0x2ba92)
    def rows():
        return [list(struct.unpack('<6i',read(target+36+i*44,24))) for i in range(6)]
    report={'scores':rows()}
    def save():
        (out/'inheritance.json').write_text(json.dumps(report,indent=2)+'\n')
    save()
    def enter(site,button):
        arm(site)
        for attempt in range(10):
            key(button)
            try:
                wait([site],2)
                return
            except TimeoutError:
                if attempt==9:raise
    enter(0x37528,'ESC')
    enter(0x30610,'ESC')
    arm()
    time.sleep(.8)
    deadline=time.monotonic()+22
    while word(active)!=1 and time.monotonic()<deadline:key('RIGHT')
    assert word(active)==1
    cmd('BREAK')
    enter(0x382d8,'ENTER')
    enter(0x33f4c,'ENTER')
    enter(0x2ba81,'ENTER')
    # Choose the first custom setup at the garage-to-race initializer boundary.
    # This leaves all six previous entrant records exactly as the game supplied them.
    slot=word(base+0x2bac3)
    cmd(f'EXEC SMP {slot:x} d:0')
    assert word(slot)==0
    report['before_setup']=rows()
    arm(0x2bb6b);wait([0x2bb6b])
    report['initialized']=rows()
    save()
    arm(0x28517)
    actual=[]
    for driver in range(6):
        wait([0x28517],30)
        pointer=int(cmd('EXEC EV EDX').strip().splitlines()[-1],16)
        idx,rem=divmod(pointer-target-36,44)
        assert 0<=idx<6 and rem==0
        actual.append(dict(entrant=idx,setup=list(struct.unpack('<6i',read(pointer,24)))))
        arm(0x2851c);wait([0x2851c])
        if driver<5:arm(0x28517)
    report['constructor']=actual
    save()
    assert {r['entrant'] for r in actual}==set(range(6))
    assert all(r['setup']==report['initialized'][r['entrant']] for r in actual)
    assert report['before_setup'][1:]==report['initialized'][1:]
    print(report,flush=True)


if __name__=='__main__':
    p=arguments()
    for arg in ('choice','recording'):
        p.add_argument('--'+arg,type=Path,required=True)
    p.set_defaults(pro_track=None,profile=None,menu_team=None,ghost=False,traffic=False,observe=False,timeout=70)
    args=p.parse_args()
    if args.exe!='STARTL':p.error('Live constructor sites are pinned to STARTL')
    with tempfile.TemporaryDirectory() as d:
        choice,files=fixtures(Path(d),args.choice,args.recording,(0,))
        args.replay=files[0]
        run(args,choice=choice,after_scores=capture)
