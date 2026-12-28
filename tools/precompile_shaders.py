#!/usr/bin/env python3
"""Precompile the game's Maxwell shader stages from the UE4 pak into an indexed pack.

The tool has four stages:
1. Read the clean-room UE4 v4 pak index and locate the pak under --romfs.
2. Scan .uexp entries and GlobalShaderCache-GLSL_SWITCH.bin for embedded zlib shader payloads,
   deduplicate them by code hash, and keep VS, FS, GS and CS stages.
3. Translate the unique stages with persistent CraftedRecomp_xlate --serve children, using
   zero-initialized GfxShaderAnswers, the requested sbuf_align and reduced mode.
4. Write the TKSPB001 pack atomically. Completed entries are appended to <out>.ckpt so an
   interrupted run can continue with --resume.

Usage:
  python tools/precompile_shaders.py --romfs <romfs_dir> --xlate <xlate_exe> --out <out_pack>
      [--workers N] [--sbuf-align 16] [--resume] [--limit N]
"""

from __future__ import annotations

import argparse
import concurrent.futures
import hashlib
import json
import os
import queue
import re
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from concurrent.futures.process import BrokenProcessPool
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

# ---- formats

PACK_MAGIC = b"TKSPB001"
PACK_VERSION = 1
PACK_HEADER_FMT = "<8sIIII64s"
PACK_HEADER_SIZE = struct.calcsize(PACK_HEADER_FMT)  # 88 bytes
PACK_INDEX_FMT = "<32sIIQIIII"
PACK_INDEX_SIZE = struct.calcsize(PACK_INDEX_FMT)  # 64 bytes
PACK_FLAG_REDUCED = 1
PACK_FLAG_ZLIB = 1

CKPT_MAGIC = b"TKSPCKPT"
CKPT_VERSION = 1
CKPT_HEADER_FMT = "<8sII64s"
CKPT_HEADER_SIZE = struct.calcsize(CKPT_HEADER_FMT)  # 80 bytes
CKPT_RECORD_FMT = "<32sIIIIIII"
CKPT_RECORD_SIZE = struct.calcsize(CKPT_RECORD_FMT)  # 60 bytes
CKPT_FLUSH_EVERY = 500

ANSWERS_SIZE = 152
USE_MAGIC = 0x4D554B54  # "TKUM"
USE_VERSION = 1
USE_SIZE = 20

PAK_MAGIC = 0x5A6F12E1
PAK_FOOTER_FMT = "<IIQQ20s"
PAK_FOOTER_SIZE = struct.calcsize(PAK_FOOTER_FMT)  # 44 bytes
PAK_STORED_HEADER_SIZE = 53

STAGE_VS = 0
STAGE_TCS = 1
STAGE_TES = 2
STAGE_GS = 3
STAGE_FS = 4
STAGE_CS = 5
STAGE_NAMES = {STAGE_VS: "vs", STAGE_GS: "gs", STAGE_FS: "ps", STAGE_CS: "cs"}
STAGE_BY_MAGIC = {
    b"LSLGSV": STAGE_VS,
    b"LSLGSP": STAGE_FS,
    b"LSLGSC": STAGE_CS,
    b"LSLGSG": STAGE_GS,
}

CONTROL_SIZE = 0x880
CONTROL_MAGIC = b"\x34\x12\x76\x98"
CODE_SKIP = 0x30

ZLIB_HEADER_RE = re.compile(rb"\x78[\x01\x5e\x9c\xda]")


class PakError(Exception):
    """Raised when a pak file does not match the supported UE4 v4 layout."""


class PrecompileError(Exception):
    """Raised when scanning, translation or pack writing cannot complete."""


# ---- pak v4 reader


def read_fstring(buf: bytes, offset: int) -> tuple[str, int]:
    """Read a UE4 FString (i32 length including NUL, ANSI or UTF-16LE) from buf."""
    if offset + 4 > len(buf):
        raise PakError("truncated FString length")
    n = struct.unpack_from("<i", buf, offset)[0]
    offset += 4
    if n == 0:
        return "", offset
    if n > 0:
        end = offset + n
        if end > len(buf):
            raise PakError("truncated FString data")
        text = buf[offset:end - 1].decode("latin1")
        return text, end
    n = -n
    size = 2 * n
    end = offset + size
    if end > len(buf):
        raise PakError("truncated UTF-16 FString data")
    text = buf[offset:end - 2].decode("utf-16-le")
    return text, end


@dataclass
class PakEntry:
    name: str
    offset: int
    size: int
    usize: int
    method: int
    sha1: bytes
    blocks: list[tuple[int, int]]
    flags: int
    block_size: int


class PakReader:
    """Minimal UE4 v4 pak reader (plaintext stored and zlib-compressed entries)."""

    def __init__(self, path: str | os.PathLike[str]):
        self.path = Path(path)
        if not self.path.is_file():
            raise PakError(f"pak not found: {self.path}")
        with open(self.path, "rb") as f:
            file_size = f.seek(0, os.SEEK_END)
            if file_size < PAK_FOOTER_SIZE:
                raise PakError(f"pak too small: {self.path}")
            f.seek(file_size - PAK_FOOTER_SIZE)
            footer = f.read(PAK_FOOTER_SIZE)
            magic, version, index_offset, index_size, index_hash = struct.unpack(PAK_FOOTER_FMT, footer)
            if magic != PAK_MAGIC:
                raise PakError(f"bad pak footer magic 0x{magic:08X}")
            if version != 4:
                raise PakError(f"unsupported pak version {version}")
            if index_offset + index_size > file_size:
                raise PakError("pak index lies past the end of the file")
            f.seek(index_offset)
            index = f.read(index_size)
        if len(index) != index_size:
            raise PakError("truncated pak index")
        if hashlib.sha1(index).digest() != index_hash:
            raise PakError("pak index SHA-1 mismatch")
        self.mount, self.entries = parse_pak_index(index)

    def open(self):
        return open(self.path, "rb", buffering=0)

    def read_entry(self, entry: PakEntry, f) -> bytes:
        return read_pak_entry(entry, f)


