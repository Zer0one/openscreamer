#!/usr/bin/env python3
"""
state_image.py - read the files os_image_dump writes (host/port.c, the switch OS_IMAGE) and say
what two of them differ in, by the names of the program's variables.

  state_image.py diff A B --binary <program or core> [--all] [--top N]
  state_image.py list A --binary <program or core>
  state_image.py changed C... --binary <program or core>     (files of OS_IMAGE_CHANGES)

A file holds everything the program can write: its writable sections, and every block a part
allocated, oldest first.  Two files are held against each other range by range:

  * a section's differing bytes are counted under the variable they are in (nm's names; a
    variable inside a function shows as function.variable);
  * an 8-byte word that is an address in both files -- of a place in a section or in a block --
    and names the same place in both (the same section and offset, the same block by its order
    and offset) is not a difference: the two runs only had their memory somewhere else.  A word
    that is an address in both and names two places is listed as "address";
  * blocks are matched by their order.  A block is named after the variable that points at it,
    when one does.

It is the tool behind two questions of stage A6: which variables change while a game runs
(two files of one run), and whether a kept state is whole (the file of a run that went on, and
the file of a run that was made again from the state).
"""
import array
import argparse
import bisect
import struct
import subprocess
import sys


class Image(list):
    """the ranges of one file; .part: how many parts of the run came before the one it was written in"""


def load(path):
    with open(path, 'rb') as f:
        data = f.read()
    assert data[:8] == b'OSIMAGE2', path
    part, count = struct.unpack_from('<QQ', data, 8)
    at = 24
    ranges = Image()
    ranges.part = part
    for _ in range(count):
        kind, addr, length = struct.unpack_from('<QQQ', data, at)
        name = data[at + 24:at + 40].split(b'\0')[0].decode()
        ranges.append(dict(kind=kind, addr=addr, len=length, name=name))
        at += 40
    for r in ranges:
        if r['kind'] == 3:              # the whole image: where it is, for telling addresses; no bytes
            r['bytes'] = b''
            continue
        r['bytes'] = data[at:at + r['len']]
        at += r['len']
    return ranges


def symbols(binary):
    """{section name: sorted [(offset, name)]} of the writable sections, offsets from the section's start"""
    out = {}
    if sys.platform == 'darwin':
        start = {}
        text = subprocess.run(['otool', '-l', binary], capture_output=True, text=True).stdout.splitlines()
        for i, line in enumerate(text):
            if line.strip().startswith('sectname '):
                name = line.split()[1]
                addr = int(text[i + 2].split()[1], 16)
                start[name] = addr
        for line in subprocess.run(['nm', '-n', '-m', binary], capture_output=True, text=True).stdout.splitlines():
            parts = line.split()
            if len(parts) < 4 or not line[0].isalnum():
                continue
            for sect in ('__data', '__bss', '__common'):
                if '(__DATA,%s)' % sect in line:
                    name = parts[-1]
                    out.setdefault(sect, []).append((int(parts[0], 16) - start[sect], name.lstrip('_')))
    else:
        for line in subprocess.run(['nm', '-n', binary], capture_output=True, text=True).stdout.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in 'dDbB':
                out.setdefault('.data' if parts[1] in 'dD' else '.bss', []).append((int(parts[0], 16), parts[2]))
        for sect, edge in (('.data', '__data_start'), ('.bss', '__bss_start')):
            base = [a for a, n in out.get(sect, []) if n == edge]
            base = base[0] if base else (out[sect][0][0] if sect in out else 0)
            out[sect] = [(a - base, n) for a, n in out.get(sect, [])]
    for sect in out:
        out[sect].sort()
    return out


class Places:
    """which range an address is in"""
    def __init__(self, ranges):
        # (the sections lie inside the image: a section's own range comes first for an address in it)
        self.order = sorted((r['addr'], r['addr'] + r['len'], i) for i, r in enumerate(ranges) if r['len'] and r['kind'] != 3)
        self.image = [(r['addr'], r['addr'] + r['len']) for r in ranges if r['kind'] == 3]
        self.starts = [a for a, _, _ in self.order]
        self.alias = {}                 # a range's index -> what it is called instead (state_check.py)

    def of(self, addr):
        i = bisect.bisect_right(self.starts, addr) - 1
        if i >= 0 and self.order[i][0] <= addr < self.order[i][1]:
            return self.alias.get(self.order[i][2], self.order[i][2]), addr - self.order[i][0]
        for lo, hi in self.image:
            if lo <= addr < hi:
                return -1, addr - lo
        return None


def name_at(table, offset):
    """the variable a section's offset is in, and where in it"""
    if not table:
        return '?', offset
    i = bisect.bisect_right(table, (offset, '\U0010ffff')) - 1
    if i < 0:
        return '?', offset
    return table[i][1], offset - table[i][0]


def size_of(table, name_index, length):
    nxt = table[name_index + 1][0] if name_index + 1 < len(table) else length
    return nxt - table[name_index][0]


def compare(a, b, pa, pb):
    """offsets of differing bytes that are not the same place by another address: (plain, address)"""
    plain, address = [], []
    if a == b:
        return plain, address
    n = min(len(a), len(b))
    i = 0
    while i < n:
        if a[i] == b[i]:
            # skip quickly over equal stretches
            j = i + 4096
            if j <= n and a[i:j] == b[i:j]:
                i = j
                continue
            i += 1
            continue
        w = i & ~7
        if w + 8 <= n:
            va, = struct.unpack_from('<Q', a, w)
            vb, = struct.unpack_from('<Q', b, w)
            la, lb = pa.of(va), pb.of(vb)
            if la is not None and lb is not None:
                if la != lb:
                    address.append(w)
                i = w + 8
                continue
        plain.append(i)
        i += 1
    return plain, address


