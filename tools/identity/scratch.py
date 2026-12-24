"""The folder a check works in: made by the run, emptied by the run, nothing else touched.

A mark in the folder names every entry the tool puts there, before it is made.  Only those are ever
removed; a folder without the mark is refused, and what somebody else put into a marked one stays.
A link is removed as a link, never followed.  The mark is locked while a run lasts, so that a second
run does not clear the folder of the first.
"""
import fcntl
import os
from pathlib import Path
import shutil
import threading

MARK = 'made-by-identity_set'
HEAD = 'entries made by tools/identity_set.py; it removes these alone'


def remove(path):
    if path.is_dir() and not path.is_symlink():
        shutil.rmtree(path)                     # (does not go through the links inside)
    elif path.is_symlink() or path.exists():
        path.unlink()


def size(path):
    return sum(p.lstat().st_blocks * 512 for p in path.rglob('*') if p.is_symlink() or p.is_file())


class Scratch:
    def __init__(self, folder, limit, apart_from):
        """folder: absolute; limit: bytes of what is kept; apart_from: folders this may not lie in or hold."""
        if folder.is_symlink():
            raise SystemExit(f'{folder} is a link: name the folder itself')
        real = folder.resolve()
        for other in (p.resolve() for p in apart_from):
            if real == other or other in real.parents or real in other.parents:
                raise SystemExit(f'{folder} and {other} may not hold one another')
        self.path, self.limit, self.kept, self.short = folder, limit, 0, 0
        self.guard, mark = threading.Lock(), folder / MARK
        if folder.exists() and any(folder.iterdir()):
            if mark.is_symlink() or not mark.is_file() or mark.read_text().split('\n')[0] != HEAD:
                raise SystemExit(f'{folder} holds something else: name another folder with --output')
        folder.mkdir(parents=True, exist_ok=True)
        self.mark = mark.open('a+')
        try:
            fcntl.flock(self.mark, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            raise SystemExit(f'{folder} is in use by another run: name another folder with --output') from None
        self.mark.seek(0)
        for name in self.mark.read().split('\n')[1:]:
            if name and name == Path(name).name and name not in ('.', '..', MARK):
                remove(folder / name)
        self.mark.truncate(0)
        self.mark.write(HEAD + '\n')
        self.mark.flush()
        self.names, self.done = set(), set()
        rest = sorted(p.name for p in folder.iterdir() if p.name != MARK)
        if rest:
            print(f"left alone in {folder}, not this tool's: {', '.join(rest[:5])}{' ...' if len(rest) > 5 else ''}")

    def entry(self, name):
        """The path of an entry of this run, written into the mark first."""
        with self.guard:
            path = self.path / name
            if name not in self.names:
                if path.is_symlink() or path.exists():
                    raise RuntimeError(f'{path} is not this run\'s')
                self.names.add(name)
                self.mark.write(name + '\n')
                self.mark.flush()
            return path

    def drop(self, name):
        if name in self.names:
            remove(self.path / name)

    def keep(self, name):
        """A run whose files are wanted.  Over the limit its pictures go: hashes, sound and text stay."""
        with self.guard:
            self.done.add(name)
            path = self.path / name
            self.kept += size(path)
            if self.kept > self.limit:
                self.kept -= size(path)
                for p in (path / 'out').glob('f*.png'):
                    p.unlink()
                self.kept += size(path)
                self.short += 1

    def close(self):
        """What is neither kept nor finished goes, also after an error or Ctrl-C."""
        for name in self.names - self.done:
            remove(self.path / name)
        self.mark.close()
