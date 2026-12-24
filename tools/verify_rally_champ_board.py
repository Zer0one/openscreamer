"""Compare live and stored championship tables with each pinned DOS image."""
import ctypes as C
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP,UC_X86_REG_EIP
from rally_f0_page_routes import decode,profiles,stack
from rally_f0_replays import Original,u32
from verify_rally_attack_board import CB,shim
from verify_rally_solo_finish import entries

adapter=r"""
void champ(int count,int finished,int saved,int replay,int choice,int blink){
    rally_champ_standings t={.count=count};
    for(int i=0;i<count;i++){
        int rank=count-i;
        rally_champ_driver *row=t.drivers+(saved?rank-1:i);
        *row=(rally_champ_driver){.rank=rank,.finished=rank<=finished,.model=(i+1)%5,.team=i%4,.time=61.25f+i};
        snprintf(row->name,4,"%03d",i);
    }
    snprintf(rally_game_text[17],40,"CONTINUE");snprintf(rally_game_text[18],40,"POSITION");
    rally_champ_score_board(&t,saved,2,replay,choice,blink);
}
"""
def verify(name,pc,lib,frames=None,labels=None):
    orig=Original(name);u=orig.machine
    raw=Path(profiles[name]['image']).read_bytes()
    fn=orig.functions[pc];ins=list(decode.disasm(raw[pc:pc+fn['bytes']+4],pc))
    calls=[int(x,16) for x in fn['calls']]
    scale=2 if name in ('STARTH','START65H','rally-3dfx') else 1
    rgb=name.startswith('START65')
    def operand(mn,begin,k):
        return next(x.operands[k].mem.disp for x in ins if x.mnemonic==mn and x.op_str.startswith(begin))
    def put(addr,v):u.mem_write(addr,u32(v))
    timer=operand('fld','dword ptr [0x',0)
    text=operand('mov','eax, dword ptr [0x',1)-7*4
    course=next(x.operands[1].mem.disp for i,x in enumerate(ins) if x.mnemonic=='mov' and i+2<len(ins) and ins[i+1].op_str=='edx, 4' and ins[i+2].op_str=='eax, 0x23')
    race=course-4;roster=race+16
    blink=next(ins[i+1].operands[0].mem.disp for i,x in enumerate(ins) if x.mnemonic=='call' and x.operands[0].imm==calls[10])
    rank=operand('mov','ebx, dword ptr [eax +',1)
    lap=next(x.operands[1].mem.disp for x in ins if x.mnemonic=='cmp' and 'dword ptr [eax +' in x.op_str and x.op_str.startswith(('edi,','esi,')))
    captured=next(x.operands[0].mem.disp for x in ins if x.mnemonic=='push' and x.op_str.startswith('dword ptr [esi +') and x.operands[0].mem.disp>rank+12)
    mode=next(x.operands[0].mem.disp for x in ins if x.mnemonic=='test' and x.op_str.endswith('], 0x30'))
    for i,label in (labels or {13:b'REPLAY',17:b'CONTINUE',18:b'POSITION'}).items():
        ptr=stack+0x100+32*i;u.mem_write(ptr,label+b'\0');put(text+i*4,ptr)
    put(course,2);put(race+0x158,3);u.mem_write(timer,struct.pack('<f',5));put(timer+4,1)
    expected=[];actual=[]
    @CB
    def emit(*v):actual.append(v)
    if lib is not None:lib.start(scale,emit)
    def hook(uc,at,length,kind):
        a,d,b,c,sp=[uc.reg_read(r) for r in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX,UC_X86_REG_ESP)]
        def arg(i):return int.from_bytes(u.mem_read(sp+4*i,4),'little')
        if kind=='fmt':
            fmt=orig.string(arg(2))
            vals=(arg(3),*(orig.string(arg(i)) for i in (4,5,6))) if b'%c' in fmt else tuple(arg(i) for i in (3,4,5))
            u.mem_write(arg(1),fmt%vals+b'\0')
        elif kind=='title':expected.append((0,a,d,0,0,0,b''))
        elif kind=='shade':expected.append((1,*((a,d,b,c) if rgb else (d,b,c,arg(1))),0,b''))
        elif kind=='half':expected.append((2,c+b//2,d,arg(1),arg(2),0,orig.string(a)))
        elif kind=='centre':expected.append((2,160,d,b,c,0,orig.string(a)))
        elif kind=='row':expected.append((2,d//scale,b//scale,arg(1),arg(2),0,orig.string(c)))
        elif kind=='sprite':expected.append((3,d//scale,b//scale,c,0,0,b''))
    for idx,kind,pop in [(0,'input',0),(7,'audio',0),(12,'title',0),(13,'shade',0 if rgb else 4),(14,'half',8),(16,'centre',4),(18,'row',12),(21,'fmt',0),(23,'sprite',4)]:
        at=calls[idx];u.mem_write(at,b'\xc2'+struct.pack('<H',pop));u.hook_add(UC_HOOK_CODE,hook,kind,begin=at,end=at)
    if frames is not None:
        save_pc=next(i for i,op in enumerate(ins) if op.mnemonic=='cmp'
                     and op.operands[0].mem.disp==timer+0x70 and ins[i+1].mnemonic=='jne')
        save_begin=ins[save_pc].address
        save_end=ins[save_pc+1].operands[0].imm
        captured_table=False
        for frame in frames:
            rows=frame['drivers']
            put(race,len(rows))
            for i,row in enumerate(rows):
                place,done,team,model,driver,seconds=row
                put(rank+0xcc8*i,place)
                put(lap+0xcc8*i,3 if done else 2)
                time=struct.pack('<f',seconds)
                u.mem_write(rank+12+0xcc8*i,time)
                u.mem_write(roster+44*i,struct.pack('<2I4s',team,model,driver.encode('ascii')))
            if frame['saved'] and not captured_table:
                # Enter stores the competitors by rank before starting the replay.
                put(timer+0x70,0)
                u.emu_start(save_begin,save_end,count=200)
                assert u.reg_read(UC_X86_REG_EIP)==save_end
                captured_table=True
            for a,v in [(course,frame['circuit']),(mode,2),(timer+0x70,frame['saved']),
                        (timer+0x6c,frame['replay']),(timer+0x88,frame['replay']),
                        (timer+36,frame['choice']),(blink,frame['ticks'])]:
                put(a,v)
            expected.clear()
            orig.run(pc,0,0)
            actual=[(*command[:-1],command[-1].encode('latin1')) for command in frame['draw']]
            if expected!=actual:
                raise AssertionError((name,frame['saved'],expected,actual))
        return len(frames)
    cases=0
    for count in (1,4,6):
        put(race,count)
        for finished in range(count+1):
            for i in range(count):
                pos=count-i;slot=pos-1
                for addr,val in ((rank,pos),(lap,3 if pos<=finished else 2)):
                    put(addr+0xcc8*i,val)
                time=struct.pack('<f',61.25+i);u.mem_write(rank+12+i*0xcc8,time)
                u.mem_write(roster+44*i,struct.pack('<2I4s',i%4,(i+1)%5,f'{i:03}'.encode()))
                for col,val in ((-72,i%4),(-48,(i+1)%5),(-24,i)):put(captured+4*slot+col,val)
                u.mem_write(captured+4*slot,time)
            for saved in (0,1):
                for replay in (0,1):
                    for choice in range(replay+1):
                        for flash in (0,32):
                            for a,v in [(mode,2),(timer+0x70,saved),(timer+0x6c,replay),(timer+0x88,replay),(timer+36,choice),(blink,flash)]:put(a,v)
                            actual.clear();expected.clear();orig.run(pc,0,0)
                            lib.champ(count,finished,saved,replay,choice,flash)
                            assert actual==expected,(name,count,finished,saved,replay,[(a,b) for a,b in zip(actual,expected) if a!=b][:3],len(actual),len(expected))
                            cases+=1
    return {'entry':hex(pc),'cases':cases}
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp)/'champ.c';dylib=src.with_suffix('.dylib');src.write_text(shim+adapter)
        subprocess.run(['cc','-dynamiclib','-Iport/src',src,'port/src/screamerrally/sr_save_choice.c','-o',dylib],check=True)
        lib=C.CDLL(str(dylib))
        report={k:verify(k,v[1],lib) for k,v in entries.items()}
    out=Path('build/verification/rally-f2/solo-results/champ-standings.json');out.parent.mkdir(parents=True,exist_ok=True)
    out.write_text(json.dumps(report,indent=2)+'\n')
    print(sum(r['cases'] for r in report.values()),'original/native Championship tables')
