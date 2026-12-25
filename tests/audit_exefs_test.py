"""Unit checks for tools/audit_exefs.py on a synthetic NSO0 and NPDM (no game data)."""

import struct
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import audit_exefs as ae  # noqa: E402


def synth_nso() -> bytes:
    """Smallest NSO0 that recomp/nso.py accepts: MOD0 in rodata, one needed lib, 2 imports, 1 export."""
    text, ro, data = bytearray(0x1000), bytearray(0x2000), bytearray(0x1000)
    mod0, dynamic, strtab, symtab, hashes, markers = 0x1000, 0x1040, 0x1100, 0x1200, 0x1300, 0x1400
    struct.pack_into('<I', text, 4, mod0)  # recomp/nso.py reads the MOD0 offset from image offset 4
    ro[mod0 - 0x1000:mod0 - 0x1000 + 4] = b'MOD0'
    struct.pack_into('<iiiiii', ro, mod0 - 0x1000 + 4, dynamic - mod0, 0x4000 - mod0, 0x4100 - mod0, 0, 0, 0)
    names = b'\0libnn_os.so\0nn::os::YieldThread\0nn::fs::MountRom\0main\0'
    syms = [(0, 0, 0, 0, 0, 0),
            (names.index(b'nn::os::YieldThread\0'), 0x12, 0, 0, 0, 0),
            (names.index(b'nn::fs::MountRom\0'), 0x12, 0, 0, 0, 0),
            (names.index(b'main\0'), 0x12, 0, 1, 0x10, 0x20)]
    dyn = b''.join(struct.pack('<QQ', t, v) for t, v in [(1, names.index(b'libnn_os.so\0')), (4, hashes),
                                                           (5, strtab), (6, symtab), (0, 0)])
    ro[dynamic - 0x1000:dynamic - 0x1000 + len(dyn)] = dyn
    ro[strtab - 0x1000:strtab - 0x1000 + len(names)] = names
    ro[symtab - 0x1000:symtab - 0x1000 + len(syms) * 24] = b''.join(
        struct.pack('<IBBHQQ', *s) for s in syms)
    ro[hashes - 0x1000:hashes - 0x1000 + 24] = struct.pack('<IIIIII', 1, len(syms), 0, 0, 0, 0)
    mark = b'NintendoSDK 12.3.0\0++UE4+Release-4.26\0Audiokinetic Wwise\0'
    ro[markers - 0x1000:markers - 0x1000 + len(mark)] = mark
    hdr = bytearray(0x100)
    hdr[0:4] = b'NSO0'
    off = 0x100
    for i, seg in enumerate((text, ro, data)):
        struct.pack_into('<IIII', hdr, 0x10 + i * 0x10, off, (0, 0x1000, 0x3000)[i], len(seg), 0)
        struct.pack_into('<I', hdr, 0x60 + i * 4, len(seg))
        off += len(seg)
    struct.pack_into('<I', hdr, 0x3C, 0x100)
    hdr[0x40:0x5C] = bytes(range(0x10, 0x2C))
    return bytes(hdr) + bytes(text) + bytes(ro) + bytes(data)


def synth_npdm() -> bytes:
    """META header + ACID + ACI0 like a real main.npdm (Title ID at ACI0+0x10)."""
    raw = bytearray(0x600)
    raw[0:4] = b'META'
    raw[0x0C] = 0x07
    raw[0x0E] = 44
    raw[0x0F] = 0
    struct.pack_into('<I', raw, 0x1C, 0x20000)
    raw[0x20:0x25] = b'PJ033'
    raw[0x280:0x284] = b'ACID'
    raw[0x430:0x434] = b'ACI0'
    struct.pack_into('<Q', raw, 0x440, 0x01006000040C2000)
    return bytes(raw)


def check(name, got, want):
    ok = got == want
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {got!r} (expected {want!r})")
    return ok


