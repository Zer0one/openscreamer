#!/usr/bin/env python3
"""
state_check.py - is a kept state the whole game?  (docs/ENGINE_ARCHITECTURE.md 3.9)

  tools/state_check.py --core build/core/openscreamer_libretro.dylib [--only NAME] [--short] [--keep]
  tools/state_check.py list

For each case (tools/state/cases.py) the Libretro core is run in the checks' own frontend
(tools/state/front.c), on its fixed clock, keys from a script:

  the run        from the start to the last picture; states kept at the case's pictures N; some
                 pictures after each N everything the program can write goes to a file (OS_IMAGE;
                 for a few N at a time, by the run once more: --room)
  each N         another process begins the game somewhere else, with no key pressed, loads the
                 state of N after picture N and goes on to the last picture.  From N on its
                 pictures and its sound are the run's; the files it leaves are the run's (it
                 goes on from the save folder as the run had it at N: the game's own files are
                 no part of a state, as a console's card is not); and its
                 memory some pictures after N differs from the run's in nothing but what
                 tools/state/not_state.txt lists.  A variable that is state and is in no module's list is printed BY NAME.
                 When the state is loaded, what that file calls "drawn" is filled with a pattern.
  back           the run again, going back to N some pictures after it (rewind's case): the
                 pictures and sound from N on come twice the same
  ahead          the run again with two more calls made after every picture and the state loaded
                 again (a frontend that runs ahead): the run's pictures and sound
  every          the run again with a state kept after every picture: the same; its time is told

Everything is made in build/scratch/state (emptied first, removed at the end unless --keep).
The games are the player's own copies: --data, or the folders the reference set uses.  macOS.
"""
import argparse
import concurrent.futures
import hashlib
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'tools' / 'state'))
import state_image as S          # noqa: E402
import cases as C                # noqa: E402

SLUG = {1: 'screamer', 2: 'screamer2', 3: 'screamerrally'}


def not_state():
    """{name: kind} of tools/state/not_state.txt"""
    names = {}
    for line in (ROOT / 'tools/state/not_state.txt').read_text().splitlines():
        line = line.split('#')[0].strip()
        if line:
            kind, name = line.split(None, 1)
            assert kind in ('drawn', 'cache', 'host'), line
            names[name.strip()] = kind
    return names


def fill_file(path, core, names):
    """the places of the names, for OS_STATE_FILL"""
    syms = S.symbols(str(core))
    out = []
    for sect, table in syms.items():
        for i, (off, name) in enumerate(table):
            end = table[i + 1][0] if i + 1 < len(table) else off
            if names.get(name) == 'drawn' and end > off:
                out.append('S %s %d %d' % (sect, off, end - off))
            if names.get('-> ' + name) == 'drawn':
                out.append('P %s %d' % (sect, off))
    path.write_text('\n'.join(out) + '\n')


def game_folder(work, data, game):
    """the game's folder in a zip, nothing packed; a game that is a file -- an image of its disc, a
    zip -- is loaded as it is"""
    if (data / SLUG[game]).is_file():
        return (data / SLUG[game]).resolve()
    packed = work / 'games' / (SLUG[game] + '.zip')
    if not packed.exists():
        packed.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(packed, 'w') as z:
            for at, _, files in os.walk(data / SLUG[game], followlinks=True):
                for name in files:
                    z.write(os.path.realpath(Path(at) / name), Path(at, name).relative_to(data / SLUG[game]))
    return packed


def run(front, core, work, name, case, content, frames, extra, env_more=None):
    out = work / name
    shutil.rmtree(out, ignore_errors=True)
    (out / 'save').mkdir(parents=True)
    (out / 'system').mkdir()
    if case.get('system'):                  # a file of the player's own that the core reads there
        (out / 'system/openscreamer').mkdir()
        shutil.copy(ROOT / case['system'], out / 'system/openscreamer')
    if case.get('home'):                    # the game's own files as an earlier game left them
        shutil.copytree(ROOT / case['home'], out / 'save' / 'openscreamer' / SLUG[case['game']])
    env = {k: v for k, v in os.environ.items() if not k.startswith(('OS_', 'OPENSCREAMER'))}
    env['OS_SEED'] = '1'
    env.update(case.get('env', {}))
    env.update(env_more or {})
    env = {k: v for k, v in env.items() if v is not None}
    command = [str(front), str(core), '--system', str(out / 'system'), '--save', str(out / 'save'), '--content', str(content),
               '--frames', str(frames), '--sums', str(out / 'sums.txt')]
    if case.get('keys'):
        command += ['--keys', case['keys']]
    if case.get('pad'):
        command += ['--pad', case['pad']]
    if case.get('opt'):
        command += ['--opt', case['opt']]
    with (out / 'log.txt').open('w') as log:
        code = subprocess.run(command + extra, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=1800).returncode
    return out, code


