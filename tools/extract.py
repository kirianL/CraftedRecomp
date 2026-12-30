"""Unpack ExeFS and RomFS from the user's own NSP / XCI / NUP files or extracted folder into the work folder.

Reads the inputs and the keys path from config.local.toml (keys are only needed for encrypted NSP / XCI inputs;
unencrypted .nup packages and extracted exefs/romfs folders need no keys). For every Application or Patch title found
it writes

    <work>/extract/<title id>/v<version>/exefs/    main, main.npdm, rtld, sdk, subsdk*
    <work>/extract/<title id>/v<version>/romfs/    the RomFS tree (base game only; see below)
    <work>/extract/<title id>/v<version>/manifest.json

and checks the SHA-256 of each ExeFS module against tools/data/exefs_hashes.json (check_hashes says which
differences stop it).

The RomFS is extracted for the newest version of each game only, since each copy is the full game data (11 GB for
the game). An update's RomFS is a BKTR patch, rebuilt on top of the base game's RomFS, so the base game must be among
the inputs. --verify checks the RomFS against its IVFC hash tree (or NUP per-file SHA-256) before extracting.

--dest DIR also places the newest version's exefs/ and romfs/ in DIR (hard links when the volume allows it, else
copies), the layout the runtime's --exefs/--romfs expect: e.g. --dest ../game_files gives game_files/exefs and
game_files/romfs. It needs exactly one game among the inputs.
"""

import argparse
import hashlib
import json
import os
import shutil
import sys
import tomllib
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

import game_profile
from nx import FormatError
from nx.cnmt import CONTENT_PROGRAM, ContentMeta, read_cnmt
from nx.keys import Keys
from nx.nca import ENC_BKTR, FS_PFS0, FS_ROMFS, Nca
from nx.nup import KIND_BASE, KIND_UPDATE, NO_DIR, NupArchive, NupPackage, is_nup_path, open_nup
from nx.pfs import read_partition
from nx.romfs import iter_files
from nx.storage import FileStorage, Storage
from nx.ticket import read_ticket
from nx.xci import read_xci

ROOT = Path(__file__).resolve().parent.parent
HASHES = ROOT / "tools" / "data" / "exefs_hashes.json"
EXTRACTED_TYPES = ("Application", "Patch")
PATCH_BIT = 0x800  # an update's title id is its game's title id with this bit set


@dataclass
class Title:
    meta: ContentMeta
    files: dict[str, Storage]
    title_keys: dict[bytes, bytes]
    source: str

    @property
    def game_id(self) -> int:
        return self.meta.title_id & ~PATCH_BIT

    def program(self, keys: Keys) -> Nca:
        return program_nca(self.files, self.meta, keys, self.title_keys)


def open_container(storage: FileStorage) -> dict[str, Storage]:
    path = storage.path
    suffix = path.suffix.lower()
    if suffix in (".nsz", ".xcz"):
        raise FormatError(f"{path.name}: compressed {suffix} input is not supported yet; decompress it first")
    if suffix == ".xci":
        partitions = read_xci(storage)
        if "secure" not in partitions:
            raise FormatError(f"{path.name}: XCI has no secure partition")
        return partitions["secure"]
    return read_partition(storage)


def title_keys(files: dict[str, Storage]) -> dict[bytes, bytes]:
    keys = {}
    for name, storage in files.items():
        if name.lower().endswith(".tik"):
            rights_id, key = read_ticket(storage.read(0, storage.size))
            keys[rights_id] = key
    return keys


def content_metas(files: dict[str, Storage], keys: Keys, tks: dict[bytes, bytes]) -> list[ContentMeta]:
    metas = []
    for name, storage in files.items():
        if not name.lower().endswith(".cnmt.nca"):
            continue
        nca = Nca(storage, keys, tks)
        for info in nca.sections:
            for inner, data in read_partition(nca.data(info)).items():
                if inner.lower().endswith(".cnmt"):
                    metas.append(read_cnmt(data.read(0, data.size)))
    return metas


