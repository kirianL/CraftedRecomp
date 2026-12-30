"""Clean-room NUP v1 (unencrypted NX package format) reader.

Follows NUP 1.0-draft specification:
  magic b"NUP\\x01", 0x80-byte superblock, SHA-256-verified TOC, raw (0) and zstd (1) codecs.
Standard library only on Python 3.14+ (uses compression.zstd); falls back to the third-party
`zstandard` module on older Python versions when reading zstd-compressed entries.
"""

from __future__ import annotations

from collections.abc import Iterator
from dataclasses import dataclass
import hashlib
import struct
from pathlib import Path

from . import FormatError
from .storage import FileStorage, Storage

NUP_MAGIC = b"NUP\x01"
TOC_MAGIC = b"TOC\x01"
SUPERBLOCK_SIZE = 0x80
TOC_HEADER_SIZE = 0x30
PACKAGE_SIZE = 0x40
DIR_SIZE = 0x18
FILE_SIZE = 0x50
EXTENT_ALIGN = 16
NO_DIR = 0xFFFFFFFF

KIND_BASE = 0
KIND_UPDATE = 1
KIND_ADDON = 2
MAX_KNOWN_KIND = 4

CODEC_RAW = 0
CODEC_ZSTD = 1


def _decompress_zstd(data: bytes, expected_size: int, name: str) -> bytes:
    try:
        from compression import zstd as stdlib_zstd  # type: ignore[import-not-found]
    except ImportError:
        stdlib_zstd = None
    if stdlib_zstd is not None:
        try:
            out = stdlib_zstd.decompress(data)
        except Exception as e:
            raise FormatError(f"NUP: zstd decompression failed for {name}: {e}") from e
    else:
        try:
            import zstandard  # type: ignore[import-not-found]
        except ImportError as e:
            raise FormatError(
                "zstd decompression requires Python 3.14+ (compression.zstd) or zstandard"
            ) from e
        try:
            out = zstandard.ZstdDecompressor().decompress(data, max_output_size=max(expected_size, 1))
        except Exception as e:
            raise FormatError(f"NUP: zstd decompression failed for {name}: {e}") from e
    if len(out) != expected_size:
        raise FormatError(
            f"NUP: size mismatch for {name} after zstd decompression (got {len(out)}, expected {expected_size})"
        )
    return out


def _validate_entry_name(name: str) -> None:
    if not name or name in (".", "..") or "/" in name or "\\" in name or "\x00" in name:
        raise FormatError(f"NUP: invalid entry name {name!r}")


@dataclass(frozen=True)
class NupPackage:
    title_id: int
    root_dir: int
    exefs_dir: int
    romfs_dir: int
    version: int
    kind: int
    flags: int
    meta_offset: int
    meta_size: int


@dataclass(frozen=True)
class NupDir:
    name: str
    first_child: int
    child_count: int


@dataclass(frozen=True)
class NupFile:
    name: str
    size: int
    extent_offset: int
    extent_size: int
    sha256: bytes
    codec: int
    codec_flags: int


