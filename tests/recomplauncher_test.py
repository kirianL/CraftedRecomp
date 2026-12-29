"""Validate docs/recomp-launcher/recomplauncher.json and installer/make_release.py checks."""

import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "installer"))
import make_release  # noqa: E402

MANIFEST = ROOT / "docs" / "recomp-launcher" / "recomplauncher.json"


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
        self.assertEqual(doc["start"]["opens"], "launcher")
        self.assertIn("logs", doc["folders"])
        self.assertEqual(
            doc["folders"]["logs"],
            [
                {"path": "{install}/game/logs", "if": "{install}/game/logs"},
                {"path": "{install}/logs"},
            ],
        )
        self.assertIn("mods", doc["folders"])
        self.assertIn("{install}/profile/save", doc["saves"])
        self.assertEqual(doc["system"]["windows"]["version"], "10")
        self.assertEqual(doc["system"]["windows"]["graphics"], {"vulkan": "1.3"})

    def test_manifest_rejects_unknown_key(self) -> None:
        bad = json.dumps({"format": 1, "start": {"program": ["CraftedRecomp.exe"]}, "version": "0.4.0"}).encode()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(bad, {"CraftedRecomp.exe"}, "windows")

    def test_manifest_rejects_missing_executable(self) -> None:
        raw = MANIFEST.read_bytes()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(raw, {"Other.exe"}, "windows")

    def test_manifest_rejects_local_paths(self) -> None:
        bad = json.dumps({"format": 1, "name": "C:\\Users\\test", "start": {"program": ["CraftedRecomp.exe"]}}).encode()
        with self.assertRaises(SystemExit):
            make_release.validate_recomplauncher(bad, {"CraftedRecomp.exe"}, "windows")


if __name__ == "__main__":
    unittest.main()
