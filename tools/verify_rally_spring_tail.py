"""Compare damaged spring compression at the six grip entries beyond the final ordinary easing row."""
import argparse
import ctypes as C
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile
from types import SimpleNamespace

from rally_f0_page_routes import profiles, read
from rally_f0_replays import indexed, match
from verify_rally_car import Original, Contact, Suspension, SuspensionInput


def track_words(file):
    text=file.read_text(encoding='latin1').split('TRACK_DATA',1)[1].split('END_LIST',1)[0]
    tokens=' '.join(line.split('*')[0] for line in text.splitlines()).split()
    return b''.join(struct.pack('<f',float(t[1:])) if t[0]=='f' else struct.pack('<i',int(t[1:])) for t in tokens)


def compare(name,lib,assets,live):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    dos=Original(image)
    dos.CAR=0x280000
    fields={}
    catalog=SimpleNamespace(functions=indexed(name))
    baseline=indexed('rally')
    pc=match(catalog,baseline,0x19ed4,fields)
    match(catalog,baseline,0x3e64c,fields)
    tail=fields[0x12584c]
    assert tail==fields[0x120a2c]+5000*4
    source=tail+28*4
    # The track initializer reads the original first surface record at this address.
    owners=[f['entry'] for f in read('direct-closure/'+name+'-facts')['functions']
            if any(i['text']==f'MOV ESI,{source:#x}' for i in f['instructions'])]
    assert len(owners)==1
    tested=0
    changed=0
    altitude_cases=0
    rounded_body_differences=0
    finite_other=0
    adjacent_cases=0
    exceptional=[]
    for n in range(1,8):
        file=assets/f'MAP{n}'/f'MAP{n}DAT.DTR'
        raw=track_words(file)
        assert len(raw)==68*4
        if n==live['track']+1:
            assert list(struct.unpack('<30I',raw[:120]))==live['easing_tail_words'][14:44]
        dos.u.mem_write(tail+14*4,raw)
        inp=SuspensionInput()
        inp.step=.01
        inp.top_speed=150
        assert lib.tail(file.read_bytes(),file.stat().st_size,inp.easing)
        dos.i(tail,tail-400)
        # Word 100 is the live DOS row pointer itself. Words 101..113
        # precede the first track word in the memory captured during a race.
        dos.u.mem_write(tail+4,struct.pack('<13I',*live['easing_tail_words'][1:14]))
        dos.f(fields[0x135d10],inp.step)
        for index in range(100,144):
            coeff=dos.getf(tail+4*(index-100))
            grip=index in (129,130,131,138,139,140)
            if index>=114:
                assert bytes(inp.easing)[4*index:4*(index+1)]==raw[4*(index-114):4*(index-113)]
            heights = [(0,h) for h in (5,15,27)]
            if grip:
                heights += [(elevation,h) for elevation in (-5154,5154) for h in (5,10,15,20,25)]
            for ground,height in heights:
                s=Suspension()
                contacts=(Contact*4)()
                dos.u.mem_write(dos.CAR,bytes(0xcc8))
                dos.i(dos.CAR,100)
                dos.f(dos.CAR+0x5c,150)
                for j in range(4):
                    w=s.wheel[j]
                    w.rest=w.travel=w.length=30
                    w.height=ground+height
                    w.corner_height=w.height
                    inp.spring_rate[j]=index
                    contacts[j].touching=1
                    contacts[j].height=ground
                    off=dos.CAR+0x574+0x70*j
                    for k,v in [(0x18,30),(0x20,30),(0x14,30)]:
                        dos.f(off+k,v)
                    for k,v in [(8,1),(0x28,index),(0x30,w.height),(0x44,ground)]:
                        dos.i(off+k,v)
                    dos.f(dos.CAR+0x518+12*j,w.corner_height)
                dos.run(pc)
                assert lib.rally_suspension_step(C.byref(s),contacts,C.byref(inp))
                if not math.isfinite(coeff):
                    for j,w in enumerate(s.wheel):
                        off=dos.CAR+0x574+0x70*j
                        assert struct.pack("<f",w.length)==bytes(dos.u.mem_read(off+0x14,4))
                        assert w.height==dos.geti(off+0x30)
                    assert (s.body_height,s.mean_length)==(dos.geti(dos.CAR+0x4dc),dos.geti(dos.CAR+0x4f4))
                    exceptional.append(dict(track=n,index=index,height=height,
                                            wheel_length_bits=hex(dos.geti(dos.CAR+0x574+0x14)&0xffffffff),
                                            wheel_height=dos.geti(dos.CAR+0x574+0x30),
                                            body_height=dos.geti(dos.CAR+0x4dc)))
                    continue
                for j,w in enumerate(s.wheel):
                    off=dos.CAR+0x574+0x70*j
                    assert w.length==dos.getf(off+0x14) and w.height==dos.geti(off+0x30),(name,n,index,w.length,dos.getf(off+0x14))
                    changed+=int(not ground and grip and w.length!=w.rest)
                assert (s.body_height,s.mean_length)==(dos.geti(dos.CAR+0x4dc),dos.geti(dos.CAR+0x4f4))
                if ground:
                    rounded_sum=0
                    for w in s.wheel:
                        rounded_sum=int(C.c_float((w.height-w.length)+C.c_float(rounded_sum).value).value)
                    rounded_body_differences+=int(int(rounded_sum/4)!=s.body_height)
                    altitude_cases+=1
                else:
                    tested+=int(grip)
                adjacent_cases+=int(index<114)
                finite_other+=int(index>=114 and not grip)
    return dict(image_sha256=profiles[name]['image_sha256'],spring=hex(pc),track_owner=owners[0],
                first_file_order_surface=hex(source),cases=tested,elevated_finite_cases=altitude_cases,
                rounded_body_differences=rounded_body_differences,other_finite_track_cases=finite_other,
                exceptional=exceptional,adjacent_memory_cases=adjacent_cases,
                wheel_results_different_from_zero_tail=changed)


def build_reference(tmp):
    src=Path(tmp)/'spring.c'
    src.write_text('''#include "screamerrally/sr_sim_drive.c"
int tail(const char *data,size_t size,float out[200]){
 rally_track t;
 if(!rally_track_read(data,size,&t))return 0;
 rally_easing_coefficients(49,out);
 suspension_easing_tail(&t,49,out+100);
 return 1;
}
''')
    dll=Path(tmp)/'spring.dylib'
    subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src',src,'port/src/screamerrally/sr_sim_car.c','-o',dll],check=True)
    lib=C.CDLL(str(dll))
    lib.tail.argtypes=[C.c_char_p,C.c_size_t,C.POINTER(C.c_float)]
    lib.rally_suspension_step.argtypes=[C.POINTER(Suspension),C.POINTER(Contact),C.POINTER(SuspensionInput)]
    return lib


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data',type=Path,required=True)
    p.add_argument('--guest',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    args=p.parse_args()
    live=json.loads(args.guest.read_text())
    with tempfile.TemporaryDirectory() as tmp:
        lib=build_reference(tmp)
        results={n:compare(n,lib,args.data,live) for n in profiles if n!='s2'}
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(results,indent=2)+'\n')
    print({n:r['cases'] for n,r in results.items()})


if __name__=='__main__':
    main()
