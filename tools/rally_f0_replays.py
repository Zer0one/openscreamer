"""Exercise original replay and leaderboard code at the Watcom filesystem boundary."""
import hashlib
import json
import struct
from pathlib import Path

from unicorn import UC_HOOK_CODE, UcError
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP,
                               UC_X86_REG_GDTR, UC_X86_REG_CS, UC_X86_REG_DS,
                               UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_FPCW, UC_X86_REG_FPTAG)

from rally_f0_page_routes import directory, original_machine, profiles, read, stack

ROOT = b'C:\\RALLY'
TEMP = ROOT + b'\\replays\\temp.rpl'
NAME = stack + 0x200
BUFFER = stack + 0x1000
SECOND = stack + 0x2000
STOP = stack + 0xf000


def u32(value):
    return struct.pack('<I', value)


def indexed(name):
    return {int(f['entry'], 16): f for f in read(name + '-functions')}


class Original:
    def __init__(self, name):
        blob = Path(profiles[name]['image']).read_bytes()
        assert hashlib.sha256(blob).hexdigest() == profiles[name]['image_sha256']
        self._initialize(blob, indexed(name))

    @classmethod
    def from_image(cls, image, functions):
        original = cls.__new__(cls)
        original._initialize(image, functions)
        return original

    def _initialize(self, blob, functions):
        self.machine = original_machine(blob)
        # Watcom memcpy saves ES, reloads it from DS, then restores it.
        gdt = stack + 0xe000
        descriptors = struct.pack('<QQQ', 0, 0xcf9b000000ffff, 0xcf93000000ffff)
        self.machine.mem_write(gdt, descriptors)
        self.machine.reg_write(UC_X86_REG_GDTR, (0, gdt, len(descriptors)-1, 0))
        self.machine.reg_write(UC_X86_REG_CS, 8)
        for reg in (UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_FPCW, UC_X86_REG_FPTAG):
            self.machine.reg_write(reg, 16)
        self.machine.reg_write(UC_X86_REG_FPCW, 0x127f)  # Watcom runtime, 53-bit precision
        self.machine.reg_write(UC_X86_REG_FPTAG, 0xffff)
        self.functions = functions
        self.files = {}
        self.events = []
        self.active = None
        self.offset = 0

    def string(self, ptr):
        raw = bytes(self.machine.mem_read(ptr, 160))
        assert b'\0' in raw
        return raw.split(b'\0', 1)[0]

    def run(self, entry, eax, edx):
        uc = self.machine
        sp = stack + 0x8000
        uc.reg_write(UC_X86_REG_ESP, sp)
        uc.mem_write(sp, u32(STOP))
        uc.reg_write(UC_X86_REG_EAX, eax)
        uc.reg_write(UC_X86_REG_EDX, edx)
        try:
            uc.emu_start(entry, STOP, count=150000)
        except UcError as err:
            raise RuntimeError(f"entry {entry:#x}, PC {uc.reg_read(UC_X86_REG_EIP):#x}") from err
        assert uc.reg_read(UC_X86_REG_EIP) == STOP and uc.reg_read(UC_X86_REG_ESP) == sp + 4, (hex(entry),hex(uc.reg_read(UC_X86_REG_EIP)),hex(uc.reg_read(UC_X86_REG_ESP)))
        return uc.reg_read(UC_X86_REG_EAX)

    def intercept(self, address, action):
        def callback(uc, pc, size, context):
            eax, edx, ebx, ecx = [uc.reg_read(r) for r in (
                UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ECX)]
            if action == 'open':
                assert self.active is None
                path, mode = self.string(eax).lower(), self.string(edx)
                self.events.append(('open', path, mode))
                if mode == b'wb':
                    self.files[path] = bytearray()
                else:
                    assert mode == b'rb'
                self.active = path if path in self.files else None
                self.offset = 0
                result = int(self.active is not None)
            elif action in ('read', 'write'):
                assert ecx == 1 and self.active is not None
                data = self.files[self.active]
                self.events.append((action, edx, ebx))
                length = edx * ebx
                if action == 'read':
                    chunk = data[self.offset:self.offset + length]
                    uc.mem_write(eax, bytes(chunk))
                    self.offset += len(chunk)
                    result = len(chunk) // edx
                else:
                    data.extend(uc.mem_read(eax, length))
                    result = ebx
            elif action == 'close':
                assert eax == 1 and self.active is not None
                self.active = None
                self.events.append(('close',))
                result = 0
            elif action == 'stat':
                path = self.string(eax).lower()
                self.events.append(('stat', path))
                result = 0 if path in self.files else -1
            elif action == 'unlink':
                path = self.string(eax).lower()
                self.events.append(('unlink', path))
                result = 0 if self.files.pop(path, None) is not None else -1
            else:
                assert action == 'rename'
                src, dst = self.string(eax).lower(), self.string(edx).lower()
                self.events.append(('rename', src, dst))
                if src in self.files and dst not in self.files:
                    self.files[dst] = self.files.pop(src)
                    result = 0
                else:
                    result = -1
            uc.reg_write(UC_X86_REG_EAX, result & 0xffffffff)
        self.machine.mem_write(address, b'\xc3')
        self.machine.hook_add(UC_HOOK_CODE, callback, begin=address, end=address)