def sums(out):
    """[[lines of a pass]]: a pass ends where the run went back"""
    passes = [{}]
    for line in (out / 'sums.txt').read_text().splitlines():
        if line.startswith('# back'):
            passes.append({})
        elif not line.startswith('#'):
            n, rest = line.split(' ', 1)
            passes[-1][int(n)] = rest
    return passes


def files_of(folder):
    out = {}
    for p in sorted(folder.rglob('*')):
        if p.is_file():
            out[str(p.relative_to(folder))] = hashlib.md5(p.read_bytes()).hexdigest()
    return out


def first_difference(a, b, lo, hi):
    for n in range(lo, hi + 1):
        if a.get(n) != b.get(n):
            return n
    return None


def image_names(core, a, b, allowed):
    """the variables two images differ in that are not allowed to"""
    syms = S.symbols(str(core))
    A, B = S.load(a), S.load(b)
    pa, pb = S.Places(A), S.Places(B)
    bad = []
    if A.part != B.part:
        pass                                    # (the two runs came to this part by different ways)
    # the blocks: each with the one of the same owner and length in the other image, in order
    # (the two processes need not have asked for them in the same order), and an address into a
    # block is the same place when it is into the other image's block of that name
    # (an owner is a name to pair the two images' blocks by, and a variable's stale word can be
    # the address a block came to lie at in one process alone -- seen once, a file of Rally's
    # world that no variable points at the start of, named after the samples' table in the image
    # after the state: where the two images do not agree on whose the blocks of one length are,
    # those blocks are paired by their length alone)
    def named(image, places):
        owners = S.owners(image, places, syms)
        return {i: owners.get(i, '?').split('+')[0] for i, r in enumerate(image) if r['kind'] == 1}
    def census(image, names):
        d = {}
        for i, name in names.items():
            if ('-> ' + name) not in allowed:
                d[(image[i]['len'], name)] = d.get((image[i]['len'], name), 0) + 1
        return d
    na, nb = named(A, pa), named(B, pb)
    ca, cb = census(A, na), census(B, nb)
    loose = {key[0] for key in set(ca) | set(cb) if ca.get(key) != cb.get(key)}
    def by_owner(image, places, names):
        d, kept = {}, {}
        for i, r in enumerate(image):
            if r['kind'] == 1:
                name = names[i]
                if r['len'] in loose and ('-> ' + name) not in allowed:
                    name = '?'
                key = (name, r['len'])
                d.setdefault(key, []).append(r)
                places.alias[i] = key + (len(d[key]),)
            elif r['kind'] == 2:                # (kept memory: by its size)
                kept[r['len']] = kept.get(r['len'], 0) + 1
                places.alias[i] = ('kept', r['len'], kept[r['len']])
        return d
    ba, bb = by_owner(A, pa, na), by_owner(B, pb, nb)
    for ra, rb in zip(A, B):
        if ra['kind'] != 0:
            continue
        table = syms.get(ra['name'], [])
        plain, address = S.compare(ra['bytes'], rb['bytes'], pa, pb)
        seen, first = {}, {}
        for o in sorted(plain + address):
            name, into = S.name_at(table, o)
            seen[name] = seen.get(name, 0) + 1
            first.setdefault(name, into)
        bad += ['%s (%d bytes, from +%d)' % (n, c, first[n]) for n, c in sorted(seen.items()) if n not in allowed]
    for key in sorted(set(ba) | set(bb)):
        owner, length = key
        if ('-> ' + owner) in allowed:
            continue
        la, lb = ba.get(key, []), bb.get(key, [])
        if len(la) != len(lb):
            bad.append('blocks of %s, %d bytes: %d in the run, %d after the state' % (owner, length, len(la), len(lb)))
        for ra, rb in zip(la, lb):
            plain, address = S.compare(ra['bytes'], rb['bytes'], pa, pb)
            if plain or address:
                at = sorted(plain + address)
                bad.append('block of %s, %d bytes: %d differ, from +%d' % (owner, length, len(at), at[0]))
    return bad