def read_pak_entry(entry: PakEntry, f) -> bytes:
    """Read and decompress one entry from an open binary file handle."""
    if entry.flags != 0:
        raise PakError(f"encrypted pak entry is not supported: {entry.name}")
    if entry.method == 0:
        f.seek(entry.offset + PAK_STORED_HEADER_SIZE)
        data = f.read(entry.size)
        if len(data) != entry.size:
            raise PakError(f"truncated stored entry: {entry.name}")
        return data
    if entry.method == 1:
        if not entry.blocks:
            raise PakError(f"compressed entry has no blocks: {entry.name}")
        parts = []
        for start, end in entry.blocks:
            if end < start:
                raise PakError(f"bad block range in {entry.name}")
            f.seek(start)
            raw = f.read(end - start)
            if len(raw) != end - start:
                raise PakError(f"truncated block in {entry.name}")
            try:
                parts.append(zlib.decompress(raw))
            except zlib.error as exc:
                raise PakError(f"bad zlib block in {entry.name}: {exc}") from exc
        return b"".join(parts)
    raise PakError(f"unsupported pak entry method {entry.method}: {entry.name}")


def parse_pak_index(index: bytes) -> tuple[str, list[PakEntry]]:
    mount, offset = read_fstring(index, 0)
    if offset + 4 > len(index):
        raise PakError("truncated pak entry count")
    count = struct.unpack_from("<i", index, offset)[0]
    offset += 4
    if count < 0:
        raise PakError(f"negative pak entry count {count}")
    entries: list[PakEntry] = []
    for _ in range(count):
        name, offset = read_fstring(index, offset)
        if offset + 28 + 20 > len(index):
            raise PakError("truncated pak entry")
        off, size, usize, method = struct.unpack_from("<QQQI", index, offset)
        offset += 28
        digest = index[offset:offset + 20]
        offset += 20
        blocks: list[tuple[int, int]] = []
        if method != 0:
            if offset + 4 > len(index):
                raise PakError("truncated pak block count")
            block_count = struct.unpack_from("<i", index, offset)[0]
            offset += 4
            if block_count < 0:
                raise PakError("negative pak block count")
            if offset + block_count * 16 > len(index):
                raise PakError("truncated pak block table")
            for _ in range(block_count):
                start, end = struct.unpack_from("<QQ", index, offset)
                offset += 16
                blocks.append((start, end))
        if offset + 5 > len(index):
            raise PakError("truncated pak entry trailer")
        flags = index[offset]
        offset += 1
        block_size = struct.unpack_from("<I", index, offset)[0]
        offset += 4
        entries.append(PakEntry(name, off, size, usize, method, digest, blocks, flags, block_size))
    if offset != len(index):
        raise PakError(f"pak index has {len(index) - offset} trailing bytes")
    return mount, entries


def find_pak(romfs: str | os.PathLike[str]) -> Path:
    root = Path(romfs)
    if not root.is_dir():
        raise PrecompileError(f"romfs directory not found: {root}")
    direct = root / "PJ033" / "Content" / "Paks" / "PJ033-Switch.pak"
    if direct.is_file():
        return direct
    matches = sorted(root.rglob("PJ033-Switch.pak"))
    if matches:
        return matches[0]
    raise PrecompileError(f"PJ033-Switch.pak not found under {root}")


# ---- shader payload extraction


@dataclass
class ShaderStage:
    stage: int
    code_hash: bytes
    control: bytes
    code: bytes

    @property
    def hex_hash(self) -> str:
        return self.code_hash.hex()

    @property
    def c1(self) -> bytes:
        c1_off, length = struct.unpack_from("<II", self.control, 0x700)
        return self.code[c1_off:length]


def compute_code_hash(stage: int, control: bytes, code: bytes) -> bytes:
    """SHA-256 over stage, control, code length, code, c1 length and c1."""
    c1_off, length = struct.unpack_from("<II", control, 0x700)
    c1 = code[c1_off:length]
    h = hashlib.sha256()
    h.update(struct.pack("<I", stage))
    h.update(control)
    h.update(struct.pack("<Q", length))
    h.update(code[:length])
    h.update(struct.pack("<I", len(c1)))
    h.update(c1)
    return h.digest()


def parse_shader_payload(dec: bytes) -> ShaderStage | None:
    if len(dec) < 32:
        return None
    stage = STAGE_BY_MAGIC.get(dec[:6])
    if stage is None:
        return None
    ti = dec.find(CONTROL_MAGIC)
    if ti < 0 or ti + CONTROL_SIZE > len(dec):
        return None
    control = dec[ti:ti + CONTROL_SIZE]
    try:
        c1_off, length = struct.unpack_from("<II", control, 0x700)
    except struct.error:
        return None
    if length == 0 or length > 0x200000 or c1_off > length:
        return None
    ci = ti - 4 - length
    if ci < 0:
        return None
    code = dec[ci:ci + length]
    if len(code) != length:
        return None
    return ShaderStage(stage, compute_code_hash(stage, control, code), control, code)


