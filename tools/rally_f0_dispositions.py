#!/usr/bin/env python3
"""Cross-check F0 decisions against the compiled source index and its callers."""
from collections import Counter, defaultdict
import json
from pathlib import Path
from rally_f0_native import rally_source


def main():
    root = Path('docs/assessment')
    private = Path('build/verification/rally-f0')
    decisions = json.loads((root/'SCREAMER_RALLY_NATIVE_DECISIONS.json').read_text())
    units = json.loads((private/'native-call-index-current.json').read_text())['units']
    by_name = defaultdict(list)
    actual = set()
    for tu, fs in units.items():
        for name, fn in fs.items():
            by_name[name].append((tu, fn['source']))
            if rally_source(fn['source']):
                actual.add((fn['source'], name))
    callers = defaultdict(set)
    for tu, fs in units.items():
        for name, fn in fs.items():
            for callee in fn['calls']:
                locs = by_name[callee]
                if callee in fs:
                    source = fs[callee]['source']
                elif len(locs) == 1:
                    source = locs[0][1]
                else:
                    continue
                callers[(source, callee)].add(f"{fn['source']}::{name}")
    controls = []
    covered = set()
    counts = Counter()
    for group in decisions['groups']:
        for evidence in group['evidence']:
            if not Path(evidence).exists():
                raise ValueError(f'Missing evidence {evidence}')
        for name in group['names']:
            key = group['source'], name
            if key in covered or key not in actual:
                raise ValueError(f'Duplicate or absent function {key}')
            covered.add(key)
            counts[group['action']] += 1
            if group['action'] == 'replace_original_path':
                controls.append(dict(source=key[0], function=name,
                                     direct_callers=sorted(callers[key]),
                                     original_anchors=group['startl_anchors']))
    if actual != covered:
        raise ValueError(f'Missing decisions for {sorted(actual-covered)}')
    if decisions['dedicated_functions'] != len(actual):
        raise ValueError('Decision registry count differs from the compiled definitions')
    print('Compiled Rally definitions',len(actual))
    print(dict(counts))
    report = dict(counts=counts, replacement_controls=controls,
                  acceptance='Restore and exercise the corresponding original path. Remove its superseded native implementation and incoming references. If an independently required shared or migration service remains, document its callers and prove the game cannot select the substitute. Check indirect references and each applicable build separately.')
    (private/'native-replacement-callers.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__ == '__main__':
    main()
