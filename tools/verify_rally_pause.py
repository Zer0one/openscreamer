"""Run the original pause menu's row construction, selection and return on five Rally images."""
import ctypes as C
import json
import struct
import subprocess
import tempfile
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EAX, UC_X86_REG_EIP
from rally_f0_page_routes import decode, directory, profiles, stack
from rally_f0_replays import Original, STOP, indexed, match, u32


class Menu(C.Structure):
    _fields_=[('rows',C.c_int*4),('count',C.c_int),('selected',C.c_int)]


def exercise(profile,baseline,lib):
    orig=Original(profile)
    uc=orig.machine
    fields={}
    caller=match(orig,baseline,0x25518,fields)
    entry=int(orig.functions[caller]['calls'][-1],16)
    blob=Path(profiles[profile]['image']).read_bytes()
    ops=list(decode.disasm(blob[entry:entry+1600],entry))
    end=next(i for i in ops if i.mnemonic=='ret')
    ops=[i for i in ops if i.address<=end.address]
    calls=[i for i in ops if i.mnemonic=='call']
    assert len(calls)==16
    master=calls[2].operands[0].imm
    assert calls[-1].operands[0].imm==master
    # Execute both the pause caller's float-to-integer conversion and the
    # digital master update. Only the final driver setter is intercepted.
    block=list(decode.disasm(blob[master:master+200],master))
    setter=next(i.operands[0].imm for i in block if i.mnemonic=='call')
    uc.mem_write(setter,b'\xc3')
    clock_op=next(i for i in reversed(ops[:ops.index(calls[1])]) if i.mnemonic=='fld')
    context=next(i.operands[1].mem.disp for i in ops if clock_op.address<i.address<calls[1].address and i.mnemonic=='mov' and i.op_str.startswith('eax, dword ptr ['))
    mixer=stack+0x1000
    fx=next(i.operands[1].mem.disp for i in ops if calls[-2].address<i.address<calls[-1].address and i.op_str.startswith('edx, dword ptr ['))
    restore=next(i for i in ops if i.mnemonic=='mov' and i.op_str.startswith('edx, dword ptr [') and i.operands[1].mem.disp==fx and i.address>calls[-2].address)
    uc.mem_write(context,u32(mixer))
    uc.mem_write(mixer+0x6264,u32(1))
    def execute_block(first,call):
        uc.reg_write(UC_X86_REG_ESP,stack+0xa000)
        uc.emu_start(first.address,call.address+call.size,count=256)
        assert uc.reg_read(UC_X86_REG_EIP)==call.address+call.size
        return int.from_bytes(uc.mem_read(mixer+0x18,4),'little')
    gain_updates=0
    for dt in (.02,.04,.05,.13,.2):
        dt=C.c_float(dt).value
        uc.mem_write(clock_op.operands[0].mem.disp,struct.pack('<f',dt))
        for start_gain in (0,1,8192,24575,32767):
            gain=start_gain
            uc.mem_write(mixer+0x18,u32(gain))
            for _ in range(52):
                gain=lib.gain(gain,0,int(dt*32767))
                assert execute_block(clock_op,calls[2])==gain
                gain_updates+=1
            for target in (0,1,7000,24575,32767):
                uc.mem_write(mixer+0x18,u32(start_gain))
                uc.mem_write(fx,u32(target))
                assert execute_block(restore,calls[-1])==lib.gain(start_gain,target,target)
                gain_updates+=1
    # Navigation starts from a separate guest so that the gain tests cannot
    # leave scratch registers or live mixer state in the page fixture.
    uc=Original.from_image(blob,{}).machine
    # Four row flags, four resulting action IDs, selected index in the original stack frame.
    first_draw=calls[0].address
    frame_start=calls[1].address
    enter_test=calls[10].address+calls[10].size
    row_base=next(i.operands[1].mem.disp for i in reversed(ops) if i.mnemonic=="mov" and i.op_str.startswith("eax, dword ptr [esp + eax*4"))
    # Navigation branches back to the race drawing loop while waiting for another key.
    loop=next(i.operands[0].imm for i in ops if i.mnemonic=='je' and i.address>enter_test
              and i.operands[0].imm<frame_start)
    cd_service=calls[13].operands[0].imm
    cd_visits=[]
    from unicorn import UC_HOOK_CODE
    uc.hook_add(UC_HOOK_CODE,lambda *args:cd_visits.append(True),begin=cd_service,end=cd_service)
    for call in (calls[11],calls[12],calls[13],calls[14],calls[15]):
        uc.mem_write(call.operands[0].imm,b'\xc3')
    keys=dict(zip((0x10001e,0x10004a,0x100052,0x100003),
                  (i.operands[0].mem.disp for i in ops if i.address>=enter_test and
                   i.mnemonic=='cmp' and i.op_str.startswith('byte ptr [0x')),strict=True))
    cd_global=next(i.operands[1].mem.disp for i in ops if i.mnemonic=='mov' and i.op_str.startswith('eax, dword ptr [0x')
                   and i.address<first_draw)
    def run_to(pc,stop):
        uc.emu_start(pc,stop,count=3000)
        assert uc.reg_read(UC_X86_REG_EIP)==stop
    def readint(addr):
        return struct.unpack('<i',uc.mem_read(addr,4))[0]
    total=0
    for championship in (0,1):
        for cd in (0,1):
            options=2+(not championship)+cd
            for index in range(options):
                for cancel in (False,True):
                    native=Menu()
                    lib.start(C.byref(native),championship,cd)
                    sp=stack+0x8000
                    uc.reg_write(UC_X86_REG_ESP,sp)
                    uc.mem_write(sp,u32(STOP))
                    uc.mem_write(fields[0x132a28],u32(championship*2))
                    uc.mem_write(cd_global,u32(cd))
                    for addr in keys.values(): uc.mem_write(addr,b'\0')
                    run_to(entry,first_draw)
                    local=uc.reg_read(UC_X86_REG_ESP)
                    assert readint(local+0x44)==native.count==options
                    assert [readint(local+row_base+i*4) for i in range(options)]==list(native.rows[:options]), (profile,championship,cd,hex(local),[readint(local+i*4) for i in range(19)],list(native.rows))
                    # Run the original geometry/setup instructions up to the draw loop.
                    run_to(first_draw+calls[0].size,loop)
                    def keypress(key,expected_end):
                        for code,addr in keys.items(): uc.mem_write(addr,bytes([int(code==key)]))
                        run_to(enter_test,expected_end)
                    for key,move in [(0x10004a,-1),(0x100052,1)]+[(0x100052,1)]*index:
                        keypress(key,loop)
                        assert lib.select_row(C.byref(native),move,0,0)==4
                        assert readint(local+0x48)==native.selected
                        keypress(None,loop)
                    cd_visits.clear()
                    action=lib.select_row(C.byref(native),0,int(not cancel),int(cancel))
                    keypress(0x100003 if cancel else 0x10001e,STOP)
                    assert uc.reg_read(UC_X86_REG_EAX)==(0 if action==2 else action)
                    assert bool(cd_visits)==(action==2)
                    total+=1
    return dict(image_sha256=profiles[profile]['image_sha256'],entry=hex(entry),cases=total,gain_updates=gain_updates)


def main():
    baseline=indexed('rally')
    with tempfile.TemporaryDirectory() as work:
        src=Path(work)/'menu.c'
        src.write_text('#include "screamerrally/sr_pause.h"\n'
            'int gain(int current,int target,int amount){return rally_master_step(current,target,amount);}\n'
            'void start(rally_pause_menu *m,int c,int d){rally_pause_list(m,c,d);}\n'
            'int select_row(rally_pause_menu *m,int dir,int confirm,int esc){return rally_pause_select(m,dir,confirm,esc);}\n')
        dll=Path(work)/'menu.dylib'
        subprocess.run(['cc','-dynamiclib','-Iport/src',src,'-o',dll],check=True)
        lib=C.CDLL(str(dll))
        report={n:exercise(n,baseline,lib) for n in profiles if n!='s2'}
    (directory/'pause-selection.json').write_text(json.dumps(report,indent=2)+'\n')
    print({n:r['cases'] for n,r in report.items()})


if __name__=='__main__':
    main()
