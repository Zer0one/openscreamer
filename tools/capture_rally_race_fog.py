"""Observe STRT3FX weather and range calls at normal Arcade startup in DOSBox-X."""
import json
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_ranked_reference import SITES
from capture_rally_spring_reference import capture


def run(args):
    demo,name,main,active,_,_,reader=SITES['STRT3FX']
    def race(output,tmp,base,cmd,arm,wait,read,word,key,selector):
        end=time.monotonic()+15
        while word(selector)!=0 and time.monotonic()<end:
            key('RIGHT')
        assert word(selector)==0
        setup, colour, distance, loop = 0x3d83b, 0x54e99, 0x5527a, 0x34815
        cmd('BREAK')
        arm(setup)
        for _ in range(60):
            if f'\n160 {base+setup:x}\n' in cmd('EXEC EV CS EIP'):
                break
            key('ENTER')
        wait([setup])
        # Arcade normally picks clear weather. Repeat the earlier China fixture
        # at the same store and let the game load its own selected resources.
        weather=word(base+0x3d835+2)
        assert word(weather)==0
        cmd(f'EXEC SMP {weather:x} d:{args.weather:x}')
        assert word(weather)==args.weather
        calls=[]
        arm(colour,distance,loop)
        for _ in range(60):
            pos=cmd('EXEC EV CS EIP')
            if any(f'\n160 {base+pc:x}\n' in pos for pc in (colour,distance,loop)):
                break
            key('ENTER')
        for _ in range(50):
            at=wait([colour,distance,loop])
            if at==loop:
                break
            raw=cmd('EXEC EV EAX EDX ESP').strip().splitlines()[-1]
            eax,edx,esp=(int(value,16) for value in raw.split())
            addr=word(base+0x5528e)
            calls.append(dict(site=hex(at),caller=hex(word(esp)-base),eax=eax,edx=edx,
                              cached_range=struct.unpack('<2i',read(addr,8)),
                              prior_colour=word(word(base+0x54eb6+1))))
            arm(colour,distance,loop)
        assert at==loop and calls,calls
        ptr=word(base+0x5528e)
        far,near=struct.unpack('<2i',read(ptr,8))
        actual=word(word(base+0x23b4f+1))
        assert actual==args.weather
        result=dict(weather=actual,colour=word(word(base+0x54eb6+1)),near=-near,far=-far,
                    table=read(ptr-0xc4,64).hex(),calls=calls)
        (output/'arcade.json').write_text(json.dumps(result,indent=2)+'\n')
        print(result,flush=True)
    capture(args,main_probe=race,menu_sites=(demo,name,main,active,reader+0x52))


if __name__=='__main__':
    p=arguments()
    p.add_argument('--weather',type=int,required=True,choices=range(3))
    p.set_defaults(pro_track=None,fresh_profile=False)
    args=p.parse_args()
    assert args.exe=='STRT3FX'
    run(args)
