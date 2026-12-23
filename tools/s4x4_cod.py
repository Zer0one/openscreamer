#!/usr/bin/env python3
"""Read Screamer 4x4 COD stored byte ranges without extracting game content.

Index observations are independently checked against the supplied archives.
Stored bytes have no asserted decompression, geometry or texture semantics.
"""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import ExitStack
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import struct
import tempfile
from typing import BinaryIO, Iterable

MAGIC = b"->Unique Pc HUNGARY<-"
HEADER_SIZE = 28
RECORD_SIZE = 136


class CodError(ValueError):
    """The archive index or an explicitly selected range is invalid."""


def lookup_key(name: str) -> str:
    """Normalise resource separators/case while rejecting parent traversal."""
    if not name or "\0" in name or ":" in name:
        raise CodError("empty, NUL-containing or drive-qualified resource name")
    path = name.replace("\\", "/")
    if path.startswith("/"):
        raise CodError("absolute resource name")
    parts = path.split("/")
    if ".." in parts:
        raise CodError("parent traversal in resource name")
    result = "/".join(part for part in parts if part and part != ".").casefold()
    if not result:
        raise CodError("resource name has no path components")
    return result


@dataclass(frozen=True)
class CodEntry:
    name: str
    offset: int
    size: int


class CodArchive:
    """Own one open archive and its validated index; reads are size bounded."""

    def __init__(self, path: Path, *, max_index_bytes: int = 64 * 1024 * 1024):
        self.path = Path(path).resolve()
        self._file: BinaryIO = self.path.open("rb")
        try:
            self._file.seek(0, 2)
            self.size = self._file.tell()
            self._file.seek(0)
            header = self._file.read(HEADER_SIZE)
            if len(header) != HEADER_SIZE or header[:len(MAGIC)] != MAGIC:
                raise CodError("truncated or unrecognised COD header")
            self.reserved_header_hex = header[len(MAGIC):24].hex()
            index_size = struct.unpack_from("<I", header, 24)[0]
            if index_size % RECORD_SIZE:
                raise CodError("index size is not a multiple of 136 bytes")
            if index_size > self.size - HEADER_SIZE:
                raise CodError("index extends beyond the archive")
            if index_size > max_index_bytes:
                raise CodError("index exceeds the caller's memory bound")
            self.data_start = HEADER_SIZE + index_size
            index = self._file.read(index_size)
            if len(index) != index_size:
                raise CodError("archive shortened while reading its index")
            entries = {}
            for start in range(0, index_size, RECORD_SIZE):
                raw_name = index[start:start + 128]
                name = raw_name.split(b"\0", 1)[0].decode("latin1")
                key = lookup_key(name)
                offset, size = struct.unpack_from("<II", index, start + 128)
                if offset < self.data_start or offset > self.size or size > self.size - offset:
                    raise CodError(f"entry outside the data region: {name!r}")
                if key in entries:
                    raise CodError(f"ambiguous duplicate resource name: {name!r}")
                entries[key] = CodEntry(name, offset, size)
            self.entries = entries
        except BaseException:
            self._file.close()
            raise

    def __enter__(self) -> CodArchive:
        return self

    def __exit__(self, *unused: object) -> None:
        self.close()

    def close(self) -> None:
        self._file.close()

    def find(self, name: str) -> CodEntry:
        return self.entries[lookup_key(name)]

    def read(self, name: str, *, offset: int = 0, size: int | None = None,
             max_bytes: int = 32 * 1024 * 1024) -> bytes:
        entry = self.find(name)
        amount = entry.size - offset if size is None else size
        if offset < 0 or amount < 0 or offset > entry.size or amount > entry.size - offset:
            raise CodError("requested subrange is outside its entry")
        if amount > max_bytes:
            raise CodError("read exceeds the caller's output bound")
        self._file.seek(entry.offset + offset)
        result = self._file.read(amount)
        if len(result) != amount:
            raise CodError("archive shortened while reading an entry")
        return result

    def sha256(self) -> str:
        self._file.seek(0)
        digest = hashlib.sha256()
        while chunk := self._file.read(1024 * 1024):
            digest.update(chunk)
        return digest.hexdigest()


