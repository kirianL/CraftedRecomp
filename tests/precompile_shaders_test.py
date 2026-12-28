"""Unit and integration checks for tools/precompile_shaders.py. Standard library only."""

from __future__ import annotations

import hashlib
import io
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import precompile_shaders as ps  # noqa: E402

STAGE_MAGIC = {
    ps.STAGE_VS: b"LSLGSV",
    ps.STAGE_FS: b"LSLGSP",
    ps.STAGE_CS: b"LSLGSC",
    ps.STAGE_GS: b"LSLGSG",
}


def fstring(text: str) -> bytes:
    raw = text.encode("latin1")
    return struct.pack("<i", len(raw) + 1) + raw + b"\0"


def make_shader_payload(stage: int, tag: str) -> dict:
    """Build one synthetic decompressed Maxwell payload plus its embedded zlib stream."""
    magic = STAGE_MAGIC[stage]
    code_len = 0x70 if stage != ps.STAGE_CS else 0x40
    code = bytearray((i * 37 + len(tag) + stage) & 0xFF for i in range(code_len))
    if stage != ps.STAGE_CS:
        code[0:4] = b"\x78\x56\x34\x12"
    marker = tag.encode("ascii")
    code[8:8 + len(marker)] = marker
    c1 = bytes((0xA0 + i + stage) & 0xFF for i in range(16))
    code = bytes(code) + c1
    c1_off = len(code) - len(c1)
    control = bytearray(ps.CONTROL_SIZE)
    control[0:4] = ps.CONTROL_MAGIC
    struct.pack_into("<II", control, 0x700, c1_off, len(code))
    if stage == ps.STAGE_CS:
        struct.pack_into("<3I", control, 0x748, 8, 4, 1)
        struct.pack_into("<I", control, 0x754, 1024)
    if stage == ps.STAGE_FS:
        control[0x718] = 1
    control = bytes(control)
    prefix = magic + b"SYNTHETIC-" + marker + b"-HEADER"
    dec = prefix + code + b"\0\0\0\0" + control
    assert dec.find(ps.CONTROL_MAGIC) == len(prefix) + len(code) + 4
    digest = ps.compute_code_hash(stage, control, code)
    return {
        "stage": stage,
        "code": code,
        "control": control,
        "hash": digest,
        "hash_hex": digest.hex(),
        "dec": dec,
        "stream": zlib.compress(dec, 6),
    }


def build_synthetic_pak(path: Path, entries: list[tuple[str, bytes, int]]) -> None:
    """Write a UE4 v4 pak with entries as (name, uncompressed data, method 0 stored or 1 zlib)."""
    index_entries = []
    with open(path, "wb") as f:
        for name, data, method in entries:
            offset = f.tell()
            digest = hashlib.sha1(data).digest()
            if method == 0:
                header = struct.pack("<QQQI20sBI", offset, len(data), len(data), 0, digest, 0, 0)
                f.write(header)
                f.write(data)
                index_entry = {
                    "name": name, "offset": offset, "size": len(data), "usize": len(data),
                    "method": 0, "hash": digest, "blocks": [], "flags": 0, "block_size": 0,
                }
            elif method == 1:
                block_size = 4096
                chunks = [data[i:i + block_size] for i in range(0, len(data), block_size)] or [b""]
                compressed = [zlib.compress(chunk, 6) for chunk in chunks]
                header_size = ps.PAK_STORED_HEADER_SIZE + 4 + 16 * len(compressed)
                header_start = f.tell()
                f.write(b"\0" * header_size)
                blocks = []
                for chunk in compressed:
                    start = f.tell()
                    f.write(chunk)
                    end = f.tell()
                    blocks.append((start, end))
                end_of_blocks = f.tell()
                size = sum(end - start for start, end in blocks)
                header = struct.pack("<QQQI20sI", header_start, size, len(data), 1, digest, len(blocks))
                header += b"".join(struct.pack("<QQ", start, end) for start, end in blocks)
                header += struct.pack("<BI", 0, block_size)
                assert len(header) == header_size
                f.seek(header_start)
                f.write(header)
                f.seek(end_of_blocks)
                index_entry = {
                    "name": name, "offset": header_start, "size": size, "usize": len(data),
                    "method": 1, "hash": digest, "blocks": blocks, "flags": 0, "block_size": block_size,
                }
            else:
                raise ValueError(f"bad method {method}")
            index_entries.append(index_entry)
        index_offset = f.tell()
        index = fstring("../../../") + struct.pack("<i", len(index_entries))
        parts = [index]
        for entry in index_entries:
            parts.append(fstring(entry["name"]))
            parts.append(struct.pack("<QQQI", entry["offset"], entry["size"], entry["usize"], entry["method"]))
            parts.append(entry["hash"])
            if entry["method"] != 0:
                parts.append(struct.pack("<i", len(entry["blocks"])))
                for start, end in entry["blocks"]:
                    parts.append(struct.pack("<QQ", start, end))
            parts.append(struct.pack("<BI", entry["flags"], entry["block_size"]))
        index = b"".join(parts)
        f.write(index)
        f.write(struct.pack("<IIQQ20s", ps.PAK_MAGIC, 4, index_offset, len(index), hashlib.sha1(index).digest()))


