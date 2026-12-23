"""Original x86 Glide oracle shared by developer-only Rally/S2 fixtures."""
import re
import struct
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import *
from verify_rally_car import Original

class GlideImage(Original):
    def __init__(self,image,s2=False):
        super().__init__(image)
        if s2:
            self.allocate,self.release,self.failure=0x5382e,(0x53c08,0x53cd9),(0x5435e,0x54404,0xbb6d0)
            base=0xf064c
            names=[]
            for i in range(125):
                pointer=struct.unpack_from('<I',image,0xf08d8+4*i)[0]
                name=image[pointer:pointer+90].split(b'\0')[0]
                if not re.fullmatch(rb'_[A-Z0-9_]+@[0-9]+',name):break
                names.append(name.decode())
        else:
            self.allocate,self.release,self.failure=0x52330,(0x526ce,0x52795),(0x52d9a,0x52e58,0xb9ca0)
            base=0xee92c
            names=[m[0][:-1].decode() for m in re.finditer(rb'_[A-Z][A-Z0-9_]+@[0-9]+\x00',image[0xed000:base])]
        self.stubs={base+5*i:name for i,name in enumerate(names)}
        self.calls=[]
        self.heap=0x200000
        self.heap_limit=0x260000
        for address in (self.allocate,*self.release,*self.failure):
            self.u.hook_add(UC_HOOK_CODE,self.hook,begin=address,end=address)
        self.u.hook_add(UC_HOOK_CODE,self.hook,begin=base,end=max(self.stubs))

    def hook(self,u,at,size,data):
        value=pop=0
        sp=u.reg_read(UC_X86_REG_ESP)
        if at==self.allocate:
            n=u.reg_read(UC_X86_REG_EBX);value=self.heap
            self.heap=(self.heap+n+15)&~15
            assert self.heap<self.heap_limit
        elif at in self.failure:raise AssertionError(('original failure',hex(at)))
        elif at in self.stubs:
            name=self.stubs[at];pop=int(name.split('@')[1])
            self.calls.append((name,struct.unpack('<'+'I'*(pop//4),u.mem_read(sp+4,pop))))
        elif at not in self.release:return
        u.reg_write(UC_X86_REG_EAX,value);u.reg_write(UC_X86_REG_ESP,sp+4+pop);u.reg_write(UC_X86_REG_EIP,self.geti(sp))

    def execute(self,entry,end=None,eax=0,edx=0):
        self.calls.clear();u=self.u
        self.i(self.STACK,self.RET);u.reg_write(UC_X86_REG_EAX,eax);u.reg_write(UC_X86_REG_EDX,edx)
        u.reg_write(UC_X86_REG_ESP,self.STACK);u.reg_write(UC_X86_REG_FPCW,0x127f)
        u.reg_write(UC_X86_REG_FPSW,0);u.reg_write(UC_X86_REG_FPTAG,0xffff)
        u.emu_start(entry,end or self.RET,count=6000000)
        assert u.reg_read(UC_X86_REG_EIP)==(end or self.RET)



def rgb565(c):
    r,g,b=c>>11,c>>5&63,c&31
    return 0xff000000|(r<<3|r>>2)<<16|(g<<2|g>>4)<<8|(b<<3|b>>2)
def decode(address,count,fmt,table,u):
    if fmt==5:
        colors=struct.unpack('<256I',u.mem_read(table,1024))
        return [0xff000000|colors[x] for x in u.mem_read(address,count)]
    words=struct.unpack('<'+'H'*count,u.mem_read(address,count*2))
    if fmt==10:return [rgb565(c) for c in words]
    assert fmt==12
    return [((c>>12)*17)<<24|((c>>8&15)*17)<<16|((c>>4&15)*17)<<8|(c&15)*17 for c in words]