class CodOverlay:
    """Apply an explicitly supplied search order; later archives take priority."""

    def __init__(self, archives: Iterable[CodArchive]):
        self.archives = tuple(archives)

    def resolve(self, name: str) -> tuple[CodArchive, CodEntry]:
        key = lookup_key(name)
        for archive in reversed(self.archives):
            if key in archive.entries:
                return archive, archive.entries[key]
        raise KeyError(name)

    def read(self, name: str, **bounds: int) -> bytes:
        archive, entry = self.resolve(name)
        return archive.read(entry.name, **bounds)


def entry_observation(archive: CodArchive, entry: CodEntry) -> dict:
    prefix = archive.read(entry.name, size=min(entry.size, 64))
    result = dict(archive=str(archive.path), name=entry.name, offset=entry.offset,
                  bytes=entry.size, first_64_bytes_hex=prefix.hex())
    if len(prefix) >= 16:
        result["first_four_u32_le"] = list(struct.unpack_from("<4I", prefix))
        result["first_four_f32_le"] = [value if math.isfinite(value) else str(value)
                                      for value in struct.unpack_from("<4f", prefix)]
    return result


def baseline(archives: list[CodArchive]) -> dict:
    summaries = []
    selected = []
    for archive in archives:
        counts = Counter(Path(e.name).suffix.lower() for e in archive.entries.values())
        summaries.append(dict(path=str(archive.path), bytes=archive.size, sha256=archive.sha256(),
                              entries=len(archive.entries), data_start=archive.data_start,
                              reserved_header_hex=archive.reserved_header_hex,
                              extensions=dict(sorted(counts.items())), duplicate_names=0))
        for suffix in [".height", ".vert", ".cell", ".vrt", ".fce", ".tex"]:
            matches = [e for e in archive.entries.values() if e.name.lower().endswith(suffix)]
            if matches:
                selected.append(entry_observation(archive, matches[0]))
    overlay = CodOverlay(archives)
    collisions = []
    for archive in archives:
        for key, entry in archive.entries.items():
            contenders = [a for a in archives if key in a.entries]
            if len(contenders) > 1 and archive is contenders[0]:
                winner, chosen = overlay.resolve(entry.name)
                collisions.append(dict(name=chosen.name, candidates=[str(a.path) for a in contenders],
                                       selected=str(winner.path)))
    configs = []
    for name in ["Cfg/Menu.cfg", "car/Jeep_Cj7/Single/carsetup.cfg",
                 "car/Jeep_Cj7/Single/carvisual.cfg", "terrain/Multi/catchup/demo1.cfg"]:
        try:
            archive, entry = overlay.resolve(name)
        except KeyError:
            continue
        data = archive.read(entry.name, max_bytes=1024 * 1024)
        configs.append(dict(name=entry.name, selected_archive=str(archive.path), bytes=len(data),
                            sha256=hashlib.sha256(data).hexdigest(),
                            first_30_lines=data.decode("latin1").splitlines()[:30]))
    return dict(scope="Original COD index and stored byte observations; target executables were not run",
                archives=summaries, explicit_overlay_order=[str(a.path) for a in archives],
                overlay_order_evidence="Caller-selected test policy; original executable precedence requires REA confirmation",
                collisions=collisions, selected_members=selected, configuration_samples=configs,
                hypotheses=["65536-byte height members are consistent with a 256 by 256 byte grid; dimensions and value interpretation remain unverified",
                            "4194304-byte vertex members and 2621440-byte cell members admit multiple strides; no stride is confirmed from size alone"],
                unknowns=["Payload compression and texture decoding", "Terrain coordinates, cell and vertex layout",
                          "Vehicle face and vertex records", "Original archive lookup order and duplicate-name handling"])


