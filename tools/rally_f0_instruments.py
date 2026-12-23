"""Trace the original SR and Italian S2 race instruments to their drawing calls."""
import hashlib
import json
import math
import struct
from pathlib import Path

from capstone.x86 import X86_OP_IMM, X86_OP_MEM
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP,
                               UC_X86_REG_FPCW)

from rally_f0_assets import attract_sprites
from rally_f0_page_routes import decode, directory, hud_entries, original_machine, profiles, read, stack
from dat_container import read_container
from lzw import lzw_decode


def disp(ins):
    return next(op.mem.disp for op in ins.operands if op.type == X86_OP_MEM)


def hud_banks():
    result = {}
    pins = read('content-pins')['files']
    for bank in ('GAME1', 'GAME2'):
        path = f'GFX/{bank}.DAT'
        data, entries = read_container(Path('build/assessment/series/rally-cd') / path)
        assert hashlib.sha256(data).hexdigest() == next(p['sha256'] for p in pins if p['path'].upper() == path)
        for entry in entries:
            if entry['name'] not in ('GAMEL.SPR', 'GAMEH.SPR'):
                continue
            start = entry['offset']
            packed = data[start:start + entry['stored']]
            raw = lzw_decode(packed, expected=entry['uncompressed']) if entry['method'] else packed
            result[f"{bank}/{entry['name']}"] = attract_sprites(raw, bank == 'GAME2')[0x16]
    assert len(result) == 4
    return result


def original_fields(name, ins, blob, functions):
    s2 = name == 's2'
    cmp_view = next(j for j,i in enumerate(ins) if i.op_str == 'dword ptr [eax + 0xae4], 1')
    fields = {'camera_car': disp(ins[cmp_view-1])}
    speed, rpm = [disp(i) for i in ins if i.mnemonic == 'fld' and
                  (i.op_str.startswith('dword ptr [esi +') if not s2 else
                   i.op_str.startswith(('dword ptr [eax +', 'dword ptr [edx +')))][:2]
    cmps = [disp(i) for i in ins if i.mnemonic == 'cmp' and i.op_str.startswith('dword ptr [0x')
             and i.op_str.endswith('], 0')]
    mode = next(i for i in ins if i.op_str.startswith('ah, byte ptr [') or
                i.mnemonic == 'test' and i.op_str.startswith('byte ptr [') and i.op_str.endswith(', 0x40'))
    car = next(i for i in ins if i.mnemonic == 'imul' and i.op_str.startswith('eax, dword ptr [0x'))
    fields.update(mode=disp(mode), unit=cmps[0], overlay=cmps[1], selected_car=disp(car),
                  stride=car.operands[-1].imm, speed=speed, rpm=rpm,
                  maxrpm=disp(next(i for i in ins if i.mnemonic == 'fdiv' and '[' in i.op_str)))
    gear = rpm + 4
    assert any(disp(i)==gear for i in ins if any(op.type == X86_OP_MEM for op in i.operands))
    fields['gear'] = gear
    smooth = functions['easing']
    fields['table'] = disp(next(i for i in decode.disasm(blob[smooth:smooth+96],smooth)
                                if i.mnemonic == 'mov' and i.op_str.startswith('edx, dword ptr [0x')))
    return fields


def run_case(blob, entry, fn, field, *, view=0, split=False, miles=False, overlay=False, speed=100):
    uc = original_machine(blob)
    def put(address, value):
        uc.mem_write(address, struct.pack('<I', value))
    def putf(address, value):
        uc.mem_write(address, struct.pack('<f', value))
    def word(address):
        return struct.unpack('<I', uc.mem_read(address, 4))[0]
    def reg(register):
        return uc.reg_read(register)

    work = stack + 0x1000
    put(field['camera_car'], work)
    put(work + 0xae4, view)
    put(field['mode'], 0x40 if split else 0)
    put(field['unit'], int(miles))
    put(field['selected_car'], 0)
    put(field['overlay'], int(overlay))
    put(field['table'], work + 0x1000)
    putf(work + 0x1000 + 4*0x32, 0.5)
    for player in range(2):
        off = player * field['stride']
        putf(off + field['speed'], speed * (1 + player))
        putf(off + field['rpm'], 50 * (1 + player))
        putf(off + field['maxrpm'], 100)
        put(off + field['gear'], 2 + player)
    uc.reg_write(UC_X86_REG_FPCW, 0x37f)
    trace = []
    # Leave the original easing and x87 number conversions running. Intercept
    # only services downstream of the values/coordinates under examination.
    for label, pop in [('clip',4),('sprite',4),('format',0),('text',12),
                       ('needle',4),('blit',0),('cockpit',0)]:
        if label not in fn:
            continue
        target = fn[label]
        uc.mem_write(target, b'\xc2'+struct.pack('<H',pop))
        def capture(uc, at, size, kind):
            sp = reg(UC_X86_REG_ESP)
            if kind == 'sprite':
                trace.append([kind, reg(UC_X86_REG_ECX), reg(UC_X86_REG_EDX), reg(UC_X86_REG_EBX)])
            elif kind == 'format':
                fmt = bytes(uc.mem_read(word(sp+8),5)).split(b'\0')[0].decode('ascii')
                trace.append([kind,fmt,word(sp+12)])
            elif kind == 'text':
                trace.append([kind,reg(UC_X86_REG_EDX),reg(UC_X86_REG_EBX),
                              word(sp+4),word(sp+8),word(sp+12)])
            elif kind == 'needle':
                xy = struct.unpack('<ii',uc.mem_read(reg(UC_X86_REG_EAX),8))
                angle, = struct.unpack('<f', uc.mem_read(sp+4,4))
                trace.append([kind,*xy,reg(UC_X86_REG_EDX),angle])
            elif kind in ('blit','cockpit'):
                trace.append([kind])
        uc.hook_add(UC_HOOK_CODE,capture,label,begin=target,end=target)
    stop = stack + 0xf000
    put(reg(UC_X86_REG_ESP),stop)
    uc.emu_start(entry,stop,count=3500)
    assert reg(UC_X86_REG_EIP) == stop and reg(UC_X86_REG_ESP) == stack+0x8004
    return trace


