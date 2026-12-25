"""Checks tools/hostenv.py: Windows environment defaults and the default toolchain prefix. Standard library only."""

import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402


def check(name, got, want):
    ok = got == want
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {got!r} (expected {want!r})")
    return ok


def main() -> int:
    saved = {k: os.environ.get(k) for k in ("TEMP", "TMP", "OS", "ProgramFiles(x86)", "CRAFTED_TOOLCHAIN")}
    try:
        if os.name == "nt":
            for k in ("TEMP", "TMP", "OS", "ProgramFiles(x86)"):
                os.environ.pop(k, None)
            os.environ["TEMP"] = r"C:\Windows\Temp"   # an existing value must be kept
            added = hostenv.ensure()
            results = [
                check("ensure keeps existing TEMP", os.environ["TEMP"], r"C:\Windows\Temp"),
                check("ensure fills TMP", os.environ.get("TMP"), str(Path(os.environ["LOCALAPPDATA"]) / "Temp")),
                check("ensure fills OS", os.environ.get("OS"), "Windows_NT"),
                check("ensure fills ProgramFiles(x86)", os.environ.get("ProgramFiles(x86)"),
                      r"C:\Program Files (x86)"),
                check("ensure does not report kept TEMP", "TEMP" in added, False),
            ]
        else:
            results = [check("ensure on POSIX adds nothing", hostenv.ensure(), {})]
        os.environ["CRAFTED_TOOLCHAIN"] = r"C:\custom\prefix"
        results.append(check("toolchain_prefix uses CRAFTED_TOOLCHAIN", hostenv.toolchain_prefix(),
                              Path(r"C:\custom\prefix")))
        os.environ.pop("CRAFTED_TOOLCHAIN", None)
        has_clang64 = os.name == "nt" and (hostenv.MSYS2_CLANG64 / "bin" / "clang.exe").is_file()
        if has_clang64:
            results.append(check("toolchain_prefix defaults to MSYS2 CLANG64", hostenv.toolchain_prefix(),
                                  hostenv.MSYS2_CLANG64))
        else:
            results.append(check("toolchain_prefix without CLANG64 or env", hostenv.toolchain_prefix(), None))
    finally:
        for k, v in saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