def self_test() -> list[str]:
    passed = []
    with tempfile.TemporaryDirectory(prefix="s4x4-cod-") as directory:
        root = Path(directory)
        def fixture(path: Path, rows: list[tuple[str, bytes]]) -> bytes:
            start = HEADER_SIZE + RECORD_SIZE * len(rows)
            index = bytearray()
            payload = bytearray()
            for name, data in rows:
                index.extend(name.encode("latin1").ljust(128, b"\0"))
                index.extend(struct.pack("<II", start + len(payload), len(data)))
                payload.extend(data)
            image = MAGIC.ljust(24, b"\0") + struct.pack("<I", len(index)) + index + payload
            path.write_bytes(image)
            return image
        base, patch = root / "base.cod", root / "patch.cod"
        image = fixture(base, [("Cfg/Menu.cfg", b"original"), ("empty", b"")])
        fixture(patch, [("cfg/menu.CFG", b"patched")])
        with CodArchive(base) as a, CodArchive(patch) as b:
            assert a.read("CFG\\MENU.CFG") == b"original"
            assert a.read("cfg//./Menu.cfg", offset=1, size=3) == b"rig"
            assert a.read("empty") == b""
            assert CodOverlay([a, b]).read("CFG/MENU.CFG") == b"patched"
            assert CodOverlay([b, a]).read("CFG/MENU.CFG") == b"original"
            passed += ["case/separator lookup", "bounded subrange", "empty entry", "explicit patch precedence", "reverse precedence"]
            for arguments in [dict(offset=-1), dict(size=9), dict(offset=9, size=0), dict(max_bytes=2)]:
                try:
                    a.read("Cfg/Menu.cfg", **arguments)
                except CodError:
                    pass
                else:
                    raise AssertionError(arguments)
            assert a.read("Cfg/Menu.cfg", offset=8, size=0) == b""
            passed.append("invalid read ranges and output bound")
        empty = root / "empty.cod"
        fixture(empty, [])
        with CodArchive(empty) as archive:
            assert not archive.entries and archive.data_start == HEADER_SIZE
        passed.append("empty archive")
        try:
            CodArchive(base, max_index_bytes=RECORD_SIZE)
        except CodError:
            passed.append("index memory bound")
        else:
            raise AssertionError("index memory bound ignored")
        malformed = [b"", b"invalid" + image[7:], image[:100]]
        odd_index = bytearray(image)
        struct.pack_into("<I", odd_index, 24, 135)
        malformed.append(bytes(odd_index))
        for offset, size in [(0, 1), (len(image) + 1, 0), (HEADER_SIZE + 2 * RECORD_SIZE, 0xffffffff)]:
            mutation = bytearray(image)
            struct.pack_into("<II", mutation, HEADER_SIZE + 128, offset, size)
            malformed.append(bytes(mutation))
        for number, data in enumerate(malformed):
            path = root / f"bad{number}.cod"
            path.write_bytes(data)
            try:
                CodArchive(path)
            except CodError:
                pass
            else:
                raise AssertionError(f"malformed fixture {number} accepted")
        passed.append(f"{len(malformed)} malformed index/header/range fixtures")
        duplicate = root / "duplicate.cod"
        fixture(duplicate, [("Cfg/Menu.cfg", b"x"), ("CFG\\MENU.CFG", b"y")])
        try:
            CodArchive(duplicate)
        except CodError:
            passed.append("duplicate normalised names rejected")
        else:
            raise AssertionError("duplicate name accepted")
        for name in ["../escape", "/absolute", "C:\\game", "a/../b", "\0", "./"]:
            try:
                lookup_key(name)
            except CodError:
                pass
            else:
                raise AssertionError(name)
        passed.append("unsafe resource names rejected")
    return passed


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archives", nargs="*", type=Path,
                        help="archive precedence from lowest to highest")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if not args.archives and not args.self_test:
        parser.error("supply archive paths or --self-test")
    result = {}
    if args.self_test:
        result["self_tests"] = self_test()
    if args.archives:
        with ExitStack() as stack:
            archives = [stack.enter_context(CodArchive(path)) for path in args.archives]
            result.update(baseline(archives))
    output = json.dumps(result, indent=2, allow_nan=False) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(output)
    else:
        print(output, end="")


if __name__ == "__main__":
    main()
