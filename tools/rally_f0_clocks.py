"""Compare the original race and menu timebases on the five Rally profiles and S2."""
import ctypes
import json
import subprocess
import tempfile
from pathlib import Path
import struct

from unicorn import UC_HOOK_CODE

from rally_f0_page_routes import directory, profiles
from rally_f0_replays import Original, indexed, match


def f32(x):
    return struct.unpack('<f',struct.pack('<f',x))[0]


def clock_sample(mode, previous, ticks):
    elapsed = f32(ticks*0.01)
    if mode=='race':
        step = min(f32((9*previous+1.1*elapsed)/10), f32(2*previous))
        elapsed = min(elapsed, f32(0.3))
    else:
        step = f32((9*previous+elapsed)/10)
    return max(f32(0.02),min(f32(0.2),step)), elapsed


def exercise(name, baseline):
    original = Original(name)
    return exercise_image(name, baseline, original, profiles[name]['image_sha256'])


def exercise_image(name, baseline, original, image_sha256):
    machine = original.machine
    fields = {}
    menus, races, easing = [match(original,baseline,pc,fields) for pc in (0x3e42e,0x3e4d0,0x3e64c)]
    clock = fields[0x135d10]
    elapsed = fields[0x135d14]
    def read_float(addr):
        return struct.unpack('<f',machine.mem_read(addr,4))[0]
    def read_u32(addr):
        return struct.unpack('<I',machine.mem_read(addr,4))[0]
    poll = int(original.functions[races]['calls'][0],16) + 1
    deliveries = []
    def tick(uc, pc, length, data):
        deliveries.append(read_u32(fields[0x400da]))
        if len(deliveries)>1:
            uc.mem_write(fields[0x400da], struct.pack('<I', deliveries[-1]+1))
    machine.hook_add(UC_HOOK_CODE,tick,begin=poll,end=poll)
    minimum = 2 if name=='s2' else 1
    results = {}
    for mode, pc in (('menu',menus),('race',races)):
        sequences = [
            ('reset',0,[1,1,100,3]), ('steady',0.04,[4,4,4,4]), ('variable',0.04,[1,3,8,12,2,1]),
            ('hitch',0.04,[100,1,1,1]), ('floor',0.001,[1,2]),
            ('ceiling',0.20,[40,60]), ('elapsed_cap',0.15,[29,30,31]),
        ]
        records = []
        for label, previous, ticks in sequences:
            previous = f32(previous)
            machine.mem_write(clock,struct.pack('<f',previous))
            samples = []
            for counter in ticks:
                # Supply one more hardware tick only if the original polls again.
                deliveries.clear()
                machine.mem_write(fields[0x400da],struct.pack('<I',counter))
                original.run(pc,0,0)
                values = read_float(clock),read_float(elapsed)
                assert len(deliveries)==1+max(0,minimum-counter)
                expected = clock_sample(mode,previous,max(minimum,counter))
                assert values==expected,(name,mode,label,counter,values,expected)
                assert read_u32(fields[0x400da])==0
                if mode=='menu':
                    # Table selection consumes the published step in the same invocation.
                    rate = int(1.0/values[0])
                    limit = read_float(fields[0x1118d4])
                    pointer = fields[0x1256bc] if 1/values[0]>=limit else fields[0x120a2c]+rate*400
                    assert read_u32(fields[0x12584c]) == pointer,(name,label,rate)
                samples.append([counter,*values])
                previous = values[0]
            records.append(dict(case=label,samples=samples))
        results[mode] = dict(entry=hex(pc),caller_entries=[f['entry'] for f in original.functions.values()
                                     if hex(pc) in f['calls']],traces=records)
    results['minimum_ticks'] = minimum
    results['image_sha256']=image_sha256
    return results


if __name__=='__main__':
    baseline=indexed('rally')
    report={n:exercise(n,baseline) for n in profiles}
    for mode in ('menu','race'):
        assert all(v[mode]['traces']==report['rally'][mode]['traces'] for n,v in report.items() if n!='s2')
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp)/'menu.dylib'
        shim = """#include "screamerrally/sr_sim_clock.h"
void race(float previous, unsigned ticks, float *out) {
    rally_clock_sample s=rally_race_clock(previous,ticks);
    out[0]=s.step;
    out[1]=s.elapsed;
}
"""
        subprocess.run(['cc','-shared','-fPIC','-ffp-contract=off','-Iport/src','-x','c','-',
                        'port/src/screamerrally/sr_menu_scene.c','-lm','-o',str(target)],input=shim,text=True,check=True)
        lib=ctypes.CDLL(str(target))
        menu=lib.rally_menu_clock_step
        menu.argtypes=[ctypes.c_float,ctypes.c_uint]
        menu.restype=ctypes.c_float
        lib.race.argtypes=[ctypes.c_float,ctypes.c_uint,ctypes.POINTER(ctypes.c_float)]
        for name,result in report.items():
            if name=='s2':
                continue
            for mode in ('menu','race'):
                count=0
                for case in result[mode]['traces']:
                    prev={'reset':0,'floor':.001,'ceiling':.2,'elapsed_cap':.15}.get(case['case'],.04)
                    for ticks,expected,elapsed in case['samples']:
                        if mode=='race':
                            pair=(ctypes.c_float*2)()
                            lib.race(prev,ticks,pair)
                            assert list(pair)==[expected,elapsed],(name,case,ticks,list(pair))
                            prev=pair[0]
                        else:
                            prev=menu(prev,ticks)
                            assert prev==expected,(name,case,ticks,prev)
                        count+=1
                result[mode]['native_steps_matched']=count
    (directory/'original-clocks.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Profiles:',len(report),'sequences per profile:',sum(len(report['rally'][k]['traces']) for k in ('menu','race')))
