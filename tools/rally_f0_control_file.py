"""Exercise the DOS controls loader on the shipped file and distinct control banks."""
import hashlib
import json
from pathlib import Path
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX

from rally_f0_replays import Original, ROOT
from rally_f0_page_routes import profiles, read, directory


def audit(name, fixture):
    original = Original(name)
    pc = int(read('startup-profiles')[name]['controls'],16)
    body = original.functions[pc]
    calls = [int(a,16) for a in body['calls']]
    fmt, opn, reader = calls[:3]
    assert calls.count(reader) == 4
    close = calls[-1]
    machine = original.machine
    # Let Watcom format the actual path from the game's own root variable.
    root, pattern = [int(v['target'],16) for v in body['relocated_operands'][:2]]
    assert original.string(pattern) == b'%s\\config\\controls.cfg'
    machine.mem_write(root,ROOT+b'\0')
    destinations=[]
    def record(uc,at,size,context):
        destinations.append((uc.reg_read(UC_X86_REG_EAX),uc.reg_read(UC_X86_REG_EDX)*uc.reg_read(UC_X86_REG_EBX)))
    machine.hook_add(UC_HOOK_CODE, record, begin=reader,end=reader)
    for target,action in [(opn,'open'),(reader,'read'),(close,'close')]:
        original.intercept(target,action)
    results={}
    for label,data in [('installed',fixture),('distinct banks',bytes((i//168+13*i)%256 for i in range(1496)))]:
        original.files={ROOT.lower()+b'\\config\\controls.cfg':bytearray(data)}
        original.events=[]
        destinations.clear()
        original.run(pc,0,0)
        assert original.events[0][0]=='open' and original.events[-1]==('close',)
        assert [n for _,n in destinations]==[168,168,1120,40]
        start=0
        for dest,length in destinations:
            assert bytes(machine.mem_read(dest,length))==data[start:start+length]
            start+=length
        # The working banks follow the two user banks at strides of 192.
        base = destinations[0][0]
        assert destinations[1][0]==base+192
        for dest in [base+384,base+576]:
            assert bytes(machine.mem_read(dest,168))==data[:168]
        results[label] = dict(digest=hashlib.sha256(data).hexdigest(), read_bytes=start,
                              read_destinations=[hex(d) for d,_ in destinations], working_bank_source=hex(base))
    return dict(entry=hex(pc),fixtures=results)


if __name__=='__main__':
    fixture=Path('build/assessment/rally-dosbox/SR/CONFIG/CONTROLS.CFG').read_bytes()
    assert len(fixture)==1496
    report={n:audit(n,fixture) for n in profiles}
    (directory/'control-file.json').write_text(json.dumps(report,indent=2)+'\n')
    for n,r in report.items():
        print(n,r['entry'],len(r['fixtures']))