def minimal_spirv(in_location: int | None = None, out_location: int | None = None) -> bytes:
    words = [0x07230203, 0x00010000, 0, 10, 0]
    if in_location is not None:
        words += [(4 << 16) | 71, 1, 30, in_location]
        words += [(4 << 16) | 59, 2, 1, 1]
    if out_location is not None:
        words += [(4 << 16) | 71, 5, 30, out_location]
        words += [(4 << 16) | 59, 2, 5, 3]
    return struct.pack(f"<{len(words)}I", *words)


class FakeWorkerFactory:
    def __init__(self, fail_after: int | None = None, marker: str = "run1"):
        self.fail_after = fail_after
        self.marker = marker
        self.calls: list[bytes] = []
        self.lock = threading.Lock()

    def create_worker(self, work_dir: Path, out_dir: Path, index: int):
        return FakeWorker(self)

    def record_call(self, shader: ps.ShaderStage) -> str:
        with self.lock:
            if self.fail_after is not None and len(self.calls) >= self.fail_after:
                raise RuntimeError("simulated translator failure")
            self.calls.append(shader.code_hash)
            return self.marker


class FakeWorker:
    def __init__(self, factory: FakeWorkerFactory):
        self.factory = factory

    def translate(self, shader: ps.ShaderStage, sbuf_align: int) -> tuple[bytes, bytes]:
        marker = self.factory.record_call(shader)
        spv = minimal_spirv(in_location=1 if shader.stage == ps.STAGE_VS else None,
                             out_location=2 if shader.stage == ps.STAGE_FS else None)
        res = json.dumps({
            "key": shader.hex_hash,
            "stage": ps.STAGE_NAMES[shader.stage],
            "tex_queried": [0, 31, 40] if shader.stage == ps.STAGE_FS else [],
            "img_queried": [4] if shader.stage == ps.STAGE_FS else [],
            "notes": [marker, str(sbuf_align)],
        }).encode("utf-8")
        return spv, res

    def stop(self) -> None:
        pass


class PrecompileShadersTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)

    def make_synthetic_pak(self) -> tuple[Path, dict]:
        shaders = {
            "vs": make_shader_payload(ps.STAGE_VS, "vs-one"),
            "fs": make_shader_payload(ps.STAGE_FS, "fs-one"),
            "gs": make_shader_payload(ps.STAGE_GS, "gs-one"),
            "cs": make_shader_payload(ps.STAGE_CS, "cs-one"),
        }
        no_shader_stream = zlib.compress(b"NOTLSLG" + bytes(range(32)), 6)
        uexp_a = (b"PREFIX" + shaders["vs"]["stream"] + b"MIDDLE" + shaders["fs"]["stream"] + b"SUFFIX")
        uexp_b = (b"STORED-ENTRY" + shaders["fs"]["stream"] + shaders["gs"]["stream"] + no_shader_stream)
        gsc = b"GLOBAL" + shaders["cs"]["stream"] + shaders["vs"]["stream"]
        ignored_uasset = b"UASSET" + shaders["cs"]["stream"]
        entries = [
            ("PJ033/Content/Assets/Materials/M_Test.uexp", uexp_a, 1),
            ("PJ033/Content/Assets/Materials/M_Dup.uexp", uexp_b, 0),
            ("Engine/GlobalShaderCache-GLSL_SWITCH.bin", gsc, 1),
            ("PJ033/Content/Assets/Materials/M_Test.uasset", ignored_uasset, 0),
        ]
        romfs = self.tmp / "romfs"
        pak = romfs / "PJ033" / "Content" / "Paks" / "PJ033-Switch.pak"
        pak.parent.mkdir(parents=True, exist_ok=True)
        build_synthetic_pak(pak, entries)
        return pak, {"shaders": shaders, "entries": entries}

    def test_pak_v4_reader_and_scan(self):
        pak, info = self.make_synthetic_pak()
        romfs = self.tmp / "romfs"
        self.assertEqual(ps.find_pak(romfs), pak)
        reader = ps.PakReader(pak)
        self.assertEqual(reader.mount, "../../../")
        self.assertEqual(len(reader.entries), 4)
        by_name = {entry.name: entry for entry in reader.entries}
        for name, data, method in info["entries"]:
            entry = by_name[name]
            self.assertEqual(entry.method, method)
            self.assertEqual(entry.usize, len(data))
            with reader.open() as f:
                self.assertEqual(reader.read_entry(entry, f), data)
        self.assertEqual(by_name["PJ033/Content/Assets/Materials/M_Test.uexp"].blocks[0][0] > 0, True)

        lines = io.StringIO()
        progress = ps.Progress(stream=lines, interval=0.0)
        shaders = ps.scan_pak_shaders(pak, workers=2, progress=progress)
        self.assertEqual(len(shaders), 4)
        self.assertEqual({s.stage for s in shaders}, {ps.STAGE_VS, ps.STAGE_FS, ps.STAGE_GS, ps.STAGE_CS})
        self.assertEqual([(s.code_hash, s.stage) for s in shaders],
                         sorted((s.code_hash, s.stage) for s in shaders))
        expected = {(s["stage"], s["hash"]): s for s in info["shaders"].values()}
        for shader in shaders:
            item = expected[(shader.stage, shader.code_hash)]
            self.assertEqual(shader.control, item["control"])
            self.assertEqual(shader.code, item["code"])
            c1_off, length = struct.unpack_from("<II", shader.control, 0x700)
            self.assertEqual(shader.c1, item["code"][c1_off:length])
        text = lines.getvalue().splitlines()
        self.assertEqual(text[0], "SCAN 0/3")
        self.assertTrue(any(line.startswith("SCAN ") and line.endswith("/3") for line in text))

        bad = self.tmp / "bad.pak"
        bad.write_bytes(b"\0" * 128)
        with self.assertRaises(ps.PakError):
            ps.PakReader(bad)
        with self.assertRaises(ps.PrecompileError):
            ps.find_pak(self.tmp / "missing_romfs")

    def test_pack_roundtrip_sorting_and_zlib(self):
        xlate_id = "a1" * 32
        h_a = bytes([0x11]) * 32
        h_b = bytes([0x22]) * 32
        use_b = b"U" * 20
        use_cs = b"V" * 20
        use_vs = b"W" * 20
        entries = [
            ps.make_pack_entry(ps.STAGE_FS, h_b, use_b, b"spv-b" * 100, b'{"key":"b","stage":"ps"}'),
            ps.make_pack_entry(ps.STAGE_CS, h_a, use_cs, b"spv-cs" * 80, b'{"key":"a","stage":"cs"}'),
            ps.make_pack_entry(ps.STAGE_VS, h_a, use_vs, b"spv-vs" * 60, b'{"key":"a","stage":"vs"}'),
        ]
        out = self.tmp / "sub" / "shader.pack"
        ps.write_pack(out, entries, xlate_id, sbuf_align=16, reduced=True)
        raw_file = out.read_bytes()
        header = struct.unpack_from(ps.PACK_HEADER_FMT, raw_file, 0)
        self.assertEqual(len(raw_file[:ps.PACK_HEADER_SIZE]), 88)
        magic, version, count, flags, reserved, xid = header
        self.assertEqual(magic, b"TKSPB001")
        self.assertEqual(version, 1)
        self.assertEqual(count, 3)
        self.assertEqual(flags, 1 | (16 << 8))
        self.assertEqual(reserved, 0)
        self.assertEqual(xid, xlate_id.encode("ascii"))
        self.assertEqual((flags >> 8) & 0xFF, 16)

        parsed_header, records = ps.unpack_pack(out)
        self.assertEqual(parsed_header["magic"], b"TKSPB001")
        self.assertEqual(parsed_header["xlate_id_text"], xlate_id)
        self.assertEqual(parsed_header["sbuf_align"], 16)
        self.assertTrue(parsed_header["reduced"])
        keys = [(rec["code_hash"], rec["stage"]) for rec in records]
        self.assertEqual(keys, [(h_a, ps.STAGE_VS), (h_a, ps.STAGE_CS), (h_b, ps.STAGE_FS)])
        self.assertEqual(records[0]["use"], use_vs)
        self.assertEqual(records[0]["spv"], b"spv-vs" * 60)
        self.assertEqual(records[0]["res_json"], b'{"key":"a","stage":"vs"}')
        self.assertEqual(len(records[0]["answers"]), ps.ANSWERS_SIZE)
        self.assertEqual(records[0]["answers"], bytes(ps.ANSWERS_SIZE))
        self.assertEqual(records[0]["use_size"], 20)
        expected_offset = 88 + 3 * 64
        for rec in records:
            self.assertEqual(rec["offset"], expected_offset)
            self.assertEqual(rec["payload_flags"], 1)
            comp = raw_file[rec["offset"]:rec["offset"] + rec["comp_size"]]
            raw_payload = zlib.decompress(comp)
            self.assertEqual(len(raw_payload), rec["raw_size"])
            self.assertEqual(raw_payload, ps.build_payload(rec["use"], rec["spv"], rec["res_json"]))
            expected_offset += rec["comp_size"]

        out32 = self.tmp / "align32.pack"
        ps.write_pack(out32, entries, "b2" * 32, sbuf_align=32, reduced=True)
        header32 = ps.read_pack_index(out32)[0]
        self.assertEqual(header32["flags"], 1 | (32 << 8))
        self.assertEqual(header32["sbuf_align"], 32)

        with self.assertRaises(ps.PrecompileError):
            ps.write_pack(self.tmp / "dup.pack", [entries[0], entries[0]], xlate_id)
        with self.assertRaises(ps.PrecompileError):
            ps.write_pack(self.tmp / "badalign.pack", entries, xlate_id, sbuf_align=300)

    def test_use_bytes_and_spirv_masks(self):
        spv_vs = minimal_spirv(in_location=3, out_location=7)
        in_mask, out_mask = ps.spirv_io_masks(spv_vs)
        self.assertEqual(in_mask, 1 << 3)
        self.assertEqual(out_mask, 1 << 7)
        spv_fs = minimal_spirv(in_location=1, out_location=2)
        in_mask, out_mask = ps.spirv_io_masks(spv_fs)
        self.assertEqual(in_mask, 1 << 1)
        self.assertEqual(out_mask, 1 << 2)
        res_vs = json.dumps({"stage": "vs", "tex_queried": [0, 31, 32], "img_queried": [4]}).encode()
        use_vs = ps.build_use_bytes(spv_vs, res_vs)
        self.assertEqual(len(use_vs), 20)
        self.assertEqual(struct.unpack("<5I", use_vs),
                         (ps.USE_MAGIC, ps.USE_VERSION, (1 << 0) | (1 << 31) | (1 << 4), 1 << 3, 0))
        res_fs = json.dumps({"stage": "ps", "tex_queried": [5], "img_queried": []}).encode()
        use_fs = ps.build_use_bytes(spv_fs, res_fs)
        self.assertEqual(struct.unpack("<5I", use_fs),
                         (ps.USE_MAGIC, ps.USE_VERSION, 1 << 5, 0, 1 << 2))
        res_cs = json.dumps({"stage": "cs", "tex_queried": [], "img_queried": [0, 1]}).encode()
        use_cs = ps.build_use_bytes(spv_fs, res_cs)
        self.assertEqual(struct.unpack("<5I", use_cs),
                         (ps.USE_MAGIC, ps.USE_VERSION, 0b11, 0, 0))

    def test_resume_from_partial_checkpoint(self):
        shaders = [
            ps.ShaderStage(ps.STAGE_VS, *self._stage_fields(ps.STAGE_VS, "resume-vs")),
            ps.ShaderStage(ps.STAGE_FS, *self._stage_fields(ps.STAGE_FS, "resume-fs")),
            ps.ShaderStage(ps.STAGE_CS, *self._stage_fields(ps.STAGE_CS, "resume-cs")),
        ]
        shaders.sort(key=lambda s: (s.code_hash, s.stage))
        xlate_id = "cd" * 32
        out = self.tmp / "resume.pack"
        ckpt = out.with_name(out.name + ".ckpt")

        first_factory = FakeWorkerFactory(fail_after=1, marker="run1")
        with self.assertRaises(ps.PrecompileError):
            ps.run_precompile(shaders, out, xlate_id, workers=1, sbuf_align=16, reduced=True, resume=False,
                              worker_factory=first_factory, progress=ps.Progress(stream=io.StringIO()))
        self.assertTrue(ckpt.is_file())
        self.assertFalse(out.exists())
        self.assertEqual(len(first_factory.calls), 1)
        first_hash = first_factory.calls[0]

        # Simulate an interrupted write at the end of the checkpoint.
        with open(ckpt, "ab") as f:
            f.write(b"\x99" * 25)
        lines = io.StringIO()
        second_factory = FakeWorkerFactory(fail_after=None, marker="run2")
        written = ps.run_precompile(shaders, out, xlate_id, workers=2, sbuf_align=16, reduced=True, resume=True,
                                    worker_factory=second_factory, progress=ps.Progress(stream=lines, interval=0.0))
        self.assertEqual(written, 3)
        self.assertEqual(len(second_factory.calls), 2)
        self.assertNotIn(first_hash, second_factory.calls)
        self.assertEqual(set(second_factory.calls),
                         {s.code_hash for s in shaders if s.code_hash != first_hash})
        self.assertTrue(out.is_file())
        self.assertFalse(ckpt.exists())
        header, records = ps.unpack_pack(out)
        self.assertEqual(header["count"], 3)
        self.assertEqual(len(records), 3)
        markers = {rec["code_hash"]: json.loads(rec["res_json"])["notes"][0] for rec in records}
        self.assertEqual(markers[first_hash], "run1")
        for rec in records:
            if rec["code_hash"] != first_hash:
                self.assertEqual(markers[rec["code_hash"]], "run2")
            self.assertEqual(len(rec["answers"]), 152)
            self.assertEqual(len(rec["use"]), 20)
            self.assertEqual(struct.unpack_from("<2I", rec["use"], 0), (ps.USE_MAGIC, ps.USE_VERSION))
        progress_text = lines.getvalue()
        self.assertIn("PRECOMPILE 1/3 ", progress_text)
        self.assertIn("PRECOMPILE 3/3 100.0% ETA 0.0s", progress_text)

        # A resume with a different translator identity or host alignment is rejected.
        stale = self.tmp / "stale.pack"
        stale_ckpt = stale.with_name(stale.name + ".ckpt")
        with self.assertRaises(ps.PrecompileError):
            ps.run_precompile(shaders, stale, xlate_id, workers=1, sbuf_align=32, reduced=True, resume=False,
                              worker_factory=FakeWorkerFactory(fail_after=0), progress=ps.Progress(stream=io.StringIO()))
        self.assertTrue(stale_ckpt.is_file())
        with self.assertRaises(ps.PrecompileError):
            ps.run_precompile(shaders, stale, "ef" * 32, workers=1, sbuf_align=32, reduced=True, resume=True,
                              worker_factory=FakeWorkerFactory(), progress=ps.Progress(stream=io.StringIO()))

    def _stage_fields(self, stage: int, tag: str) -> tuple[bytes, bytes, bytes]:
        item = make_shader_payload(stage, tag)
        return item["hash"], item["control"], item["code"]

    def test_real_limit_10(self):
        xlate = ROOT / "build" / "xlate" / ("CraftedRecomp_xlate.exe" if os.name == "nt" else "CraftedRecomp_xlate")
        romfs = ROOT / "build" / "extract" / "01006000040C2800" / "v65536" / "romfs"
        if not romfs.is_dir():
            found = sorted((ROOT / "build" / "extract").glob("*/v*/romfs")) if (ROOT / "build" / "extract").is_dir() else []
            romfs = found[0] if found else romfs
        if not xlate.is_file() or not romfs.is_dir():
            self.skipTest("real xlate executable or extracted romfs not present")
        out = self.tmp / "real_limit.pack"
        cmd = [
            sys.executable, str(ROOT / "tools" / "precompile_shaders.py"),
            "--romfs", str(romfs), "--xlate", str(xlate), "--out", str(out),
            "--workers", "2", "--limit", "10",
        ]
        result = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
        self.assertEqual(result.returncode, 0, f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}")
        scan_lines = re.findall(r"^SCAN\s+(\d+)/(\d+)$", result.stdout, re.M)
        self.assertTrue(scan_lines, result.stdout)
        self.assertEqual(int(scan_lines[-1][0]), int(scan_lines[-1][1]))
        pre_lines = re.findall(r"^PRECOMPILE\s+(\d+)/(\d+)\s+([\d.]+)%\s+ETA\s+([\d.]+)s$", result.stdout, re.M)
        self.assertTrue(pre_lines, result.stdout)
        self.assertEqual((int(pre_lines[-1][0]), int(pre_lines[-1][1])), (10, 10))
        self.assertAlmostEqual(float(pre_lines[-1][2]), 100.0, places=1)
        self.assertGreaterEqual(float(pre_lines[-1][3]), 0.0)
        self.assertFalse(out.with_name(out.name + ".ckpt").exists())

        id_text = xlate.with_suffix(".id").read_text(encoding="ascii").strip()
        header, records = ps.unpack_pack(out)
        self.assertEqual(header["magic"], b"TKSPB001")
        self.assertEqual(header["version"], 1)
        self.assertEqual(header["count"], 10)
        self.assertEqual(header["flags"], 1 | (16 << 8))
        self.assertEqual(header["reserved"], 0)
        self.assertEqual(header["xlate_id_text"], id_text)
        keys = [(rec["code_hash"], rec["stage"]) for rec in records]
        self.assertEqual(keys, sorted(keys))
        for rec in records:
            self.assertEqual(rec["payload_flags"], 1)
            self.assertEqual(rec["answers_size"], 152)
            self.assertEqual(rec["answers"], bytes(152))
            self.assertEqual(len(rec["use"]), 20)
            self.assertEqual(struct.unpack_from("<2I", rec["use"], 0), (ps.USE_MAGIC, ps.USE_VERSION))
            self.assertEqual(struct.unpack_from("<I", rec["spv"], 0)[0], 0x07230203)
            res = json.loads(rec["res_json"])
            self.assertEqual(res["key"], rec["code_hash"].hex())
            self.assertEqual(res["stage"], ps.STAGE_NAMES[rec["stage"]])
            raw = out.read_bytes()[rec["offset"]:rec["offset"] + rec["comp_size"]]
            self.assertEqual(zlib.decompress(raw), ps.build_payload(rec["use"], rec["spv"], rec["res_json"]))


if __name__ == "__main__":
    unittest.main(verbosity=2)