def race_labels(blob, selector, body, text_service, scale):
    """Record the label and the following numeric draw in the single-view branch."""
    ins = list(decode.disasm(blob[selector:selector+body['bytes']],selector))
    text_calls = [i for i,op in enumerate(ins)
                  if op.mnemonic == 'call' and op.operands[0].imm == text_service]
    result = {}
    for idx,site in enumerate(text_calls[:-1]):
        setup = ins[site-10:site]
        immediates = {i.op_str for i in setup if i.mnemonic == 'mov'}
        if f'ebx, {2*scale}' not in immediates:
            continue
        labels = {f'edx, {312*scale:#x}': 'position',
                  ('edx, 8' if scale==1 else 'edx, 0x10'): 'lap'}
        for operand, label in labels.items():
            if operand not in immediates:
                continue
            next_site = text_calls[idx+1]
            def args(block):
                return [i.operands[0].imm if i.operands[0].type == X86_OP_IMM else None
                        for i in reversed(block) if i.mnemonic=='push']
            assert args(setup) == [3,3,-1]
            number_args = args(ins[next_site-7:next_site])
            assert number_args[:2] == [1,1], (label,number_args)
            assert label not in result
            result[label] = dict(label_draw=hex(ins[site].address), label_font=3, label_colour=3,
                                 number_draw=hex(ins[next_site].address), number_font=1, number_colour=1)
    assert set(result) == {'position','lap'}
    return result


def verify(name):
    entry = hud_entries[name][1]
    blob = Path(profiles[name]['image']).read_bytes()
    sha = hashlib.sha256(blob).hexdigest()
    assert sha == profiles[name]['image_sha256']
    functions = {f['entry']:f for f in read(name+'-functions')}
    body = functions[hex(entry)]
    c = [int(s,16) for s in body['calls']]
    s2 = name == 's2'
    fn = dict(clip=c[0],easing=c[1 if s2 else 7],sprite=c[3 if s2 else 9],
              format=c[5 if s2 else 2],text=c[8 if s2 else 3],needle=c[-1],blit=c[14])
    if s2:
        fn['cockpit'] = c[17]
    ins = list(decode.disasm(blob[entry:entry+body['bytes']],entry))
    field = original_fields(name,ins,blob,fn)
    scale = 2 if name in ('STARTH','START65H','rally-3dfx') else 1
    cases = {}
    for label, params in [('stationary',dict(speed=0)),('metric',{}),('imperial',dict(miles=True)),
                          ('view1',dict(view=1,overlay=True)),('view6',dict(view=6)),
                          ('overlay',dict(overlay=True)),('split',dict(split=True))]:
        trace = run_case(blob,entry,fn,field,**params)
        cases[label] = trace
        nums = [r[2] for r in trace if r[0]=='format']
        dials = [r[1:] for r in trace if r[0]=='sprite']
        needles = [r[1:] for r in trace if r[0]=='needle']
        if label=='view1':
            assert not trace
            continue
        if s2 and label=='view6':
            assert ['cockpit'] in trace and not dials and not needles
            continue
        assert (['blit'] in trace) == (label=='overlay')
        expected = [75,2] if label!='imperial' else [47,2]
        if label=='stationary':
            expected = [0,2]
        if label=='split':
            expected += [151,3]
        assert nums==expected,(name,label,nums,expected)
        ys = [35,135] if label=='split' else [132]
        assert dials==[[26 if s2 else 22,238*scale,y*scale] for y in ys],(name,label,dials)
        text = [r[1:] for r in trace if r[0]=='text']
        expected_text = [[x*scale, y*scale, 2, colour, style]
                         for y in ([80,180] if label=='split' else [177])
                         for x,colour,style in [(267,5 if s2 else 4,1),(299,4,2*scale)]]
        assert text == expected_text, (name,label,text)
        pivots = [71,171] if label=='split' else [168]
        assert len(needles)==len(pivots)
        for i,(x,y,length,angle) in enumerate(needles):
            assert (x,y,length)==(271,pivots[i],30)
            assert math.isclose(angle,math.pi*0.25*(1+i),rel_tol=1e-6)
    selector = hud_entries[name][0]
    labels = race_labels(blob,selector,functions[hex(selector)],fn['text'],scale)
    return dict(image_sha256=sha,entry=hex(entry),race_labels=labels,services={k:hex(v) for k,v in fn.items()},cases=cases)


if __name__ == '__main__':
    result = dict(banks=hud_banks(), profiles={n:verify(n) for n in hud_entries})
    (directory/'race-instruments.json').write_text(json.dumps(result,indent=2)+'\n')
    print('Verified seven instrument cases per image for', ', '.join(result['profiles']))
