"""Validate root recomplauncher.json and installer/make_release.py checks."""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "installer"))
import make_release  # noqa: E402

MANIFEST = ROOT / "recomplauncher.json"
CFG_DEFAULTS = ROOT / "runtime" / "cfg_defaults.h"


def load_cfg_defaults() -> dict[str, str]:
    text = CFG_DEFAULTS.read_text(encoding="utf-8")
    out: dict[str, str] = {}
    for name, val in re.findall(r'\{"(CRAFTED_[A-Z0-9_]+)",\s*"([^"]*)"\}', text):
        out.setdefault(name[len("CRAFTED_"):].lower(), val)
    return out


class RecompLauncherManifestTest(unittest.TestCase):
    def test_manifest_valid_for_windows(self) -> None:
        raw = MANIFEST.read_bytes()
        make_release.validate_recomplauncher(raw, {"CraftedRecomp.exe"}, "windows")
        doc = json.loads(raw.decode("utf-8"))
        self.assertEqual(doc["$schema"], "https://recomplauncher.com/schema/recomplauncher.json")
        self.assertEqual(doc["format"], 1)
        self.assertEqual(doc["name"], "CraftedRecomp")
        self.assertEqual(doc["repo"], "kirianL/CraftedRecomp")
        self.assertEqual(doc["start"]["program"], ["CraftedRecomp.exe"])
        self.assertEqual(doc["start"]["args"], ["--play"])
        self.assertEqual(doc["start"]["opens"], "game")
        self.assertEqual(doc["prepare"]["program"], ["CraftedRecomp.exe"])
        self.assertTrue(doc["prepare"]["keeps_copy"])
        self.assertEqual(doc["prepare"]["done"], ["{install}/game/yoshi_game.exe", "{install}/game/build.version"])
        inputs_by_id = {inp["id"]: inp for inp in doc["inputs"]}
        self.assertIn("game", inputs_by_id)
        self.assertEqual(inputs_by_id["game"]["formats"][0], {"type": "file", "extensions": ["nup"]})
        self.assertEqual(inputs_by_id["game"]["check"]["nup_build_id"], "44ae9fd12897c7028bdc393bb0d833d3")
        self.assertIn("keys", inputs_by_id)
        self.assertIn("update", inputs_by_id)
        self.assertIn("dlss", inputs_by_id)
        self.assertEqual(inputs_by_id["dlss"]["shared"], "nvidia.dlss")
        self.assertEqual(inputs_by_id["dlss"]["destination"], "game/nvngx_dlss.dll")
        self.assertEqual(
            doc["saves"],
            [
                "{install}/profile/save",
                "{install}/profile/settings.ini",
                "{install}/profile/account.uid",
            ],
        )
        self.assertEqual(
            doc["folders"]["logs"],
            [
                {"path": "{install}/game/logs", "if": "{install}/game/logs"},
                {"path": "{install}/logs"},
            ],
        )
        self.assertIn("mods", doc["folders"])
        action_ids = {a["id"] for a in doc["actions"]}
        self.assertIn("mods", action_ids)
        self.assertIn("saves", action_ids)
        self.assertIn("logs", action_ids)
        self.assertIn("cache", action_ids)
        self.assertEqual(doc["exit_codes"]["20"], "The game has not been built yet. Run Easy Setup from the game's page to build it from your copy.")
        self.assertEqual(doc["system"]["windows"]["version"], "10")
        self.assertEqual(doc["system"]["windows"]["graphics"], {"vulkan": "1.3"})

    def test_settings_keys_match_cfg_defaults(self) -> None:
        doc = json.loads(MANIFEST.read_text(encoding="utf-8"))
        defaults = load_cfg_defaults()
        for setting in doc["settings"]:
            if "slider" in setting:
                key = setting["slider"]["key"]
                if key == "window_mode":
                    continue
                self.assertIn(key, defaults, f"slider key {key!r} missing from cfg_defaults.h")
                self.assertEqual(setting["defaults"][key], defaults[key], f"default mismatch for {key}")
            for choice in setting.get("choices", []):
                for key in choice.get("set", {}):
                    if key == "window_mode":
                        continue
                    self.assertIn(key, defaults, f"choice key {key!r} missing from cfg_defaults.h")
            for key, val in setting.get("defaults", {}).items():
                if key == "window_mode":
                    self.assertEqual(val, "windowed")
                    continue
                self.assertIn(key, defaults, f"default key {key!r} missing from cfg_defaults.h")
                self.assertEqual(val, defaults[key], f"default mismatch for {key}")

    def test_optional_jsonschema_validation(self) -> None:
        schema_path = os.environ.get("RECOMPLAUNCHER_SCHEMA_PATH", "")
        if not schema_path or not Path(schema_path).is_file():
            self.skipTest("RECOMPLAUNCHER_SCHEMA_PATH not set")
        import jsonschema  # type: ignore[import-not-found]

        schema = json.loads(Path(schema_path).read_text(encoding="utf-8"))
        doc = json.loads(MANIFEST.read_text(encoding="utf-8"))
        jsonschema.Draft7Validator(schema).validate(doc)

    def test_manifest_rejects_unknown_key(self) -> None:
        bad = json.dumps({"format": 1, "start": {"program": ["CraftedRecomp.exe"]}, "version": "0.4.0"}).encode()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(bad, {"CraftedRecomp.exe"}, "windows")

    def test_manifest_rejects_missing_executable(self) -> None:
        raw = MANIFEST.read_bytes()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(raw, {"Other.exe"}, "windows")

    def test_manifest_rejects_missing_prepare_executable(self) -> None:
        bad = json.dumps({
            "format": 1,
            "start": {"program": ["CraftedRecomp.exe"]},
            "prepare": {"program": ["Missing.exe"]},
        }).encode()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(bad, {"CraftedRecomp.exe"}, "windows")

    def test_manifest_rejects_local_paths(self) -> None:
        bad = json.dumps({"format": 1, "name": "C:\\Users\\test", "start": {"program": ["CraftedRecomp.exe"]}}).encode()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(bad, {"CraftedRecomp.exe"}, "windows")

    def test_make_release_bundles_manifest_at_zip_root(self) -> None:
        ver = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            launcher = t / "launcher"
            xlate = t / "xlate"
            toolchain = t / "toolchain"
            out = t / "out"
            launcher.mkdir()
            xlate.mkdir()
            toolchain.mkdir()
            for name in ("CraftedRecomp.exe", "SDL3.dll", "libiconv-2.dll"):
                (launcher / name).write_bytes(b"stub")
            for name in ("CraftedRecomp_xlate.exe", "CraftedRecomp_xlate.id"):
                (xlate / name).write_bytes(b"stub")
            (toolchain / "toolchain.id").write_text("0123456789abcdef0123456789abcdef\n", encoding="utf-8")
            for rel in (
                "share/licenses/SDL3/LICENSE.txt",
                "share/licenses/libiconv/COPYING.LIB",
                "share/licenses/libvpx/LICENSE",
                "share/licenses/libvpx/PATENTS",
                "share/licenses/opus/COPYING",
            ):
                p = toolchain / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_text("license\n", encoding="utf-8")
            cmd = [
                sys.executable, str(ROOT / "installer" / "make_release.py"),
                "--platform", "windows",
                "--launcher", str(launcher),
                "--xlate", str(xlate),
                "--toolchain", str(toolchain),
                "--src", str(ROOT),
                "--version", ver,
                "--out", str(out),
            ]
            subprocess.run(cmd, check=True, capture_output=True, text=True)
            zip_path = out / f"CraftedRecomp-{ver}-windows-x64.zip"
            self.assertTrue(zip_path.is_file())
            with zipfile.ZipFile(zip_path) as z:
                names = set(z.namelist())
                self.assertIn("recomplauncher.json", names)
                rl_bytes = z.read("recomplauncher.json")
                self.assertEqual(rl_bytes, MANIFEST.read_bytes())
                make_release.validate_recomplauncher(rl_bytes, names, "windows")

    def test_launcher_recomp_mode_suppresses_self_update_and_syncs_version(self) -> None:
        if os.name != "nt":
            self.skipTest("Windows launcher binary test")
        src_bin = ROOT / "build" / "launcher" / "bin"
        src_exe = src_bin / "CraftedRecomp.exe"
        if not src_exe.is_file():
            self.skipTest("build/launcher/bin/CraftedRecomp.exe not built")
        ver = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
        with tempfile.TemporaryDirectory() as tmp:
            inst = Path(tmp)
            for name in ("CraftedRecomp.exe", "SDL3.dll", "libiconv-2.dll"):
                shutil.copy2(src_bin / name, inst / name)
            orig_bytes = (inst / "CraftedRecomp.exe").read_bytes()
            for vdir in ("0.4.3", ver):
                d = inst / "versions" / vdir
                d.mkdir(parents=True, exist_ok=True)
                (d / "game.json").write_text("{}\n", encoding="utf-8")
            (inst / "current.txt").write_text("0.4.3\n", encoding="utf-8")
            (inst / "launcher.toml").write_text("[update]\napi = 'http://127.0.0.1:1'\n", encoding="utf-8")
            stage = inst / ".stage"
            stage.mkdir()
            (stage / "CraftedRecomp.exe").write_bytes(b"STALE")
            (inst / "update.journal").write_text(
                "move\t.stage/CraftedRecomp.exe\tCraftedRecomp.exe\ncurrent\t0.4.3\n", encoding="utf-8"
            )
            env = os.environ.copy()
            env["RECOMPLAUNCHER"] = "1"
            expected = {
                "check": "self-update disabled under RecompLauncher",
                "update": "self-update disabled under RecompLauncher",
                "dlss": "DLSS download disabled under RecompLauncher",
            }
            for task, marker in expected.items():
                res = subprocess.run(
                    [str(inst / "CraftedRecomp.exe"), "--headless", "--do", task],
                    cwd=str(inst),
                    env=env,
                    capture_output=True,
                    text=True,
                    timeout=30,
                )
                self.assertEqual(res.returncode, 0, f"--do {task} failed: {res.stdout}{res.stderr}")
                log_text = (inst / "logs" / "launcher.log").read_text(encoding="utf-8")
                self.assertIn("update.journal ignored under RecompLauncher", log_text)
                self.assertIn(f"version in use: {ver}", log_text)
                self.assertIn(marker, log_text)
            self.assertTrue((inst / "update.journal").is_file())
            self.assertEqual((inst / "CraftedRecomp.exe").read_bytes(), orig_bytes)
            self.assertTrue((inst / "versions" / ver / "game.json").is_file())
            cur_lines = (inst / "current.txt").read_text(encoding="utf-8").splitlines()
            self.assertGreaterEqual(len(cur_lines), 2)
            self.assertEqual(cur_lines[:2], [ver, "0.4.3"])


if __name__ == "__main__":
    unittest.main()
