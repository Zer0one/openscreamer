#!/usr/bin/env python3
"""The reference set: does this build still behave as the kept one?

  tools/identity_set.py record  --binary B      keep B and everything it does as the reference
  tools/identity_set.py check   --binary B      run B through the same scenarios, say what differs
  tools/identity_set.py check   --binary B --short     the short version, for each small move
  tools/identity_set.py check   --binary B --switch OS_X=1     ... with a switch more in every run,
                                                where a check of the program must change nothing
  tools/identity_set.py list                    the scenarios

One scenario is one run of the unchanged program under tools/identity/recorder.c: its own clock,
keys from a script, every picture and every quarter of a second of sound as a hash, the files it
left, what it printed. A run is therefore the same on every try and does not wait for real time.
On a difference both builds run again up to it, and the two pictures are kept side by side.

A check works in build/scratch/identity, which it makes and empties itself (tools/identity/scratch.py):
only the scenarios that differ stay, up to --limit, and results.txt; --keep keeps them all. The
next check clears what the last one left. A reference is never replaced: record refuses one that is
there, move it away or name another.

Everything recorded comes from the player's own copy of the games and stays in build/ (ignored).
macOS only.
"""
import argparse
import concurrent.futures
import hashlib
import itertools
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
from identity.scenarios import scenarios          # noqa: E402
from identity.scratch import Scratch               # noqa: E402

KEYS = dict(U='Up', D='Down', L='Left', R='Right', E='Return', X='Escape')


def script_lines(text):
    """U D L R E X press a key; . waits half a second, comma two; {Name} presses, {Name:4} holds for
    4 s, {+Name} {-Name} hold and let go, {wait 10}, {keep}, {pad 1}, {button 0 0 1}, {axis 0 0 9000},
    {click 480 300}."""
    at, lines = 0, []

    def press(name, held=80, gap=320):
        nonlocal at
        lines.append((at, f'down {name}'))
        lines.append((at + held, f'up {name}'))
        at += held + gap
    for part in re.findall(r'\{[^}]*\}|\S', text):
        if part in KEYS:
            press(KEYS[part])
        elif part in '.,':
            at += 500 if part == '.' else 2000
        elif part.startswith('{'):
            word = part[1:-1]
            if word.startswith('wait '):
                at += round(float(word[5:]) * 1000)
            elif word.startswith(('pad ', 'button ', 'axis ', 'click ')) or word == 'keep':
                lines.append((at, word))
            elif word[0] in '+-' and len(word) > 1:
                lines.append((at, ('down ' if word[0] == '+' else 'up ') + word[1:]))
            else:
                name, _, held = word.partition(':')
                press(name, round(float(held) * 1000) if held else 80, 0 if held else 320)
        else:
            raise ValueError(f'not a script: {part!r}')
    return ''.join(f'{t} {what}\n' for t, what in sorted(lines, key=lambda x: x[0])), at


def recorder(work):
    """The library, built again when its source is newer."""
    source, lib = ROOT / 'tools/identity/recorder.c', work / 'recorder.dylib'
    if not lib.exists() or lib.stat().st_mtime < source.stat().st_mtime:
        work.mkdir(parents=True, exist_ok=True)
        flags = subprocess.run(['pkg-config', '--cflags', '--libs', 'sdl2'], capture_output=True, text=True, check=True).stdout.split()
        subprocess.run(['clang', '-Wall', '-Wextra', '-O2', '-dynamiclib', str(source), *flags, '-lz', '-o', str(lib)], check=True)
    return lib


def tidy(text, folder, data):
    """What is printed, without what may change from one run or build to the next."""
    text = text.replace(str(folder), '<run>').replace(str(data), '<data>')
    # (which release the files are, the copy of files kept before releases were told apart, and
    # the image a game is read from are said at the start: files_of lists what is kept as the
    # reference knows it, and a game read from its disc must do what the folder's does; so is
    # which of its two musics Screamer plays)
    drop = re.compile(r'^OpenScreamer \d|/T/|0x[0-9a-f]{9,}|^Release: |before releases were told apart|^Read from the disc\'s image|^Read from the archive|^Disc: |^Screamer\'s music: ')
    return [x for x in text.splitlines() if not drop.search(x)]


SWITCHES = {}       # --switch: the environment's switches more, in every run of a check