def program_nca(files: dict[str, Storage], meta: ContentMeta, keys: Keys, tks: dict[bytes, bytes]) -> Nca:
    ids = meta.contents.get(CONTENT_PROGRAM, [])
    if not ids:
        raise FormatError(f"title {meta.title_id:016X} lists no Program NCA")
    for nca_id in ids:
        if nca_id + ".nca" in files:
            return Nca(files[nca_id + ".nca"], keys, tks)
        if nca_id + ".ncz" in files:
            raise FormatError(f"{nca_id}.ncz is compressed; decompress the input first")
    raise FormatError(f"Program NCA {ids[0]}.nca is missing from the input")


def sha256_of(storage: Storage) -> str:
    h = hashlib.sha256()
    pos = 0
    while pos < storage.size:
        n = min(8 << 20, storage.size - pos)
        h.update(storage.read(pos, n))
        pos += n
    return h.hexdigest()


def romfs_section(nca: Nca):
    for info in nca.sections:
        if info.fs_type == FS_ROMFS:
            return info
    raise FormatError("the Program NCA has no RomFS section")


def extract_program(nca: Nca, out: Path, romfs: str | None, base: Callable[[], Storage] | None,
                    verify: bool) -> dict:
    """Extract ExeFS, and RomFS unless `romfs` gives the reason it is skipped. `base` opens the base game's RomFS
    section, which an update's RomFS is rebuilt on."""
    report: dict = {"exefs": {}, "romfs": "absent"}
    for info in nca.sections:
        if info.fs_type == FS_PFS0:
            pfs = read_partition(nca.data(info))
            if "main.npdm" not in pfs:
                continue  # the logo section is a PFS0 too
            (out / "exefs").mkdir(parents=True)
            for name, data in sorted(pfs.items()):
                data.copy_to(out / "exefs" / name)
                report["exefs"][name] = sha256_of(data)
        elif info.fs_type == FS_ROMFS:
            if romfs is not None:
                report["romfs"] = f"skipped ({romfs})"
                continue
            section = None
            if info.encryption == ENC_BKTR:
                if base is None:
                    raise FormatError("this update's RomFS needs the base game, which is not among the inputs")
                section = nca.patch_section(info, base())
            if verify:
                print("  verifying RomFS hashes")
                bad = nca.verify_ivfc(info, section, progress)
                print()
                if bad:
                    raise FormatError(f"{bad} RomFS blocks fail their IVFC hash; the dump or the keys are bad")
            report["romfs"] = extract_romfs(nca.data(info, section), out / "romfs")
            report["romfs"]["verified"] = verify
    if not report["exefs"]:
        raise FormatError("the Program NCA has no ExeFS")
    return report


def progress(done: int, total: int) -> None:
    if done == total or done % 20000 < 512:
        print(f"\r    {100 * done // total}%", end="", flush=True)


def extract_romfs(storage: Storage, out: Path) -> dict:
    count = total = 0
    for path, data in iter_files(storage):
        target = out / path
        target.parent.mkdir(parents=True, exist_ok=True)
        data.copy_to(target)
        count += 1
        total += data.size
        if count % 500 == 0:
            print(f"    {count} files, {total / 2**30:.2f} GiB")
    return {"files": count, "bytes": total}


# Files whose difference from the known-good table does not stop the install: main.npdm holds the release's ACID
# signature and public key (cartridge, eShop and other dumps of one version differ there) and launch settings the
# runtime checks itself (runtime/boot.c check_npdm). The code modules are what the generated C is made from.
METADATA_FILES = {"main.npdm"}


def check_hashes(meta: ContentMeta, exefs: dict[str, str], known: dict, built: bool) -> bool:
    """Compare against the known-good table. Returns False when a difference makes the dump unusable.

    A file may list several accepted hashes. Only the code modules of a version that gets built must match: built is
    True for the newest version of each game among the inputs, whose ExeFS recomp/gen.py turns into C. The ExeFS of
    the base game under an update and of older updates is not used (the base game gives only its RomFS, which the
    update's patch is rebuilt on), and main.npdm is metadata (METADATA_FILES); a difference there is reported and
    accepted, so a clean dump from another release or dump tool is not refused for files the build never reads."""
    expected = known.get(f"{meta.title_id:016X}", {}).get(str(meta.version))
    if expected is None:
        print(f"  v{meta.version} is not in {HASHES.name}; its hashes are in the manifest. "
              "Add them if this is a clean dump of a released version.")
        return True
    ok = True
    noted = False
    for name in sorted(set(expected) | set(exefs)):
        accepted = expected.get(name)
        if isinstance(accepted, str):
            accepted = [accepted]
        if exefs.get(name) in (accepted or []):
            continue
        want = " or ".join(accepted) if accepted else "no such file"
        if built and name not in METADATA_FILES:
            print(f"  MISMATCH {name}: expected {want}, got {exefs.get(name)}")
            ok = False
        else:
            why = "it is metadata" if name in METADATA_FILES else f"v{meta.version}'s code is not built"
            print(f"  note: {name} differs from the known-good hash ({want}, got {exefs.get(name)}); "
                  f"accepted, {why}")
            noted = True
    if ok:
        print(f"  ExeFS {'is usable against' if noted else 'matches'} the known-good hashes for v{meta.version}")
    return ok


