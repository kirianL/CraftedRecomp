"""Build CraftedRecomp release assets: the launcher zip, the toolchain zip, release.json and SHA256SUMS.

    python installer/make_release.py --launcher build/launcher/bin --xlate build/xlate --toolchain build/toolchain --out OUT

Standard library only.
"""

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from check_content import problems_for  # noqa: E402

CODE = ["VERSION", "LICENSE", "THIRD_PARTY_NOTICES.md", "recomp", "runtime", "tools"]
LEFT_OUT = ("tools/vendor/", "tools/xlate/")
XLATE_FILES = {"windows": ["CraftedRecomp_xlate.exe", "CraftedRecomp_xlate.id"],
               "linux": ["CraftedRecomp_xlate", "CraftedRecomp_xlate.id"]}
DATE = (1980, 1, 1, 0, 0, 0)


def launcher_exe(plat: str) -> str:
    return "CraftedRecomp.exe" if plat == "windows" else "CraftedRecomp"


def launcher_files(plat: str) -> list[str]:
    exe = launcher_exe(plat)
    return [exe, "SDL3.dll", "libiconv-2.dll"] if plat == "windows" else [exe, "libSDL3.so.0"]


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(1 << 20):
            h.update(chunk)
    return h.hexdigest()


def tracked(src: Path) -> list[str]:
    out = subprocess.run(["git", "-C", str(src), "ls-files", "-z", "--", *CODE], check=True,
                         capture_output=True).stdout
    files = [p for p in out.decode("utf-8").split("\0") if p]
    return sorted(p for p in files if not p.startswith(LEFT_OUT) and (src / p).is_file())


def add(z: zipfile.ZipFile, arc: str, data: bytes, unix: bool = False, executables: set[str] | None = None) -> None:
    info = zipfile.ZipInfo(arc, DATE)
    info.compress_type = zipfile.ZIP_DEFLATED
    executable = unix and arc.rsplit("/", 1)[-1] in (executables or {"CraftedRecomp", "CraftedRecomp_xlate"})
    info.external_attr = (0o100755 if executable else 0o100644 if unix else 0o644) << 16
    if unix:
        info.create_system = 3
    z.writestr(info, data, compresslevel=6)


def toolchain_zip(toolchain: Path, out: Path) -> tuple[str, Path]:
    tc_id = (toolchain / "toolchain.id").read_text().strip()
    path = out / f"CraftedRecomp-toolchain-{tc_id[:16]}-windows-x64.zip"
    if path.is_file():
        print(f"{path.name} is there")
        return tc_id, path
    tmp = path.with_suffix(".zip.tmp")
    files = sorted(p for p in toolchain.rglob("*") if p.is_file())
    with zipfile.ZipFile(tmp, "w", allowZip64=False) as z:
        for i, p in enumerate(files):
            add(z, p.relative_to(toolchain).as_posix(), p.read_bytes())
            if i % 2000 == 0:
                print(f"  toolchain {i}/{len(files)} files", flush=True)
    tmp.replace(path)
    return tc_id, path


def write_manifest(out: Path, version: str, toolchain: str | None, assets: dict[str, dict]) -> None:
    manifest = {"version": version, "toolchain": toolchain, "assets": assets}
    if toolchain is None:
        del manifest["toolchain"]
    (out / "release.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    (out / "SHA256SUMS").write_text("".join(f"{v['sha256']}  {k}\n" for k, v in sorted(assets.items())),
                                    encoding="utf-8", newline="\n")


def merge(dirs: list[Path], out: Path) -> None:
    out.mkdir(parents=True, exist_ok=True)
    version, toolchain, assets = None, None, {}
    for d in dirs:
        m = json.loads((d / "release.json").read_text(encoding="utf-8"))
        if version and m["version"] != version:
            sys.exit(f"{d}: version {m['version']}, the others {version}")
        version = m["version"]
        toolchain = toolchain or m.get("toolchain")
        for name, info in m["assets"].items():
            if sha256(d / name) != info["sha256"]:
                sys.exit(f"{d / name}: SHA-256 does not match its release.json")
            if d.resolve() != out.resolve():
                shutil.copy2(d / name, out / name)
            assets[name] = info
    write_manifest(out, version, toolchain, assets)
    for k, v in sorted(assets.items()):
        print(f"{k}: {v['size'] / 2**20:.1f} MiB, sha256 {v['sha256']}")
    print(f"release {version} -> {out}")