def play(case, binary, lib, data, folder, fixtures, pick=None):
    """One run into folder; returns the seconds it took."""
    if folder.exists():
        shutil.rmtree(folder)
    home, out = folder / 'home', folder / 'out'
    home.mkdir(parents=True)
    out.mkdir()
    kept = case.get('files') or case.get('home') and fixtures / case['home']
    if kept:
        shutil.copytree(kept, home, dirs_exist_ok=True)
    for name, at, put in case.get('patch', []):
        with (home / name).open('r+b') as f:
            f.seek(at)
            f.write(put)
    lines, length = script_lines(case['script'])
    (folder / 'script.txt').write_text(lines)
    end = case.get('end') or length / 1000 + 1
    media = data / {1: 'screamer', 2: 'screamer2', 3: 'screamerrally'}[case['game']] if case['game'] else None
    env = {k: v for k, v in os.environ.items() if not k.startswith(('OS_', 'IDENT_', 'SDL_', 'OPENSCREAMER'))}
    env['OS_NOPADS'] = '0'      # (the pads are the recorder's own: it stands in for SDL's)
    env.update(IDENT_OUT=str(out), IDENT_SCRIPT=str(folder / 'script.txt'), IDENT_END=str(round(end * 1000)),
               IDENT_STEP=str(case.get('step', 33333)), IDENT_EVERY=str(case.get('every', 90)),
               DYLD_INSERT_LIBRARIES=str(lib), OS_ONETHREAD='1',
               OS_MUSICFROM='fm',       # (Screamer's sound card, the one music it had when the reference was made)
               OS_FILE_PICK='')         # (OPEN DISC IMAGE: no window of the system's, as if the player closed it)
    for name, value in case.get('env', {}).items():
        if value is None:
            env.pop(name, None)
        else:
            env[name] = str(value).replace('<out>', str(out))
    env.update(SWITCHES)
    if pick:
        env.update(IDENT_PICK=','.join(map(str, pick)), IDENT_EVERY='0')
    command = [str(binary), '-home', str(home)]
    command += ['-data', str(media), '-game', str(case['game'])] if media else []
    began = time.monotonic()
    # the program looks beside itself and in the current folder for the games: scenarios without
    # -data are run from a folder that has all three
    where = folder if media else data
    with (folder / 'log').open('w') as log:
        try:
            code = subprocess.run(command + case.get('args', []), env=env, cwd=where, stdout=log, stderr=subprocess.STDOUT, timeout=600).returncode
        except subprocess.TimeoutExpired:
            code = 'no end after 600 s'
    took = time.monotonic() - began
    (folder / 'exit').write_text(f'{code}\n')
    (folder / 'log.txt').write_text('\n'.join(tidy((folder / 'log').read_text(errors='replace'), folder, data)) + '\n')
    (folder / 'log').unlink()
    return took


def files_of(folder):
    """What a run left, by name.  A game keeps its files in a folder of the home directory named
    after its release (s2-italy: port.c, release_take); they are listed here as if they lay in the
    home directory itself, where they lay when the reference was made, and in the place of the
    file of that name a scenario was given to start from (the program copies those, once, and
    leaves them as they are).  openscreamer.releases, which notes that copy, is not listed."""
    found = {}
    for top in ('home', 'out'):
        own = {}
        for p in sorted((folder / top).rglob('*')):
            if p.is_file() and not p.is_symlink() and not (top == 'out' and re.fullmatch(r'f\d+\.png|frames\.txt|sound\.txt|sound\.s16', p.name)):
                name = str(p.relative_to(folder / top))
                if top == 'home' and name == 'openscreamer.releases':
                    continue
                release = top == 'home' and re.match(r'(s1|s2|sr)-[a-z0-9-]+/', name)
                (own if release else found)[f'{top}/{name[release.end():] if release else name}'] = hashlib.sha256(p.read_bytes()).hexdigest()
        found.update(own)
    for p in sorted(folder.glob('*.ppm')):
        found[p.name] = hashlib.sha256(p.read_bytes()).hexdigest()
    return found


def rows(path):
    return [x.split() for x in path.read_text().splitlines()]