def owners(ranges, places, syms):
    """{block index: the variable that points at its start} -- or at the start of a block that
    points at it (a model's versions for a distance are a block of the model's own, and their
    arrays blocks of that one): the variable the block is reached from"""
    out = {}
    starts = {r['addr']: i for i, r in enumerate(ranges) if r['kind'] == 1}
    for r in ranges:
        if r['kind'] != 0:
            continue
        table = syms.get(r['name'], [])
        data = r['bytes']
        for w in range(0, len(data) - 7, 8):
            v, = struct.unpack_from('<Q', data, w)
            if v in starts and starts[v] not in out:
                out[starts[v]] = '%s+%d' % name_at(table, w)
    # ... one variable after another by name, so that a block two variables reach (a model's
    # part that two models share) has the same owner in every run, wherever its blocks lie
    first, addresses = {}, set(starts)
    for i, name in out.items():
        first.setdefault(name, []).append(i)
    for name in sorted(first):
        reached = first[name]
        while reached:
            i = reached.pop()
            data = ranges[i]['bytes']
            words = array.array('Q')
            words.frombytes(bytes(data[:len(data) & ~7]))
            for v in addresses.intersection(words):
                if starts[v] not in out:
                    out[starts[v]] = name
                    reached.append(starts[v])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('what', choices=['diff', 'list', 'changed'])
    ap.add_argument('files', nargs='+')
    ap.add_argument('--binary', required=True)
    ap.add_argument('--all', action='store_true', help='every variable, not the first --top')
    ap.add_argument('--top', type=int, default=400)
    args = ap.parse_args()
    syms = symbols(args.binary)
    A = load(args.files[0])
    if args.what == 'changed':          # files of OS_IMAGE_CHANGES: the variables with a marked byte, over all of them
        seen = {}
        for path in args.files:
            for r in load(path):
                table = syms.get(r['name'], [])
                data = r['bytes']
                at = data.find(b'\x01')
                while at >= 0:
                    name, _ = name_at(table, at)
                    i = bisect.bisect_right(table, (at, '\U0010ffff'))
                    end = table[i][0] if i < len(table) else len(data)
                    e = seen.setdefault((r['name'], name), [0, set()])
                    e[0] = max(e[0], data.count(b'\x01', at, end))
                    e[1].add(path)
                    at = data.find(b'\x01', end)
        for (sect, name), (count, paths) in sorted(seen.items(), key=lambda kv: kv[0][1]):
            print('%-9s %-44s %8d bytes %3d runs' % (sect, name, count, len(paths)))
        return
    if args.what == 'list':
        for r in A:
            if r['kind'] == 0:
                print('%-10s %10d bytes, %d names' % (r['name'], r['len'], len(syms.get(r['name'], []))))
        blocks = [r for r in A if r['kind'] == 1]
        own = owners(A, Places(A), syms)
        print('%d blocks, %d bytes' % (len(blocks), sum(r['len'] for r in blocks)))
        for i, r in enumerate(A):
            if r['kind'] == 1 and r['len'] >= 65536:
                print('  block %4d %10d bytes  %s' % (i, r['len'], own.get(i, '')))
        return
    B = load(args.files[1])
    if A.part != B.part:
        print('parts %d and %d: not the same part of a run' % (A.part, B.part))
    pa, pb = Places(A), Places(B)
    total = {}
    for ra, rb in zip(A, B):
        if ra['kind'] != 0:
            continue
        table = syms.get(ra['name'], [])
        plain, address = compare(ra['bytes'], rb['bytes'], pa, pb)
        for kind, offsets in (('bytes', plain), ('address', address)):
            for o in offsets:
                name, _ = name_at(table, o)
                entry = total.setdefault((ra['name'], name), dict(bytes=0, address=0, first=o))
                entry[kind] += 1
    rows = sorted(total.items(), key=lambda kv: (kv[0][0], kv[0][1]))
    print('variables that differ: %d' % len(rows))
    for (sect, name), e in rows[:None if args.all else args.top]:
        print('  %-9s %-44s %8d bytes %5d addresses' % (sect, name, e['bytes'], e['address']))
    ba = [(i, r) for i, r in enumerate(A) if r['kind'] == 1]
    bb = [(i, r) for i, r in enumerate(B) if r['kind'] == 1]
    own = owners(A, pa, syms)
    print('blocks: %d and %d' % (len(ba), len(bb)))
    differ = 0
    for (ia, ra), (ib, rb) in zip(ba, bb):
        if ra['len'] != rb['len']:
            print('  block %d: %d bytes and %d bytes  %s' % (ia, ra['len'], rb['len'], own.get(ia, '')))
            differ += 1
            continue
        plain, address = compare(ra['bytes'], rb['bytes'], pa, pb)
        if plain or address:
            differ += 1
            print('  block %4d %9d bytes: %8d bytes %5d addresses differ, first at %d  %s'
                  % (ia, ra['len'], len(plain), len(address), (plain or address)[0], own.get(ia, '')))
    print('blocks that differ: %d' % differ)


if __name__ == '__main__':
    main()
