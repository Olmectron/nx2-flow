#!/usr/bin/env python3
"""
merge_mpa_nup.py — Merge multi-program Switch / Switch 2 NUP files into a single .nup.

Zero external dependencies: uses only the Python 3 standard library.
No decompression or recompression is performed — file payloads (raw, zstd, lz4b)
and metadata blocks from Program 1..N are copied verbatim and appended to Program 0,
then a new NUP v1 TOC and header are written.

Usage:
  Fast in-place merge (appends Program1+ to Program0 in ~1s without copying 40+ GB):
    python merge_mpa_nup.py "Game [Program0].nup" "Game [Program1].nup"

  Write to a separate output file (leaves originals untouched):
    python merge_mpa_nup.py "Game [Program0].nup" "Game [Program1].nup" -o "Game.nup"

  Inspect packages inside a NUP file:
    python merge_mpa_nup.py --inspect "Game.nup"

  Remove embedded sub-program(s) from a merged NUP (fast in-place truncate):
    python merge_mpa_nup.py --remove 1 "Game [Program0+1].nup"
    python merge_mpa_nup.py --remove all "Game [Program0+1+2].nup"
    python merge_mpa_nup.py --remove 1 "Game [Program0+1].nup" -o "Game_clean.nup"

Sub-programs are stored with package kind=5 (subprogram) so stock menus and older
loaders ignore them cleanly while MPA-aware nx2-flow switches to them seamlessly.
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import shutil
import struct
import sys
import tempfile
import time

NUP_MAGIC = b"NUP\x01"
TOC_MAGIC = b"TOC\x01"
NONE_U32 = 0xFFFFFFFF
KIND_NAMES = {
    0: "base",
    1: "update",
    2: "addon",
    3: "addon_update/subprogram",
    4: "save",
    5: "subprogram",
}
CODEC_NAMES = {0: "raw", 1: "zstd", 2: "lz4b"}


def align16(n: int) -> int:
    return (n + 0xF) & ~0xF


def paths_refer_to_same_file(a: str, b: str) -> bool:
    """Return True if a and b refer to the same file (case-insensitive on Windows, symlink-aware)."""
    try:
        if os.path.exists(a) and os.path.exists(b) and os.path.samefile(a, b):
            return True
    except OSError:
        pass
    return os.path.normcase(os.path.realpath(a)) == os.path.normcase(os.path.realpath(b))


def make_temp_output_path(target_path: str) -> str:
    """Create a unique temporary file alongside target_path so os.replace() is atomic on the same volume."""
    abs_target = os.path.abspath(target_path)
    out_dir = os.path.dirname(abs_target) or "."
    base_name = os.path.basename(abs_target)
    fd, tmp_path = tempfile.mkstemp(dir=out_dir, prefix=f".{base_name}.", suffix=".tmp")
    os.close(fd)
    return tmp_path


def find_nup_parts(path: str) -> list[str]:
    """Return ordered list of part paths for a single-file or split FAT32 NUP."""
    if os.path.isdir(path):
        parts = []
        for idx in range(64):
            for fmt in (f"{idx:02d}", str(idx)):
                p = os.path.join(path, fmt)
                if os.path.isfile(p):
                    parts.append(p)
                    break
            else:
                break
        if parts:
            return parts
        raise FileNotFoundError(f"No split NUP parts (00, 01, ...) found in folder: {path}")

    if not os.path.isfile(path):
        raise FileNotFoundError(f"File not found: {path}")

    # Check if this is part 0 of a split NUP (.nup.00 or .nup.part00)
    m = re.match(r"^(.*?)(\.part00|\.00)$", path, re.IGNORECASE)
    if m:
        prefix, suffix = m.group(1), m.group(2)
        is_part = suffix.lower().startswith(".part")
        parts = []
        for idx in range(64):
            cand = f"{prefix}.part{idx:02d}" if is_part else f"{prefix}.{idx:02d}"
            if os.path.isfile(cand):
                parts.append(cand)
            else:
                break
        if parts:
            return parts

    return [path]


class NupReader:
    """Read-only random-access reader supporting both single and split NUP files."""

    def __init__(self, path: str):
        self.path = path
        self.part_paths = find_nup_parts(path)
        self.is_split = len(self.part_paths) > 1 or os.path.isdir(path)
        self.parts: list[tuple[object, int, int]] = []  # (fp, start_off, size)
        off = 0
        for pp in self.part_paths:
            sz = os.path.getsize(pp)
            self.parts.append((open(pp, "rb"), off, sz))
            off += sz
        self.total_size = off

    def close(self):
        for fp, _, _ in self.parts:
            fp.close()
        self.parts.clear()

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()

    def read_at(self, offset: int, size: int) -> bytes:
        if size == 0:
            return b""
        if offset < 0 or offset + size > self.total_size:
            raise ValueError(f"{self.path}: read out of bounds (0x{offset:x} + 0x{size:x} > 0x{self.total_size:x})")
        out = bytearray()
        rem = size
        pos = offset
        for fp, start, psz in self.parts:
            if pos >= start + psz:
                continue
            local = pos - start
            take = min(rem, psz - local)
            fp.seek(local)
            chunk = fp.read(take)
            if len(chunk) != take:
                raise IOError(f"{self.path}: short read at 0x{pos:x}")
            out.extend(chunk)
            pos += take
            rem -= take
            if rem == 0:
                break
        return bytes(out)

    def copy_to(self, offset: int, size: int, dst_fp, buf_size: int = 8 * 1024 * 1024) -> int:
        if size == 0:
            return 0
        if offset < 0 or offset + size > self.total_size:
            raise ValueError(f"{self.path}: copy out of bounds (0x{offset:x} + 0x{size:x} > 0x{self.total_size:x})")
        copied = 0
        rem = size
        pos = offset
        for fp, start, psz in self.parts:
            if pos >= start + psz:
                continue
            local = pos - start
            fp.seek(local)
            part_rem = min(rem, psz - local)
            while part_rem > 0:
                chunk = fp.read(min(buf_size, part_rem))
                if not chunk:
                    raise IOError(f"{self.path}: unexpected EOF at 0x{pos:x}")
                dst_fp.write(chunk)
                n = len(chunk)
                pos += n
                rem -= n
                part_rem -= n
                copied += n
            if rem == 0:
                break
        return copied


def parse_npdm_program_id(meta_bytes: bytes) -> int:
    """Extract ACI0 ProgramId from a NUP package metadata TLV block, if present."""
    at = 0
    n = len(meta_bytes)
    while at + 8 <= n:
        _kind, _flags, tsz = struct.unpack_from("<HHI", meta_bytes, at)
        if tsz > n - (at + 8):
            break
        payload = meta_bytes[at + 8 : at + 8 + tsz]
        if tsz >= 0x80 and payload[:4] == b"META":
            aci_off, aci_sz = struct.unpack_from("<II", payload, 0x70)
            if aci_sz >= 0x20 and aci_off <= tsz and aci_sz <= tsz - aci_off:
                if payload[aci_off : aci_off + 4] == b"ACI0":
                    return struct.unpack_from("<Q", payload, aci_off + 0x10)[0]
            break
        at += 8 + tsz
    return 0


class ParsedNup:
    def __init__(self, reader: NupReader):
        self.path = reader.path
        self.is_split = reader.is_split
        self.total_size = reader.total_size
        if self.total_size < 0xB0:
            raise ValueError(f"{self.path}: file too small to be a NUP ({self.total_size} bytes)")
        self.header = reader.read_at(0, 0x80)
        if self.header[:4] != NUP_MAGIC:
            raise ValueError(f"{self.path}: invalid NUP magic {self.header[:4]!r}")
        self.toc_off, self.toc_size = struct.unpack_from("<QQ", self.header, 0x08)
        self.toc_sha = self.header[0x18:0x38]
        self.hdr_npkg = struct.unpack_from("<I", self.header, 0x48)[0]
        if self.toc_off > self.total_size or self.toc_size > self.total_size - self.toc_off:
            raise ValueError(f"{self.path}: TOC out of bounds (off=0x{self.toc_off:x}, size=0x{self.toc_size:x})")
        self.toc = reader.read_at(self.toc_off, self.toc_size)
        if len(self.toc) < 0x30 or self.toc[:4] != TOC_MAGIC:
            raise ValueError(f"{self.path}: invalid TOC magic {self.toc[:4]!r}")
        _, self.npkg, self.ndirs, self.nfiles, self.pool_at, self.pool_size, self.reserved = struct.unpack_from(
            "<4sIQQQQQ", self.toc, 0
        )
        if self.npkg != self.hdr_npkg or self.npkg == 0 or self.npkg > 64:
            raise ValueError(f"{self.path}: invalid package count (hdr={self.hdr_npkg}, toc={self.npkg})")

        self.pkgs_off = 0x30
        self.dirs_off = self.pkgs_off + 0x40 * self.npkg
        self.files_off = self.dirs_off + 0x18 * self.ndirs
        self.children_off = self.files_off + 0x50 * self.nfiles
        if self.children_off > self.pool_at or self.pool_at + self.pool_size > self.toc_size:
            raise ValueError(f"{self.path}: TOC table offsets out of bounds")
        self.nchildren = (self.pool_at - self.children_off) // 4

        self.packages = []
        for i in range(self.npkg):
            raw = self.toc[self.pkgs_off + 0x40 * i : self.pkgs_off + 0x40 * (i + 1)]
            tid, root, exefs, romfs, ver, kind, pad7, meta_at, meta_sz, pad20 = struct.unpack("<QIIIIB7sQI20s", raw)
            resolved_tid = tid
            if (resolved_tid == 0 or (resolved_tid & 0xFF) == 0) and meta_sz >= 0x90 and meta_at + meta_sz <= self.total_size:
                npdm_tid = parse_npdm_program_id(reader.read_at(meta_at, min(meta_sz, 8192)))
                if npdm_tid:
                    resolved_tid = npdm_tid
            self.packages.append(
                {
                    "title": tid,
                    "resolved_title": resolved_tid,
                    "root": root,
                    "exefs": exefs,
                    "romfs": romfs,
                    "version": ver,
                    "kind": kind,
                    "pad7": pad7,
                    "meta_at": meta_at,
                    "meta_size": meta_sz,
                    "pad20": pad20,
                    "raw": raw,
                }
            )

        self.dirs = []
        for i in range(self.ndirs):
            raw = self.toc[self.dirs_off + 0x18 * i : self.dirs_off + 0x18 * (i + 1)]
            noff, nlen, first, count, parent, pad4 = struct.unpack("<IIIII4s", raw)
            self.dirs.append((noff, nlen, first, count, parent, pad4))

        self.files = []
        for i in range(self.nfiles):
            raw = self.toc[self.files_off + 0x50 * i : self.files_off + 0x50 * (i + 1)]
            noff, nlen, size, at, kept, sha, codec, pad15 = struct.unpack("<IIQQQ32sB15s", raw)
            self.files.append((noff, nlen, size, at, kept, sha, codec, pad15))

        self.children = list(struct.unpack_from(f"<{self.nchildren}I", self.toc, self.children_off))
        self.pool = self.toc[self.pool_at : self.pool_at + self.pool_size]

    def primary_title(self) -> int:
        for want_kind in (0, 1):
            for p in self.packages:
                if p["kind"] == want_kind and p["resolved_title"]:
                    return p["resolved_title"]
        for p in self.packages:
            if p["resolved_title"]:
                return p["resolved_title"]
        return 0

    def program_index(self) -> int:
        return self.primary_title() & 0xFF


def verify_nup(path: str) -> None:
    """Validate NUP header, TOC SHA-256, layout bounds, entry bounds, and payload ranges."""
    with NupReader(path) as r:
        p = ParsedNup(r)
        actual_sha = hashlib.sha256(p.toc).digest()
        if actual_sha != p.toc_sha:
            raise ValueError(f"TOC SHA-256 mismatch: header={p.toc_sha.hex()}, actual={actual_sha.hex()}")

        nodes = p.ndirs + p.nfiles
        room = (p.toc_size - p.children_off) // 4
        claimed = 0
        for d_idx, (noff, nlen, first, count, parent, _) in enumerate(p.dirs):
            if noff > p.pool_size or nlen > p.pool_size - noff:
                raise ValueError(f"Dir {d_idx} name out of pool bounds")
            if first > room or count > room - first:
                raise ValueError(f"Dir {d_idx} children out of bounds")
            claimed += count
            if claimed > room:
                raise ValueError(f"Total claimed children ({claimed}) exceeds room ({room})")
            if parent != NONE_U32 and parent >= p.ndirs:
                raise ValueError(f"Dir {d_idx} parent {parent} >= ndirs {p.ndirs}")
            for i in range(count):
                node = p.children[first + i]
                if node >= nodes:
                    raise ValueError(f"Dir {d_idx} child[{i}]={node} >= nodes {nodes}")

        for f_idx, (noff, nlen, _size, at, kept, _sha, _codec, _) in enumerate(p.files):
            if noff > p.pool_size or nlen > p.pool_size - noff:
                raise ValueError(f"File {f_idx} name out of pool bounds")
            if kept and (at > p.total_size or kept > p.total_size - at):
                raise ValueError(f"File {f_idx} data out of file bounds (0x{at:x}+0x{kept:x} > 0x{p.total_size:x})")

        for idx, pkg in enumerate(p.packages):
            for field in ("root", "exefs", "romfs"):
                val = pkg[field]
                if val != NONE_U32 and val >= p.ndirs:
                    raise ValueError(f"Package {idx} {field}={val} >= ndirs {p.ndirs}")
            if pkg["meta_size"] and (pkg["meta_at"] > p.total_size or pkg["meta_size"] > p.total_size - pkg["meta_at"]):
                raise ValueError(f"Package {idx} metadata out of file bounds")


def inspect_nup(path: str) -> None:
    with NupReader(path) as r:
        p = ParsedNup(r)
        toc_ok = hashlib.sha256(p.toc).digest() == p.toc_sha
        codecs = {}
        for _, _, _, _, _, _, c, _ in p.files:
            codecs[c] = codecs.get(c, 0) + 1
        codec_str = ", ".join(f"{CODEC_NAMES.get(k, k)}:{v}" for k, v in sorted(codecs.items()))
        print(f"File: {path}")
        print(f"  Size: {p.total_size / (1024**3):.2f} GiB ({p.total_size:,} bytes) | split={p.is_split}")
        print(f"  TOC:  off=0x{p.toc_off:x}, size={p.toc_size:,} B, sha256={'OK' if toc_ok else 'MISMATCH'}")
        print(f"  Tree: {p.npkg} package(s), {p.ndirs} dir(s), {p.nfiles} file(s) [{codec_str}]")
        for i, pkg in enumerate(p.packages):
            kname = KIND_NAMES.get(pkg["kind"], f"kind_{pkg['kind']}")
            print(
                f"  Pkg[{i}]: kind={pkg['kind']} ({kname}) title=0x{pkg['title']:016x} "
                f"(resolved=0x{pkg['resolved_title']:016x}, prog={pkg['resolved_title'] & 0xFF}) "
                f"ver={pkg['version']} exefs={pkg['exefs']} romfs={pkg['romfs']} meta={pkg['meta_size']}B"
            )


def is_subprogram_pkg(pkg: dict, base_family: int) -> bool:
    """Return True if pkg is an embedded MPA sub-program (never matches Program 0 or DLC)."""
    kind = pkg["kind"]
    if kind in (2, 4):
        return False
    tid = pkg["resolved_title"]
    idx = tid & 0xFF
    if idx < 1:
        return False
    if kind == 5:
        return True
    same_family = (not base_family) or ((tid & ~0x8FF) == (base_family & ~0x8FF))
    if kind == 3 and same_family:
        return True
    if kind in (0, 1) and base_family and (tid & ~0x8FF) == (base_family & ~0x8FF):
        return True
    return False


def build_merged_filename(path: str, all_prog_indices: list[int]) -> str:
    """Update filename to reflect embedded program indices, e.g. [Program0] <-> [Program0+1]."""
    dirname, basename = os.path.split(path)
    unique_progs = sorted(set(all_prog_indices))
    tag = "[Program" + "+".join(str(i) for i in unique_progs) + "]"
    # Replace an existing [Program0] or [Program0+1+...] tag (case-insensitive)
    new_base, n = re.subn(r"\[Program\d+(?:\+\d+)*\]", tag, basename, count=1, flags=re.IGNORECASE)
    if n == 0:
        if len(unique_progs) <= 1:
            return path
        stem, ext = os.path.splitext(basename)
        new_base = f"{stem} {tag}{ext}"
    return os.path.join(dirname, new_base) if dirname else new_base


def merge_nups(inputs: list[str], output_path: str | None, sub_kind: int, force_family: bool, no_rename: bool = False) -> None:
    if len(inputs) < 2:
        raise SystemExit("Error: pass at least 2 NUP files (Program 0 + Program 1 ...).")

    t0 = time.time()
    # 1. Inspect all inputs and auto-order Program 0 first, then Program 1..15
    entries = []
    for p in inputs:
        with NupReader(p) as r:
            parsed = ParsedNup(r)
            tid = parsed.primary_title()
            entries.append((parsed.program_index(), tid, p, parsed, list(r.part_paths)))

    entries.sort(key=lambda x: x[0])
    base_idx, base_tid, base_path, base_parsed, _ = entries[0]
    if base_idx != 0:
        raise SystemExit(
            f"Error: lowest program index among inputs is {base_idx} (title 0x{base_tid:016x} in {base_path}), expected Program 0."
        )
    if base_tid == 0:
        raise SystemExit(f"Error: could not determine Title ID of base NUP {base_path}.")

    base_family = base_tid & ~0x8FF
    subs = entries[1:]

    # Check existing sub-program packages in base for duplicates (ignore DLC kind=2)
    existing_sub_keys = {
        (pkg["resolved_title"], pkg["version"])
        for pkg in base_parsed.packages
        if is_subprogram_pkg(pkg, base_family)
    }

    for prog_idx, tid, spath, sparsed, _ in subs:
        if prog_idx == 0:
            raise SystemExit(f"Error: {spath} also has program index 0 (title 0x{tid:016x}).")
        if not force_family and (tid & ~0x8FF) != base_family:
            raise SystemExit(
                f"Error: Title ID family mismatch: base is 0x{base_tid:016x}, but {spath} is 0x{tid:016x}. "
                f"(Use --force-family to override.)"
            )
        for pkg in sparsed.packages:
            if pkg["kind"] in (0, 1, 3, 5):
                out_tid = pkg["resolved_title"] if (pkg["resolved_title"] & 0xFF) == prog_idx else (base_family | prog_idx)
                key = (out_tid, pkg["version"])
                if key in existing_sub_keys:
                    raise SystemExit(
                        f"Error: Program {prog_idx} (title 0x{out_tid:016x}, ver {pkg['version']}) "
                        f"is already embedded in {base_path} or passed twice."
                    )
                existing_sub_keys.add(key)

    total_new_dirs = base_parsed.ndirs + sum(s[3].ndirs for s in subs)
    total_new_files = base_parsed.nfiles + sum(s[3].nfiles for s in subs)
    total_new_pkgs = base_parsed.npkg + sum(
        sum(1 for pkg in s[3].packages if pkg["kind"] in (0, 1, 3, 5)) for s in subs
    )
    if total_new_pkgs > 64:
        raise SystemExit(f"Error: merged NUP would have {total_new_pkgs} packages (NUP v1 limit is 64).")

    # Decide target file (in-place vs temporary file + atomic rename)
    in_place = output_path is None
    tmp_path: str | None = None
    if in_place:
        if base_parsed.is_split:
            raise SystemExit("Error: base NUP is split into FAT32 parts; use -o <output.nup> to create a merged file.")
        target_path = base_path
        work_path = target_path
        print(f"Mode: fast in-place append to {target_path}")
        print("      (existing data is not moved; original header is updated only at the very end)")
    else:
        target_path = output_path
        if os.path.isdir(target_path):
            raise SystemExit(f"Error: -o path is an existing directory: {target_path}")
        for _, _, inp_path, inp_parsed, inp_parts in entries:
            if inp_parsed.is_split:
                for pp in inp_parts:
                    if paths_refer_to_same_file(target_path, pp):
                        raise SystemExit(
                            f"Error: -o path ({target_path}) points to a split part of input {inp_path}."
                        )
        tmp_path = make_temp_output_path(target_path)
        work_path = tmp_path
        print(f"Mode: copy base NUP ({base_parsed.total_size / (1024**3):.2f} GiB) -> {target_path} (via temporary file)")
        try:
            if base_parsed.is_split:
                with NupReader(base_path) as r, open(work_path, "wb") as dst:
                    r.copy_to(0, base_parsed.total_size, dst)
            else:
                shutil.copyfile(base_path, work_path)
        except BaseException:
            if os.path.exists(work_path):
                try:
                    os.remove(work_path)
                except OSError:
                    pass
            raise

    orig_size = os.path.getsize(work_path)

    print(f"Base: {base_path} (title=0x{base_tid:016x}, {base_parsed.npkg} pkg, {base_parsed.nfiles} files)")
    for prog_idx, tid, spath, sparsed, _ in subs:
        print(f"  + Program {prog_idx}: {spath} (title=0x{tid:016x}, {sparsed.npkg} pkg, {sparsed.nfiles} files)")

    # 2. Build merged tables & append payloads/metadata
    new_pkgs_raw = bytearray()
    for pkg in base_parsed.packages:
        new_pkgs_raw.extend(pkg["raw"])

    new_dirs_raw = bytearray(base_parsed.toc[base_parsed.dirs_off : base_parsed.files_off])
    new_files_raw = bytearray(base_parsed.toc[base_parsed.files_off : base_parsed.children_off])

    # Remap base children: file nodes (>= base.ndirs) shift to total_new_dirs + (node - base.ndirs)
    base_file_shift = total_new_dirs - base_parsed.ndirs
    new_children = [n + base_file_shift if n >= base_parsed.ndirs else n for n in base_parsed.children]
    new_pool = bytearray(base_parsed.pool)

    dir_base = base_parsed.ndirs
    file_base = base_parsed.nfiles
    child_base = len(new_children)
    pool_base = len(new_pool)

    fp = open(work_path, "r+b")
    try:
        fp.seek(0, os.SEEK_END)
        cur = fp.tell()
        assert cur == orig_size

        def write_pad16():
            nonlocal cur
            pad = align16(cur) - cur
            if pad:
                fp.write(b"\x00" * pad)
                cur += pad

        for prog_idx, sub_tid, spath, sp, _ in subs:
            print(f"Appending Program {prog_idx} payloads ({sp.nfiles} files)...")
            with NupReader(spath) as sr:
                # Dirs
                for noff, nlen, first, count, parent, pad4 in sp.dirs:
                    new_parent = NONE_U32 if parent == NONE_U32 else parent + dir_base
                    new_dirs_raw.extend(
                        struct.pack("<IIIII4s", noff + pool_base, nlen, first + child_base, count, new_parent, pad4)
                    )

                # Children
                for node in sp.children:
                    if node < sp.ndirs:
                        new_children.append(node + dir_base)
                    else:
                        new_children.append(total_new_dirs + file_base + (node - sp.ndirs))

                # Files (raw payload copied verbatim, preserving codec / sha256 / kept / size)
                copied_bytes = 0
                for noff, nlen, size, orig_at, kept, sha, codec, pad15 in sp.files:
                    if kept > 0:
                        write_pad16()
                        new_at = cur
                        sr.copy_to(orig_at, kept, fp)
                        cur += kept
                        copied_bytes += kept
                    else:
                        new_at = 0
                    new_files_raw.extend(
                        struct.pack("<IIQQQ32sB15s", noff + pool_base, nlen, size, new_at, kept, sha, codec, pad15)
                    )

                # Pool
                new_pool.extend(sp.pool)

                # Packages (retagged as kind=sub_kind, e.g. 5=subprogram, with resolved title_id)
                for pkg in sp.packages:
                    if pkg["kind"] not in (0, 1, 3, 5):
                        continue
                    new_meta_at = 0
                    meta_sz = pkg["meta_size"]
                    if meta_sz > 0:
                        write_pad16()
                        new_meta_at = cur
                        sr.copy_to(pkg["meta_at"], meta_sz, fp)
                        cur += meta_sz
                    new_root = NONE_U32 if pkg["root"] == NONE_U32 else pkg["root"] + dir_base
                    new_exefs = NONE_U32 if pkg["exefs"] == NONE_U32 else pkg["exefs"] + dir_base
                    new_romfs = NONE_U32 if pkg["romfs"] == NONE_U32 else pkg["romfs"] + dir_base
                    out_tid = pkg["resolved_title"] if (pkg["resolved_title"] & 0xFF) == prog_idx else (base_family | prog_idx)
                    new_pkgs_raw.extend(
                        struct.pack(
                            "<QIIIIB7sQI20s",
                            out_tid,
                            new_root,
                            new_exefs,
                            new_romfs,
                            pkg["version"],
                            sub_kind,
                            pkg["pad7"],
                            new_meta_at,
                            meta_sz,
                            pkg["pad20"],
                        )
                    )

                print(f"  copied {copied_bytes / (1024**2):.2f} MiB of file data from Program {prog_idx}")

            dir_base += sp.ndirs
            file_base += sp.nfiles
            child_base = len(new_children)
            pool_base = len(new_pool)

        # 3. Assemble and write new TOC
        new_dirs_off = 0x30 + 0x40 * total_new_pkgs
        new_files_off = new_dirs_off + 0x18 * total_new_dirs
        new_ch_off = new_files_off + 0x50 * total_new_files
        new_pool_at = new_ch_off + 4 * len(new_children)

        new_toc = bytearray()
        new_toc.extend(
            struct.pack(
                "<4sIQQQQQ",
                TOC_MAGIC,
                total_new_pkgs,
                total_new_dirs,
                total_new_files,
                new_pool_at,
                len(new_pool),
                0,
            )
        )
        new_toc.extend(new_pkgs_raw)
        new_toc.extend(new_dirs_raw)
        new_toc.extend(new_files_raw)
        new_toc.extend(struct.pack(f"<{len(new_children)}I", *new_children))
        new_toc.extend(new_pool)

        write_pad16()
        new_toc_off = cur
        fp.write(new_toc)
        cur += len(new_toc)
        fp.flush()
        os.fsync(fp.fileno())

        # 4. Atomically update the 128-byte NUP header last
        new_toc_sha = hashlib.sha256(new_toc).digest()
        new_hdr = bytearray(base_parsed.header)
        struct.pack_into("<QQ", new_hdr, 0x08, new_toc_off, len(new_toc))
        new_hdr[0x18:0x38] = new_toc_sha
        struct.pack_into("<I", new_hdr, 0x48, total_new_pkgs)

        fp.seek(0)
        fp.write(new_hdr)
        fp.flush()
        os.fsync(fp.fileno())
    except BaseException:
        # Roll back appended bytes in-place, or remove temporary output file without touching any input
        if in_place:
            try:
                fp.truncate(orig_size)
                fp.flush()
            except OSError:
                pass
        fp.close()
        if tmp_path is not None and os.path.exists(tmp_path):
            try:
                os.remove(tmp_path)
            except OSError:
                pass
        raise
    else:
        fp.close()

    # 5. Full self-verification (before atomically replacing target_path when -o was used)
    print("Verifying merged NUP integrity...")
    try:
        verify_nup(work_path)
        if tmp_path is not None:
            os.replace(tmp_path, target_path)
            tmp_path = None
    except BaseException:
        if tmp_path is not None and os.path.exists(tmp_path):
            try:
                os.remove(tmp_path)
            except OSError:
                pass
        raise

    # 6. In-place mode: rename base file so it clearly shows all embedded programs (e.g. [Program0+1].nup)
    final_path = target_path
    if in_place and not no_rename:
        all_progs = {0}
        for pkg in base_parsed.packages:
            if is_subprogram_pkg(pkg, base_family):
                all_progs.add(pkg["resolved_title"] & 0xFF)
        for prog_idx, _, _, _, _ in subs:
            all_progs.add(prog_idx)
        renamed = build_merged_filename(target_path, sorted(all_progs))
        if not paths_refer_to_same_file(renamed, target_path):
            if os.path.exists(renamed):
                print(f"Note: did not rename to {renamed} (file already exists)")
            else:
                os.rename(target_path, renamed)
                final_path = renamed
                print(f"Renamed: {os.path.basename(target_path)} -> {os.path.basename(final_path)}")

    dt = time.time() - t0
    print(f"DONE in {dt:.2f}s! Output: {final_path} ({cur / (1024**3):.2f} GiB, {total_new_pkgs} packages)")
    inspect_nup(final_path)


def remove_subprograms(
    nup_path: str,
    remove_spec: str,
    output_path: str | None,
    no_rename: bool = False,
) -> None:
    """Remove one or more embedded sub-programs (Program 1..N) from a NUP file."""
    t0 = time.time()
    spec = remove_spec.strip().lower()
    remove_all = spec == "all"
    target_indices: set[int] = set()
    if not remove_all:
        for tok in spec.split(","):
            tok = tok.strip()
            if not tok:
                continue
            try:
                val = int(tok, 10)
            except ValueError:
                raise SystemExit(f"Error: invalid program index '{tok}' in --remove (use e.g. '1', '1,2', or 'all').")
            if val <= 0 or val > 255:
                raise SystemExit(f"Error: cannot remove Program {val} (only sub-programs 1..255 can be removed).")
            target_indices.add(val)
        if not target_indices:
            raise SystemExit("Error: --remove requires at least one program index (e.g. '1', '1,2', or 'all').")

    with NupReader(nup_path) as r:
        input_parts = list(r.part_paths)
        p = ParsedNup(r)
        base_tid = p.primary_title()
        base_family = base_tid & ~0x8FF

        kept_pkgs = []
        removed_pkgs = []
        for pkg in p.packages:
            sub = is_subprogram_pkg(pkg, base_family)
            prog_idx = pkg["resolved_title"] & 0xFF
            if sub and (remove_all or prog_idx in target_indices):
                removed_pkgs.append(pkg)
            else:
                kept_pkgs.append(pkg)

        if not removed_pkgs:
            available = sorted({pkg["resolved_title"] & 0xFF for pkg in p.packages if is_subprogram_pkg(pkg, base_family)})
            avail_str = ", ".join(str(x) for x in available) if available else "none"
            raise SystemExit(f"Error: no matching sub-program(s) found in {nup_path} (embedded sub-programs: {avail_str}).")
        if not kept_pkgs:
            raise SystemExit("Error: refusing to remove all packages from the NUP.")

        # Walk directory trees of all kept packages to find reachable dirs & files
        kept_dir_set: set[int] = set()
        kept_file_set: set[int] = set()
        stack: list[int] = []
        for pkg in kept_pkgs:
            for root_d in (pkg["root"], pkg["exefs"], pkg["romfs"]):
                if root_d != NONE_U32 and root_d < p.ndirs and root_d not in kept_dir_set:
                    kept_dir_set.add(root_d)
                    stack.append(root_d)
        while stack:
            d_idx = stack.pop()
            _, _, first, count, _, _ = p.dirs[d_idx]
            for i in range(count):
                node = p.children[first + i]
                if node < p.ndirs:
                    if node not in kept_dir_set:
                        kept_dir_set.add(node)
                        stack.append(node)
                else:
                    f_idx = node - p.ndirs
                    if f_idx < p.nfiles:
                        kept_file_set.add(f_idx)

        kept_dirs = sorted(kept_dir_set)
        kept_files = sorted(kept_file_set)
        dir_map = {old: new for new, old in enumerate(kept_dirs)}
        file_map = {old: new for new, old in enumerate(kept_files)}

        in_place = output_path is None
        if in_place and p.is_split:
            raise SystemExit("Error: input NUP is split into FAT32 parts; use -o <output.nup> to write a cleaned NUP.")
        if not in_place:
            if os.path.isdir(output_path):
                raise SystemExit(f"Error: -o path is an existing directory: {output_path}")
            if p.is_split:
                for pp in input_parts:
                    if paths_refer_to_same_file(output_path, pp):
                        raise SystemExit(
                            f"Error: -o path ({output_path}) points to a split part of input {nup_path}."
                        )

        rem_str = ", ".join(
            f"Program {pkg['resolved_title'] & 0xFF} (kind={pkg['kind']}, ver={pkg['version']})" for pkg in removed_pkgs
        )
        print(f"Removing: {rem_str}")
        print(f"Keeping:  {len(kept_pkgs)} package(s), {len(kept_dirs)} dir(s), {len(kept_files)} file(s)")

        new_ndirs = len(kept_dirs)
        new_nfiles = len(kept_files)
        new_pool = bytearray()
        intern_cache: dict[bytes, tuple[int, int]] = {}

        def intern_bytes(b: bytes) -> tuple[int, int]:
            hit = intern_cache.get(b)
            if hit is not None:
                return hit
            off = len(new_pool)
            new_pool.extend(b)
            res = (off, len(b))
            intern_cache[b] = res
            return res

        # Build remapped dirs & children
        new_dirs_raw = bytearray()
        new_children: list[int] = []
        for old_d in kept_dirs:
            noff, nlen, first, count, parent, pad4 = p.dirs[old_d]
            name_b = p.pool[noff : noff + nlen]
            n_noff, n_nlen = intern_bytes(name_b)
            n_first = len(new_children)
            for i in range(count):
                node = p.children[first + i]
                if node < p.ndirs:
                    if node in dir_map:
                        new_children.append(dir_map[node])
                else:
                    f_idx = node - p.ndirs
                    if f_idx in file_map:
                        new_children.append(new_ndirs + file_map[f_idx])
            n_count = len(new_children) - n_first
            n_parent = dir_map[parent] if parent in dir_map else NONE_U32
            new_dirs_raw.extend(struct.pack("<IIIII4s", n_noff, n_nlen, n_first, n_count, n_parent, pad4))

        if in_place:
            # Keep existing file & metadata offsets untouched; compute end of all kept data
            max_kept_end = 0x80
            new_files_raw = bytearray()
            for old_f in kept_files:
                noff, nlen, size, at, kept, sha, codec, pad15 = p.files[old_f]
                name_b = p.pool[noff : noff + nlen]
                n_noff, n_nlen = intern_bytes(name_b)
                new_files_raw.extend(struct.pack("<IIQQQ32sB15s", n_noff, n_nlen, size, at, kept, sha, codec, pad15))
                if kept > 0 and at + kept > max_kept_end:
                    max_kept_end = at + kept

            new_pkgs_raw = bytearray()
            for pkg in kept_pkgs:
                n_root = dir_map[pkg["root"]] if pkg["root"] in dir_map else NONE_U32
                n_exefs = dir_map[pkg["exefs"]] if pkg["exefs"] in dir_map else NONE_U32
                n_romfs = dir_map[pkg["romfs"]] if pkg["romfs"] in dir_map else NONE_U32
                if pkg["meta_size"] > 0 and pkg["meta_at"] + pkg["meta_size"] > max_kept_end:
                    max_kept_end = pkg["meta_at"] + pkg["meta_size"]
                new_pkgs_raw.extend(
                    struct.pack(
                        "<QIIIIB7sQI20s",
                        pkg["title"],
                        n_root,
                        n_exefs,
                        n_romfs,
                        pkg["version"],
                        pkg["kind"],
                        pkg["pad7"],
                        pkg["meta_at"],
                        pkg["meta_size"],
                        pkg["pad20"],
                    )
                )

            # Check if any removed payloads lie before max_kept_end (interior dead space)
            dead_bytes = 0
            for old_f in range(p.nfiles):
                if old_f not in kept_file_set:
                    _, _, _, at, kept, _, _, _ = p.files[old_f]
                    if kept > 0 and at < max_kept_end:
                        dead_bytes += kept

            new_npkg = len(kept_pkgs)
            new_pool_at = 0x30 + len(new_pkgs_raw) + len(new_dirs_raw) + len(new_files_raw) + 4 * len(new_children)
            new_toc = bytearray(
                struct.pack("<4sIQQQQQ", TOC_MAGIC, new_npkg, new_ndirs, new_nfiles, new_pool_at, len(new_pool), 0)
            )
            new_toc.extend(new_pkgs_raw)
            new_toc.extend(new_dirs_raw)
            new_toc.extend(new_files_raw)
            new_toc.extend(struct.pack(f"<{len(new_children)}I", *new_children))
            new_toc.extend(new_pool)

            new_toc_off = align16(max_kept_end)
            new_end = new_toc_off + len(new_toc)
            new_toc_sha = hashlib.sha256(new_toc).digest()
            new_hdr = bytearray(p.header)
            struct.pack_into("<QQ", new_hdr, 0x08, new_toc_off, len(new_toc))
            new_hdr[0x18:0x38] = new_toc_sha
            struct.pack_into("<I", new_hdr, 0x48, new_npkg)

            orig_size = p.total_size
            orig_hdr = p.header
            orig_toc_off = p.toc_off
            orig_toc = p.toc
            reclaimed = orig_size - new_end
            target_path = nup_path
        else:
            target_path = output_path

    if in_place:
        print(f"Mode: fast in-place remove + truncate on {target_path}")
        if dead_bytes > 0:
            print(
                f"Note: {dead_bytes / (1024**2):.2f} MiB of removed data sat before kept data; "
                f"use -o <clean.nup> to fully compact interior space."
            )
        fp = open(target_path, "r+b")
        try:
            pad_len = new_toc_off - max_kept_end
            if pad_len > 0:
                fp.seek(max_kept_end)
                fp.write(b"\x00" * pad_len)
            fp.seek(new_toc_off)
            fp.write(new_toc)
            fp.flush()
            os.fsync(fp.fileno())

            fp.seek(0)
            fp.write(new_hdr)
            fp.flush()
            os.fsync(fp.fileno())

            fp.truncate(new_end)
            fp.flush()
            os.fsync(fp.fileno())
        except BaseException:
            # Best-effort restore of original TOC + header
            try:
                fp.seek(orig_toc_off)
                fp.write(orig_toc)
                fp.seek(0)
                fp.write(orig_hdr)
                fp.flush()
            except OSError:
                pass
            fp.close()
            raise
        else:
            fp.close()
        cur = new_end
        if reclaimed >= 0:
            print(f"Reclaimed: {reclaimed / (1024**2):.2f} MiB")
    else:
        tmp_path = make_temp_output_path(target_path)
        print(f"Mode: writing compacted NUP -> {target_path} (via temporary file)")
        fp = open(tmp_path, "wb")
        try:
            with NupReader(nup_path) as sr:
                fp.write(b"\x00" * 0x80)
                cur = 0x80

                def write_pad16_out():
                    nonlocal cur
                    pad = align16(cur) - cur
                    if pad:
                        fp.write(b"\x00" * pad)
                        cur += pad

                new_files_raw = bytearray()
                for old_f in kept_files:
                    noff, nlen, size, orig_at, kept, sha, codec, pad15 = p.files[old_f]
                    name_b = p.pool[noff : noff + nlen]
                    n_noff, n_nlen = intern_bytes(name_b)
                    if kept > 0:
                        write_pad16_out()
                        new_at = cur
                        sr.copy_to(orig_at, kept, fp)
                        cur += kept
                    else:
                        new_at = 0
                    new_files_raw.extend(struct.pack("<IIQQQ32sB15s", n_noff, n_nlen, size, new_at, kept, sha, codec, pad15))

                new_pkgs_raw = bytearray()
                for pkg in kept_pkgs:
                    new_meta_at = 0
                    meta_sz = pkg["meta_size"]
                    if meta_sz > 0:
                        write_pad16_out()
                        new_meta_at = cur
                        sr.copy_to(pkg["meta_at"], meta_sz, fp)
                        cur += meta_sz
                    n_root = dir_map[pkg["root"]] if pkg["root"] in dir_map else NONE_U32
                    n_exefs = dir_map[pkg["exefs"]] if pkg["exefs"] in dir_map else NONE_U32
                    n_romfs = dir_map[pkg["romfs"]] if pkg["romfs"] in dir_map else NONE_U32
                    new_pkgs_raw.extend(
                        struct.pack(
                            "<QIIIIB7sQI20s",
                            pkg["title"],
                            n_root,
                            n_exefs,
                            n_romfs,
                            pkg["version"],
                            pkg["kind"],
                            pkg["pad7"],
                            new_meta_at,
                            meta_sz,
                            pkg["pad20"],
                        )
                    )

                new_npkg = len(kept_pkgs)
                new_pool_at = 0x30 + len(new_pkgs_raw) + len(new_dirs_raw) + len(new_files_raw) + 4 * len(new_children)
                new_toc = bytearray(
                    struct.pack("<4sIQQQQQ", TOC_MAGIC, new_npkg, new_ndirs, new_nfiles, new_pool_at, len(new_pool), 0)
                )
                new_toc.extend(new_pkgs_raw)
                new_toc.extend(new_dirs_raw)
                new_toc.extend(new_files_raw)
                new_toc.extend(struct.pack(f"<{len(new_children)}I", *new_children))
                new_toc.extend(new_pool)

                write_pad16_out()
                new_toc_off = cur
                fp.write(new_toc)
                cur += len(new_toc)

                new_hdr = bytearray(p.header)
                struct.pack_into("<QQ", new_hdr, 0x08, new_toc_off, len(new_toc))
                new_hdr[0x18:0x38] = hashlib.sha256(new_toc).digest()
                struct.pack_into("<I", new_hdr, 0x48, new_npkg)
                fp.seek(0)
                fp.write(new_hdr)
                fp.flush()
                os.fsync(fp.fileno())
        except BaseException:
            fp.close()
            if os.path.exists(tmp_path):
                try:
                    os.remove(tmp_path)
                except OSError:
                    pass
            raise
        else:
            fp.close()

    print("Verifying cleaned NUP integrity...")
    if in_place:
        verify_nup(target_path)
    else:
        try:
            verify_nup(tmp_path)
            os.replace(tmp_path, target_path)
            tmp_path = None
        except BaseException:
            if tmp_path is not None and os.path.exists(tmp_path):
                try:
                    os.remove(tmp_path)
                except OSError:
                    pass
            raise

    final_path = target_path
    if in_place and not no_rename:
        rem_progs = {0}
        for pkg in kept_pkgs:
            if is_subprogram_pkg(pkg, base_family):
                rem_progs.add(pkg["resolved_title"] & 0xFF)
        renamed = build_merged_filename(target_path, sorted(rem_progs))
        if not paths_refer_to_same_file(renamed, target_path):
            if os.path.exists(renamed):
                print(f"Note: did not rename to {renamed} (file already exists)")
            else:
                os.rename(target_path, renamed)
                final_path = renamed
                print(f"Renamed: {os.path.basename(target_path)} -> {os.path.basename(final_path)}")

    dt = time.time() - t0
    print(f"DONE in {dt:.2f}s! Output: {final_path} ({cur / (1024**3):.2f} GiB, {len(kept_pkgs)} packages)")
    inspect_nup(final_path)


def main():
    ap = argparse.ArgumentParser(
        description="Merge multi-program NUP files (Program 0 + Program 1..N) into a single .nup without recompressing."
    )
    ap.add_argument("inputs", nargs="+", help="NUP files (or split .nup.00 / folder) to merge or inspect")
    ap.add_argument("-o", "--output", default=None, help="Output .nup path (omit for fast in-place append to Program 0)")
    ap.add_argument("--inspect", action="store_true", help="Only inspect packages inside the given NUP file(s)")
    ap.add_argument(
        "--remove",
        default=None,
        metavar="LIST",
        help="Remove embedded sub-program(s) from a NUP file (e.g. '1', '1,2', or 'all')",
    )
    ap.add_argument(
        "--kind",
        type=int,
        default=5,
        choices=(0, 3, 5),
        help="Package kind for embedded sub-programs (default: 5 = subprogram)",
    )
    ap.add_argument(
        "--force-family",
        action="store_true",
        help="Allow merging NUPs whose upper 56-bit Title IDs do not match",
    )
    ap.add_argument(
        "--no-rename",
        action="store_true",
        help="Keep original filename in in-place mode instead of updating [Program0] <-> [Program0+1]",
    )
    args = ap.parse_args()

    if args.inspect:
        for p in args.inputs:
            inspect_nup(p)
        return

    if args.remove is not None:
        if len(args.inputs) != 1:
            raise SystemExit("Error: --remove expects exactly 1 input NUP file.")
        remove_subprograms(args.inputs[0], args.remove, args.output, args.no_rename)
        return

    merge_nups(args.inputs, args.output, args.kind, args.force_family, args.no_rename)


if __name__ == "__main__":
    main()