def differences(old, new):
    """What differs between two runs of one scenario, in plain words; and the first picture that does."""
    said, first = [], None
    if (old / 'exit').read_text() != (new / 'exit').read_text():
        said.append(f"exit {(old / 'exit').read_text().strip()} -> {(new / 'exit').read_text().strip()}")
    a, b = rows(old / 'out/frames.txt'), rows(new / 'out/frames.txt')
    ap, bp = a[:-1], b[:-1]
    wrong = [i for i, (x, y) in enumerate(zip(ap, bp)) if x[2:] != y[2:]]
    late = [i for i, (x, y) in enumerate(zip(ap, bp)) if x[1] != y[1]]
    if wrong:
        first = wrong[0]
        same_set = [x[3] for x in ap] != [x[3] for x in bp] and dedup(ap) == dedup(bp)
        said.append(f'{len(wrong)} of {len(ap)} pictures, the first is {first} at {int(ap[first][1]) / 1000:.2f} s'
                    + (' (the same pictures in the same order, at other times)' if same_set else ''))
    if len(ap) != len(bp):
        said.append(f'{len(ap)} -> {len(bp)} pictures')
        if first is None:
            first = min(len(ap), len(bp)) - 1
    if late and not wrong:
        said.append(f'{len(late)} pictures shown at another time, the first is {late[0]}')
    a, b = rows(old / 'out/sound.txt'), rows(new / 'out/sound.txt')
    wrong = [i for i, (x, y) in enumerate(zip(a, b)) if x[2] != y[2]]
    if wrong or len(a) != len(b):
        said.append(f'sound: {len(wrong)} of {len(a)} quarters of a second' + (f', the first at {wrong[0] * 11 * 1024 / 44100:.2f} s of sound' if wrong else '')
                    + (f', length {len(a)} -> {len(b)}' if len(a) != len(b) else ''))
    a, b = files_of(old), files_of(new)
    for name in sorted(a.keys() | b.keys()):
        if a.get(name) != b.get(name):
            said.append(f"{name}: {'missing' if name not in b else 'new' if name not in a else 'other content'}")
    a, b = (old / 'log.txt').read_text().splitlines(), (new / 'log.txt').read_text().splitlines()
    if a != b:
        at = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
        said.append(f'printed text, line {at + 1}: {(a[at:at + 1] or ["(end)"])[0][:90]!r} -> {(b[at:at + 1] or ["(end)"])[0][:90]!r}')
    return said, first


def dedup(frames):
    out = []
    for x in frames:
        if not out or out[-1] != x[3]:
            out.append(x[3])
    return out


def tested(args, cases, run):
    """Every scenario through run(case), several at once, slowest first."""
    jobs = args.jobs or max(1, (os.cpu_count() or 4) - 3)
    order = sorted(cases, key=lambda c: -args.times.get(c['name'], 5))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        futures = {pool.submit(run, c): c for c in order}
        try:
            for f in concurrent.futures.as_completed(futures):
                yield futures[f], f.result()
        except BaseException:                      # (Ctrl-C too: do not begin those that wait)
            pool.shutdown(wait=True, cancel_futures=True)
            raise


def chosen(args):
    cases = scenarios(ROOT)
    if getattr(args, 'short', False):
        cases = [c for c in cases if c.get('short')]
    if args.only:
        cases = [c for c in cases if re.search(args.only, c['name'])]
    return cases


def record(args):
    ref = args.reference
    binary = args.binary.resolve()
    if not args.only and (ref / 'runs').exists():
        sys.exit(f'{ref} is a reference already: move it away, or name another folder with --reference')
    ref.mkdir(parents=True, exist_ok=True)
    kept = ref / 'openscreamer'
    if not args.only or not kept.exists():
        shutil.copy2(binary, kept)
    elif hashlib.sha256(binary.read_bytes()).digest() != hashlib.sha256(kept.read_bytes()).digest():
        sys.exit('--only adds to the reference: it needs the build the reference was made with')
    lib = recorder(ref.parent)
    began, bad = time.monotonic(), 0
    cases = chosen(args)
    fixtures = ref / 'fixtures'

    def one(case):
        took = play(case, kept, lib, args.data, ref / 'runs' / case['name'], fixtures)
        if case.get('gives'):
            to = fixtures / case['gives']
            if to.exists():
                shutil.rmtree(to)
            shutil.copytree(ref / 'runs' / case['name'] / 'home', to)
        return took
    # those that start from what another left come after it
    first, then = [c for c in cases if not c.get('home')], [c for c in cases if c.get('home')]
    for case, took in itertools.chain(tested(args, first, one), tested(args, then, one)):
        args.times[case['name']] = round(took, 1)
        folder = ref / 'runs' / case['name']
        code = (folder / 'exit').read_text().strip()
        bad += code != str(case.get('exit', 0))
        print(f"{'ok  ' if code == str(case.get('exit', 0)) else 'EXIT ' + code} {case['name']:34} {took:6.1f} s  {len(rows(folder / 'out/frames.txt')) - 1} pictures", flush=True)
    (ref / 'times.json').write_text(json.dumps(args.times, indent=1, sort_keys=True) + '\n')
    print(f'{len(cases)} scenarios recorded in {time.monotonic() - began:.0f} s; reference in {ref}')
    return 1 if bad else 0