def linux_toolchain_zip(made: Path, out: Path) -> tuple[str, Path]:
    with zipfile.ZipFile(made) as z:
        tc_id = z.read("toolchain.id").decode().strip()
    path = out / f"CraftedRecomp-toolchain-{tc_id[:16]}-linux-x64.zip"
    if made.resolve() != path.resolve():
        shutil.copyfile(made, path)
    return tc_id, path


RECOMPLAUNCHER_SRC = ROOT / "docs" / "recomp-launcher" / "recomplauncher.json"
RECOMPLAUNCHER_KEYS = {
    "$schema", "format", "name", "repo", "game", "inputs", "start", "prepare", "config", "folders",
    "exit_codes", "handles_discord_presence", "settings", "groups", "saves", "android_saves",
    "android_saves_shared", "games", "looks", "mods", "actions", "system", "retroachievements",
}


def validate_recomplauncher(data: bytes, zip_names: set[str], plat: str) -> None:
    doc = json.loads(data.decode("utf-8"))
    if not isinstance(doc, dict):
        sys.exit("recomplauncher.json must be a JSON object")
    if doc.get("format") != 1:
        sys.exit(f"recomplauncher.json: expected format 1, got {doc.get('format')!r}")
    extra = sorted(set(doc) - RECOMPLAUNCHER_KEYS)
    if extra:
        sys.exit(f"recomplauncher.json: unknown top-level keys: {extra}")
    start = doc.get("start")
    if not isinstance(start, dict) or not isinstance(start.get("program"), list) or not start["program"]:
        sys.exit("recomplauncher.json: start.program must be a non-empty list")
    if plat == "windows":
        if start["program"][0] not in zip_names:
            sys.exit(f"recomplauncher.json: start.program[0] ({start['program'][0]!r}) not found at zip root")
    raw = data.decode("utf-8")
    for bad in ("C:\\", "C:/", "/Users/", "/home/", "\u2014", "\u2013", "\u00b7"):
        if bad in raw:
            sys.exit(f"recomplauncher.json: forbidden substring {bad!r}")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--platform", choices=["windows", "linux"], default="linux" if sys.platform == "linux" else "windows")
    ap.add_argument("--launcher", type=Path, help="folder with the built launcher and its libraries")
    ap.add_argument("--xlate", type=Path, default=ROOT / "build" / "xlate", help="folder with the built translator and .id")
    ap.add_argument("--toolchain", type=Path, help="toolchain folder (Windows) or zip (Linux)")
    ap.add_argument("--src", type=Path, default=ROOT, help="checkout to take the code from")
    ap.add_argument("--version", help="release version (default: VERSION of --src)")
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "release")
    ap.add_argument("--merge", type=Path, nargs="+", metavar="DIR", help="combine these release folders into --out")
    a = ap.parse_args()
    if a.merge:
        merge(a.merge, a.out.resolve())
        return
    plat = a.platform
    if not a.launcher or not a.toolchain:
        ap.error("--launcher and --toolchain are needed")
    unix = plat == "linux"
    src = a.src.resolve()
    version = a.version or (src / "VERSION").read_text().strip()
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)

    if plat == "windows":
        tc_id, tc_zip = toolchain_zip(a.toolchain.resolve(), out)
    else:
        tc_id, tc_zip = linux_toolchain_zip(a.toolchain.resolve(), out)
    tc_info = {"id": tc_id, "asset": tc_zip.name, "sha256": sha256(tc_zip), "size": tc_zip.stat().st_size}

    entries: list[tuple[str, bytes, Path | None]] = []
    for name in launcher_files(plat):
        entries.append((name, (a.launcher / name).read_bytes(), a.launcher / name))
    ui_assets = ("background.png", "logo.png", "icon_play.png", "icon_files.png", "icon_settings.png",
                 "icon_updates.png", "icon_folder.png")
    assets_dir = ROOT / "installer" / "assets"
    for name in ui_assets:
        p = assets_dir / name
        if p.is_file():
            entries.append((name, p.read_bytes(), p))
    readme = ROOT / "installer" / "README.md"
    entries.append(("README.txt", readme.read_bytes(), readme))
    base = f"versions/{version}/"
    for rel in tracked(src):
        data = (src / rel).read_bytes()
        if rel == "VERSION":
            data = (version + "\n").encode()
        entries.append((base + rel, data, src / rel))
    for name in XLATE_FILES[plat]:
        entries.append((base + "xlate/" + name, (a.xlate / name).read_bytes(), a.xlate / name))
    if plat == "windows":
        lic = a.toolchain.resolve() / "share" / "licenses"
        for pkg in ("SDL3", "libiconv"):
            pkg_dir = lic / pkg
            if pkg_dir.is_dir():
                for f in sorted(pkg_dir.rglob("*")):
                    if f.is_file():
                        entries.append((base + "licenses/" + f.relative_to(lic).as_posix(), f.read_bytes(), f))
    else:
        f = a.launcher / "licenses" / "SDL3.txt"
        entries.append((base + "licenses/SDL3/LICENSE.txt", f.read_bytes(), f))
    ofl = ROOT / "installer" / "fonts" / "OFL.txt"
    entries.append((base + "licenses/Baloo2/OFL.txt", ofl.read_bytes(), ofl))
    for dst_rel, src_rel in (
        ("licenses/SMAA/LICENSE.txt", "THIRD_PARTY/smaa/LICENSE.txt"),
        ("licenses/RenHDrum/LICENSE-MIT", "THIRD_PARTY/renhdrum/LICENSE-MIT"),
        ("licenses/RenHDrum/LICENSE-APACHE", "THIRD_PARTY/renhdrum/LICENSE-APACHE"),
    ):
        p = ROOT / src_rel
        if p.is_file():
            entries.append((base + dst_rel, p.read_bytes(), p))
    meta = ROOT / "installer" / "game.json"
    entries.append((base + "game.json", meta.read_bytes(), meta))
    entries.append((base + "toolchain.json", (json.dumps(tc_info, indent=2) + "\n").encode(), None))
    if plat == "windows" and RECOMPLAUNCHER_SRC.is_file():
        rl_bytes = RECOMPLAUNCHER_SRC.read_bytes()
        validate_recomplauncher(rl_bytes, {arc for arc, _, _ in entries}, plat)
        entries.append(("recomplauncher.json", rl_bytes, RECOMPLAUNCHER_SRC))

    bad = []
    for arc, _, path in entries:
        found = problems_for(path) if path is not None else problems_for(Path(arc))
        bad += [f"{arc}: {p}" for p in found if "KiB limit" not in p]
    if bad:
        sys.exit("refusing to build the release:\n  " + "\n  ".join(bad))

    execs = {launcher_exe("linux"), "CraftedRecomp_xlate"}
    zip_path = out / f"CraftedRecomp-{version}-{plat}-x64.zip"
    tmp = zip_path.with_suffix(".zip.tmp")
    with zipfile.ZipFile(tmp, "w", allowZip64=False) as z:
        for arc, data, _ in sorted(entries, key=lambda e: e[0]):
            add(z, arc, data, unix, execs)
    tmp.replace(zip_path)

    assets = {p.name: {"sha256": sha256(p), "size": p.stat().st_size} for p in (zip_path, tc_zip)}
    write_manifest(out, version, tc_id, assets)
    for k, v in assets.items():
        print(f"{k}: {v['size'] / 2**20:.1f} MiB, sha256 {v['sha256']}")
    print(f"release {version} -> {out}")


if __name__ == "__main__":
    main()