class NupArchive:
    """Validated read-only view over an unencrypted NUP v1 container."""

    def __init__(self, storage: Storage) -> None:
        self.storage = storage
        if storage.size < SUPERBLOCK_SIZE:
            raise FormatError("NUP: file is smaller than the 0x80-byte superblock")

        sb = storage.read(0, SUPERBLOCK_SIZE)
        magic = sb[0x00:0x04]
        if magic != NUP_MAGIC:
            raise FormatError(f"NUP: bad magic {magic!r} (expected {NUP_MAGIC!r})")

        header_size, header_version = struct.unpack_from("<HH", sb, 0x04)
        toc_offset, toc_size = struct.unpack_from("<QQ", sb, 0x08)
        toc_sha256 = sb[0x18:0x38]
        blob_offset, file_size = struct.unpack_from("<QQ", sb, 0x38)
        package_count, flags = struct.unpack_from("<II", sb, 0x48)

        if header_size < SUPERBLOCK_SIZE or header_version < 1:
            raise FormatError(f"NUP: invalid header_size={header_size:#x} header_version={header_version}")
        if flags != 0:
            raise FormatError(f"NUP: unsupported superblock flags {flags:#x}")
        if toc_offset != header_size:
            raise FormatError(f"NUP: toc_offset ({toc_offset:#x}) != header_size ({header_size:#x})")
        if toc_size < TOC_HEADER_SIZE:
            raise FormatError(f"NUP: toc_size ({toc_size:#x}) is smaller than TOC header")
        if blob_offset % EXTENT_ALIGN != 0:
            raise FormatError(f"NUP: blob_offset ({blob_offset:#x}) is not 16-byte aligned")
        if blob_offset < toc_offset + toc_size:
            raise FormatError("NUP: TOC overlaps blob region")
        if file_size != storage.size:
            raise FormatError(f"NUP: file_size ({file_size}) does not match actual size ({storage.size})")
        if package_count < 1:
            raise FormatError("NUP: package_count must be at least 1")
        if toc_offset + toc_size > storage.size:
            raise FormatError("NUP: TOC extends past end of file")

        toc = storage.read(toc_offset, toc_size)
        if hashlib.sha256(toc).digest() != toc_sha256:
            raise FormatError("NUP: TOC SHA-256 verification failed")

        toc_magic, toc_pkg_count, dir_count, file_count, str_off, str_size, _reserved = struct.unpack_from(
            "<4sIQQQQQ", toc, 0
        )
        if toc_magic != TOC_MAGIC:
            raise FormatError(f"NUP: bad TOC magic {toc_magic!r} (expected {TOC_MAGIC!r})")
        if toc_pkg_count != package_count:
            raise FormatError(
                f"NUP: TOC package_count ({toc_pkg_count}) != superblock package_count ({package_count})"
            )

        pkg_off = TOC_HEADER_SIZE
        dirs_off = pkg_off + package_count * PACKAGE_SIZE
        files_off = dirs_off + dir_count * DIR_SIZE
        children_off = files_off + file_count * FILE_SIZE

        if children_off > toc_size:
            raise FormatError("NUP: TOC record tables exceed toc_size")
        if str_off < children_off or str_off > toc_size or str_size > toc_size - str_off:
            raise FormatError("NUP: string pool out of bounds or overlaps TOC tables")
        children_bytes = str_off - children_off
        if children_bytes % 4 != 0:
            raise FormatError("NUP: children array length is not a multiple of 4 bytes")
        child_slot_count = children_bytes // 4

        pool = toc[str_off : str_off + str_size]

        def read_str(offset: int, length: int) -> str:
            if offset > str_size or length > str_size - offset:
                raise FormatError("NUP: string entry out of bounds")
            try:
                return pool[offset : offset + length].decode("utf-8")
            except UnicodeDecodeError as e:
                raise FormatError(f"NUP: invalid UTF-8 string entry: {e}") from e

        self.blob_offset = blob_offset
        self.file_size = file_size
        self.packages: list[NupPackage] = []
        self.dirs: list[NupDir] = []
        self.files: list[NupFile] = []

        for i in range(package_count):
            off = pkg_off + i * PACKAGE_SIZE
            (
                title_id,
                root_dir,
                exefs_dir,
                romfs_dir,
                version,
                kind,
                pkg_flags,
                _r1,
                _r2,
                meta_offset,
                meta_size,
                _r3,
            ) = struct.unpack_from("<QIIIIBBHIQI20s", toc, off)
            if kind > MAX_KNOWN_KIND:
                raise FormatError(f"NUP: unknown package kind {kind}")
            if root_dir >= dir_count:
                raise FormatError(f"NUP: package {i} root_dir ({root_dir}) out of range")
            if exefs_dir != NO_DIR and exefs_dir >= dir_count:
                raise FormatError(f"NUP: package {i} exefs_dir ({exefs_dir}) out of range")
            if romfs_dir != NO_DIR and romfs_dir >= dir_count:
                raise FormatError(f"NUP: package {i} romfs_dir ({romfs_dir}) out of range")
            if meta_size > 0 and (meta_offset < blob_offset or meta_offset > file_size or meta_size > file_size - meta_offset):
                raise FormatError(f"NUP: package {i} meta block out of bounds")
            self.packages.append(
                NupPackage(
                    title_id=title_id,
                    root_dir=root_dir,
                    exefs_dir=exefs_dir,
                    romfs_dir=romfs_dir,
                    version=version,
                    kind=kind,
                    flags=pkg_flags,
                    meta_offset=meta_offset,
                    meta_size=meta_size,
                )
            )

        for i in range(dir_count):
            off = dirs_off + i * DIR_SIZE
            name_off, name_len, first_child, child_count, _r = struct.unpack_from("<IIIIQ", toc, off)
            if first_child > child_slot_count or child_count > child_slot_count - first_child:
                raise FormatError(f"NUP: directory {i} children range out of bounds")
            self.dirs.append(NupDir(name=read_str(name_off, name_len), first_child=first_child, child_count=child_count))

        for i in range(file_count):
            off = files_off + i * FILE_SIZE
            name_off, name_len, size, ext_off, ext_size, digest, codec, codec_flags, _r2, _r3 = struct.unpack_from(
                "<IIQQQ32sBBH12s", toc, off
            )
            name = read_str(name_off, name_len)
            _validate_entry_name(name)
            if codec not in (CODEC_RAW, CODEC_ZSTD):
                raise FormatError(f"NUP: unsupported codec {codec} for {name}")
            if size == 0:
                if ext_size != 0 or codec != CODEC_RAW:
                    raise FormatError(f"NUP: invalid zero-length file record for {name}")
            else:
                if ext_off < blob_offset or ext_off > file_size or ext_size > file_size - ext_off:
                    raise FormatError(f"NUP: extent out of bounds for {name}")
                if ext_off % EXTENT_ALIGN != 0:
                    raise FormatError(f"NUP: extent for {name} is not 16-byte aligned")
                if codec == CODEC_RAW and ext_size != size:
                    raise FormatError(f"NUP: raw extent size ({ext_size}) != file size ({size}) for {name}")
            self.files.append(
                NupFile(
                    name=name,
                    size=size,
                    extent_offset=ext_off,
                    extent_size=ext_size,
                    sha256=digest,
                    codec=codec,
                    codec_flags=codec_flags,
                )
            )

        self.children: tuple[int, ...] = (
            struct.unpack_from(f"<{child_slot_count}I", toc, children_off) if child_slot_count else ()
        )
        total_nodes = dir_count + file_count
        for slot in self.children:
            if slot >= total_nodes:
                raise FormatError(f"NUP: child node id ({slot}) out of range")

    def iter_files(self, dir_idx: int) -> Iterator[tuple[str, NupFile]]:
        if dir_idx == NO_DIR:
            return
        if dir_idx >= len(self.dirs):
            raise FormatError(f"NUP: dir index {dir_idx} out of range")
        dir_count = len(self.dirs)
        visiting: set[int] = set()

        def walk(idx: int, prefix: str) -> Iterator[tuple[str, NupFile]]:
            if idx in visiting:
                raise FormatError("NUP: cycle detected in directory tree")
            visiting.add(idx)
            try:
                d = self.dirs[idx]
                for slot_idx in range(d.first_child, d.first_child + d.child_count):
                    nid = self.children[slot_idx]
                    if nid < dir_count:
                        child = self.dirs[nid]
                        _validate_entry_name(child.name)
                        sub = f"{prefix}/{child.name}" if prefix else child.name
                        yield from walk(nid, sub)
                    else:
                        fnode = self.files[nid - dir_count]
                        _validate_entry_name(fnode.name)
                        rel = f"{prefix}/{fnode.name}" if prefix else fnode.name
                        yield rel, fnode
            finally:
                visiting.remove(idx)

        yield from walk(dir_idx, "")

    def read_file(self, node: NupFile, verify: bool = False) -> bytes:
        if node.size == 0:
            data = b""
        else:
            raw = self.storage.read(node.extent_offset, node.extent_size)
            if len(raw) != node.extent_size:
                raise FormatError(f"NUP: short read for {node.name}")
            if node.codec == CODEC_RAW:
                data = raw
            elif node.codec == CODEC_ZSTD:
                data = _decompress_zstd(raw, node.size, node.name)
            else:
                raise FormatError(f"NUP: unsupported codec {node.codec} for {node.name}")
        if len(data) != node.size:
            raise FormatError(f"NUP: length mismatch for {node.name}")
        if verify and hashlib.sha256(data).digest() != node.sha256:
            raise FormatError(f"NUP: SHA-256 mismatch for {node.name}")
        return data


def is_nup_path(path: Path) -> bool:
    if not path.is_file():
        return False
    if path.suffix.lower() == ".nup":
        return True
    try:
        with path.open("rb") as f:
            return f.read(4) == NUP_MAGIC
    except OSError:
        return False


def open_nup(path: Path) -> tuple[FileStorage, NupArchive]:
    storage = FileStorage(path)
    try:
        return storage, NupArchive(storage)
    except Exception:
        storage.close()
        raise