def input_kind(path: Path) -> str:
    if path.is_dir():
        return "folder"
    if is_nup_path(path):
        return "nup"
    return "encrypted"


def _copy_file_sha256(src: Path, dst: Path) -> str:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)
    h = hashlib.sha256()
    with src.open("rb") as f:
        while chunk := f.read(8 << 20):
            h.update(chunk)
    return h.hexdigest()


def extract_nup_inputs(nup_entries: list[tuple[Path, NupArchive]], work: Path, known: dict, args) -> tuple[bool, list[tuple[int, int]]]:
    """Extract base + newest update from one or more unencrypted NUP v1 archives."""
    bases: list[tuple[Path, NupArchive, NupPackage]] = []
    updates: list[tuple[Path, NupArchive, NupPackage]] = []
    for path, arc in nup_entries:
        for pkg in arc.packages:
            if pkg.kind == KIND_BASE:
                bases.append((path, arc, pkg))
            elif pkg.kind == KIND_UPDATE:
                updates.append((path, arc, pkg))
    if not bases and not updates:
        print("  error: NUP archive contains no base or update package")
        return False, []

    newest_by_game: dict[int, tuple[Path, NupArchive, NupPackage]] = {}
    base_by_game: dict[int, tuple[Path, NupArchive, NupPackage]] = {}
    for entry in bases:
        gid = entry[2].title_id & ~PATCH_BIT
        base_by_game[gid] = entry
        cur = newest_by_game.get(gid)
        if cur is None or entry[2].version >= cur[2].version:
            newest_by_game[gid] = entry
    for entry in updates:
        gid = entry[2].title_id & ~PATCH_BIT
        cur = newest_by_game.get(gid)
        if cur is None or entry[2].version > cur[2].version or (
            entry[2].version == cur[2].version and cur[2].kind == KIND_BASE
        ):
            newest_by_game[gid] = entry

    ok = True
    produced: list[tuple[int, int]] = []
    for gid, (src_path, arc, pkg) in sorted(newest_by_game.items()):
        is_patch = pkg.kind == KIND_UPDATE or pkg.version > 0
        out_tid = (pkg.title_id | PATCH_BIT) if is_patch else (pkg.title_id & ~PATCH_BIT)
        out_ver = pkg.version
        pkg_type = "Patch" if is_patch else "Application"
        print(f"{pkg_type} {out_tid:016X} v{out_ver} ({src_path.name})")
        out = work / "extract" / f"{out_tid:016X}" / f"v{out_ver}"
        manifest_path = out / "manifest.json"
        skip = "--no-romfs" if args.no_romfs else None
        if manifest_path.is_file() and not args.force:
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            if skip is not None or isinstance(manifest.get("romfs"), dict):
                print(f"  already extracted to {out}")
                meta = ContentMeta(out_tid, out_ver, 0x81 if is_patch else 0x80, {})
                ok &= check_hashes(meta, manifest["exefs"], known, True)
                produced.append((out_tid, out_ver))
                continue

        if pkg.exefs_dir == NO_DIR:
            print(f"  error: {src_path.name}: package {out_tid:016X} v{out_ver} has no ExeFS directory")
            ok = False
            continue
        base_entry = base_by_game.get(gid)
        if skip is None:
            has_update_romfs = pkg.romfs_dir != NO_DIR
            has_base_romfs = base_entry is not None and base_entry[2].romfs_dir != NO_DIR
            if not has_update_romfs and not has_base_romfs:
                print(f"  error: {src_path.name}: package {out_tid:016X} v{out_ver} has no RomFS directory")
                ok = False
                continue

        try:
            partial = out.with_name(out.name + ".partial")
            shutil.rmtree(partial, ignore_errors=True)
            report: dict = {"exefs": {}, "romfs": f"skipped ({skip})" if skip else "absent"}

            for rel, node in arc.iter_files(pkg.exefs_dir):
                data = arc.read_file(node, verify=True)
                target = partial / "exefs" / rel
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(data)
                report["exefs"][rel] = hashlib.sha256(data).hexdigest()
            if not report["exefs"]:
                raise FormatError(f"{src_path.name}: ExeFS directory is empty")

            if skip is None:
                # Layer base RomFS first, then overlay update RomFS entries (update shadows base).
                layered: dict[str, tuple[NupArchive, object]] = {}
                if base_entry is not None and base_entry[2].romfs_dir != NO_DIR and (
                    base_entry[1] is not arc or base_entry[2].romfs_dir != pkg.romfs_dir
                ):
                    for rel, node in base_entry[1].iter_files(base_entry[2].romfs_dir):
                        layered[rel] = (base_entry[1], node)
                if pkg.romfs_dir != NO_DIR:
                    for rel, node in arc.iter_files(pkg.romfs_dir):
                        layered[rel] = (arc, node)
                count = total = 0
                for rel, (node_arc, node) in sorted(layered.items()):
                    data = node_arc.read_file(node, verify=args.verify)
                    target = partial / "romfs" / rel
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(data)
                    count += 1
                    total += len(data)
                    if count % 500 == 0:
                        print(f"    {count} files, {total / 2**30:.2f} GiB")
                report["romfs"] = {"files": count, "bytes": total, "verified": args.verify}

            manifest = {
                "title_id": f"{out_tid:016X}",
                "version": out_ver,
                "type": pkg_type,
                "source": src_path.name,
                **report,
            }
            (partial / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            shutil.rmtree(out, ignore_errors=True)
            partial.rename(out)
        except (FormatError, OSError) as e:
            print(f"  error: {e}")
            ok = False
            continue

        print(f"  extracted to {out}")
        meta = ContentMeta(out_tid, out_ver, 0x81 if is_patch else 0x80, {})
        ok &= check_hashes(meta, report["exefs"], known, True)
        produced.append((out_tid, out_ver))
    return ok, produced


def extract_folder_input(path: Path, work: Path, known: dict, args) -> tuple[bool, list[tuple[int, int]]]:
    """Copy an extracted exefs/romfs folder into work/extract/<title_id>/v<version>/ (independent copy)."""
    main_nso = path / "exefs" / "main"
    if not main_nso.is_file():
        print(f"  error: folder does not contain exefs/main: {path}")
        return False, []
    try:
        build_id = game_profile.read_build_id(main_nso)
        prof = game_profile.profile_info(build_id)
    except ValueError as e:
        print(f"  error: unsupported Build ID: {e}")
        return False, []

    out_tid = int(prof["title_id"], 16)
    out_ver = int(prof["package_version"])
    is_patch = out_ver > 0
    pkg_type = "Patch" if is_patch else "Application"
    print(f"{pkg_type} {out_tid:016X} v{out_ver} ({path.name})")
    out = work / "extract" / f"{out_tid:016X}" / f"v{out_ver}"
    manifest_path = out / "manifest.json"
    skip = "--no-romfs" if args.no_romfs else None
    if manifest_path.is_file() and not args.force:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        if skip is not None or isinstance(manifest.get("romfs"), dict):
            print(f"  already extracted to {out}")
            meta = ContentMeta(out_tid, out_ver, 0x81 if is_patch else 0x80, {})
            return check_hashes(meta, manifest["exefs"], known, True), [(out_tid, out_ver)]

    exefs_dir = path / "exefs"
    romfs_dir = path / "romfs"
    if skip is None and not romfs_dir.is_dir():
        print(f"  error: folder does not contain romfs/: {path}")
        return False, []

    try:
        partial = out.with_name(out.name + ".partial")
        shutil.rmtree(partial, ignore_errors=True)
        report: dict = {"exefs": {}, "romfs": f"skipped ({skip})" if skip else "absent"}
        for p in sorted(exefs_dir.iterdir()):
            if p.is_file():
                report["exefs"][p.name] = _copy_file_sha256(p, partial / "exefs" / p.name)
        if skip is None:
            count = total = 0
            for p in sorted(romfs_dir.rglob("*")):
                if not p.is_file():
                    continue
                rel = p.relative_to(romfs_dir)
                target = partial / "romfs" / rel
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(p, target)
                count += 1
                total += p.stat().st_size
                if count % 500 == 0:
                    print(f"    {count} files, {total / 2**30:.2f} GiB")
            report["romfs"] = {"files": count, "bytes": total, "verified": False}
        manifest = {
            "title_id": f"{out_tid:016X}",
            "version": out_ver,
            "type": pkg_type,
            "source": path.name,
            **report,
        }
        (partial / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        shutil.rmtree(out, ignore_errors=True)
        partial.rename(out)
    except OSError as e:
        print(f"  error: {e}")
        return False, []

    print(f"  extracted to {out}")
    meta = ContentMeta(out_tid, out_ver, 0x81 if is_patch else 0x80, {})
    return check_hashes(meta, report["exefs"], known, True), [(out_tid, out_ver)]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", type=Path, default=ROOT / "config.local.toml")
    parser.add_argument("--no-romfs", action="store_true", help="extract ExeFS only")
    parser.add_argument("--force", action="store_true", help="extract again over a finished extraction")
    parser.add_argument("--verify", action="store_true", help="check the RomFS against its hashes first")
    parser.add_argument("--dest", type=Path,
                        help="also place the newest version's exefs/ and romfs/ in DIR (e.g. ../game_files)")
    args = parser.parse_args()

    if not args.config.is_file():
        print(f"{args.config} not found: copy config.example.toml to config.local.toml and fill it in.")
        return 2
    config = tomllib.loads(args.config.read_text(encoding="utf-8"))
    # Relative paths in the config are relative to the repository root, wherever the tool is run from.
    inputs = [ROOT / config["input"]["base"]] + [ROOT / p for p in config["input"].get("updates", [])]
    work = ROOT / config.get("work", {}).get("dir", "build")
    kinds = [(path, input_kind(path)) for path in inputs]
    need_keys = any(k == "encrypted" for _, k in kinds)
    keys: Keys | None = None
    if need_keys:
        keys_raw = str(config["input"].get("keys", "")).strip()
        if not keys_raw:
            print("error: the keys file is not usable: no keys path given")
            return 2
        try:
            keys = Keys.load(ROOT / keys_raw)
        except (FormatError, OSError) as e:
            print(f"error: the keys file is not usable: {e}")
            return 2
    known = json.loads(HASHES.read_text(encoding="utf-8"))

    ok = True
    opened: list[FileStorage] = []
    titles: list[Title] = []
    nup_entries: list[tuple[Path, NupArchive]] = []
    produced: list[tuple[int, int]] = []
    try:
        # Open every input first: an update's RomFS is rebuilt from the base game in another file.
        for path, kind in kinds:
            print(f"{path.name}")
            if kind == "folder":
                f_ok, f_out = extract_folder_input(path, work, known, args)
                ok &= f_ok
                produced.extend(f_out)
                continue
            if kind == "nup":
                try:
                    storage, arc = open_nup(path)
                    opened.append(storage)
                    for pkg in arc.packages:
                        kind_name = "Base" if pkg.kind == KIND_BASE else "Update" if pkg.kind == KIND_UPDATE else f"Kind{pkg.kind}"
                        print(f"  NUP {kind_name} {pkg.title_id:016X} v{pkg.version}")
                    nup_entries.append((path, arc))
                except (FormatError, OSError) as e:
                    print(f"  error: {e}")
                    ok = False
                continue
            assert keys is not None
            try:
                storage = FileStorage(path)
                opened.append(storage)
                files = open_container(storage)
                tks = title_keys(files)
                for meta in content_metas(files, keys, tks):
                    print(f"  {meta.type_name} {meta.title_id:016X} v{meta.version}")
                    if meta.type_name in EXTRACTED_TYPES:
                        titles.append(Title(meta, files, tks, path.name))
            except (FormatError, OSError) as e:
                print(f"  error: {e}")
                ok = False

        if nup_entries:
            n_ok, n_out = extract_nup_inputs(nup_entries, work, known, args)
            ok &= n_ok
            produced.extend(n_out)

        if titles:
            assert keys is not None
            newest: dict[int, int] = {}
            for t in titles:
                newest[t.game_id] = max(newest.get(t.game_id, -1), t.meta.version)
            for t in titles:
                ok &= extract_title(t, titles, newest[t.game_id], keys, work, known, args)
            for g in sorted({t.game_id for t in titles}):
                best = next(t for t in titles if t.game_id == g and t.meta.version == newest[g])
                produced.append((best.meta.title_id, newest[g]))

        if args.dest:
            games = {tid & ~PATCH_BIT for tid, _ in produced}
            if len(games) != 1:
                print("  error: --dest needs exactly one game among the inputs")
                ok = False
            elif ok:
                tid, ver = max(produced, key=lambda tv: tv[1])
                ok = place_newest(tid, ver, work, args.dest)
    finally:
        for storage in opened:
            storage.close()
    return 0 if ok else 1


def place_tree(src: Path, dst: Path) -> int:
    """Place the files of src under dst: hard links when the volume allows it (no extra space or time), else copies."""
    if dst.exists():
        shutil.rmtree(dst)
    count = 0
    for p in sorted(src.rglob("*")):
        target = dst / p.relative_to(src)
        if p.is_dir():
            target.mkdir(parents=True, exist_ok=True)
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        try:
            os.link(p, target)
        except OSError:
            shutil.copy2(p, target)
        count += 1
    return count


def place_newest(title_id: int, version: int, work: Path, dest: Path) -> bool:
    """Place the extracted exefs/, romfs/ and manifest.json of one version in dest (the runtime's --exefs/--romfs)."""
    src = work / "extract" / f"{title_id:016X}" / f"v{version}"
    if not (src / "exefs").is_dir():
        print(f"  error: {src / 'exefs'} does not exist")
        return False
    dest.mkdir(parents=True, exist_ok=True)
    for name in ("exefs", "romfs"):
        if (src / name).is_dir():
            n = place_tree(src / name, dest / name)
            print(f"  placed {n} files in {dest / name}")
    manifest = src / "manifest.json"
    if manifest.is_file():
        shutil.copy2(manifest, dest / "manifest.json")
    return True


def extract_title(t: Title, titles: list[Title], newest: int, keys: Keys, work: Path, known: dict, args) -> bool:
    meta = t.meta
    print(f"{meta.type_name} {meta.title_id:016X} v{meta.version} ({t.source})")
    if args.no_romfs:
        skip = "--no-romfs"
    elif meta.version != newest:
        skip = f"v{newest} is newer"
    else:
        skip = None
    out = work / "extract" / f"{meta.title_id:016X}" / f"v{meta.version}"
    manifest_path = out / "manifest.json"
    if manifest_path.is_file() and not args.force:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        if skip is not None or isinstance(manifest.get("romfs"), dict):
            print(f"  already extracted to {out}")
            return check_hashes(meta, manifest["exefs"], known, meta.version == newest)

    def base() -> Storage:
        games = [g for g in titles if g.meta.type_name == "Application" and g.meta.title_id == t.game_id]
        if not games:
            raise FormatError(f"base game {t.game_id:016X} is not among the inputs")
        nca = games[0].program(keys)
        return nca.open_section(romfs_section(nca))

    try:
        partial = out.with_name(out.name + ".partial")
        shutil.rmtree(partial, ignore_errors=True)
        report = extract_program(t.program(keys), partial, skip,
                                 base if meta.type_name == "Patch" else None, args.verify)
        manifest = {"title_id": f"{meta.title_id:016X}", "version": meta.version,
                    "type": meta.type_name, "source": t.source, **report}
        (partial / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        shutil.rmtree(out, ignore_errors=True)
        partial.rename(out)
    except (FormatError, OSError) as e:
        print(f"  error: {e}")
        return False
    print(f"  extracted to {out}")
    return check_hashes(meta, report["exefs"], known, meta.version == newest)


if __name__ == "__main__":
    sys.exit(main())