def check(args):
    ref, binary = args.reference, args.binary.resolve()
    if not (ref / 'runs').is_dir():
        sys.exit(f'no reference in {ref}: run "record" with the build to compare with')
    lib = recorder(ref.parent)
    work = Scratch(args.output, args.limit * 1000000, (ref, args.data, ROOT / 'port', ROOT / 'tools'))
    try:
        return compare(args, work, ref, binary, lib)
    finally:
        work.close()


def compare(args, work, ref, binary, lib):
    results = work.entry('results.txt').open('w')
    work.done.add('results.txt')

    def say(text):
        print(text, flush=True)
        results.write(text + '\n')
        results.flush()
    began, differ = time.monotonic(), []
    cases = chosen(args)
    absent = [c['name'] for c in cases if not (ref / 'runs' / c['name'] / 'exit').exists()]
    cases = [c for c in cases if c['name'] not in absent]

    def one(case):
        old, new = ref / 'runs' / case['name'], work.entry(case['name'])
        play(case, binary, lib, args.data, new, ref / 'fixtures')
        said, first = differences(old, new)
        if said and first is not None and not args.quick:
            pair = work.entry('pictures')
            work.done.add('pictures')
            pair.mkdir(exist_ok=True)
            for which, b in (('kept', ref / 'openscreamer'), ('new', binary)):
                again = work.entry(f"again-{case['name']}-{which}")
                play(case, b, lib, args.data, again, ref / 'fixtures', pick=[first])
                for p in (again / 'out').glob('f*.png'):
                    p.rename(pair / f"{case['name']}-{first}-{which}.png")
                work.drop(again.name)
        if said or args.keep:
            work.keep(case['name'])
        else:
            work.drop(case['name'])
        return said
    for case, said in tested(args, cases, one):
        if said:
            differ.append(case['name'])
            say(f"DIFFERS {case['name']}\n    " + '\n    '.join(said))
        elif args.verbose:
            say(f"same    {case['name']}")
    for name in absent:
        say(f'NOT IN THE REFERENCE {name}')
    if work.short:
        say(f'over --limit {args.limit} MB: {work.short} scenarios without their pictures')
    say(f"{len(cases) - len(differ)} of {len(cases)} scenarios the same, {len(differ)} differ, {time.monotonic() - began:.0f} s"
          + (f'; details in {work.path}' if differ else ''))
    return 1 if differ or absent else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('what', choices=['record', 'check', 'list'])
    p.add_argument('--binary', type=Path, default=ROOT / 'port/build/openscreamer')
    p.add_argument('--data', type=Path, default=Path(os.environ.get('OPENSCREAMER_GAMES', ROOT / 'build/games')),
                   help='the folder with screamer, screamer2 and screamerrally (default: $OPENSCREAMER_GAMES, build/games)')
    p.add_argument('--reference', type=Path, default=ROOT / 'build/identity/reference')
    p.add_argument('--output', type=Path, default=ROOT / 'build/scratch/identity', help='the folder a check works in and empties (default: build/scratch/identity)')
    p.add_argument('--keep', action='store_true', help='keep every scenario\'s files, not only of those that differ')
    p.add_argument('--limit', type=int, default=500, metavar='MB', help='of what is kept; over it the pictures of a scenario go (default: 500)')
    p.add_argument('--short', action='store_true', help='the short version')
    p.add_argument('--only', help='only the scenarios whose name has this pattern')
    p.add_argument('--switch', action='append', default=[], metavar='NAME=VALUE',
                   help='check: a switch of the program more, in every run (may be given more than once)')
    p.add_argument('--jobs', type=int, help='runs at the same time (default: processors less three)')
    p.add_argument('--quick', action='store_true', help='do not run again for the pictures')
    p.add_argument('--verbose', action='store_true')
    args = p.parse_args()
    if args.switch and args.what != 'check':
        p.error('--switch is for a check: a reference is recorded without switches of its own')
    for one in args.switch:
        name, _, value = one.partition('=')
        SWITCHES[name] = value
    for name in ('data', 'reference'):
        setattr(args, name, getattr(args, name).resolve())
    args.output = args.output.absolute()           # (not resolved: a link is refused, not followed)
    times = args.reference / 'times.json'
    args.times = json.loads(times.read_text()) if times.exists() else {}
    if args.what == 'list':
        for c in chosen(args):
            print(f"{c['name']:34} {'short' if c.get('short') else '     '} {c['about']}")
        return 0
    if not args.binary.is_file():
        sys.exit(f'no program at {args.binary}')
    if not (args.data / 'screamer').exists():         # (a folder, or an image of the disc)
        sys.exit(f'no games in {args.data}: name the folder with --data')
    return record(args) if args.what == 'record' else check(args)


if __name__ == '__main__':
    sys.exit(main())
