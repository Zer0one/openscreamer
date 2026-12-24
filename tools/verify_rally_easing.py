"""Compare Rally's ordinary easing rows and timestep selector with the five DOS images."""
import ctypes
import hashlib
import json
from pathlib import Path
from types import SimpleNamespace
import struct
import subprocess
import tempfile

from rally_f0_page_routes import decode, directory, profiles
from rally_f0_replays import indexed, match
from verify_rally_car import Original


def compare(name, profile, native, baseline):
    blob = Path(profile['image']).read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profile['image_sha256']
    fields = {}
    functions = SimpleNamespace(functions=indexed(name))
    selector = match(functions, baseline, 0x3e64c, fields)
    # Start at the two row-counter instructions before MOV EBX,table.
    signature = bytes.fromhex('be64000000eb1addd8ddd8ddd8')
    assert blob.count(signature) == 1
    start = blob.index(signature) - 11
    ops = list(decode.disasm(blob[start:start+114], start))
    assert ops[0].op_str == 'ebx, ebx' and ops[2].operands[1].imm == fields[0x120a2c]
    stop = next(op.operands[0].imm for op in ops if op.mnemonic == 'jge')
    dos = Original(blob)
    dos.run(start, stop, max_instructions=3000000)
    table = bytes(dos.u.mem_read(fields[0x120a2c], 50*400))
    for row in range(50):
        out = (ctypes.c_float*100)()
        assert native.rally_easing_coefficients(row, out)
        assert bytes(out) == table[400*row:400*(row+1)], (name, row)
    steps = {.005, .04, .2, .3}
    for reciprocal in range(1, 52):
        bits, = struct.unpack('<I', struct.pack('<f', 1./reciprocal))
        for delta in (-1, 0, 1):
            steps.add(struct.unpack('<f', struct.pack('<I', bits+delta))[0])
    steps = sorted({ctypes.c_float(s).value for s in steps})
    rounded_differences = []
    for step in steps:
        dos.f(fields[0x135d10], step)
        dos.run(selector)
        row = native.rally_easing_row(step)
        assert fields[0x120a2c]+400*row == dos.geti(fields[0x12584c]), (name, step, row)
        if min(49,int(ctypes.c_float(1./step).value)) != row:
            rounded_differences.append(step)
    return dict(image_sha256=profile['image_sha256'], generator=hex(start), selector=hex(selector),
                coefficients=5000, table_sha256=hashlib.sha256(table).hexdigest(),
                steps=len(steps), single_precision_disagreements=rounded_differences)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        lib = Path(tmp)/'easing.dylib'
        subprocess.run(['cc','-Iport/src','-dynamiclib','-O2','-ffp-contract=off','port/src/screamerrally/sr_sim_drive.c',
                        'port/src/screamerrally/sr_sim_car.c','-o',str(lib)],check=True)
        native = ctypes.CDLL(str(lib))
        native.rally_easing_row.argtypes = [ctypes.c_float]
        native.rally_easing_coefficients.argtypes = [ctypes.c_int,ctypes.POINTER(ctypes.c_float)]
        baseline = indexed('rally')
        results = {k:compare(k,p,native,baseline) for k,p in profiles.items() if k!='s2'}
    (directory/'easing-tables.json').write_text(json.dumps(results,indent=2)+'\n')
    for name,row in results.items():
        print(name,row['coefficients'],row['steps'],len(row['single_precision_disagreements']))


if __name__=='__main__':
    main()