def match(original, baseline, pc, addresses):
    ref = baseline[pc]
    [func] = [f for f in original.functions.values() if f['candidate_sha256'] == ref['candidate_sha256']]
    for src, dst in zip(ref['relocated_operands'], func['relocated_operands'], strict=True):
        assert src['at'] == dst['at']
        key, value = int(src['target'], 16), int(dst['target'], 16)
        assert addresses.setdefault(key, value) == value
    return int(func['entry'], 16)


# S2 Italian counterpart globals from direct operands in its writer and reader.
S2_FIELDS = {
    0x120720:0x11eff8, 0x135a34:0x1330cc, 0x1207f8:0x11f0d0,
    0x132a28:0x130d10, 0x135a14:0x1330ac, 0x135a18:0x1330b0,
    0x132a84:0x130d6c, 0x128f1c:0x127708, 0x128fdc:0x1277c8,
    0x132a68:0x130d50, 0x135a24:0x1330bc, 0x135a30:0x1330c8,
    0x135a1c:0x1330b4, 0x135a20:0x1330b8, 0x135a28:0x1330c0,
    0x135a2c:0x1330c4, 0x135a38:0x1330d0, 0x119120:0x1193b4,
    0x135d10:0x133350, 0x119070:0x119304, 0x1190b8:0x11934c,
    0x1207d0:0x11f0a8, 0x1207c8:0x11f0a0,
    0x132908:0x130c48, 0x132a4c:0x130d34, 0x1207f4:0x11f0cc,
}


def replay_cases(original, fields, save, load, is_s2):
    machine = original.machine
    writer, reader = [[int(a, 16) for a in original.functions[pc]['calls']] for pc in (save, load)]
    for address, action in ((writer[1], 'open'), (writer[-2], 'write'), (writer[-1], 'close'),
                            (reader[3] if is_s2 else reader[2], 'read')):
        original.intercept(address, action)
    def put(key, value):
        machine.mem_write(fields[key], u32(value))
    def get(key):
        return struct.unpack('<I', machine.mem_read(fields[key], 4))[0]
    machine.mem_write(fields[0x120720], ROOT + b'\0')
    machine.mem_write(NAME, b'temp\0')
    settings_size = 0x124 if is_s2 else 0x17c
    settings = bytes((17 + i * 7) % 256 for i in range(settings_size))
    players = [bytes((i + j) % 256 for i in range(168)) for j in (1, 83)]
    bodies = [bytes((i * j + 14) % 256 for i in range(96)) for j in (3, 5)]
    machine.mem_write(fields[0x132a84], settings)
    for addr, block in zip((0x128f1c, 0x128fdc), players, strict=True):
        machine.mem_write(fields[addr], block)
    cases = []
    for mode, index in ((0, 0), (4, 1)):
        put(0x132a28, mode)
        put(0x1207f8, index)
        put(0x135a34, 3)
        put(0x135a14, BUFFER)
        put(0x135a18, SECOND)
        machine.mem_write(BUFFER, bodies[0])
        machine.mem_write(SECOND, bodies[1])
        original.events.clear()
        assert original.run(save, NAME, 0) == 0
        header = u32(3) + u32(index) + b''.join(players) + settings
        raw = bytes(original.files[TEMP.lower()])
        assert raw == header + bodies[index]
        assert original.events == [('open', TEMP.lower(), b'wb'), ('write', len(header), 1),
                                   ('write', 32, 3), ('close',)]
        for label, copy_body, capacity, buffer, enabled, want, result in (
                ('header_only', 0, 10, BUFFER, 1, False, 0),
                ('playback', 1, 10, BUFFER, 1, True, 0),
                ('capacity_equal', 1, 6 if mode else 3, BUFFER, 1, False, 0),
                ('no_buffer', 1, 10, 0, 1, False, 1),
                ('disabled', 1, 10, BUFFER, 0, not mode, 0)):
            put(0x132a28, mode)
            put(0x132a68, enabled)
            put(0x135a14, buffer)
            put(0x135a24, capacity)
            machine.mem_write(BUFFER, b'\xa5' * 96)
            original.events.clear()
            assert original.run(load, NAME, copy_body) == result, (label, mode)
            expected = [('open', TEMP.lower(), b'rb'), ('read', len(header), 1)]
            if want:
                expected.append(('read', 32, 3))
            assert original.events == expected + [('close',)], (label, mode, original.events)
            assert bytes(machine.mem_read(BUFFER, 96)) == (bodies[index] if want else b'\xa5'*96)
            if not copy_body:
                assert original.string(fields[0x132a4c]) == b'temp'
            if mode and (label == 'capacity_equal' or not enabled):
                assert get(0x135a30) == 0
            cases.append([mode, label])
        # Header-only restores the live player configuration in the normal mode.
        for addr, block in zip((0x128f1c, 0x128fdc), players, strict=True):
            machine.mem_write(fields[addr], block)
    del original.files[TEMP.lower()]
    for mode in (0, 4):
        put(0x132a28, mode)
        original.events.clear()
        assert original.run(load, NAME, 1) == (0 if mode else 1)
        assert original.events == [('open', TEMP.lower(), b'rb')]
        if mode:
            assert get(0x135a30) == get(0x135a34) == get(0x1207f8) == 0 and get(0x1207f4) == 1
        cases.append([mode, 'missing'])
    return dict(writer=hex(save), reader=hex(load), header_bytes=len(header), record_bytes=32, loads=cases)


