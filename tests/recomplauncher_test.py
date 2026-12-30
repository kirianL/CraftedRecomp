"""Validate root recomplauncher.json and installer/make_release.py checks."""

import json
import os
import re
import sys
import unittest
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


if __name__ == "__main__":
    unittest.main()
