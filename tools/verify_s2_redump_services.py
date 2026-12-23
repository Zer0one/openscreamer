"""Execute the menu/race clocks, CHOICE reader/writer and replay routines on Redump S2 images."""
from bisect import bisect_left
import hashlib
import json
from pathlib import Path
import struct

from capstone.x86 import X86_OP_IMM
from compare_s2_redump_code import exe_files
from rally_f0_choice import exercise_image as exercise_choice
from rally_f0_clocks import exercise_image as exercise_clocks
from rally_f0_page_routes import decode
from rally_f0_replays import Original, S2_FIELDS, clock_cases, indexed, replay_cases
from unle import apply_fixups, materialize, parse_le

ROOT = Path('build/verification/rally-f0')
MEDIA = ROOT / 's2-redump'
CLOCKS = (0x4ad4c, 0x4adee, 0x4af6a)
CHOICE = (0x32d07, 0x33190)
REPLAY = (0x32696, 0x327a1, 0x4a318, 0x4a35b, 0x4a3a9, 0x4a3dc, 0x4a4ee)


def read_catalog(image, sites, matches, italian, reference_image):
    """Read actual call destinations and data operands from each uniquely matched body."""
    functions, globals_, entries = {}, {}, {}
    for src in (*CLOCKS, *CHOICE, *REPLAY):
        ref = italian[src]
        [dst] = matches[hex(src)]
        start = int(dst, 16)
        entries[src] = start
        ins = list(decode.disasm(image[start:start+ref['bytes']], start))
        assert sum(i.size for i in ins) == ref['bytes']
        by_offset = {i.address-start:i for i in ins}
        calls = [hex(i.operands[0].imm) for i in ins if i.mnemonic=='call' and i.operands[0].type==X86_OP_IMM]
        assert len(calls) == len(ref['calls'])
        for before, after in zip(ref['calls'], calls, strict=True):
            candidates = matches.get(before)
            if candidates:
                assert after in candidates
        operands = []
        for op in ref['relocated_operands']:
            instruction = by_offset[op['at']]
            a = bisect_left(sites, instruction.address)
            b = bisect_left(sites, instruction.address+instruction.size)
            [fixup] = [site for site in sites[a:b]
                       if struct.unpack_from('<I', reference_image, src+site-start)[0]==int(op['target'],16)]
            target, = struct.unpack_from('<I', image, fixup)
            assert globals_.setdefault(int(op['target'],16),target) == target
            operands.append(dict(at=op['at'],target=hex(target)))
        functions[start] = dict(entry=dst, calls=calls, relocated_operands=operands,
                                candidate_sha256=ref['candidate_sha256'], bytes=ref['bytes'])
    return entries, functions, globals_


def measure(blob, comparison, italian, rally, fixture, reference_image):
    header, objects = parse_le(blob)
    image = materialize(blob, header, objects)
    sites = apply_fixups(blob, header, objects, image)['sites']
    image = bytes(image)
    checksum = hashlib.sha256(image).hexdigest()
    assert checksum == comparison['image_sha256']
    addr, functions, fields = read_catalog(image, sites, comparison['matches'], italian, reference_image)
    original = Original.from_image(image, functions)
    timing = exercise_clocks('s2', rally, original, checksum)
    for mode in ('menu','race'):
        # Only twelve bodies enter this service test. The graph audit tracks callers separately.
        timing[mode].pop('caller_entries')
    choice = exercise_choice('s2', fixture, image, functions, *(addr[k] for k in CHOICE))
    fields = {r:fields[s] for r,s in S2_FIELDS.items()}
    save, load, *ticks = [addr[k] for k in REPLAY]
    original = Original.from_image(image, functions)
    replay = replay_cases(original, fields, save, load, True)
    replay['ticks'] = clock_cases(original, fields, ticks, save, load, True)
    return dict(clock=timing, choice=choice, replay=replay)


def main():
    images = json.loads((MEDIA/'routine-correspondences.json').read_text())['images']
    fixture = Path('build/verification/sr-projection/s2-original/dos/S2-3DFX/CONFIG/CHOICE.DAT').read_bytes()
    clock_ref, choice_ref, replay_ref = [
        json.loads((ROOT/name).read_text())['s2']
        for name in ('original-clocks.json','choice-roundtrip.json','replay-original.json')]
    assert hashlib.sha256(fixture).hexdigest() == choice_ref['file_sha256']
    italian, rally = indexed('s2'), indexed('rally')
    reference_image = Path('build/assessment/rally-re/s2-fixed.bin').read_bytes()
    assert hashlib.sha256(reference_image).hexdigest() == choice_ref['image_sha256']
    report = {}
    for path in sorted(MEDIA.glob('Screamer 2 *.json')):
        disc = json.loads(path.read_text())
        files = {r['iso_path']:r for r in disc['executables']}
        if all(r['md5'] in report for r in files.values()):
            continue
        for side, blob in exe_files(disc['archive'], disc['data_track']):
            key = hashlib.md5(blob).hexdigest()
            assert key == files[side]['md5'] and hashlib.sha256(blob).hexdigest()==files[side]['sha256']
            if key in report:
                continue
            result = measure(blob, images[key], italian, rally, fixture, reference_image)
            for mode in ('menu','race'):
                assert result['clock'][mode]['traces'] == clock_ref[mode]['traces']
            for field in ('words','file_sha256','decoded_sha256'):
                assert result['choice'][field] == choice_ref[field]
            for field in ('header_bytes','record_bytes','loads'):
                assert result['replay'][field] == replay_ref[field], (key, field)
            assert result['replay']['ticks']['cases'] == replay_ref['ticks']['cases']
            report[key] = result
            print(key, result['choice']['bytes'], result['replay']['header_bytes'], flush=True)
    assert report.keys()==images.keys()
    (MEDIA/'service-runs.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':
    main()