def archive_cases(original, fields, pc):
    _, stat, _, unlink, rename, _ = [int(a, 16) for a in original.functions[pc]['calls']]
    for addr, action in ((stat, 'stat'), (unlink, 'unlink'), (rename, 'rename')):
        original.intercept(addr, action)
    machine = original.machine
    def put(key, value):
        machine.mem_write(fields[key], u32(value))
    for key, val in ((0x132908,1),(0x13290c,0),(0x12a3c8,0),(0x1207f8,0),
                     (0x119120,1),(0x132918,2),(0x13291c,3)):
        put(key, val)
    machine.mem_write(fields[0x132918] + 8, b'NEW\0')
    out = stack + 0x3000
    cases = []
    for label, ids, time, temp, finished, mode, expected_id in (
            ('first', [0]*15, 9., True, True, 0, 1),
            ('gap', [2,1,4]+[0]*12, 16.5, True, True, 0, 3),
            ('evicted', list(range(2,16))+[1], 10., True, True, 0, 1),
            ('no_temp', [1]*15, 9., False, True, 0, 0),
            ('lap_only', [1]*15, 80., True, True, 0, 0),
            ('unfinished', [1]*15, 9., True, False, 0, 0),
            ('arcade_map3_one_lap', [0]*15, 9., True, True, 1, 1),
            ('championship_map3_ten_lap_table', [0]*15, 9., True, True, 2, 1),
            ('time_attack_no_ranked_file', [0]*15, 9., True, True, 4, 0)):
        put(0x132a28, mode)
        category = {1:1, 2:0, 4:2}.get(mode,0)
        circuit = 2 if mode else 0
        length = 3 if mode in (2,4) else 0
        put(0x13290c,circuit)
        put(0x12a3c8,length)
        dst = fields[0x12ad7c]+300*((category*7+circuit)*4+(1 if category==2 else length))
        lap = fields[0x130fec]+300*(category*7+circuit)
        put(0x1190b8, 2 if finished else 0)
        machine.mem_write(fields[0x119ca8], struct.pack('<f', time))
        machine.mem_write(fields[0x119cb0], struct.pack('<f', 9.0))
        for table in (dst, lap):
            machine.mem_write(table, struct.pack('<15f', *range(10,25)) + bytes(240))
        machine.mem_write(dst+120, struct.pack('<15I', *ids))
        machine.mem_write(fields[0x132a4c], b'BEFORE\0')
        machine.mem_write(out, u32(0xfffffffb))
        original.files.clear()
        if temp:
            original.files[TEMP.lower()] = b'new recording'
        short = f'REP{length}{category}{circuit}'.encode() + bytes([65+expected_id])
        dest = ROOT.lower() + b'\\replays\\' + short.lower() + b'.rpl'
        original.files[dest] = b'old recording'
        original.events.clear()
        original.run(pc, category, out)
        rank = struct.unpack('<i', machine.mem_read(out, 4))[0]
        index = next((i for i in range(15) if time <= i+10), 15)
        qualifies = finished and index < 15
        assert rank == (index if qualifies else -1 if finished else -5)
        expected = [('stat', TEMP.lower())] if qualifies and mode != 4 else []
        if expected_id:
            expected += [('unlink', dest), ('rename', TEMP.lower(), dest)]
            assert original.files[dest] == b'new recording' and TEMP.lower() not in original.files
            assert original.string(fields[0x132a4c]) == short
        else:
            assert original.files[dest] == b'old recording' and (TEMP.lower() in original.files) == temp
            assert original.string(fields[0x132a4c]) == b'BEFORE'
        assert original.events == expected
        after = ids.copy()
        if qualifies:
            after.insert(index, expected_id)
        assert list(struct.unpack('<15I', machine.mem_read(dst+120,60))) == after[:15]
        assert machine.mem_read(lap+120,60) == bytes(60)
        cases.append(dict(case=label,rank=rank,replay_id=expected_id))
    return cases


