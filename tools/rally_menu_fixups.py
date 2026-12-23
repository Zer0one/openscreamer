"""Locate the menu slot and its page pointers in the five pinned SR images.

Uses the reviewed STARTL stores as anchors. Checks the instruction bytes that
reference the slot, LE relocation locations and a page entry fingerprint.
References are recorded individually, including non-control uses.
"""
from pathlib import Path
import hashlib
import json
import struct

from capstone import Cs, CS_ARCH_X86, CS_MODE_32

directory = Path('build/verification/rally-f0')
decoder = Cs(CS_ARCH_X86, CS_MODE_32)
profiles = json.loads((directory / 'census-summary.json').read_text())['profiles']
callback = json.loads((directory / 'callback-normal-return-review.json').read_text())
dispatchers = dict(rally=0x2fcd4, STARTH=0x30034, START65L=0x30a74,
                   START65H=0x30dd4, **{'rally-3dfx': 0x40fe4, 's2': 0x384ec})


def number(blob, position):
    return struct.unpack_from('<I', blob, position)[0]


def entry_shape(blob, position):
    return [item.mnemonic for item in decoder.disasm(blob[position:position+128], position, count=16)]


def slot_opcode(blob, address):
    # A1/A3 use a one-byte opcode. Other observed absolute operands use ModRM.
    return blob[address-1:address] if blob[address-1] in (0xa1, 0xa3) else blob[address-2:address]


def scan(name, dispatcher):
    image = Path(profiles[name]['image'])
    blob = image.read_bytes()
    assert hashlib.sha256(blob).hexdigest() == profiles[name]['image_sha256']
    layout = image.with_name(image.stem.replace('3dfx-fixed','3dfx')+'-layout.json')
    relocations = set(json.loads(layout.read_text())['fixup_sites'])
    routines = json.loads((directory / (name+'-functions.json')).read_text())
    routine = next(row for row in routines if int(row['entry'],16)==dispatcher)
    [call] = [int(site['address'],16) for site in routine['indirect_flows']
              if site['kind']=='call' and site['instruction'].startswith('CALL dword ptr [0x')]
    assert blob[call:call+2] == bytes.fromhex('ff15') and call+2 in relocations
    slot = number(blob, call+2)
    sites = sorted(at for at in relocations if number(blob,at)==slot)
    literals = [i for i in range(len(blob)-3) if blob.startswith(struct.pack('<I',slot),i)]
    return blob, relocations, sites, dict(slot=hex(slot),dispatcher=hex(dispatcher),call=hex(call),
        relocation_count=len(sites),extra_literal_addresses=[hex(i) for i in set(literals)-set(sites)])


def main():
    base, base_relocs, base_sites, _ = scan('rally',dispatchers['rally'])
    report = {}
    for name, dispatcher in dispatchers.items():
        blob, relocs, sites, result = scan(name,dispatcher)
        report[name] = result
        if name=='s2':
            continue
        def access(op):
            if op[0] in (0x89, 0xa3, 0xc7):
                return 'write'
            return 'dispatch' if op==bytes.fromhex('ff15') else 'read'
        assert [access(slot_opcode(blob,s)) for s in sites] == [access(slot_opcode(base,s)) for s in base_sites]
        result['instruction_encoding_differences'] = [hex(v) for b,v in zip(base_sites,sites)
            if slot_opcode(base,b)!=slot_opcode(blob,v)]
        result['accesses'] = [dict(operand=hex(s),kind=access(slot_opcode(blob,s))) for s in sites]
        pages = {}
        for target_string in callback['targets']:
            target = int(target_string,16)
            if not target:
                continue
            observations = set()
            for original, variant in zip(base_sites,sites):
                for offset in range(-32,33):
                    anchor = original+offset
                    match = variant+offset
                    if anchor in base_relocs and number(base,anchor)==target and match in relocs:
                        observations.add((match,number(blob,match)))
            choices = {value for _,value in observations}
            assert len(choices)==1,(name,target_string,choices)
            [value] = choices
            pages[target_string] = dict(entry=hex(value),operand_sites=[hex(at) for at,_ in sorted(observations)],
                first16_mnemonics_match=(entry_shape(base,target)==entry_shape(blob,value)))
        assert len({r['entry'] for r in pages.values()})==len(pages)
        result['page_pointer_correspondences'] = pages
        result['scope'] = 'Relocations with matching slot access and nearby original page operand. Runtime reachability and indirect aliases require separate evidence.'
        print(name, len(sites),len(pages),sum(p['first16_mnemonics_match'] for p in pages.values()))
    (directory/'menu-slot-variants.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
