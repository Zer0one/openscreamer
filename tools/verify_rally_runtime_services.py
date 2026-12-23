"""Measure the original scan-code snapshot and identify shared RNG callers in the six images."""
import hashlib
import json
from pathlib import Path
import struct
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_ECX
from rally_f0_page_routes import directory, profiles, read
from verify_rally_car import Original
from verify_rally_textured_clip import vertex_segments
from verify_rally_random_stream import generator_layout


def direct_sites(image,target):
    return [pc for pc in range(len(image)-5) if image[pc]==0xe8
            and pc+5+struct.unpack_from('<i',image,pc+1)[0]==target]


def main():
    report={}
    baseline=read('callback-closure/rally-functions')
    fingerprint=next(r['candidate_sha256'] for r in baseline if r['entry']=='0x3ff78')
    for name,p in profiles.items():
        image=Path(p['image']).read_bytes()
        assert hashlib.sha256(image).hexdigest()==p['image_sha256']
        owners=read('callback-closure/'+name+'-functions')
        row, = [r for r in owners if r['candidate_sha256']==fingerprint]
        snapshot=int(row['entry'],16)
        src,dest=[int(op['target'],16) for op in row['relocated_operands']]
        dos=Original(image)
        vertex_segments(dos)
        # One pattern for each make code, then a multiple-key chord and the
        # empty snapshot. The byte after the source belongs to the routine.
        patterns=[bytes(int(i==key) for i in range(128)) for key in range(128)]
        patterns.extend((bytes(i%7==0 for i in range(128)),bytes(128)))
        for data in patterns:
            dos.u.mem_write(src,data)
            dos.u.mem_write(dest-1,b'\xa7'*130)
            regs=(UC_X86_REG_EBX,UC_X86_REG_ESI,UC_X86_REG_EDI,UC_X86_REG_ECX)
            for reg in regs:dos.u.reg_write(reg,reg*1123)
            dos.run(snapshot)
            assert bytes(dos.u.mem_read(dest-1,130))==b'\xa7'+data+b'\xa7'
            assert all(dos.u.reg_read(reg)==reg*1123 for reg in regs)
        clear=0x3ff99 if name=='rally' else int(read(f'callback-closure/rally--{name}-bodies')['matches']['0x3ff99']['target'],16)
        held=bytes((index % 250)+1 for index in range(128))
        # The store is a full dword at the byte-valued scan index. A frame's
        # published snapshot changes only on the next copy from the IRQ table.
        for key in range(125):
            dos.u.mem_write(src,held)
            dos.run(snapshot)
            dos.CAR=key
            dos.run(clear)
            expected=held[:key]+bytes(4)+held[key+4:]
            assert bytes(dos.u.mem_read(src,128))==expected
            assert bytes(dos.u.mem_read(dest,128))==held
            dos.run(snapshot)
            assert bytes(dos.u.mem_read(dest,128))==expected
        generator,getter,setter,seed=generator_layout(image)
        # Check both products of rand, including overflow and a zero seed.
        for value in (0,1,23436,0x7fffffff,0x80000000,0xffffffff):
            dos.CAR=value
            dos.run(setter)
            assert dos.geti(seed)&0xffffffff==value
            for _ in range(64):
                value=(value*1103515245+12345)&0xffffffff
                dos.run(generator)
                assert dos.geti(seed)&0xffffffff==value
                assert dos.u.reg_read(UC_X86_REG_EAX)==(value>>16)&32767
        # Record raw direct call candidates with their exported ownership.
        # A missing or overlapping body range stays visible in the report.
        uses={}
        for key,target in [('seed',setter),('draw',generator),('consume_key',clear)]:
            sites=direct_sites(image,target)
            uses[key]=[dict(site=hex(pc),owners=[r['entry'] for r in owners
                       if any(int(rng['start'],16)<=pc<=int(rng['end'],16) for rng in r['body_ranges'])]) for pc in sites]
        report[name]=dict(image=p['image_sha256'],keyboard=hex(snapshot),key_cases=len(patterns),
                          clear_key=hex(clear),clear_cases=125,
                          generator=hex(generator),getter=hex(getter),setter=hex(setter),
                          seed_storage=hex(seed),random_cases=384,calls=uses)
    (directory/'runtime-services.json').write_text(json.dumps(report,indent=2)+'\n')
    print({name:(v['key_cases'],v['random_cases']) for name,v in report.items()})


if __name__=='__main__':
    main()