def allocation_cases(original, fields, allocate, release):
    machine = original.machine
    first, second, reserve = map(lambda x: int(x, 16), original.functions[allocate]['calls'])
    [free] = [int(x, 16) for x in original.functions[release]['calls']]
    assert first == second
    heap = 0x5a00
    machine.mem_write(fields[0x11ee14], u32(heap))
    observed = []

    def service(uc, pc, size, context):
        assert uc.reg_read(UC_X86_REG_EAX) == heap
        if pc == first:
            observed.append(('available',))
            uc.reg_write(UC_X86_REG_EAX, available)
        elif pc == reserve:
            observed.append(('reserve', uc.reg_read(UC_X86_REG_EBX)))
            uc.reg_write(UC_X86_REG_EAX, buffer)
        else:
            observed.append(('release',))

    hooks = []
    for pc in (first, reserve, free):
        machine.mem_write(pc, bytes([0xc3]))
        hooks.append(machine.hook_add(UC_HOOK_CODE, service, begin=pc, end=pc))
    cases = []
    for available in (0, 6399, 6400, 6463, 6464, 2999999, 3000000, 3000001, 4194304):
        count = min(available, 3000000) // 64 * 2
        for buffer in (0, BUFFER):
            observed.clear()
            for ptr in (0x135a14, 0x135a18):
                machine.mem_write(fields[ptr], u32(0))
            ok = original.run(allocate, 0, 0)
            expected = [('available',)] * (1 if available > 3000000 else 2)
            if count >= 200:
                expected.append(('reserve', 32 * count))
            assert ok == int(count >= 200 and buffer != 0)
            assert observed == expected
            assert machine.mem_read(fields[0x135a24], 4) == u32(count)
            assert machine.mem_read(fields[0x135a14], 4) == u32(buffer if ok else 0)
            assert machine.mem_read(fields[0x135a18], 4) == u32(buffer + 16 * count if ok else 0)
            if ok:
                original.run(release, 0, 0)
                assert observed == expected + [('release',)]
                assert machine.mem_read(fields[0x135a14], 4) == bytes(4)
            cases.append(dict(available=available, granted=bool(buffer), slots=count, active=bool(ok)))
    for hook in hooks:
        machine.hook_del(hook)
    return dict(allocate=hex(allocate), release=hex(release), cases=cases)


