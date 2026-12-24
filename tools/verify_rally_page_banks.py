"""Compare the Rally page records and run the original acquire/release loops with asset services intercepted."""
import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP
from rally_f0_page_routes import decode, profiles, read
from rally_f0_replays import Original
from verify_rally_menu_banks import LOADERS

OWNERS = {17:'0x34d60',0:'0x30610',1:'0x31ff4',2:'0x333dc',9:'0x34658',11:'0x33f4c',
          12:'0x35b14',8:'0x36994',20:'0x37528',4:'0x37944',10:'0x382d8',6:'0x38a44',21:'0x314f8'}
GEOMETRY = (5,6,7,9)

class Banks(C.Structure):
    _fields_=[('acquire',C.c_ubyte*12),('before',C.c_ubyte*8),('after',C.c_ubyte*12)]

def original_lists(name,image):
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    tables={}
    for page,entry in OWNERS.items():
        address=int(pages[entry]['entry'],16)
        ops=[]
        for op in decode.disasm(image[address:address+2048],address):
            if op.mnemonic=='call' and op.operands[0].imm==LOADERS[name]:break
            ops.append(op)
        else:raise AssertionError((name,page,hex(address)))
        ptr=next(i.operands[1].imm for i in reversed(ops) if i.mnemonic=='mov' and i.op_str.startswith('eax, 0x'))
        lists=[[]]
        for (bank,) in struct.iter_unpack('<i',image[ptr:ptr+200]):
            if bank==-1:
                if len(lists)==3:break
                lists.append([])
            else:
                assert 1<=bank<=12
                lists[-1].append(bank)
        tables[page]=(ptr,lists)
    return tables

class Loops:
    def __init__(self,name,image):
        self.original=Original.from_image(image,{})
        self.acquire=LOADERS[name]
        ops=list(decode.disasm(image[self.acquire:self.acquire+112],self.acquire))
        call=next(i for i in ops if i.mnemonic=='call')
        self.release=call.operands[0].imm
        read_next=call.address+call.size
        op=next(i for i in ops if i.mnemonic=='jmp')
        uc=self.original.machine
        self.events=[]
        def intercept(jump,resume,sign,reg):
            def skip(uc,address,size,user):
                self.events.append(sign*(uc.reg_read(reg)+1))
                uc.reg_write(UC_X86_REG_EIP,resume)
            uc.hook_add(UC_HOOK_CODE,skip,begin=jump,end=jump)
        intercept(op.address,read_next,1,UC_X86_REG_EDX)
        release_ops=list(decode.disasm(image[self.release:self.release+0x440],self.release))
        check=next(i.address for i in release_ops if i.op_str=='ecx, dword ptr [esi]')
        jump=next(i.address for i in release_ops if i.mnemonic=='jmp' and 'ecx*4' in i.op_str)
        intercept(jump,check,-1,UC_X86_REG_ECX)

def verify(name,native):
    image=Path(profiles[name]['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==profiles[name]['image_sha256']
    tables=original_lists(name,image)
    loops=Loops(name,image)
    resident=set()
    count=events=0
    for page,(ptr,lists) in tables.items():
        got=native(page).contents
        assert [[i for i in field if i] for field in (got.acquire,got.before,got.after)]==lists,(name,page)
    for first in tables:
        for page in (first,*tables):
            ptr,(acquire,before,after)=tables[page]
            expected=[]
            for bank in before:
                if bank in resident:
                    resident.remove(bank)
                    expected.append(-bank)
            for bank in acquire:
                if bank not in resident:
                    resident.add(bank)
                    expected.append(bank)
            for bank in after:
                if bank in resident:
                    resident.remove(bank)
                    expected.append(-bank)
            loops.events.clear()
            loops.original.run(loops.acquire,ptr,0)
            loops.original.run(loops.release,ptr,0)
            assert loops.events==expected,(name,page,loops.events,expected)
            events+=len(expected)
            count+=1
    return dict(pages=len(tables),entries_and_exits=count,bank_events=events)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,required=True)
    a=p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        src=Path(d)/'pages.c'
        src.write_text('#include "screamerrally/sr_menu_page_banks.h"\nconst rally_page_banks *banks(int page){return rally_banks_for_page(page);}\n')
        lib=src.with_suffix('.dylib')
        subprocess.run(['cc','-dynamiclib','-Iport/src',src,'-o',lib],check=True)
        native=C.CDLL(str(lib)).banks
        native.argtypes=[C.c_int]
        native.restype=C.POINTER(Banks)
        report={name:verify(name,native) for name in LOADERS}
        print(report)
        a.output.parent.mkdir(exist_ok=True,parents=True)
        a.output.write_text(json.dumps(report,indent=2)+'\n')