def iter_shader_payloads(blob: bytes) -> Iterable[ShaderStage]:
    """Find zlib streams inside an entry blob whose decompressed bytes start with LSLG."""
    skip_until = 0
    for match in ZLIB_HEADER_RE.finditer(blob):
        pos = match.start()
        if pos < skip_until:
            continue
        decompressor = zlib.decompressobj()
        parts = []
        try:
            first = blob[pos:pos + 4096]
            out = decompressor.decompress(first)
            read_pos = pos + len(first)
            if len(out) >= 4:
                if out[:4] != b"LSLG":
                    continue
            elif out and not b"LSLG".startswith(out):
                continue
            parts.append(out)
            total = len(out)
            while not decompressor.eof and total < 16_000_000 and read_pos < len(blob):
                chunk = blob[read_pos:read_pos + 65536]
                read_pos += len(chunk)
                more = decompressor.decompress(chunk)
                if more:
                    parts.append(more)
                    total += len(more)
            if not decompressor.eof:
                continue
            used = read_pos - pos - len(decompressor.unused_data)
            dec = b"".join(parts)
            if len(dec) < 32 or dec[:4] != b"LSLG":
                continue
            skip_until = pos + used
            shader = parse_shader_payload(dec)
            if shader is not None:
                yield shader
        except zlib.error:
            continue
        except Exception:
            continue


def is_shader_entry(name: str) -> bool:
    lower = name.lower()
    if lower.endswith(".uexp"):
        return True
    filename = lower.rsplit("/", 1)[-1]
    return filename == "globalshadercache-glsl_switch.bin"


class Progress:
    """Flushed progress lines (SCAN and PRECOMPILE) for the installer."""

    def __init__(self, stream=None, interval: float = 0.25):
        self.stream = stream if stream is not None else sys.stdout
        self.interval = interval
        self._last = {"SCAN": 0.0, "PRECOMPILE": 0.0}
        self._last_line = None
        self._lock = threading.Lock()

    def scan(self, done: int, total: int, force: bool = False) -> None:
        now = time.monotonic()
        line = f"SCAN {done}/{total}"
        with self._lock:
            if not force and done < total and now - self._last["SCAN"] < self.interval:
                return
            self._last["SCAN"] = now
            if line == self._last_line:
                return
            self._last_line = line
            print(line, file=self.stream, flush=True)

    def precompile(self, done: int, total: int, eta: float = 0.0, force: bool = False) -> None:
        now = time.monotonic()
        pct = 100.0 * done / total if total else 100.0
        line = f"PRECOMPILE {done}/{total} {pct:.1f}% ETA {eta:.1f}s"
        with self._lock:
            if not force and done < total and now - self._last["PRECOMPILE"] < self.interval:
                return
            self._last["PRECOMPILE"] = now
            if line == self._last_line:
                return
            self._last_line = line
            print(line, file=self.stream, flush=True)


_SCAN_FD = None
_SCAN_SEEN: set[bytes] | None = None


def _scan_proc_init(pak_path: str) -> None:
    global _SCAN_FD, _SCAN_SEEN
    _SCAN_FD = open(pak_path, "rb", buffering=0)
    _SCAN_SEEN = set()


def _scan_proc_chunk(chunk: list[PakEntry]) -> tuple[int, list[ShaderStage]]:
    global _SCAN_FD, _SCAN_SEEN
    if _SCAN_FD is None or _SCAN_SEEN is None:
        raise PrecompileError("scan worker was not initialized")
    found: list[ShaderStage] = []
    for entry in chunk:
        try:
            blob = read_pak_entry(entry, _SCAN_FD)
        except Exception as exc:
            raise PrecompileError(f"cannot read {entry.name}: {exc}") from exc
        for shader in iter_shader_payloads(blob):
            if shader.code_hash in _SCAN_SEEN:
                continue
            _SCAN_SEEN.add(shader.code_hash)
            found.append(shader)
    return len(chunk), found


def scan_pak_shaders(
    pak_path: str | os.PathLike[str],
    workers: int | None = None,
    progress: Progress | None = None,
    use_processes: bool = True,
) -> list[ShaderStage]:
    """Scan a pak for every unique VS, FS, GS and CS shader stage, sorted by (code_hash, stage)."""
    reader = PakReader(pak_path)
    entries = [e for e in reader.entries if is_shader_entry(e.name)]
    total = len(entries)
    if progress is not None:
        progress.scan(0, total, force=True)
    if workers is None:
        workers = min(12, max(2, os.cpu_count() or 2))
    workers = max(1, min(int(workers), max(1, total)))
    unique: dict[bytes, ShaderStage] = {}
    done = 0
    if entries and use_processes and total > 256 and workers > 1:
        # Large paks spend most of their time in Python-level zlib scanning, so use processes to avoid the GIL.
        chunks = [entries[i:i + 64] for i in range(0, total, 64)]
        try:
            with concurrent.futures.ProcessPoolExecutor(
                    max_workers=workers, initializer=_scan_proc_init, initargs=(str(reader.path),)) as pool:
                futures = [pool.submit(_scan_proc_chunk, chunk) for chunk in chunks]
                for future in concurrent.futures.as_completed(futures):
                    count, found = future.result()
                    done += count
                    for shader in found:
                        unique.setdefault(shader.code_hash, shader)
                    if progress is not None:
                        progress.scan(done, total)
        except (OSError, PermissionError, BrokenProcessPool):
            # Restricted environments may not allow child processes; fall back to threads.
            unique = {}
            done = 0
            use_processes = False
    if entries and not (use_processes and total > 256 and workers > 1):
        lock = threading.Lock()
        thread_local = threading.local()
        handles: list = []
        handles_lock = threading.Lock()

        def get_handle():
            handle = getattr(thread_local, "handle", None)
            if handle is None:
                handle = reader.open()
                thread_local.handle = handle
                with handles_lock:
                    handles.append(handle)
            return handle

        def scan_one(entry: PakEntry) -> None:
            try:
                blob = reader.read_entry(entry, get_handle())
            except Exception as exc:
                raise PrecompileError(f"cannot read {entry.name}: {exc}") from exc
            for shader in iter_shader_payloads(blob):
                if shader.code_hash in unique:
                    continue
                with lock:
                    if shader.code_hash not in unique:
                        unique[shader.code_hash] = shader

        try:
            with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
                futures = [pool.submit(scan_one, entry) for entry in entries]
                try:
                    for future in concurrent.futures.as_completed(futures):
                        future.result()
                        done += 1
                        if progress is not None:
                            progress.scan(done, total)
                except BaseException:
                    for future in futures:
                        future.cancel()
                    raise
        finally:
            with handles_lock:
                for handle in handles:
                    try:
                        handle.close()
                    except OSError:
                        pass
    if progress is not None:
        progress.scan(done, total, force=True)
    return sorted(unique.values(), key=lambda s: (s.code_hash, s.stage))


