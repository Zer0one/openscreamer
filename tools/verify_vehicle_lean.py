#!/usr/bin/env python3
"""Check shared body-load service against the pre-refactor S2 C routine.
This is S2 native-source regression evidence, not an aligned S2 binary oracle.
The separate Rally oracle executes the original Rally instructions.
"""
import ctypes as C,hashlib,json,random,struct,subprocess,re
from pathlib import Path
out=Path('build/verification/vehicle-lean');out.mkdir(parents=True,exist_ok=True);(out/'results.json').unlink(missing_ok=True)
# Keep the baseline explicit and reproducible even after this source is edited.
baseline=subprocess.check_output(['git','show','HEAD:port/src/screamer2/routines/s2_routines.h']).decode()
def function(s):
 a=re.search(r'static void FUN_0001c4fb\(int car\)\s*\{',s).start();start=s.index('{',a);depth=1;end=start+1
 while depth:
  depth+=(s[end]=='{')-(s[end]=='}');end+=1
 return s[a:end]
old=function(baseline).replace('FUN_0001c4fb','old_lean');new=function(Path('port/src/screamer2/routines/s2_routines.h').read_text()).replace('FUN_0001c4fb','new_lean')
source='''#include <math.h>
#include <stdint.h>
#include <string.h>
#include "common/series/lean.h"
static unsigned char mem[0x200000];
#define F32(x) (*(float*)(mem+(uint32_t)(x)))
#define I32(x) (*(int32_t*)(mem+(uint32_t)(x)))
#define U32(x) (*(uint32_t*)(mem+(uint32_t)(x)))
#define U8(x) mem[(uint32_t)(x)]
static int32_t s2_bits(float x){int32_t b;memcpy(&b,&x,4);return b;}
static void FUN_000111d6(int at,float target,int i){F32(at)=(float)(((long double)F32(at)-target)*F32(U32(0x1240c0)+4*i)+target);}
'''+old+new+'''
void fixture(unsigned char*record,float step,float*ease,int shared){memcpy(mem+0x180000,record,0xcc8);F32(0x133350)=step;U32(0x1240c0)=0x1a0000;memcpy(mem+0x1a0000,ease,400);if(shared)new_lean(0x180000);else old_lean(0x180000);memcpy(record,mem+0x180000,0xcc8);}
'''
(out/'bridge.c').write_text(source);lib=out.resolve()/'lean.dylib';subprocess.run(['cc','-dynamiclib','-O2','-ffp-contract=off','-Iport/src',str(out/'bridge.c'),'-o',str(lib)],check=True);l=C.CDLL(str(lib));l.fixture.argtypes=[C.c_void_p,C.c_float,C.POINTER(C.c_float),C.c_int]
r=random.Random(19494);maximum=0;bits_different=0
for case in range(10000):
 raw=bytearray(0xcc8);step=r.choice([.02,.04,.1]);ease=(C.c_float*100)(*[r.random() for _ in range(100)])
 for off,value in [(0x500,r.uniform(0,250)),(0x75c,r.uniform(0,250)),(0x4d4,r.uniform(-3,3)),(0x30,r.random()),(0xc18,r.uniform(-.5,.5)),(0xc20,r.uniform(-.5,.5))]:struct.pack_into('<f',raw,off,value)
 for off,value in [(0x4c8,r.randrange(1000,2200)),(0x4d0,r.randrange(2000,3500)),(0x4c,8 if case%7==0 else 0),(0x150,int(case%11==0))]:struct.pack_into('<i',raw,off,value)
 for i in range(4):
  for off in [0x18,0x1c,0x20]:struct.pack_into('<f',raw,0x574+i*0x70+off,r.uniform(10,200))
 a=C.create_string_buffer(bytes(raw));b=C.create_string_buffer(bytes(raw));l.fixture(a,step,ease,0);l.fixture(b,step,ease,1)
 for off in [0xc18,0xc20]+[0x590+i*0x70 for i in range(4)]:
  x=struct.unpack_from('<f',a.raw,off)[0];y=struct.unpack_from('<f',b.raw,off)[0];error=abs(x-y);maximum=max(maximum,error);bits_different+=a.raw[off:off+4]!=b.raw[off:off+4];assert error<.0001,(case,hex(off),x,y)
result=dict(passed=True,cases=10000,max_float_error=maximum,non_bit_matches=bits_different,baseline_function_sha256=hashlib.sha256(function(baseline).encode()).hexdigest(),scope=__doc__);(out/'results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
