"""Execute the original final-standings decision and compare the actual profile awards."""
import ctypes as C
from itertools import product
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_page_routes import decode, profiles, read
from verify_rally_car import Original

SHIM="""
#include "screamerrally/sr_menu_state.h"
int prize(int level,int team,int extra,int unlocked,int mask,int winner,int *out){
    rally_profile p;
    rally_profile_init(&p);
    p.choice.team=team;p.open_league=level;
    if(!rally_championship_start(&p,level,1))return 0;
    p.open_league=unlocked;p.open_tracks=3+extra;
    for(int i=0;i<4;i++)p.fifth[i]=(mask>>i)&1;
    p.championship.active=0;p.championship.round=rally_league[level][0];
    p.championship.points[winner]=12;
    int success=rally_championship_collect_prize(&p);
    out[0]=p.open_tracks-3;out[1]=p.open_league;
    for(int i=0;i<4;i++)out[2+i]=p.fifth[i];
    return success?1:2;
}
"""

def addresses(name):
    image=Path(profiles[name]['image']).read_bytes()
    entry=int(read('page-catalog/'+name+'-routes')['award_return']['owner'],16)
    ops=list(decode.disasm(image[entry:entry+3300],entry))
    gate=next(i for i,op in enumerate(ops) if op.mnemonic=='imul' and op.op_str.startswith('edx, dword ptr [0x') and op.op_str.endswith(', 0x1c')
              and ops[i+1].op_str.startswith('eax, dword ptr [0x') and ops[i+2].op_str.startswith('eax, dword ptr [edx +'))
    start=ops[gate].address
    # Offsets relative to the table lookup are shared. Anchor each observed
    # global through its original instruction, including the compiler's SIBs.
    code={o.address-start:o for o in ops if o.address>=start}
    def mem(at,n):return code[at-0x390d5].operands[n].mem.disp
    def target(at):return code[at-0x390d5].operands[0].imm
    data=dict(level=mem(0x390d5,1),round=mem(0x390dc,1),league_table=mem(0x390e1,1),
              mode=mem(0x390ed,1),local=mem(0x39102,1),team=mem(0x39117,1),fifth=mem(0x39121,0),
              tracks=mem(0x39162,1),leagues=mem(0x3913c,1),stage=mem(0x391a7,0))
    assert code[0x391b1-0x390d5].mnemonic=='jmp'
    return image,start,target(0x391b1),data


def compare(name,prize):
    image,start,end,field=addresses(name)
    original=Original(image)
    sp=original.STACK
    rows=0
    for level,team,extra,unlocked,mask,winner in product(range(4),range(4),(0,2,4),(0,3),(0,5,10,15),(0,1)):
        rounds=struct.unpack_from('<I',image,field['league_table']+level*28)[0]
        for k,v in dict(level=level,round=rounds,mode=0,local=0,team=team,tracks=extra,leagues=unlocked,stage=0).items():
            original.i(field[k],v)
        original.i(sp+0x144,winner)
        for i in range(4):original.i(field['fifth']+392*i,mask>>i&1)
        original.run(start,end)
        expected=[original.geti(field[k]) for k in ('tracks','leagues')]+[original.geti(field['fifth']+392*i) for i in range(4)]
        out=(C.c_int*6)()
        status=prize(level,team,extra,unlocked,mask,winner,out)
        assert expected==list(out) and status==original.geti(field['stage']),(name,level,team,extra,mask,winner,list(out),expected,status)
        rows+=1
    return dict(entry=hex(start),cases=rows)


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'award.c';path.write_text(SHIM)
        lib=path.with_suffix('.dylib')
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',path,'port/src/screamerrally/sr_menu_state.c','port/src/screamerrally/sr_save_choice.c','-o',lib],check=True)
        award=C.CDLL(str(lib)).prize
        reports={name:compare(name,award) for name in profiles if name!='s2'}
    out=Path('build/verification/rally-f2/league-prize/original-branches.json')
    out.parent.mkdir(exist_ok=True,parents=True)
    out.write_text(json.dumps(reports,indent=2)+'\n')
    print(reports)