def wrong_states(work, case):
    """files that must be refused, made from the case's first state: cut short, a byte another,
    another version of the format, another game, another edition, another content"""
    first = work / ('state-%d' % case['at'][0])
    if not first.exists():
        return []
    good = first.read_bytes()
    out = []
    def make(name, data):
        f = work / ('wrong-' + name)
        f.write_bytes(data)
        out.append(str(f))
    def changed(at, by=0x10):
        b = bytearray(good)
        b[at] ^= by
        return bytes(b)
    make('cut', good[:len(good) // 2])
    make('empty', b'')
    make('byte-in-the-middle', changed(len(good) // 2))
    make('last-byte', changed(len(good) - 1))
    for at, name in ((8, 'version'), (12, 'game'), (16, 'edition'), (24, 'content')):      # (the head: engine/state.c)
        make(name, changed(at, 1))
    make('not-a-state', bytes(len(good)))
    return out


def check_case(case, args, front, core, fill, allowed, top):
    """one case: (what is wrong with it, what it measured)"""
    work = top / case['name']
    work.mkdir()
    content = game_folder(top, Path(args.data), case['game'])
    last = case['frames']
    said, told = [], []
    states = ','.join('%d:%s' % (n, work / ('state-%d' % n)) for n in case['at'])
    gap = case.get('gap', 150)
    seen_at = {n: min(n + gap, last) for n in case['at']}
    # the run's images of the memory are large (a hundred megabytes each in Rally): they are made
    # for a few states at a time, by the run once more, so that a case's files stay under --room
    def images(some):
        return {'OS_IMAGE': ','.join('%d:%s' % (seen_at[n], work / ('image-run-%d' % n)) for n in some)}
    def fit(used, each):                    # how many images go beside what is there, and the loading process's own
        return max(1, int((args.room * 1000000 - used) // each) - 1)
    todo = list(case['at'])
    each = 110000000                        # an image's size: taken as the largest game's until one is there
    group = todo[:fit(len(todo) * 13000000, each)]
    a, code = run(front, core, work, 'run', case, content, last, ['--save-at', states], images(group))
    if code:
        said.append('the run ended with %s' % code)
    A = sums(a)[0]
    log = (a / 'log.txt').read_text(errors='replace')
    if log.count('state kept') != len(case['at']):
        said.append('states kept: %d of %d' % (log.count('state kept'), len(case['at'])))
    home = files_of(a / 'save')
    for n in case['at']:
        if n not in group:
            used = sum(f.stat().st_size for f in work.iterdir() if f.is_file())
            group = todo[todo.index(n):][:fit(used, each)]
            again, code = run(front, core, work, 'run-images', case, content, max(seen_at[m] for m in group), [], images(group))
            if code:
                said.append('the run for the images ended with %s' % code)
        if (work / ('image-run-%d' % n)).exists():
            each = max(each, (work / ('image-run-%d' % n)).stat().st_size)
        if not (work / ('state-%d' % n)).exists():
            continue
        other = dict(case)
        other['env'] = dict(case.get('env', {}))
        other['env'].update(case.get('other', {}))
        b, code = run(front, core, work, 'load', other, content, last, ['--load-at', '%d:%s' % (n, work / ('state-%d' % n))],
                      {'OS_IMAGE': '%d:%s' % (seen_at[n], work / 'image-load'), 'OS_STATE_FILL': str(fill)})
        image_run = work / ('image-run-%d' % n)
        blog = (b / 'log.txt').read_text(errors='replace')
        if 'state loaded' not in blog:
            said.append('N=%d: the state was not loaded' % n)
            continue
        d = first_difference(A, sums(b)[0], n + 1, last)
        if d:
            said.append('N=%d: picture or sound differs from %d on' % (n, d))
        left = files_of(b / 'save')             # (it went on from the run's files as they were at N)
        other = sorted(f for f in set(left) | set(home) if home.get(f) != left.get(f))
        if other:
            said.append('N=%d: files left otherwise: %s' % (n, ', '.join(other)))
        bad = []
        if image_run.exists() and (work / 'image-load').exists():
            bad = image_names(core, image_run, work / 'image-load', allowed)
            if bad:
                said.append('N=%d: not in the state: %s' % (n, ', '.join(bad[:40]) + (' ...' if len(bad) > 40 else '')))
                # (the two images of a moment that differs stay in the case's folder, to be looked at)
                shutil.copyfile(work / 'image-load', work / ('image-load-%d' % n))
        else:
            said.append('N=%d: no image of the memory' % n)
        for f in (image_run, work / 'image-load'):
            if f.exists() and not args.keep and not bad:
                f.unlink()
    # a core that has made no picture yet is given a state: RetroArch's run-ahead on a second instance
    first = [n for n in case['at'] if (work / ('state-%d' % n)).exists()][:1 if args.short else 2]
    for n in first:
        c, code = run(front, core, work, 'first', case, content, last, ['--load-first', '%d:%s' % (n, work / ('state-%d' % n))])
        d = first_difference(A, sums(c)[0], n + 1, last)
        if 'state loaded' not in (c / 'log.txt').read_text(errors='replace'):
            said.append('N=%d: refused by a core that made no picture yet' % n)
        elif d:
            said.append('N=%d, given before the first picture: picture or sound differs from %d on' % (n, d))
    if not said:
        # no part reads a picture it did not say it keeps: the run with every other picture
        # spoilt once shown (common/picture.c) is the same run
        c, code = run(front, core, work, 'forget', case, content, last, [], {'OS_PICTURE_FORGET': '1'})
        d = first_difference(A, sums(c)[0], 1, last)
        if d:
            said.append('forget: a picture that is not said to stand is read back: picture or sound differs from %d on' % d)
    if not args.short and not said:
        back = case.get('back', 125)
        far = [0] + [n for n in case['at'] if n + back < last]      # (0: the state from before the first picture)
        c, code = run(front, core, work, 'back', case, content, last, ['--rewind', ','.join('%d:%d' % (n, back) for n in far)])
        passes = sums(c)
        if len(passes) != len(far) + 1:
            said.append('back: %d times of %d' % (len(passes) - 1, len(far)))
        for n, again in zip(far, passes[1:]):       # (each pass goes on from N + 1 to where the next one went back)
            d = first_difference(A, again, n + 1, max(again))
            if d:
                said.append('back to %d: picture or sound differs from %d on' % (n, d))
        # states that are not this game's as it runs: each is refused and the run goes on untouched
        wrong = wrong_states(work, case)
        if wrong and case.get('other_size'):    # the same game in its other size: a state of another edition
            n = case['at'][0]
            run(front, core, work, 'edition', dict(case, opt=case['other_size']), content, n,
                ['--save-at', '%d:%s' % (n, work / 'wrong-other-size')])
            if (work / 'wrong-other-size').exists():
                wrong.append(str(work / 'wrong-other-size'))
            else:
                said.append('refused: no state of the other size was made')
        if wrong:
            at = [n for n in case['at'] if n < last]
            c, code = run(front, core, work, 'refused', case, content, last,
                          ['--refuse-at', ','.join('%d:%s' % (at[i % len(at)], f) for i, f in enumerate(wrong))])
            rlog = (c / 'log.txt').read_text(errors='replace')
            if rlog.count('refused, as it should be') != len(wrong) or 'LOADED, and it should not' in rlog:
                said.append('refused: %d of %d' % (rlog.count('refused, as it should be'), len(wrong)))
            d = first_difference(A, sums(c)[0], 1, last)
            if d:
                said.append('refused: picture or sound differs from %d on' % d)
            told.append('states refused and the run untouched: %d (%s)' % (len(wrong), ', '.join(Path(f).name.split('-', 1)[1] for f in wrong)))
        for name, extra in (('ahead', ['--ahead', '2']), ('every', ['--every'])):
            c, code = run(front, core, work, name, case, content, last, extra)
            d = first_difference(A, sums(c)[0], 1, last)
            if d:
                said.append('%s: picture or sound differs from %d on' % (name, d))
            for line in (c / 'log.txt').read_text(errors='replace').splitlines():
                if line.startswith('states:') and name == 'every':
                    told.append(line)
                if line.startswith(('states:', 'files:')) and name == 'ahead' and 'kept' not in line:
                    told.append('ahead ' + line)
    for log in sorted(work.glob('*/log.txt')):
        text = log.read_text(errors='replace')
        if 'A FILE WAS WRITTEN' in text:
            said.append('%s: a file was written while a state was taken in' % log.parent.name)
        if 'a state is' in text and 'bytes from here' in text:
            said.append('%s: the size of a state changed during the run' % log.parent.name)
    if not args.keep and not said:
        shutil.rmtree(work, ignore_errors=True)
    return said, told


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('what', nargs='?', default='check', choices=['check', 'list'])
    ap.add_argument('--core')
    ap.add_argument('--data', default=os.environ.get('OPENSCREAMER_GAMES', str(ROOT / 'build/games')),
                    help='the folder with screamer, screamer2 and screamerrally (default: $OPENSCREAMER_GAMES, build/games)')
    ap.add_argument('--skip', action='store_true', help='end with 77, not 1, where the games are not there (ctest)')
    ap.add_argument('--only')
    ap.add_argument('--short', action='store_true', help='the cases marked short, and no back, ahead, every')
    ap.add_argument('--keep', action='store_true', help='the folders of the cases that passed too')
    ap.add_argument('--jobs', type=int, default=4, help='cases checked at the same time')
    ap.add_argument('--room', type=int, default=900, help="megabytes a case's files may take at a time")
    ap.add_argument('--work', default=str(ROOT / 'build/scratch/state'))
    args = ap.parse_args()
    cases = [c for c in C.CASES if not args.only or c['name'].startswith(args.only)]
    if args.short:
        cases = [c for c in cases if c.get('short')]
    for c in [c for c in cases if c.get('home') and not (ROOT / c['home']).is_dir()]:
        print('%-28s not checked: its files are private and not here (%s)' % (c['name'], c['home']))
        cases.remove(c)
    for c in [c for c in cases if c.get('system') and not (ROOT / c['system']).is_file()]:
        print('%-28s not checked: its file is private and not here (%s)' % (c['name'], c['system']))
        cases.remove(c)
    if args.what == 'list':
        for c in cases:
            print('%-28s %s' % (c['name'], c['what']))
        return 0
    missing = [SLUG[g] for g in sorted(set(c['game'] for c in cases)) if not (Path(args.data) / SLUG[g]).exists()]
    if missing or not args.core:
        print('not checked: %s' % ('no --core' if not args.core else 'no %s in %s (name the folder with --data)' % (', '.join(missing), args.data)))
        return 77 if args.skip else 1
    core = Path(args.core).resolve()
    work = Path(args.work)
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    front = work / 'front'
    subprocess.run(['cc', '-O2', '-I', str(ROOT / 'port/src/host/libretro'), '-o', str(front), str(ROOT / 'tools/state/front.c')]
                   + (['-framework', 'OpenGL'] if sys.platform == 'darwin' else []), check=True)
    allowed = not_state()
    fill = work / 'fill.txt'
    fill_file(fill, core, allowed)
    for game in sorted(set(c['game'] for c in cases)):
        game_folder(work, Path(args.data), game)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        jobs = [(case, pool.submit(check_case, case, args, front, core, fill, allowed, work)) for case in cases]
        for case, job in jobs:
            try:
                said, told = job.result()
            except Exception as e:                  # (the tool's own fault: said, and the other cases go on)
                said, told = ['the check itself failed: %r' % (e,)], []
            print('%-28s %s' % (case['name'], 'ok' if not said else 'FAILED'), flush=True)
            for line in told + said:
                print('    ' + line)
            failed += bool(said)
    print('%d of %d cases the same' % (len(cases) - failed, len(cases)))
    if not args.keep and not failed:
        shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
