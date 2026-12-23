"""Replay actual DOSBox-X spring calls through each original DOS executable."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import tempfile
from types import SimpleNamespace

from rally_f0_page_routes import profiles
from rally_f0_replays import indexed, match
from verify_rally_spring_tail import build_reference
from verify_rally_car import Body, Contact, Original, Suspension, SuspensionInput


def native_call(lib, before, after, params, track_data):
    def integer(pos):
        return struct.unpack_from('<i',before,pos)[0]

    def single(pos):
        return struct.unpack_from('<f',before,pos)[0]

    state=Suspension()
    args=SuspensionInput()
    terrain=(Contact*4)()
    args.step=struct.unpack_from('<f',params,816)[0]
    args.speed, args.top_speed, args.softness, args.slip = map(single,(0x500,0x5c,0x2c,0x4d4))
    args.suppress_upward=bool(integer(0x150) or integer(0x4c)&8)
    if lib.rally_easing_row(args.step)==49:
        assert lib.tail(track_data,len(track_data),args.easing)
        assert bytes(args.easing)[114*4:144*4]==params[114*4:144*4]
    else:
        row=lib.rally_easing_row(args.step)
        assert lib.rally_easing_coefficients(row,args.easing)
        next_row=C.cast(C.byref(args.easing,400),C.POINTER(C.c_float))
        assert lib.rally_easing_coefficients(row+1,next_row)
    for w,wheel in enumerate(state.wheel):
        p=0x574+0x70*w
        wheel.vertical_speed,wheel.length,wheel.rest,wheel.travel=map(single,(p,p+0x14,p+0x18,p+0x20))
        wheel.height,wheel.bump,wheel.touching=map(integer,(p+0x30,p+0x48,p+4))
        wheel.corner_height=single(0x518+12*w)
        terrain[w].touching,terrain[w].height=map(integer,(p+8,p+0x44))
        args.rough_phase[w]=integer(p+0x2c)+integer(p+0x34)
        args.rough_mask[w]=struct.unpack_from('<i',params,800+4*w)[0]
        args.previous_contact[w]=integer(0x7d8+0x70*w)
        args.skid_height[w]=integer(p+0x60)
        args.spring_rate[w]=integer(p+0x28)
    completed=lib.rally_suspension_step(C.byref(state),terrain,C.byref(args))
    if not completed:
        return dict(completed=False)
    body=struct.unpack_from('<i',after,0x4dc)[0]
    wheels=[struct.unpack_from('<i',after,0x5a4+0x70*w)[0] for w in range(4)]
    differences=[]
    def check(pos,fmt,v):
        if struct.pack('<'+fmt,v)!=after[pos:pos+4]:
            differences.append(hex(pos))
    for j,w in enumerate(state.wheel):
        p=0x574+0x70*j
        for at,fmt,v in [(0,'f',w.vertical_speed),(4,'i',w.touching),(0x14,'f',w.length),
                         (0x30,'i',w.height),(0x48,'i',w.bump)]:
            check(p+at,fmt,v)
        check(0x518+12*j,'f',w.corner_height)
    for pos,fmt,v in [(0x4dc,'i',state.body_height),(0x4f4,'i',state.mean_length),
                      (0x4f8,'i',state.mean_ground),(0x510,'f',state.grounded)]:
        check(pos,fmt,v)
    b=Body()
    b.width,b.length=map(integer,(0x4c8,0x4d0))
    for k in range(3):
        b.position[k]=integer(0x4d8+4*k)
        b.previous_position[k]=integer(0x734+4*k)
        b.angle[k]=single(0x4e4+4*k)
    b.position[1]=state.body_height
    b.previous_heading=single(0x744)
    b.correction_time=single(0x34)
    for j,w in enumerate(state.wheel):
        for field,off in [('corner',0x514),('previous_corner',0x770),('velocity',0x544),('previous_velocity',0x7a0)]:
            getattr(b,field)[j][:]=struct.unpack_from('<3f',before,off+12*j)
        b.corner[j][1]=w.corner_height
        b.wheel_height[j]=w.height
        b.ground_height[j]=terrain[j].height
    assert lib.rally_body_motion(C.byref(b),args.step)
    speed_bits=struct.unpack('<I',struct.pack('<f',b.speed))[0]
    return dict(completed=True,body_y=b.position[1],motion_speed_bits=f'{speed_bits:08x}',
                original_suspension_body_y=body,differences=differences,
                wheel_y=[wheel.height for wheel in state.wheel],original_wheel_y=wheels)


def compare(name, data, motion):
    car_size = 0xcc8
    call_size = 2*car_size + 4*(200+4+1)
    assert 0 < len(data) <= 3*call_size and len(data) % call_size == 0
    ref_image = Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(ref_image).hexdigest() == profiles[name]['image_sha256']
    dos = Original(ref_image)
    dos.CAR = 0x280000
    globals_ = {}
    image = SimpleNamespace(functions=indexed(name))
    baseline = indexed('rally')
    entry = match(image, baseline, 0x19ed4, globals_)
    body_motion = match(image, baseline, 0x1b6c0, globals_)
    match(image, baseline, 0x3e64c, globals_)
    wheel_outputs = (0,4,0x14,0x30,0x48)
    offsets = [0x4dc,0x4f4,0x4f8,0x510]
    for wheel in range(4):
        offsets += [0x518+12*wheel] + [0x574+0x70*wheel+field for field in wheel_outputs]
    records = []
    for begin in range(0,len(data),call_size):
        before = data[begin:begin+car_size]
        after = data[begin+car_size:begin+2*car_size]
        params = begin+2*car_size
        masks = struct.unpack_from('<4I',data,params+800)
        dos.u.mem_write(dos.CAR,before)
        dos.i(globals_[0x12584c],0x260000)
        dos.u.mem_write(0x260000,data[params:params+800])
        dos.u.mem_write(globals_[0x135d10],data[params+816:params+820])
        # The optional landing sound is external to the suspension outputs.
        dos.i(globals_[0x1207f0],-1)
        for w in range(4):
            wheel=0x574+0x70*w
            if struct.unpack_from('<i',before,wheel+8)[0]:
                kind=struct.unpack_from('<i',before,wheel+0x5c)[0]
                assert 0 <= kind < 64
                dos.i(globals_[0x11e524]+0x24*kind,w)
                dos.i(globals_[0x112bb4]+4*w,masks[w])
        dos.run(entry)
        differences = [hex(o) for o in offsets if bytes(dos.u.mem_read(dos.CAR+o,4)) != after[o:o+4]]
        # Continue from the replayed suspension, as in the original caller.
        dos.run(body_motion)
        speed = f'{dos.geti(dos.CAR+0x500)&0xffffffff:08x}'
        body_y = dos.geti(dos.CAR+0x4dc)
        tick = len(records)
        if tick < len(motion) and (speed,body_y)!=(motion[tick]['speed_bits'],motion[tick]['body_y']):
            differences.append('body motion')
        records.append(dict(driver=struct.unpack_from('<i',before)[0],fields=len(offsets),
                            body_y=body_y,motion_speed_bits=speed,motion_sampled=tick<len(motion),
                            differences=differences))
    return records


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture',type=Path)
    parser.add_argument('--data',type=Path,default=Path('build/assessment/series/rally-dec'))
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    data=args.capture.read_bytes()
    observation=json.loads(args.capture.with_name('observation.json').read_text())
    motion=[s for s in observation['first_read_trace'] if s['site']=='19c49']
    assert motion and observation['captured_calls']*7364==len(data)
    results={n:compare(n,data,motion) for n in profiles if n!='s2'}
    native=[]
    with tempfile.TemporaryDirectory() as tmp:
        lib=build_reference(tmp)
        lib.rally_easing_row.argtypes=[C.c_float]
        lib.rally_body_motion.argtypes=[C.POINTER(Body),C.c_float]
        track='MAP'+str(observation['track'])
        track_data=(args.data/track/(track+'DAT.DTR')).read_bytes()
        call_size=2*0xcc8+820
        for at in range(0,len(data),call_size):
            captured=(data[at:at+0xcc8],data[at+0xcc8:at+2*0xcc8],data[at+2*0xcc8:at+call_size])
            row=native_call(lib,*captured,track_data)
            reference=results['rally'][len(native)]
            if (row.get('body_y'),row.get('motion_speed_bits'))!=(reference['body_y'],reference['motion_speed_bits']):
                row.setdefault('differences',[]).append('body motion')
            native.append(row)
    args.output.write_text(json.dumps(dict(capture_sha256=hashlib.sha256(data).hexdigest(),
                                          editions=results,native=native),indent=2)+'\n')
    for n,rows in results.items():
        print(n,[(r['body_y'],r['differences']) for r in rows])
    if (any(r['differences'] for rows in results.values() for r in rows) or
            any(not row.get('completed') or row['differences'] for row in native)):
        raise SystemExit(1)
