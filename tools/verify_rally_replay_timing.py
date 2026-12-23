"""Execute Rally's replay and ghost catch-up loops with independent recorded and display clocks."""
import json
from pathlib import Path
import struct
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP
from rally_f0_clocks import clock_sample, f32
from rally_f0_page_routes import profiles, directory, stack
from rally_f0_replays import Original, indexed, match


def check(name, ghost, baseline):
    original=Original(name)
    fields={}
    caller=0x2438c if ghost else 0x23ffc
    entry=match(original,baseline,caller,fields)
    publish=match(original,baseline,0x3e5b3,fields)
    selector=match(original,baseline,0x3e64c,fields)
    dispatch=match(original,baseline,0x3dc48,fields)
    fetch=match(original,baseline,0x3dc60,fields)
    uc=original.machine
    def write(addr,val):
        uc.mem_write(fields[addr],struct.pack('<I',val))
    def number(addr,val):
        uc.mem_write(fields[addr],struct.pack('<f',val))
    def read(addr):
        return struct.unpack('<f',uc.mem_read(fields[addr],4))[0]
    # Skip the simulation after the actual input fetch. The replay counters,
    # Watcom timer accumulator, table selector and loop branches execute.
    for target in original.functions[entry]['calls']:
        dst=int(target,16)
        if dst in (publish,fetch,dispatch,selector):
            continue
        uc.mem_write(dst,b'\xc3')
    if not ghost:
        # Return collision fraction 2.0 (no impact) at the physics boundary.
        uc.mem_write(match(original,baseline,0x1f484,fields),bytes.fromhex('d9e8d8c0c3'))
    buf=stack+0x1000
    driver=stack+0x7000
    for addr,val in [(0x135a20,1),(0x135a14,buf),(0x1207f4,0),(0x119120,driver),
                     (0x135a24,10000),(0x135a28,0),(0x135a30,10000),(0x1207d0,4)]:
        write(addr,val)
    times=[0.]
    previous=0.
    for i,t in enumerate(([100,1,4,7,4,3,2,1]*100)):
        step,elapsed=clock_sample('race',previous,t)
        previous=step
        uc.mem_write(buf+32*i,struct.pack('<2f6i',step,elapsed,*([i]*6)))
        times.append(f32(times[-1]+elapsed))
    stops={True:0x24510,False:0x2431b}
    prior=phase=wall=0.
    index=0
    advances=set()
    for draw,ticks in enumerate([1,3,7,31,2]*40):
        step,elapsed=clock_sample('race',prior,ticks)
        prior=step
        wall=f32(wall+elapsed)
        phase=f32(phase+.3*step)
        if phase>=1:
            phase=f32(phase-1)
        number(0x135d10,step)
        number(0x135d14,elapsed)
        uc.reg_write(UC_X86_REG_ESP,stack+0x8000)
        uc.emu_start(entry,entry+stops[ghost]-caller,count=50000)
        assert uc.reg_read(UC_X86_REG_EIP)==entry+stops[ghost]-caller
        before=index
        while times[index]<wall:
            index+=1
        advances.add(index-before)
        count,=struct.unpack('<I',uc.mem_read(fields[0x135a28],4))
        assert count==index and read(0x135d24)==times[index],(name,ghost,draw,count,index)
        assert [read(a) for a in (0x135d10,0x135d14,0x135d1c,0x135d18)]==[step,elapsed,wall,phase]
        anim,=struct.unpack('<I',uc.mem_read(fields[0x1371e0],4))
        assert anim==int(phase*65535)
    assert 0 in advances and max(advances)>1
    return dict(caller=hex(entry),draws=draw+1,records=index,steps_per_draw=sorted(advances))


if __name__=='__main__':
    baseline=indexed('rally')
    report={n:{kind:check(n,kind=='ghost',baseline) for kind in ('replay','ghost')} for n in profiles if n!='s2'}
    out=directory/'replay-timing.json'
    out.write_text(json.dumps(report,indent=2)+'\n')
    print(out)