def main() -> int:
    with tempfile.TemporaryDirectory() as d:
        path = Path(d) / "main"
        path.write_bytes(synth_nso())
        r = ae.module_report(path)
        checks = [
            ("file_size", r["file_size"], 0x100 + 0x1000 + 0x2000 + 0x1000),
            ("image_size", r["image_size"], 0x5000),
            ("text", r["text"], [0, 0x1000]),
            ("rodata", r["rodata"], [0x1000, 0x2000]),
            ("data", r["data"], [0x3000, 0x1000]),
            ("bss", r["bss_size"], 0x100),
            ("flags", r["flags"], "0x0"),
            ("zbic", r["zbic"], False),
            ("needed", r["needed"], ["libnn_os.so"]),
            ("imports_total", r["imports_total"], 2),
            ("exports_total", r["exports_total"], 1),
            ("markers", sorted(r["markers"]), ["Audiokinetic", "NintendoSDK", "UE4_build", "Wwise"]),
            ("build_id", r["build_id"][:8], "10111213"),
        ]
        npdm = Path(d) / "main.npdm"
        npdm.write_bytes(synth_npdm())
        p = ae.npdm_report(npdm)
        checks += [
            ("npdm magic", p["magic"], "META"),
            ("npdm title_id", p["title_id"], "01006000040C2000"),
            ("npdm priority", p["priority"], 44),
            ("npdm core", p["core"], 0),
            ("npdm stack_size", p["stack_size"], 0x20000),
            ("npdm process_name", p["process_name"], "PJ033"),
            ("npdm sections", (p["has_ACID"], p["has_ACI0"]), (True, True)),
        ]
        # Import classification against the runtime's HOST_OVERRIDE / HOST_OBSERVER tables.
        rt = Path(d) / "runtime"
        rt.mkdir()
        (rt / "test_overrides.c").write_text(
            '#define SYM_TEST "_ZN2nn2os6DetailEv"\n'
            'HOST_OVERRIDE("nn::os::YieldThread", f);\nHOST_OBSERVER("nn::fs::MountRom", g);\n'
            'HOST_OVERRIDE(SYM_TEST, h);\n', encoding="utf-8")
        overrides, observers = ae.runtime_host_symbols(rt)
        checks += [
            ("runtime overrides", sorted(overrides), ["_ZN2nn2os6DetailEv", "nn::os::YieldThread"]),
            ("runtime observers", sorted(observers), ["nn::fs::MountRom"]),
        ]
        from nso import Nso
        mod = {"main": Nso(str(path))}
        cls, exports = ae.classify(mod, overrides, observers)
        dm = ae.demangle([s[0] for s in mod["main"].syms if s[0]])
        bound = ae.bind_report("main", r, cls["main"], exports, overrides, observers, dm)
        checks += [
            ("classified override", cls["main"].get("override"), ["nn::os::YieldThread"]),
            ("classified observer", cls["main"].get("observer"), ["nn::fs::MountRom"]),
            ("classified strong unresolved", cls["main"].get("strong_unresolved", []), []),
            ("bound strong_unresolved", bound["strong_unresolved"], []),
            ("bound nn override", bound["nn_imports_by_resolution"]["override"], ["nn::os::YieldThread"]),
            ("bound nn observer", bound["nn_imports_by_resolution"]["observer"], ["nn::fs::MountRom"]),
            ("bound nn guest", bound["nn_imports_by_resolution"]["guest"], []),
            ("bound nn_imports count", bound["nn_imports"]["count"], 2),
            ("bound nn_imports names", bound["nn_imports"]["names"], ["nn::fs::MountRom", "nn::os::YieldThread"]),
            ("bound nn_imports by_submodule", bound["nn_imports"]["by_submodule"], {"fs": 1, "os": 1}),
            ("bound exports_count", bound["exports_count"], 1),
        ]
        cls_empty, _ = ae.classify(mod, {}, {})
        checks.append(("strong unresolved without runtime", cls_empty["main"].get("strong_unresolved"),
                        ["nn::fs::MountRom", "nn::os::YieldThread"]))
    ok = True
    for name, got, want in checks:
        ok = check(name, got, want) and ok
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