# ---- payload and pack format


@dataclass
class PackEntry:
    code_hash: bytes
    stage: int
    payload_flags: int
    offset: int
    comp_size: int
    raw_size: int
    spv_size: int
    res_size: int
    use_size: int
    data: bytes


def _encode_xlate_id(xlate_id: str | bytes) -> bytes:
    raw = xlate_id.encode("ascii") if isinstance(xlate_id, str) else bytes(xlate_id)
    if not raw or len(raw) > 64:
        raise PrecompileError("translator identity must be 1 to 64 ASCII bytes")
    return raw.ljust(64, b"\0")


def pack_flags(sbuf_align: int, reduced: bool = True) -> int:
    if not 0 < int(sbuf_align) <= 255:
        raise PrecompileError(f"sbuf_align must be between 1 and 255, got {sbuf_align}")
    return (1 if reduced else 0) | (int(sbuf_align) << 8)


def build_payload(use_bytes: bytes, spv_bytes: bytes, res_json_bytes: bytes) -> bytes:
    return (struct.pack("<II", ANSWERS_SIZE, len(use_bytes)) + bytes(ANSWERS_SIZE) + use_bytes
            + spv_bytes + res_json_bytes)


def split_payload(raw: bytes, spv_size: int, res_size: int) -> dict:
    if len(raw) < 8:
        raise PrecompileError("pack payload is too short")
    answers_size, use_size = struct.unpack_from("<II", raw, 0)
    expected = 8 + answers_size + use_size + spv_size + res_size
    if len(raw) != expected:
        raise PrecompileError(f"pack payload size {len(raw)} does not match header {expected}")
    offset = 8
    answers = raw[offset:offset + answers_size]
    offset += answers_size
    use = raw[offset:offset + use_size]
    offset += use_size
    spv = raw[offset:offset + spv_size]
    offset += spv_size
    res_json = raw[offset:offset + res_size]
    return {
        "answers_size": answers_size,
        "use_size": use_size,
        "answers": answers,
        "use": use,
        "spv": spv,
        "res_json": res_json,
    }


def spirv_io_masks(spv_bytes: bytes) -> tuple[int, int]:
    """Return (input Locations mask, output Locations mask) from SPIR-V."""
    if len(spv_bytes) < 20 or len(spv_bytes) % 4:
        return 0, 0
    word_count = len(spv_bytes) // 4
    if sys.byteorder == "little":
        words = memoryview(spv_bytes).cast("I")
    else:
        words = struct.unpack(f"<{word_count}I", spv_bytes)
    bound = min(words[3], 1 << 20)
    locations = [0] * bound
    in_mask = 0
    out_mask = 0
    i = 5
    while i < word_count:
        header = words[i]
        opcode = header & 0xFFFF
        length = header >> 16
        if length == 0 or i + length > word_count:
            break
        if opcode == 71 and length >= 4:  # OpDecorate
            target = words[i + 1]
            decoration = words[i + 2]
            if decoration == 30 and target < bound:  # Location
                locations[target] = words[i + 3] + 1
        elif opcode == 59 and length >= 4:  # OpVariable
            var_type = words[i + 1]
            var_id = words[i + 2]
            storage = words[i + 3]
            if (storage == 1 or storage == 3) and var_id < bound and var_type < bound:
                loc = locations[var_id] - 1
                if 0 <= loc < 32:
                    if storage == 1:
                        in_mask |= 1 << loc
                    else:
                        out_mask |= 1 << loc
        i += length
    return in_mask, out_mask


