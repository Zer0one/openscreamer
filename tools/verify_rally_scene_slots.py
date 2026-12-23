"""Execute original scene actor registration, visibility and teardown with sparse lists."""
import hashlib
import json
from pathlib import Path
import struct
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX
from rally_f0_page_routes import directory, profiles
from verify_rally_car import Original

ROLES=('attach bank','detach bank','attach','detach','toggle sign','publish','hide','mark initially hidden')
STARTL=(0x3f1d4,0x3f248,0x3f27c,0x3f2f0,0x3f344,0x3f380,0x3f3ac,0x3f3e0)
S2=(0x4bc6f,0x4bcfb,0x4bd58,0x4be0e,0x4bea6,0x4bf12,0x4bf70,0x4bfd4)


def compare(name,profile):
    data=Path(profile['image']).read_bytes()
    assert hashlib.sha256(data).hexdigest()==profile['image_sha256']
    if name=='s2':
        entries=dict(zip(ROLES,S2))
    else:
        single=bytes.fromhex('81f200000080')
        assert data.count(single)==1
        delta=data.index(single)-0x3f371
        entries=dict(zip(ROLES,(addr+delta for addr in STARTL)))
    m=Original(data)
    index=m.KEYS
    objects=0x210000
    bank=m.CAR
    table=m.SETUP
    def select(i):
        m.i(index,i)
        m.u.reg_write(UC_X86_REG_EBX,index)
    def run(role):
        m.run(entries[role],edx=index if role=='mark initially hidden' else table,max_instructions=1000000)
        return m.u.reg_read(UC_X86_REG_EAX)
    def word(addr):
        return struct.unpack('<I',m.u.mem_read(addr,4))[0]

    for i in range(200):
        m.i(bank+i*28+12,objects+i*64)
        m.i(bank+i*28+24,-1)
    singles=0
    for i in range(200):
        actor=objects+i*64
        select(i)
        assert run('attach')==0
        select(i)
        assert run('attach')==13
        assert word(table)==actor
        for role,tag in [('hide',0xc0000000),('toggle sign',0x40000000),('publish',0),('toggle sign',0x80000000)]:
            select(i)
            assert run(role)==0 and word(table)==actor^tag
        select(i)
        assert run('detach')==0 and word(table)==0
        for role,err in [('detach',12),('hide',14),('publish',14),('toggle sign',14),('mark initially hidden',16)]:
            select(i)
            assert run(role)==err
        singles+=1
    # Active records are installed in increasing index. Removing an interior
    # element leaves -1; the next attach consumes that hole before the terminator.
    bulk=0
    for stride in (1,2,7,23,199):
        selected=list(range(0,200,stride))
        for i in range(200):
            m.i(bank+i*28+20,int(i in selected));m.i(bank+i*28+24,-1)
            m.u.mem_write(objects+i*64,bytes(12))
        m.u.mem_write(table,bytes(808))
        for i in selected[1::2]:
            select(i);assert run('mark initially hidden')==0
        assert run('attach bank')==0
        for pos,i in enumerate(selected):
            assert m.geti(bank+i*28+24)==pos
            assert word(table+pos*4)==(objects+i*64)^(0xc0000000 if pos%2 else 0)
        if len(selected)>1:
            select(selected[0]);assert run('detach')==0 and m.geti(table)==-1
            select(selected[0]);assert run('attach')==0 and word(table)==objects+selected[0]*64
        assert run('detach bank')==0
        assert all(m.geti(bank+i*28+24)==-1 for i in selected)
        bulk+=len(selected)
    return dict(image_sha256=profile['image_sha256'],entries={k:hex(v) for k,v in entries.items()},
                individual_slots=singles,bulk_entries=bulk,bulk_passes=5)


if __name__=='__main__':
    report={k:compare(k,p) for k,p in profiles.items()}
    (directory/'scene-slot-services.json').write_text(json.dumps(report,indent=2)+'\n')
    print({k:(v['individual_slots'],v['bulk_entries']) for k,v in report.items()})
