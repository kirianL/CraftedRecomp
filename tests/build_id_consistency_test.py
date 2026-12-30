"""Cross-check game metadata and Build ID consistency across Python, C, and JSON manifests.

Standard library only; requires no game files and no C toolchain.

Checks parity across:
  - tools/game_profile.py (VERIFIED_BUILD_ID, BASE_BUILD_ID, ACTIVE_BUILD_ID, PROFILES)
  - installer/src/tasks.c (embedded SUPPORTED_MAIN_BUILD_ID[16] byte array)
  - installer/game.json (name, base_id, update_id, version, display, romfs_bytes)
  - tools/data/exefs_hashes.json (base/update entries and valid 64-hex SHA-256 hashes)
  - runtime/game_profile.h (game identity constants, plus Build ID macro parity if declared)
"""

import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import game_profile  # noqa: E402

HEX32_RE = re.compile(r"^[0-9a-f]{32}$")
HEX64_RE = re.compile(r"^[0-9a-f]{64}$")
TITLE_ID_RE = re.compile(r"^[0-9A-F]{16}$")
REQUIRED_EXEFS_MODULES = ("main", "main.npdm", "rtld", "sdk")


def parse_tasks_c_build_id(text: str) -> str:
    """Extract lowercase hex string from SUPPORTED_MAIN_BUILD_ID[16] in installer/src/tasks.c."""
    match = re.search(
        r"static\s+const\s+unsigned\s+char\s+SUPPORTED_MAIN_BUILD_ID\s*\[\s*16\s*\]\s*=\s*\{([^}]+)\};",
        text,
        re.S,
    )
    if not match:
        raise AssertionError("SUPPORTED_MAIN_BUILD_ID[16] definition not found in installer/src/tasks.c")
    raw_bytes = re.findall(r"0x([0-9a-fA-F]{2})", match.group(1))
    if len(raw_bytes) != 16:
        raise AssertionError(f"expected 16 hex byte literals in SUPPORTED_MAIN_BUILD_ID, found {len(raw_bytes)}")
    return "".join(b.lower() for b in raw_bytes)


def parse_header_define(text: str, name: str) -> str | None:
    """Return raw value token for `#define <name> <value>` if present."""
    match = re.search(rf"^\s*#define\s+{re.escape(name)}\s+(.+?)\s*$", text, re.M)
    if not match:
        return None
    return match.group(1).split("//", 1)[0].strip()


class BuildIdConsistencyTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.tasks_c = (ROOT / "installer" / "src" / "tasks.c").read_text(encoding="utf-8")
        cls.game_json = json.loads((ROOT / "installer" / "game.json").read_text(encoding="utf-8"))
        cls.exefs_hashes = json.loads((ROOT / "tools" / "data" / "exefs_hashes.json").read_text(encoding="utf-8"))
        cls.game_profile_h = (ROOT / "runtime" / "game_profile.h").read_text(encoding="utf-8")

    def test_game_profile_catalogue(self) -> None:
        self.assertRegex(game_profile.VERIFIED_BUILD_ID, HEX32_RE)
        self.assertRegex(game_profile.BASE_BUILD_ID, HEX32_RE)
        self.assertNotEqual(game_profile.VERIFIED_BUILD_ID, game_profile.BASE_BUILD_ID)
        self.assertEqual(game_profile.ACTIVE_BUILD_ID, game_profile.VERIFIED_BUILD_ID)

        self.assertRegex(game_profile.TITLE_ID, TITLE_ID_RE)
        self.assertRegex(game_profile.UPDATE_ID, TITLE_ID_RE)
        self.assertNotEqual(game_profile.TITLE_ID, game_profile.UPDATE_ID)

        self.assertIn(game_profile.VERIFIED_BUILD_ID, game_profile.PROFILES)
        self.assertIn(game_profile.BASE_BUILD_ID, game_profile.PROFILES)

        active = game_profile.PROFILES[game_profile.VERIFIED_BUILD_ID]
        self.assertEqual(active["version"], "1.0.1")
        self.assertEqual(active["title_id"], game_profile.UPDATE_ID)
        self.assertEqual(active["package_version"], 65536)
        self.assertIs(active["populated"], True)

        base = game_profile.PROFILES[game_profile.BASE_BUILD_ID]
        self.assertEqual(base["version"], "1.0.0")
        self.assertEqual(base["title_id"], game_profile.TITLE_ID)
        self.assertEqual(base["package_version"], 0)
        self.assertIs(base["populated"], False)

        selected = game_profile.select_profile(game_profile.VERIFIED_BUILD_ID)
        self.assertEqual(selected["build_id"], game_profile.VERIFIED_BUILD_ID)
        with self.assertRaisesRegex(ValueError, "not populated"):
            game_profile.select_profile(game_profile.BASE_BUILD_ID)

    def test_installer_tasks_c_build_id_matches_profile(self) -> None:
        embedded = parse_tasks_c_build_id(self.tasks_c)
        self.assertEqual(embedded, game_profile.VERIFIED_BUILD_ID)
        self.assertIn('#include "../../runtime/game_profile.h"', self.tasks_c)

    def test_installer_game_json_matches_profile(self) -> None:
        active = game_profile.PROFILES[game_profile.VERIFIED_BUILD_ID]
        meta = self.game_json
        self.assertEqual(meta["name"], game_profile.TITLE)
        self.assertEqual(meta["base_id"], game_profile.TITLE_ID)
        self.assertEqual(meta["update_id"], game_profile.UPDATE_ID)
        self.assertEqual(meta["version"], active["package_version"])
        self.assertEqual(meta["display"], active["version"])
        self.assertIsInstance(meta["romfs_bytes"], int)
        self.assertGreater(meta["romfs_bytes"], 0)

    def test_exefs_hashes_entries_and_sha256_format(self) -> None:
        base = game_profile.PROFILES[game_profile.BASE_BUILD_ID]
        active = game_profile.PROFILES[game_profile.VERIFIED_BUILD_ID]
        base_ver = str(base["package_version"])
        update_ver = str(active["package_version"])

        self.assertIn(game_profile.TITLE_ID, self.exefs_hashes)
        self.assertIn(game_profile.UPDATE_ID, self.exefs_hashes)
        self.assertIn(base_ver, self.exefs_hashes[game_profile.TITLE_ID])
        self.assertIn(update_ver, self.exefs_hashes[game_profile.UPDATE_ID])

        base_entry = self.exefs_hashes[game_profile.TITLE_ID][base_ver]
        update_entry = self.exefs_hashes[game_profile.UPDATE_ID][update_ver]
        for label, entry in (("base", base_entry), ("update", update_entry)):
            for module in REQUIRED_EXEFS_MODULES:
                self.assertIn(module, entry, f"missing {label} ExeFS hash for {module}")

        # Validate every SHA-256 digest in tools/data/exefs_hashes.json.
        for title_id, versions in self.exefs_hashes.items():
            self.assertRegex(title_id, TITLE_ID_RE)
            for version, modules in versions.items():
                self.assertRegex(version, r"^\d+$")
                self.assertIsInstance(modules, dict)
                for module, digest in modules.items():
                    self.assertIsInstance(digest, str, f"{title_id}/{version}/{module} hash is not a string")
                    self.assertRegex(digest, HEX64_RE, f"invalid SHA-256 for {title_id}/{version}/{module}")

        # Base 1.0.0 and update 1.0.1 main executables must have distinct SHA-256 digests.
        self.assertNotEqual(base_entry["main"], update_entry["main"])

    def test_runtime_game_profile_h_matches_profile(self) -> None:
        name = parse_header_define(self.game_profile_h, "CRAFTED_GAME_NAME")
        title = parse_header_define(self.game_profile_h, "CRAFTED_GAME_TITLE")
        app_id = parse_header_define(self.game_profile_h, "CRAFTED_APPLICATION_ID")

        self.assertEqual(name, f'"{game_profile.GAME}"')
        self.assertEqual(title, f'"{game_profile.TITLE}"')
        self.assertIsNotNone(app_id)
        assert app_id is not None
        self.assertEqual(int(app_id.rstrip("uUlL"), 16), int(game_profile.TITLE_ID, 16))

        # If runtime/game_profile.h declares a Build ID macro, require exact parity with VERIFIED_BUILD_ID.
        for match in re.finditer(r"^\s*#define\s+(CRAFTED_\w*BUILD_ID\w*)\s+(.+?)\s*$", self.game_profile_h, re.M):
            macro_name = match.group(1)
            raw_val = match.group(2).split("//", 1)[0].strip().strip('"').lower()
            if "BASE" in macro_name:
                self.assertEqual(raw_val, game_profile.BASE_BUILD_ID, f"{macro_name} mismatches BASE_BUILD_ID")
            else:
                self.assertEqual(raw_val, game_profile.VERIFIED_BUILD_ID,
                                 f"{macro_name} mismatches VERIFIED_BUILD_ID")


if __name__ == "__main__":
    unittest.main(verbosity=2)
