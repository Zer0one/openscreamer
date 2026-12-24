"""Execute the original FX gain ramps for all four race results in five Rally builds."""
import argparse
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP
from rally_f0_page_routes import decode, profiles, stack
from rally_f0_replays import Original, u32
from verify_rally_battle_results import entries as battle
from verify_rally_solo_finish import entries as solo


def check(edition, compute):
    guest = Original(edition)
    machine = guest.machine
    image = Path(profiles[edition]['image']).read_bytes()
    mixer = stack + 0x1000
    machine.mem_write(mixer+0x6264, u32(1))
    result = {}
    for entry in (battle[edition], *solo[edition]):
        end = entry+guest.functions[entry]['bytes']
        code = list(decode.disasm(image[entry:end], entry))
        idx = next(i for i,op in enumerate(code) if op.mnemonic=='fmul'
                   and op.op_str.startswith('dword ptr [0x')
                   and struct.unpack_from('<f',image,op.operands[0].mem.disp)[0]==16383.)
        start = code[idx-1]
        assert start.mnemonic=='fld'
        two = [op for op in code[idx:idx+12] if op.mnemonic=='call'][:2]
        service = two[1].operands[0].imm
        mixer_load = next(op for op in code[idx:idx+6] if op.op_str.startswith('eax, dword ptr ['))
        machine.mem_write(mixer_load.operands[1].mem.disp,u32(mixer))
        driver_set = next(op.operands[0].imm for op in decode.disasm(image[service:service+180], service)
                          if op.mnemonic=='call')
        machine.mem_write(driver_set,b'\xc3')
        count = 0
        for dt in (0.,.01,.04,.13,.2):
            dt = ctypes.c_float(dt).value
            machine.mem_write(start.operands[0].mem.disp,struct.pack('<f',dt))
            for initial in (0,1,8192,24575,32767):
                level = initial
                machine.mem_write(mixer+0x18,u32(level))
                for _ in range(60):
                    machine.reg_write(UC_X86_REG_ESP,stack+0xa000)
                    machine.reg_write(UC_X86_REG_EBP,stack+0x9000)
                    last = two[1].address+two[1].size
                    machine.emu_start(start.address,last,count=256)
                    assert machine.reg_read(UC_X86_REG_EIP)==last
                    level = compute(level,dt)
                    assert int.from_bytes(machine.mem_read(mixer+0x18,4),'little')==level
                    count += 1
        result[hex(entry)] = count
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        source=Path(work)/'fx.c'
        source.write_text('#include "screamerrally/sr_pause.h"\nint gain(int level,float step){return rally_result_master(level,step);}\n')
        lib=source.with_suffix('.dylib')
        subprocess.run(['cc','-dynamiclib','-O2','-Iport/src',source,'-o',lib],check=True)
        gain=ctypes.CDLL(str(lib)).gain
        gain.argtypes=[ctypes.c_int,ctypes.c_float]
        report={name:check(name,gain) for name in solo}
    args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(sum(sum(v.values()) for v in report.values()),'original result gain updates matched')


if __name__=='__main__':
    main()
