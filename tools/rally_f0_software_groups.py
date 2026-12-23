"""Plan the remaining original-owner review using consistent four-edition matches."""
from collections import Counter
from itertools import combinations
import json

from rally_f0_page_routes import directory, read


SOFTWARE = ('rally', 'STARTH', 'START65L', 'START65H')
COMPARISONS = ('rally-3dfx', 's2')
DOCUMENTED = 'documented role or disposition'


def rally_families(owners, pairs):
    editions = SOFTWARE + ('rally-3dfx',)
    neighbours = {(edition, addr): set() for edition in editions for addr in owners[edition]}
    for first, second in combinations(editions, 2):
        for addr, match in pairs[first, second].items():
            left, right = (first, addr), (second, match['target'])
            neighbours[left].add(right)
            neighbours[right].add(left)

    families = []
    sizes = Counter()
    documented = 0
    visited = set()
    for start in neighbours:
        if start in visited:
            continue
        members = set()
        pending = [start]
        while pending:
            node = pending.pop()
            if node not in members:
                members.add(node)
                pending.extend(neighbours[node] - members)
        # Reject ambiguous chains: each pair in a family must match directly.
        if (len({edition for edition, _ in members}) != len(members)
                or any(neighbours[node] != members - {node} for node in members)):
            raise ValueError(f'Inconsistent original-body matches: {sorted(members)}')
        visited.update(members)
        entries = dict(sorted(members))
        known = [edition for edition, addr in entries.items() if owners[edition][addr]['scope'] == DOCUMENTED]
        families.append(dict(entries=entries, documented_in=known))
        sizes[len(entries)] += 1
        documented += bool(known)
    assert sum(size * count for size, count in sizes.items()) == len(neighbours)
    return dict(original_entries=len(neighbours), families=len(families), by_size=dict(sorted(sizes.items())),
                role_documented_in_at_least_one_edition=documented, members=families)


def inventory():
    editions = SOFTWARE + COMPARISONS
    owners = {name: read(f'callback-closure/{name}-coverage')['owners'] for name in editions}
    pairs = {(a, b): read(f'callback-closure/{a}--{b}-bodies')['matches']
             for a, b in combinations(editions, 2)}
    assigned = {name: set() for name in SOFTWARE}
    groups = []
    for pc in owners[SOFTWARE[0]]:
        entries = {SOFTWARE[0]: pc}
        for name in SOFTWARE[1:]:
            match = pairs[SOFTWARE[0], name].get(pc)
            if match:
                entries[name] = match['target']
        if len(entries) != len(SOFTWARE):
            continue
        links = [pairs[a, b].get(entries[a], {}) for a, b in combinations(SOFTWARE, 2)]
        if any(link.get('target') != entries[b] for link, (_, b)
               in zip(links, combinations(SOFTWARE, 2), strict=True)):
            continue
        known = []
        callers = {}
        for name, addr in entries.items():
            assert addr not in assigned[name]
            assigned[name].add(addr)
            owner = owners[name][addr]
            if owner['scope'] == DOCUMENTED:
                known.append(name)
            callers[name] = owner['named_callers']
        extra = {}
        for name in COMPARISONS:
            targets = [pairs[a, name].get(entries[a], {}).get('target') for a in SOFTWARE]
            if targets[0] and len(set(targets)) == 1:
                extra[name] = targets[0]
        groups.append(dict(entries=entries, documented_in=known, named_callers=callers,
                           min_named_callers=min(map(len, callers.values())),
                           external_targets_paired=all(link['independently_paired_callees'] ==
                                                       link['external_control_operands'] for link in links),
                           data_prefixes_match=all(link['different_first_four_bytes'] == 0 for link in links),
                           other_unique_matches=extra))
    groups.sort(key=lambda g: (len(g['documented_in']), -g['min_named_callers'],
                               int(g['entries'][SOFTWARE[0]], 16)))
    residual = {n: sorted(set(owners[n]) - assigned[n], key=lambda s: int(s, 16)) for n in SOFTWARE}
    documented_counts = Counter(len(g['documented_in']) for g in groups)
    outstanding = sum(4 - len(g['documented_in']) for g in groups)
    residual_outstanding = {n: sum(owners[n][addr]['scope'] != DOCUMENTED for addr in residual[n])
                            for n in SOFTWARE}
    assert outstanding + sum(residual_outstanding.values()) == sum(
        owner['scope'] != DOCUMENTED for n in SOFTWARE for owner in owners[n].values())
    summary = dict(consistent_four_way=len(groups), documented_editions=dict(sorted(documented_counts.items())),
                   outstanding_in_groups=outstanding, outstanding_outside_groups=residual_outstanding,
                   separate_entries={n: len(rows) for n, rows in residual.items()})
    return dict(summary=summary, groups=groups, outside_groups=residual, rally_families=rally_families(owners, pairs))


if __name__ == '__main__':
    report = inventory()
    (directory / 'software-review-groups.json').write_text(json.dumps(report, indent=2) + '\n')
    print(report['summary'])
    for row in report['groups'][:10]:
        print(row['entries']['rally'], row['min_named_callers'], row['other_unique_matches'])
