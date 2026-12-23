#!/usr/bin/env python3
"""Exhaust the ten-bit key/ownership/mode branches of original Rally camera input.

Checks a finite logical domain with controlled globals, not physical keys or
complete camera dispatch. No original dependency is intercepted.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
from verify_rally_car import Original


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args();data=a.image.read_bytes()
    digest=hashlib.sha256(data).hexdigest()
    assert digest=='87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67'
    o=Original(data);count=0;changes={str(k):0 for k in (1,2,3,4,6)}
    for player,mask,flags,blocked,display in itertools.product(range(2),range(1024),(0,0x80,0x100,0x180),(0,2),range(3)):
        cam=o.CAR;o.u.mem_write(cam,bytes(0xb00));o.i(cam+0xae4,5)
        o.i(cam+0x40,player);o.i(cam+0x24,17);o.i(cam+0x44,99)
        o.u.mem_write(0x10003d,bytes(bool(mask & (1<<i)) for i in range(10)))
        o.i(0x1207f8,0);o.u.mem_write(0x1190b8,bytes([blocked]));o.i(0x132a28,flags)
        o.i(0x132910,display);o.i(0x1134a4,123);o.i(0x1134a8,456)
        o.run(0x12c40)
        view,slot,attachment,extent0,extent1=5,17,99,123,456
        if mask and not (flags & 0x80 or blocked):
            first=(mask & -mask).bit_length()-1
            if 4*player<=first<4*player+4:
                view=(2,4,6,3)[first-4*player];slot=-1
                if view==4:attachment=0
            elif first==8+player and flags & 0x100:view=1
            if view!=5 and display:
                extent0,extent1=((-27000,0) if view==1 else (-35000,-6000)) if display==1 else (-25000,0)
        expected=[view,slot,attachment,extent0,extent1]
        actual=[o.geti(cam+0xae4),o.geti(cam+0x24),o.geti(cam+0x44),o.geti(0x1134a4),o.geti(0x1134a8)]
        assert actual==expected,(player,mask,flags,blocked,display,actual,expected)
        if view!=5:changes[str(view)]+=1
        count+=1
    a.output.parent.mkdir(parents=True,exist_ok=True)
    result=dict(scope=__doc__,image_sha256=digest,entry='0x12c40',cases=count,passing=count,
                input_domain=dict(player=[0,1],key_masks=1024,mode_flags=[0,128,256,384],driver_block=[0,2],display=[0,1,2]),
                changed_to=changes,fields=['view','trackside_slot','attachment_reset','extent0','extent1'],
                conclusions=['Lowest held function key wins globally, including keys belonging to the other player.',
                             'Player zero uses F1/F2/F3/F4; player one uses F5/F6/F7/F8.',
                             'F9/F10 select trackside only when the 0x100 mode flag permits it.',
                             'Attract flag 0x80 and driver flag 2 suppress selection.'])
    a.output.write_text(json.dumps(result,indent=2)+'\n');print(count,'PASS')


if __name__=='__main__':main()
