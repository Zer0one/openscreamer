#!/usr/bin/env python3
"""Identify matching entry prefixes and their data references in the two OpenGL PEs."""
import argparse
import hashlib
import json
from collections import defaultdict
from pathlib import Path
import re
import struct

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('reference', type=Path)
parser.add_argument('candidate', type=Path)
parser.add_argument('reference_result', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
disasm = Cs(CS_ARCH_X86, CS_MODE_32)
disasm.detail = True

def load(path):
    data = path.read_bytes()
    pe = pefile.PE(data=data, fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_IMPORT']])
    base = pe.OPTIONAL_HEADER.ImageBase
    section = next(sec for sec in pe.sections if sec.Name.rstrip(b'\0') == b'.text')
    imports = sorted(f'{dll.dll.decode().lower()}!{i.name.decode() if i.name else i.ordinal}'
                     for dll in pe.DIRECTORY_ENTRY_IMPORT for i in dll.imports)
    extensions = sorted(s.decode() for s in re.findall(
        rb'(?<![!-~])((?:GL_(?:EXT|NV)_[A-Za-z0-9_]+|(?:gl|wgl)[A-Z][A-Za-z0-9_]*(?:EXT|NV)))\0', data))
    return (section.get_data()[:section.Misc_VirtualSize], base + section.VirtualAddress,
            base + pe.OPTIONAL_HEADER.SizeOfImage,
            dict(sha256=hashlib.sha256(data).hexdigest(), imports=imports, extensions=extensions))

original, base, end, reference = load(args.reference)
candidate, candidate_base, candidate_end, target = load(args.candidate)
inputs = json.loads(args.reference_result.read_text())
matches = {}
# The prefix can prove an entry location, never equivalence of the entire routine.
for raw in inputs['entries']:
    start = int(raw, 16)
    pattern = []
    relocated = []
    prefix_bytes = 0
    for insn in disasm.disasm(original[start-base:start-base+192], start):
        mask = set()
        for offset, size in ((insn.imm_offset, insn.imm_size), (insn.disp_offset, insn.disp_size)):
            if size != 4:
                continue
            value = struct.unpack_from('<I', insn.bytes, offset)[0]
            relative = offset == insn.imm_offset and (insn.mnemonic=='call' or insn.mnemonic.startswith('j'))
            if relative or base <= value < end:
                mask.update(range(offset, offset+4))
                if not relative:
                    relocated.append((prefix_bytes + offset, value))
        pattern.append(b''.join(b'.' if i in mask else re.escape(bytes([b])) for i,b in enumerate(insn.bytes)))
        prefix_bytes += insn.size
        if insn.mnemonic.startswith('ret') or prefix_bytes>=96:
            break
    # Start with the longest prefix. Retain a shorter prefix only when it
    # still identifies a single position in both images, including the source.
    if not pattern:
        continue
    for length in dict.fromkeys((len(pattern), min(12,len(pattern)), min(8,len(pattern)))):
        regex = re.compile(b''.join(pattern[:length]), re.DOTALL)
        hits = list(regex.finditer(candidate))
        if len(hits)!=1 or len(list(regex.finditer(original)))!=1:
            continue
        m = hits[0]
        refs = {}
        for off, old in relocated:
            if off+4<=m.end()-m.start():
                new = struct.unpack_from('<I',candidate,m.start()+off)[0]
                if candidate_base<=new<candidate_end:
                    refs[hex(old)] = hex(new)
        matches[raw] = dict(target=hex(candidate_base+m.start()), matched_bytes=m.end()-m.start(), references=refs)
        break
addresses = defaultdict(set)
for item in matches.values():
    for old,new in item['references'].items():
        addresses[old].add(new)
args.output.write_text(json.dumps(dict(reference=reference,candidate=target,
    source_entries=len(inputs['entries']),matches=matches,
    reference_candidates={key:sorted(values) for key,values in addresses.items()}),indent=2)+'\n')
print(f'{len(matches)} unique prefixes for {len(inputs["entries"])} reference entries')
