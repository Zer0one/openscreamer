"""Identify multiplayer transport branches independently in each original game image."""
import hashlib
import json
from pathlib import Path

from rally_f0_page_routes import decode, directory, profiles, read
from dat_container import read_container
from lzw import lzw_decode


def match_value(owner, value):
    return any(i['text'].endswith(','+hex(value)) for i in owner['instructions'])


def examine(name, meta):
    image = Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest() == meta['image_sha256']
    functions = read(name+'-facts')['functions']
    # Four UART bases identify the serial initializer. AX=7A00h via INT 2Fh
    # identifies the IPX installation check. Require the instruction operands,
    # not an accidental match in text or in a jump table.
    [serial] = [f for f in functions if all(match_value(f,v) for v in (0x3f8,0x2f8,0x3e8,0x2e8))]
    [ipx] = [f for f in functions if all(match_value(f,v) for v in (0x7a00,0x2f,0x300,0xff))]
    rows = read('page-catalog/'+name+'-functions')

    def caller(entry):
        [owner] = [r for r in rows if entry in r['calls']]
        return owner

    lan = caller(caller(ipx['entry'])['entry'])
    page = caller(serial['entry'])
    assert lan['entry'] in page['calls']
    if name != 's2':
        mapping = read('menu-slot-variants')[name]['page_pointer_correspondences']
        assert page['entry'] == mapping['0x314f8']['entry']

    ops = []
    for span in page['body_ranges']:
        lo, hi = int(span['start'],16), int(span['end'],16)+1
        ops.extend(decode.disasm(image[lo:hi],lo))
    audit = {}
    for kind, target, succeeds in [('lan',lan['entry'],'je'), ('serial',serial['entry'],'jne')]:
        [idx] = [i for i,op in enumerate(ops) if op.mnemonic=='call' and op.op_str==target]
        test = idx + (2 if kind=='lan' else 1)
        cmp, branch = ops[test:test+2]
        assert (cmp.mnemonic,cmp.op_str) == ('test','eax, eax') and branch.mnemonic == succeeds
        success = branch.operands[0].imm
        failure = branch.address+branch.size
        # The failure path actually sets a five-second timer and leaves the
        # success path via a jump. Check the visible duration in original code.
        assert any('0x40a00000' in i.op_str for i in ops[test+2:] if i.address<success)
        audit[kind] = dict(call=hex(ops[idx].address), init=target, success=hex(success),
                           failure=hex(failure), success_if='zero' if kind=='lan' else 'nonzero',
                           failure_timer_seconds=5)
    return dict(image_sha256=meta['image_sha256'], page=page['entry'], ipx_probe=ipx['entry'], routes=audit)


def original_labels():
    path = Path('build/assessment/series/rally-cd/DATA/LOCAL.DAT')
    expected = next(f for f in read('content-pins')['files'] if f['path']=='DATA/LOCAL.DAT')
    blob, entries = read_container(path)
    assert hashlib.sha256(blob).hexdigest() == expected['sha256']
    row = next(e for e in entries if e['name']=='STRINGS.TXT')
    raw = blob[row['offset']:row['offset']+row['stored']]
    if row['method']:
        raw = lzw_decode(raw,row['uncompressed'])
    labels = [v.strip() for v in raw.decode('latin1').splitlines() if not v.startswith('*')]
    result = {}
    for label in ['MOD. COMBATTIMENTO','GIOCO IN RETE','COLLEG. SERIALE',
                  'INITIALIZZAZIONE RETE FALLITA','IMPOSSIBILE STABILIRE CONNESSIONE']:
        assert labels.count(label)==1
        result[label]=labels.index(label)
    return result


if __name__ == '__main__':
    results = {n:examine(n,m) for n,m in profiles.items()}
    report = dict(profiles=results,localized_rows=original_labels(),
                  scope='Static menu branches and transport discovery. No connected peers exercised.')
    (directory/'multiplayer-transports.json').write_text(json.dumps(report,indent=2)+'\n')
    print('Multiplayer original transport branches:',sum(len(r['routes']) for r in results.values()))
