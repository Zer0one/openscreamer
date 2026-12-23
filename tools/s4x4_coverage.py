"""Count distinct REA procedure entries reached by verified runs of one edition."""
import argparse
import json
import re
from pathlib import Path


def coverage(catalog, runs):
    evidence = json.loads(catalog.read_text())['response']['result']['structuredContent']
    digest = evidence['subject']['digest']['sha256']
    procedures = {int(row['address'], 16) for row in evidence['normalized_result']
                  if not row['procedure']['external'] and row['address'].startswith('0x')}
    if not procedures:
        raise ValueError('REA catalog has no internal procedure addresses')
    reached = set()
    lifted = set()
    results = []
    for path in runs:
        run = json.loads(path.read_text())
        if run.get('executable_sha256') != digest or not run.get('verified_boundary'):
            raise ValueError(f'{path}: expected a verified run of {digest}')
        entries = {int(value, 16) for value in run['entries']}
        with path.with_name('content-trace.log').open() as trace:
            seen = {int(m[1], 16) for line in trace
                    if (m := re.fullmatch(r'enter ([0-9a-fA-F]+)\n?', line))}
        if len(seen) != run['reached_functions'] or not seen <= entries:
            raise ValueError(f'{path}: trace and run disagree')
        new = (seen & procedures) - reached
        reached.update(seen & procedures)
        lifted.update(entries)
        results.append(dict(run=path.parent.name, reached=len(seen),
                            new_catalog_entries=len(new), cumulative=len(reached)))
    return dict(executable=digest, catalog_internal=len(procedures),
                catalog_lifted=len(procedures & lifted), catalog_reached=len(reached),
                reached_percent=round(100 * len(reached) / len(procedures), 1),
                runs=results)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('catalog', type=Path)
    parser.add_argument('runs', nargs='+', type=Path)
    args = parser.parse_args()
    print(json.dumps(coverage(args.catalog, args.runs), indent=2))
