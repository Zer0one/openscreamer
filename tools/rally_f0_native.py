#!/usr/bin/env python3
"""Index the compiled standalone source paths for F0, including private helpers.

Clang emits temporary unoptimized IR. Debug metadata supplies source locations
for definitions in included headers. Direct call edges are name-resolved in
their translation unit first. Indirect sites are kept as explicit obligations.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

ROOT = Path.cwd()
SYMBOL = r'[-A-Za-z$._0-9]+'
DEF = re.compile(r'^define .*?@('+SYMBOL+r')\(.* !dbg !(\d+).*\{')
DIRECT = re.compile(r'\b(?:call|invoke)\b.*?@('+SYMBOL+r')\(')
INDIRECT = re.compile(r'\b(?:call|invoke)\b.*?%'+SYMBOL+r'\(')


def rally_source(path):
    """A file written for Rally, also the two that now stand under common/."""
    path = str(path)
    return Path(path).name.startswith('sr_') or path.endswith(('common/sound_sb16.h','common/series/control_sampler.h'))


def make_commands(build):
    target = build/'CMakeFiles/openscreamer.dir'
    variables = dict(re.findall(r'^(\w+) = (.*)$', (target/'flags.make').read_text(), re.M))
    commands = []
    for line in (target/'build.make').read_text().splitlines():
        if not line.startswith('\t') or ' -c ' not in line or '$(C' not in line and '$(OBJC' not in line:
            continue
        cmd = shlex.split(re.sub(r'\$\((\w+)\)', lambda m: variables[m[1]], line))
        source = Path(cmd[cmd.index('-c')+1])
        if source.suffix not in ['.c','.m']:
            continue
        flags = []
        i = 1
        while i < len(cmd):
            if cmd[i] in ['-MT','-MF','-o','-c']:
                i += 2
            elif cmd[i] in ['-MD','-MMD'] or cmd[i].startswith('-O'):
                i += 1
            else:
                flags.append(cmd[i])
                i += 1
        commands.append((source, [cmd[0], *flags]))
    return commands


def index(source, cmd, dest):
    subprocess.run([*cmd, '-Wno-everything', '-O0', '-g', '-femit-all-decls',
                    '-S','-emit-llvm',str(source),'-o',str(dest)],check=True)
    text = dest.read_text()
    files = {int(i): Path(directory)/name for i, name, directory in re.findall(
        r'^!(\d+) = !DIFile\(filename: "([^"]+)", directory: "([^"]*)"', text, re.M)}
    subs = {int(i):(int(file),int(line)) for i,file,line in re.findall(
        r'^!(\d+) = distinct !DISubprogram\(.*?file: !(\d+), line: (\d+)', text, re.M)}
    # Constant callback tables (for example the live ground and wall service)
    # are part of the call contract even when LLVM never emits a direct call.
    pointers = re.compile(r'@('+SYMBOL+r')')
    tables = {}
    for line in text.splitlines():
        if line.startswith('@') and ' constant ' in line and 'ptr @' in line:
            table,*refs = pointers.findall(line)
            tables[table] = refs
    functions = {}
    current = None
    for line in text.splitlines():
        if line.startswith('define '):
            match = DEF.match(line)
            current = None
            if match:
                file, number = subs[int(match[2])]
                path = files[file].resolve()
                if path.is_relative_to(ROOT/'port/src'):
                    current = dict(source=str(path.relative_to(ROOT)), line=number,
                                   calls=set(), references=set(), indirect_sites=0)
                    functions[match[1]] = current
        elif line == '}':
            current = None
        elif current is not None:
            refs = set(pointers.findall(line))
            for ref in list(refs):
                refs.update(tables.get(ref,()))
            match = DIRECT.search(line)
            if match and not match[1].startswith('llvm.'):
                current['calls'].add(match[1])
                refs.discard(match[1])
            elif INDIRECT.search(line):
                current['indirect_sites'] += 1
            current['references'].update(refs)
    for f in functions.values():
        f['calls'] = sorted(f['calls'])
        f['references'] = sorted(f['references'])
    return functions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
    parser.add_argument('--output',type=Path,default=Path('build/verification/rally-f0/native-call-index-current.json'))
    args = parser.parse_args()
    units = {}
    with tempfile.TemporaryDirectory() as tmp:
        for source,cmd in make_commands(args.build):
            unit = str(source.relative_to(ROOT))
            units[unit] = index(source,cmd,Path(tmp)/'source.ll')
    symbols = defaultdict(list)
    records = {}
    for unit,funcs in units.items():
        for name,r in funcs.items():
            key = (unit,name)
            records[key] = r
            symbols[name].append(key)
    # The normal menu and race are roots. Keep test/diagnostic paths separately
    # visible when they are compiled into a function reached by either root.
    roots = [key for key in records if key[1] in ('rally_menu','rally_viewer')]
    assert len(roots)==2
    if not all(key in records for key in roots):
        raise ValueError('Missing normal entry point in compiled program')
    startup=next(key for key in records if key[1]=='rally_load_race_tables')
    assert startup[1] in records[('port/src/screamerrally/sr_engine.c','sr_part')]['calls']
    for row in records.values():
        row['references']=[target for target in row['references'] if target in symbols]
    def reach(start, include_pointers):
        seen, pending = set(), list(start)
        while pending:
            key = pending.pop()
            if key in seen:
                continue
            seen.add(key)
            row=records[key]
            for callee in row['calls']+(row['references'] if include_pointers else []):
                local=(key[0],callee)
                if local in records:
                    pending.append(local)
                elif len(symbols[callee])==1:
                    pending.append(symbols[callee][0])
        return seen
    seen=reach(roots,False)
    with_bindings=reach(roots+[startup],True)
    for key,r in records.items():
        r['direct_path_from_rally_entry'] = key in seen
        r['possible_path_including_bindings'] = key in with_bindings
    dedicated = {(r['source'],r['line'],name) for (unit,name),r in records.items()
                 if rally_source(r['source'])}
    summary = dict(translation_units=len(units), dedicated_definitions=len(dedicated),
                   direct_reachable_unit_functions=len(seen),
                   dedicated_direct_reachable=len({(records[k]['source'],records[k]['line'],k[1])
                       for k in seen if rally_source(records[k]['source'])}),
                   dedicated_including_bindings=len({(records[k]['source'],k[1]) for k in with_bindings
                       if rally_source(records[k]['source'])}),
                   scope='Compiled call graph. Conditions, external libraries, indirect calls and universal dispatch require separate review.')
    args.output.write_text(json.dumps(dict(summary=summary,units=units),indent=2)+'\n')
    print(json.dumps(summary))


if __name__ == '__main__':
    main()