def clock_cases(original, fields, pcs, save, load, is_s2):
    start_record, start_play, dispatch, play, record = pcs
    uc = original.machine
    def put(key, value):
        uc.mem_write(fields[key], u32(value))
    def get(key):
        return struct.unpack('<I', uc.mem_read(fields[key], 4))[0]
    player_stride = 0xcc0 if is_s2 else 0xcc8
    players = [stack+0x3200, stack+0x3600]
    for j, player in enumerate(players):
        uc.mem_write(fields[0x119120] + j*player_stride, u32(player))
    put(0x135a14, BUFFER)
    put(0x135a18, SECOND)
    put(0x135a24, 8)
    cases = []
    for mode, pilot in ((0,0), (4,1)):
        put(0x1207f8, pilot)
        put(0x132a28, mode)
        put(0x135a1c, 1)
        put(0x135a20, 0)
        put(0x1207d0, 0)
        original.run(start_record, 0, 0)
        assert get(0x135a34) == get(0x135a2c) == 0 and get(0x135a38) == 1
        assert get(0x1207d0) == 4
        frames = []
        for i in range(3):
            clocks = struct.pack('<2f', 0.03125 + i*0.003, 0.11 + i*0.013)
            controls = struct.pack('<6I', *(0x100001*j + i for j in range(6)))
            uc.mem_write(fields[0x135d10], clocks)
            uc.mem_write(players[pilot]+0xa8, controls)
            original.run(dispatch, 0, 0)
            frames.append(clocks + controls)
        assert get(0x135a34) == get(0x135a2c) == 3
        assert uc.mem_read(SECOND if mode else BUFFER,96) == b''.join(frames)
        assert original.run(save, NAME, 0) == 0
        assert original.files[TEMP.lower()][-96:] == b''.join(frames)
        # Load the bytes back through the original reader before replaying.
        uc.mem_write(BUFFER, bytes(96))
        put(0x132a68, 1)
        assert original.run(load, NAME, 1) == 0 and get(0x135a30) == 3
        assert uc.mem_read(BUFFER, 96) == b''.join(frames)
        put(0x1207f4, pilot)
        put(0x1207c8, pilot)
        uc.mem_write(fields[0x1190b8]+player_stride*pilot, u32(0x20))
        uc.mem_write(fields[0x119070]+player_stride*pilot, u32(77))
        original.run(start_play, 0, 0)
        assert get(0x135a20) == 1 and get(0x135a28) == 0
        for i in range(2):
            original.run(dispatch, 0, 0)
            assert get(0x135a28) == i+1
            assert uc.mem_read(fields[0x135d10], 8) == frames[i][:8]
            assert uc.mem_read(players[pilot]+0xa8, 24) == frames[i][8:]
        original.run(dispatch, 0, 0)
        assert get(0x135a28) == 2 and uc.mem_read(fields[0x135d10], 8) == frames[1][:8]
        assert uc.mem_read(players[pilot]+0xa8,24) == bytes(24)
        assert uc.mem_read(fields[0x119070]+player_stride*pilot,4) == bytes(4)
        assert uc.mem_read(fields[0x1190b8]+player_stride*pilot,1) == b'!'
        assert get(0x1207d0) == (7 if pilot else 4)
        cases.append([mode, 'record_save_load_play_stop'])
        # The writer fills the last slot but clamps its published count.
        limit = 4 if mode else 8
        put(0x135a2c, limit-1)
        put(0x1207f8, pilot)
        put(0x135a38, 1)
        original.run(record, 0, 0)
        assert get(0x135a38) == 0 and get(0x135a34) == get(0x135a2c) == limit-1
        cases.append([mode, 'record_capacity'])
    put(0x135a30, 0)
    original.run(start_play, 0, 0)
    assert get(0x135a20) == 0 and get(0x135a28) == 0
    put(0x1207d0, 0)
    put(0x135a2c, 1)
    original.run(dispatch, 0, 0)
    assert get(0x135a2c) == 1
    return dict(routines=[hex(x) for x in pcs], cases=cases+['empty_playback','disabled_dispatch'])


def main():
    baseline = indexed('rally')
    report = {}
    for name in ('rally', 'STARTH', 'START65L', 'START65H', 'rally-3dfx', 's2'):
        original = Original(name)
        fields = {}
        if name == 's2':
            save, load = 0x32696, 0x327a1
            fields.update(S2_FIELDS)
            clocks = [0x4a318,0x4a35b,0x4a3a9,0x4a3dc,0x4a4ee]
        else:
            save, load, rank = [match(original, baseline, pc, fields) for pc in (0x29f14, 0x2a024, 0x2ce80)]
            clocks = [match(original, baseline, pc, fields) for pc in (0x3dbd8,0x3dc10,0x3dc48,0x3dc60,0x3dd28)]
        result = replay_cases(original, fields, save, load, name == 's2')
        if name != 's2':
            result['archives'] = archive_cases(original, fields, rank)
            alloc, free = [match(original, baseline, pc, fields) for pc in (0x3db40, 0x3dbbc)]
            result['allocation'] = allocation_cases(original, fields, alloc, free)
        result['ticks'] = clock_cases(original,fields,clocks,save,load,name == 's2')
        report[name] = result
        print(name, result['header_bytes'], len(result['loads']), len(result.get('archives', [])), flush=True)
    (directory/'replay-original.json').write_text(json.dumps(report, indent=2)+'\n')


if __name__ == '__main__':
    main()