def build_use_bytes(spv_bytes: bytes, res_json_bytes: bytes) -> bytes:
    """Build the 20-byte .use mask (TKUM version 1) from the translator's output."""
    try:
        res = json.loads(res_json_bytes.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise PrecompileError(f"invalid translator res.json: {exc}") from exc
    slots = 0
    for key in ("tex_queried", "img_queried"):
        values = res.get(key) or []
        if isinstance(values, list):
            for value in values:
                if isinstance(value, int) and 0 <= value < 32:
                    slots |= 1 << value
    stage_text = res.get("stage", "")
    in_mask, out_mask = spirv_io_masks(spv_bytes)
    attrs = in_mask if stage_text == "vs" else 0
    fouts = (out_mask & 0xFF) if stage_text == "ps" else 0
    return struct.pack("<5I", USE_MAGIC, USE_VERSION, slots, attrs, fouts)


def make_pack_entry(stage: int, code_hash: bytes, use_bytes: bytes, spv_bytes: bytes,
                    res_json_bytes: bytes) -> PackEntry:
    if len(code_hash) != 32:
        raise PrecompileError("code hash must be 32 bytes")
    raw = build_payload(use_bytes, spv_bytes, res_json_bytes)
    data = zlib.compress(raw, 6)
    return PackEntry(
        code_hash=code_hash,
        stage=stage,
        payload_flags=PACK_FLAG_ZLIB,
        offset=0,
        comp_size=len(data),
        raw_size=len(raw),
        spv_size=len(spv_bytes),
        res_size=len(res_json_bytes),
        use_size=len(use_bytes),
        data=data,
    )


def write_pack(path: str | os.PathLike[str], entries: Iterable[PackEntry], xlate_id: str | bytes,
               sbuf_align: int = 16, reduced: bool = True) -> None:
    """Write an indexed zlib pack atomically, sorted by (code_hash, stage)."""
    target = Path(path)
    target.parent.mkdir(parents=True, exist_ok=True)
    items = sorted(list(entries), key=lambda e: (e.code_hash, e.stage))
    seen: set[tuple[bytes, int]] = set()
    for entry in items:
        key = (entry.code_hash, entry.stage)
        if key in seen:
            raise PrecompileError(f"duplicate pack entry {entry.code_hash.hex()}")
        seen.add(key)
    count = len(items)
    flags = pack_flags(sbuf_align, reduced)
    header = struct.pack(PACK_HEADER_FMT, PACK_MAGIC, PACK_VERSION, count, flags, 0, _encode_xlate_id(xlate_id))
    offset = PACK_HEADER_SIZE + PACK_INDEX_SIZE * count
    index_parts = []
    for entry in items:
        if len(entry.code_hash) != 32:
            raise PrecompileError("pack entry code hash must be 32 bytes")
        data = entry.data
        entry.offset = offset
        entry.comp_size = len(data)
        index_parts.append(struct.pack(
            PACK_INDEX_FMT, entry.code_hash, entry.stage, entry.payload_flags, offset, len(data),
            entry.raw_size, entry.spv_size, entry.res_size))
        offset += len(data)
    index = b"".join(index_parts)
    tmp = target.with_name(f"{target.name}.tmp.{os.getpid()}.{threading.get_ident()}")
    try:
        with open(tmp, "wb") as f:
            f.write(header)
            f.write(index)
            for entry in items:
                f.write(entry.data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, target)
    except BaseException:
        try:
            tmp.unlink()
        except OSError:
            pass
        raise


def read_pack_index(path: str | os.PathLike[str]) -> tuple[dict, list[PackEntry]]:
    target = Path(path)
    with open(target, "rb") as f:
        head = f.read(PACK_HEADER_SIZE)
        if len(head) != PACK_HEADER_SIZE:
            raise PrecompileError("pack header is truncated")
        magic, version, count, flags, reserved, xlate_raw = struct.unpack(PACK_HEADER_FMT, head)
        if magic != PACK_MAGIC:
            raise PrecompileError(f"bad pack magic {magic!r}")
        if version != PACK_VERSION:
            raise PrecompileError(f"unsupported pack version {version}")
        index_raw = f.read(PACK_INDEX_SIZE * count)
        if len(index_raw) != PACK_INDEX_SIZE * count:
            raise PrecompileError("pack index is truncated")
        file_size = os.fstat(f.fileno()).st_size
    header = {
        "magic": magic,
        "version": version,
        "count": count,
        "flags": flags,
        "reserved": reserved,
        "xlate_id": xlate_raw,
        "xlate_id_text": xlate_raw.rstrip(b"\0").decode("ascii", "replace"),
        "reduced": bool(flags & PACK_FLAG_REDUCED),
        "sbuf_align": (flags >> 8) & 0xFF,
    }
    entries: list[PackEntry] = []
    previous: tuple[bytes, int] | None = None
    for i in range(count):
        chunk = index_raw[i * PACK_INDEX_SIZE:(i + 1) * PACK_INDEX_SIZE]
        code_hash, stage, pflags, offset, comp_size, raw_size, spv_size, res_size = struct.unpack(PACK_INDEX_FMT, chunk)
        if offset + comp_size > file_size:
            raise PrecompileError(f"pack entry {i} lies past the end of the file")
        if raw_size < 8 + ANSWERS_SIZE or raw_size < 8 + ANSWERS_SIZE + spv_size + res_size:
            raise PrecompileError(f"pack entry {i} has invalid sizes")
        use_size = raw_size - 8 - ANSWERS_SIZE - spv_size - res_size
        if previous is not None and not (previous[0] < code_hash or (previous[0] == code_hash and previous[1] < stage)):
            raise PrecompileError(f"pack index is not sorted at entry {i}")
        previous = (code_hash, stage)
        entries.append(PackEntry(code_hash, stage, pflags, offset, comp_size, raw_size, spv_size, res_size,
                                 use_size, b""))
    return header, entries


def unpack_pack(path: str | os.PathLike[str]) -> tuple[dict, list[dict]]:
    header, entries = read_pack_index(path)
    records = []
    with open(path, "rb") as f:
        for entry in entries:
            if entry.payload_flags & ~PACK_FLAG_ZLIB:
                raise PrecompileError(f"unsupported payload flags 0x{entry.payload_flags:X}")
            f.seek(entry.offset)
            raw = f.read(entry.comp_size)
            if len(raw) != entry.comp_size:
                raise PrecompileError("pack payload is truncated")
            if entry.payload_flags & PACK_FLAG_ZLIB:
                try:
                    raw = zlib.decompress(raw)
                except zlib.error as exc:
                    raise PrecompileError(f"bad zlib payload: {exc}") from exc
            if len(raw) != entry.raw_size:
                raise PrecompileError(f"pack payload size {len(raw)} != index raw_size {entry.raw_size}")
            fields = split_payload(raw, entry.spv_size, entry.res_size)
            record = {
                "code_hash": entry.code_hash,
                "stage": entry.stage,
                "payload_flags": entry.payload_flags,
                "offset": entry.offset,
                "comp_size": entry.comp_size,
                "raw_size": entry.raw_size,
                "spv_size": entry.spv_size,
                "res_size": entry.res_size,
                "use_size": entry.use_size,
                **fields,
            }
            records.append(record)
    return header, records


# ---- checkpoint


class Checkpoint:
    """Append-only checkpoint of translated entries at <out>.ckpt."""

    def __init__(self, path: str | os.PathLike[str], xlate_id: str | bytes, flags: int, resume: bool,
                 flush_every: int = CKPT_FLUSH_EVERY):
        self.path = Path(path)
        self.xlate_id = _encode_xlate_id(xlate_id)
        self.flags = int(flags)
        self.flush_every = int(flush_every)
        self.entries: dict[bytes, PackEntry] = {}
        self._file = None
        self._lock = threading.Lock()
        self._unsynced = 0
        if resume and self.path.exists():
            self._load_existing()
            self._file = open(self.path, "ab")
        else:
            self.path.parent.mkdir(parents=True, exist_ok=True)
            self._file = open(self.path, "wb")
            self._write_header()

    def _write_header(self) -> None:
        self._file.write(struct.pack(CKPT_HEADER_FMT, CKPT_MAGIC, CKPT_VERSION, self.flags, self.xlate_id))
        self._file.flush()

    def _load_existing(self) -> None:
        with open(self.path, "rb") as f:
            head = f.read(CKPT_HEADER_SIZE)
            if len(head) != CKPT_HEADER_SIZE or head[:8] != CKPT_MAGIC:
                raise PrecompileError(f"checkpoint has a bad header: {self.path}")
            _, version, flags, xlate_raw = struct.unpack(CKPT_HEADER_FMT, head)
            if version != CKPT_VERSION:
                raise PrecompileError(f"unsupported checkpoint version {version}: {self.path}")
            if flags != self.flags or xlate_raw != self.xlate_id:
                raise PrecompileError(
                    f"checkpoint {self.path} was made for a different translator or host options; "
                    "delete it or rerun without --resume")
            valid_end = CKPT_HEADER_SIZE
            while True:
                rec = f.read(CKPT_RECORD_SIZE)
                if len(rec) < CKPT_RECORD_SIZE:
                    break
                (code_hash, stage, pflags, comp_size, raw_size, spv_size, res_size,
                 use_size) = struct.unpack(CKPT_RECORD_FMT, rec)
                if comp_size > 256 * 1024 * 1024:
                    break
                data = f.read(comp_size)
                if len(data) != comp_size:
                    break
                expected_raw = 8 + ANSWERS_SIZE + use_size + spv_size + res_size
                if raw_size != expected_raw or use_size != USE_SIZE:
                    break
                entry = PackEntry(code_hash, stage, pflags, 0, comp_size, raw_size, spv_size, res_size,
                                  use_size, data)
                self.entries.setdefault(code_hash, entry)
                valid_end += CKPT_RECORD_SIZE + comp_size
        if valid_end != self.path.stat().st_size:
            with open(self.path, "r+b") as f:
                f.truncate(valid_end)

    def append(self, entry: PackEntry) -> None:
        with self._lock:
            if self._file is None:
                raise PrecompileError("checkpoint is closed")
            record = struct.pack(
                CKPT_RECORD_FMT, entry.code_hash, entry.stage, entry.payload_flags, len(entry.data),
                entry.raw_size, entry.spv_size, entry.res_size, entry.use_size)
            self._file.write(record)
            self._file.write(entry.data)
            self._file.flush()
            self.entries[entry.code_hash] = entry
            self._unsynced += 1
            if self._unsynced >= self.flush_every:
                os.fsync(self._file.fileno())
                self._unsynced = 0

    def close(self, remove: bool = False) -> None:
        with self._lock:
            if self._file is not None:
                try:
                    self._file.flush()
                    os.fsync(self._file.fileno())
                except OSError:
                    pass
                try:
                    self._file.close()
                except OSError:
                    pass
                self._file = None
        if remove:
            try:
                self.path.unlink()
            except FileNotFoundError:
                pass
            except OSError as exc:
                raise PrecompileError(f"cannot remove checkpoint {self.path}: {exc}") from exc


# ---- translator workers


def read_xlate_id(xlate_path: str | os.PathLike[str]) -> bytes:
    exe = Path(xlate_path)
    id_path = exe.with_suffix(".id")
    if not id_path.is_file():
        raise PrecompileError(f"translator identity file not found: {id_path}")
    text = id_path.read_text(encoding="ascii", errors="strict").strip()
    if len(text) != 64:
        raise PrecompileError(f"translator identity must be 64 ASCII hex characters: {id_path}")
    try:
        bytes.fromhex(text)
    except ValueError as exc:
        raise PrecompileError(f"translator identity is not hex: {id_path}") from exc
    return text.encode("ascii")


def build_xlate_job(shader: ShaderStage, code_path: Path, sbuf_align: int) -> dict:
    stage_name = STAGE_NAMES.get(shader.stage)
    if stage_name is None:
        raise PrecompileError(f"stage {shader.stage} is not translated")
    c1_off, length = struct.unpack_from("<II", shader.control, 0x700)
    c1 = shader.code[c1_off:length]
    job = {
        "key": shader.hex_hash,
        "stage": stage_name,
        "debug": False,
        "code": str(code_path),
        "c1": c1.hex(),
        "tex": {},
        "img": {},
        "attr": {},
        "fout": {},
        "shared": 0,
        "sbuf_align": int(sbuf_align),
        "reduced": True,
    }
    if shader.stage == STAGE_CS:
        local = list(struct.unpack_from("<3I", shader.control, 0x748))
        job["local"] = local
    if shader.stage == STAGE_FS and (shader.control[0x718] & 1):
        job["early_fragment_tests"] = True
    return job


class XlateWorker:
    """One persistent CraftedRecomp_xlate --serve child process."""

    def __init__(self, xlate_path: Path, work_dir: Path, out_dir: Path, index: int):
        self.xlate_path = Path(xlate_path)
        self.work_dir = Path(work_dir)
        self.out_dir = Path(out_dir)
        self.index = index
        self.out_dir.mkdir(parents=True, exist_ok=True)
        self.proc: subprocess.Popen | None = None

    def start(self) -> None:
        self.proc = subprocess.Popen(
            [str(self.xlate_path), "--serve"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            encoding="utf-8",
            errors="replace",
            bufsize=1,
        )

    def stop(self) -> None:
        proc = self.proc
        self.proc = None
        if proc is None:
            return
        try:
            if proc.stdin:
                proc.stdin.close()
        except OSError:
            pass
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                pass
        try:
            if proc.stdout:
                proc.stdout.close()
        except OSError:
            pass

    def _restart(self) -> None:
        self.stop()
        self.start()

    def translate(self, shader: ShaderStage, sbuf_align: int) -> tuple[bytes, bytes]:
        if self.proc is None or self.proc.poll() is not None:
            self._restart()
        hex_hash = shader.hex_hash
        skip = 0 if shader.stage == STAGE_CS else CODE_SKIP
        if len(shader.code) <= skip:
            raise PrecompileError(f"shader code is too short for stage {shader.stage}: {hex_hash}")
        code_path = self.work_dir / f"{hex_hash}.code"
        spv_path = self.out_dir / f"{hex_hash}.spv"
        res_path = self.out_dir / f"{hex_hash}.res.json"
        code_path.write_bytes(shader.code[skip:])
        job = build_xlate_job(shader, code_path, sbuf_align)
        request = json.dumps({"job": job, "out": str(self.out_dir)}, separators=(",", ":")) + "\n"
        try:
            reply = None
            for attempt in range(2):
                try:
                    if self.proc is None or self.proc.poll() is not None:
                        self._restart()
                    assert self.proc is not None and self.proc.stdin is not None and self.proc.stdout is not None
                    self.proc.stdin.write(request)
                    self.proc.stdin.flush()
                    line = self.proc.stdout.readline()
                    if not line:
                        raise EOFError("translator closed stdout")
                    reply = line.strip()
                    break
                except (BrokenPipeError, OSError, EOFError):
                    if attempt == 1:
                        raise PrecompileError(f"translator process failed for {hex_hash}")
                    self._restart()
            assert reply is not None
            parts = reply.split(" ", 2)
            if len(parts) < 2 or parts[0] != "ok" or parts[1] != hex_hash:
                raise PrecompileError(f"translator failed for {hex_hash} ({STAGE_NAMES[shader.stage]}): {reply}")
            try:
                spv = spv_path.read_bytes()
                res = res_path.read_bytes()
            except OSError as exc:
                raise PrecompileError(f"translator output missing for {hex_hash}: {exc}") from exc
            if not spv or not res:
                raise PrecompileError(f"translator output is empty for {hex_hash}")
            return spv, res
        finally:
            for path in (code_path, spv_path, res_path):
                try:
                    path.unlink()
                except OSError:
                    pass


class XlateWorkerFactory:
    def __init__(self, xlate_path: str | os.PathLike[str]):
        self.xlate_path = Path(xlate_path)

    def create_worker(self, work_dir: Path, out_dir: Path, index: int):
        return XlateWorker(self.xlate_path, work_dir, out_dir, index)


# ---- orchestration


def default_workers() -> int:
    return min(8, max(2, (os.cpu_count() or 4) - 2))


def run_precompile(
    shaders: list[ShaderStage],
    out_path: str | os.PathLike[str],
    xlate_id: str | bytes,
    workers: int | None = None,
    sbuf_align: int = 16,
    reduced: bool = True,
    resume: bool = False,
    worker_factory=None,
    xlate: str | os.PathLike[str] | None = None,
    progress: Progress | None = None,
    checkpoint_flush: int = CKPT_FLUSH_EVERY,
) -> int:
    if worker_factory is None:
        if xlate is None:
            raise PrecompileError("worker_factory or xlate is required")
        worker_factory = XlateWorkerFactory(xlate)
    if workers is None:
        workers = default_workers()
    return _run_jobs(
        shaders=shaders,
        out_path=out_path,
        xlate_id=xlate_id,
        workers=workers,
        sbuf_align=sbuf_align,
        reduced=reduced,
        resume=resume,
        worker_factory=worker_factory,
        progress=progress or Progress(),
        checkpoint_flush=checkpoint_flush,
    )


def precompile(
    romfs: str | os.PathLike[str],
    xlate: str | os.PathLike[str],
    out: str | os.PathLike[str],
    workers: int | None = None,
    sbuf_align: int = 16,
    resume: bool = False,
    limit: int | None = None,
    progress: Progress | None = None,
    worker_factory=None,
    scan_workers: int | None = None,
) -> int:
    if not 0 < int(sbuf_align) <= 255:
        raise PrecompileError(f"sbuf_align must be between 1 and 255, got {sbuf_align}")
    xlate_path = Path(xlate)
    xlate_id = read_xlate_id(xlate_path)
    if limit is not None and limit < 0:
        raise PrecompileError(f"limit must be 0 or more, got {limit}")
    pak = find_pak(romfs)
    progress = progress or Progress()
    shaders = scan_pak_shaders(pak, workers=scan_workers, progress=progress)
    shaders.sort(key=lambda s: (s.code_hash, s.stage))
    if limit is not None:
        shaders = shaders[:limit]
    factory = worker_factory or XlateWorkerFactory(xlate_path)
    return _run_jobs(
        shaders=shaders,
        out_path=out,
        xlate_id=xlate_id,
        workers=workers if workers is not None else default_workers(),
        sbuf_align=sbuf_align,
        reduced=True,
        resume=resume,
        worker_factory=factory,
        progress=progress,
    )


def _run_jobs(
    shaders: list[ShaderStage],
    out_path: str | os.PathLike[str],
    xlate_id: str | bytes,
    workers: int,
    sbuf_align: int,
    reduced: bool,
    resume: bool,
    worker_factory,
    progress: Progress,
    checkpoint_flush: int = CKPT_FLUSH_EVERY,
) -> int:
    if workers < 1:
        raise PrecompileError(f"workers must be at least 1, got {workers}")
    flags = pack_flags(sbuf_align, reduced)
    target = Path(out_path)
    target.parent.mkdir(parents=True, exist_ok=True)
    checkpoint_path = target.with_name(target.name + ".ckpt")
    checkpoint = Checkpoint(checkpoint_path, xlate_id, flags, resume, checkpoint_flush)
    targets = sorted(shaders, key=lambda s: (s.code_hash, s.stage))
    pending: list[ShaderStage] = []
    for shader in targets:
        existing = checkpoint.entries.get(shader.code_hash)
        if existing is not None and existing.stage == shader.stage:
            continue
        pending.append(shader)
    total = len(targets)
    done = total - len(pending)
    progress.precompile(done, total, 0.0, force=True)

    errors: list[tuple[ShaderStage, BaseException]] = []
    stop_event = threading.Event()
    work_lock = threading.Lock()
    start_time = time.monotonic()
    translated = 0

    def note_error(shader: ShaderStage, exc: BaseException) -> None:
        with work_lock:
            errors.append((shader, exc))
            stop_event.set()

    def worker_loop(index: int, worker, work_dir: Path, out_dir: Path) -> None:
        nonlocal done, translated
        try:
            while not stop_event.is_set():
                try:
                    shader = work_queue.get_nowait()
                except queue.Empty:
                    break
                try:
                    spv, res_json = worker.translate(shader, sbuf_align)
                    use_bytes = build_use_bytes(spv, res_json)
                    entry = make_pack_entry(shader.stage, shader.code_hash, use_bytes, spv, res_json)
                    checkpoint.append(entry)
                    with work_lock:
                        translated += 1
                        done += 1
                        elapsed = time.monotonic() - start_time
                        rate = translated / elapsed if translated > 0 and elapsed > 0 else 0.0
                        remaining = max(0, total - done)
                        eta = remaining / rate if rate > 0 else 0.0
                        progress.precompile(done, total, eta, force=(done >= total))
                except BaseException as exc:
                    note_error(shader, exc)
        finally:
            try:
                worker.stop()
            except BaseException:
                pass

    try:
        if pending:
            work_queue: queue.Queue[ShaderStage] = queue.Queue()
            for shader in pending:
                work_queue.put(shader)
            worker_count = max(1, min(workers, len(pending)))
            with tempfile.TemporaryDirectory(prefix="crafted_precompile_") as tmp:
                work_dir = Path(tmp)
                threads = []
                for index in range(worker_count):
                    out_dir = work_dir / "out" / str(index)
                    try:
                        worker = worker_factory.create_worker(work_dir, out_dir, index)
                    except BaseException as exc:
                        note_error(pending[0], exc)
                        break
                    thread = threading.Thread(
                        target=worker_loop,
                        args=(index, worker, work_dir, out_dir),
                        name=f"precompile-{index}",
                        daemon=True,
                    )
                    threads.append(thread)
                for thread in threads:
                    thread.start()
                for thread in threads:
                    thread.join()
        if errors:
            shader, exc = errors[0]
            raise PrecompileError(
                f"stopped at shader {shader.hex_hash} (stage {shader.stage}): {exc}")
        missing = [s for s in targets
                   if (s.code_hash not in checkpoint.entries or checkpoint.entries[s.code_hash].stage != s.stage)]
        if missing:
            raise PrecompileError(f"{len(missing)} shaders were not translated")
        entries = [checkpoint.entries[s.code_hash] for s in targets]
        write_pack(target, entries, xlate_id, sbuf_align, reduced)
        checkpoint.close()
        try:
            checkpoint_path.unlink()
        except FileNotFoundError:
            pass
        except OSError as exc:
            raise PrecompileError(f"cannot remove checkpoint {checkpoint_path}: {exc}") from exc
        progress.precompile(total, total, 0.0, force=True)
        return total
    except BaseException:
        try:
            checkpoint.close()
        except BaseException:
            pass
        raise


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Precompile UE4 pak Maxwell shaders into a TKSPB001 pack.")
    parser.add_argument("--romfs", required=True, type=Path, help="extracted romfs directory")
    parser.add_argument("--xlate", required=True, type=Path, help="CraftedRecomp_xlate executable")
    parser.add_argument("--out", required=True, type=Path, help="output shader pack path")
    parser.add_argument("--workers", type=int, default=None,
                        help="parallel translator workers (default min(8, max(2, cpu_count - 2)))")
    parser.add_argument("--sbuf-align", type=int, default=16, help="storage buffer alignment option (default 16)")
    parser.add_argument("--resume", action="store_true", help="continue from <out>.ckpt when present")
    parser.add_argument("--limit", type=int, default=None, help="translate only the first N unique shaders")
    args = parser.parse_args(argv)
    try:
        precompile(
            romfs=args.romfs,
            xlate=args.xlate,
            out=args.out,
            workers=args.workers,
            sbuf_align=args.sbuf_align,
            resume=args.resume,
            limit=args.limit,
        )
    except KeyboardInterrupt:
        print("precompile_shaders: interrupted; checkpoint kept", file=sys.stderr)
        return 130
    except (PakError, PrecompileError, OSError, ValueError, zlib.error) as exc:
        print(f"precompile_shaders: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
