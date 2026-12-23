#!/usr/bin/env python3
"""Reconcile Ghidra exports with curated roles without inferring equivalence."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path


def load(path):
    return json.loads(path.read_text())


def collect(functions, roles, roots=()):
    index = {f['entry']: f for f in functions}
    roles_at = defaultdict(list)
    ranges = sorted((int(span['start'], 16), int(span['end'], 16), f['entry'])
                    for f in functions for span in f['body_ranges'])

    def owner(address):
        if address in index:
            return address
        value = int(address, 16)
        return next((entry for start, end, entry in ranges if start <= value <= end), None)

    for role in roles:
        entry = owner(role['rally_entry'])
        if entry:
            roles_at[entry].append(role['role'])

    edges = {}
    rows = []
    for function in functions:
        entry = function['entry']
        targets = function['calls'] + function['external_jumps']
        edges[entry] = sorted({owner(target) for target in targets if owner(target)})
        rows.append(dict(entry=entry, roles=roles_at[entry],
                         status='role_requires_coverage_review' if roles_at[entry] else 'unmapped',
                         direct_dependencies=edges[entry],
                         targets_without_function=[target for target in targets if not owner(target)],
                         indirect_flows=function['indirect_flows']))

    def reachable(root):
        visited = set()
        pending = [root]
        while pending:
            entry = pending.pop()
            if entry in visited or entry not in edges:
                continue
            visited.add(entry)
            pending.extend(edges[entry])
        return sorted(visited)

    indirect = [dict(owner=f['entry'], **site) for f in functions for site in f['indirect_flows']]
    counts = dict(exported_functions=len(functions), roles=len(roles),
                  entries_with_roles=sum(bool(row['roles']) for row in rows),
                  entries_without_roles=sum(not row['roles'] for row in rows),
                  indirect_sites=len(indirect),
                  indirect_without_analysis_targets=sum(not site['analysis_targets'] for site in indirect),
                  roles_without_export=[r['role'] for r in roles if not owner(r['rally_entry'])])
    return dict(counts=counts, functions=rows, indirect_flows=indirect,
                dependencies={root: reachable(root) for root in roots})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--exports', type=Path, default=Path('build/verification/scope-reconciliation'))
    parser.add_argument('--manifest', type=Path, default=Path('docs/assessment/rally_routine_manifest.json'))
    parser.add_argument('--images', type=Path, default=Path('build/assessment/rally-re'))
    parser.add_argument('--output', type=Path, default=Path('docs/assessment/SCREAMER_RALLY_COVERAGE.md'))
    args = parser.parse_args()
    manifest = load(args.manifest)
    all_roles = manifest['routines']
    variants = {}
    baseline = load(args.exports / 'rally-functions.json')
    baseline_hashes = Counter(f['candidate_sha256'] for f in baseline)
    specifications = [('rally', 'rally_italian_software', args.images / 'rally-fixed.bin'),
                      ('rally-3dfx', 'rally_italian_3dfx', args.images / 'rally-3dfx-fixed.bin'),
                      ('STARTH', 'rally_italian_software_high', args.exports / 'STARTH.bin'),
                      ('START65L', 'rally_italian_65k_low', args.exports / 'START65L.bin'),
                      ('START65H', 'rally_italian_65k_high', args.exports / 'START65H.bin')]
    for name, reference, image in specifications:
        export = args.exports / (name + '-functions.json')
        roles = [r for r in all_roles if r.get('reference_build', 'rally_italian_software') == reference]
        roots = ('0x23c44', '0x23d34', '0x2fcd4', '0x12874') if name == 'rally' else ()
        digest = hashlib.sha256(image.read_bytes()).hexdigest()
        if digest != manifest['reference_builds'][reference]['flat_sha256']:
            raise ValueError(f'{image}: reference image hash mismatch')
        functions = load(export)
        variants[name] = collect(functions, roles, roots)
        variants[name]['export_sha256'] = hashlib.sha256(export.read_bytes()).hexdigest()
        variants[name]['image_sha256'] = digest
        hashes = Counter(f['candidate_sha256'] for f in functions)
        variants[name]['unique_structural_candidates_to_base'] = sum(
            baseline_hashes[h] == 1 and count == 1 for h, count in hashes.items())
    groups = Counter(r['group'] for r in all_roles)
    results = dict(overall_completion_percent=None, inventory_complete=False,
                   role_count=len(all_roles), roles_by_group=dict(groups), variants=variants,
                   reason='Indirect dispatch, unmapped functions and software variant coverage remain open.')
    callback = args.exports / 'menu-callback-references.json'
    callback_rows = load(callback)
    callback_writes = [r for r in callback_rows if r['reference_type'] == 'WRITE']
    results['menu_callback'] = dict(address='0x13490c', reference_sites=len(callback_rows),
                                    write_sites=len(callback_writes),
                                    writer_functions=len({r.get('owner') for r in callback_writes}),
                                    targets_complete=False)
    (args.exports / 'coverage.json').write_text(json.dumps(results, indent=2) + '\n')
    lines = ['# Rally scope reconciliation', '',
             'Overall audit remains open. A complete-function and behavior denominator is still being established.',
             'The historical 32/32 checklist and six passing representative scenes do not establish complete coverage.', '',
             '## Current inventory', '',
             '| Original image | Exported functions | Entries with a curated role | Unmapped entries | Indirect sites | Sites without analysis targets |',
             '| --- | --- | --- | --- | --- | --- |']
    for name, variant in variants.items():
        c = variant['counts']
        lines.append(f"| {name} | {c['exported_functions']} | {c['entries_with_roles']} | {c['entries_without_roles']} | {c['indirect_sites']} | {c['indirect_without_analysis_targets']} |")
    lines += ['', 'These are inventory counts. Unmapped entries include potential game code, shared services, runtime and platform code.',
              'Each needs an ownership and reachability decision before it contributes to implementation progress.',
              'An analysis target records Ghidra knowledge. Its presence alone cannot establish that every runtime target has been recovered.',
              'All five supplied low/high/65K/3Dfx profiles now have exports. The base software project includes manual page seeds; the new variant exports use automatic analysis from their CRT entry. Counts therefore also reflect analysis differences. All inventories require indirect-target and uncovered-region review; variant alignment remains open.', '',
              f'The curated manifest contains {len(all_roles)} roles. Counts per historical group follow.', '',
              '| Group | Curated roles | Remaining scope work |', '| --- | --- | --- |']
    work = {
        'G1': 'Reconcile race startup/frame dependencies, mode branches and original-to-host services.',
        'G2': 'Bind live AI/path/rank tests to all relevant policy and input branches.',
        'G3': 'Bind contact, retry, damage and wall tests to their original callers and side effects.',
        'G4': 'Complete camera dispatch, HUD, effects and audio mapping. Verify crest/wall/multiple-car/smoke ordering.',
        'G5': 'Resolve the page callback and all original transitions. Map host-only pages and original omissions explicitly.',
        'G6': 'Reconcile the recorded award, league, report and ghost owners; complete scoring, weather and mode branches.',
        'G7': 'Associate native persistence adapters and migration tests with their owning original state and transitions.',
        'G8': 'Align 256/65K/3Dfx entry points and renderer branches, then check host/frontend integration.'}
    for group, description in work.items():
        lines.append(f'| {group} | {groups[group]} | {description} |')
    lines += ['', '## Confirmed open behavior', '',
              '- Original camera dispatcher 0x12874 selects kinds 1 through 6. Kind 1 selects five further trackside handlers. Native player kinds 2/4/6/3 are integrated as F1/F2/F3/F4. Eight further helper pairs have original-to-original fixtures; kinds 2/4/5 additionally match native math. Trackside integration, rear-view composition, original input branches and replay-camera behavior remain open. See SCREAMER_RALLY_CAMERA_AUDIT.md for the bounded denominator.',
              '- Original menu 0x2fcd4 calls the page through the pointer at 0x13490c. Its callback target set must be reconciled with native page transitions.',
              f"  The decoded reference audit found {len(callback_writes)} writes in {results['menu_callback']['writer_functions']} owning functions. Their decompilation is retained in the private evidence; the apparent extraout_EBX assignment was resolved to zero in menu-callback-assignments.json. Indirect aliases and the full transition graph remain open.",
              '- The Italy grid shadow check covers player-body overlap. The earlier audit also requires a crest, wall, multiple cars and smoke. Those cases remain open within the requested scope.',
              '- HUD layout and original race/replay/report choreography have known native adaptations. Each needs a specific disposition and acceptance check.', '',
              'The original settings callback 0x37528 has now been seeded and exported. Its nine-row settings/high-scores behavior has a native owner in `rally_menu.h`; the inventory omission is not evidence that the whole page is absent from the port.',
              'The initial callback 0x31e44 loads the original attract sequence before the name page. Its original playback and timing need reconciliation with native startup.', '',
              '## Completion procedure', '',
              'For each original behavior, record the pinned executable, entry and callers, S2 correspondence, native owner, relevant branches, intercepted dependencies, differential evidence and integrated result.',
              'Review unknown indirect targets and uncovered code regions. Account for shared runtime and platform services explicitly.',
              'A group closes after its required branches and integration cases have evidence. Count a passing sampled case against its own criterion.',
              'Overall completion remains undetermined until the inventory and required behavior set have been reconciled.', '',
              'The current private per-function inventory, dependencies, indirect sites and export hashes are in `build/verification/scope-reconciliation/coverage.json`.',
              'The original passing camera and shadow measurements remain in `SR_GLIDE_REAUDIT.md`.']
    args.output.write_text('\n'.join(lines) + '\n')
    print(json.dumps({name: data['counts'] for name, data in variants.items()}, indent=2))


if __name__ == '__main__':
    main()
