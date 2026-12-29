"""Target game metadata and versioned Build ID profiles for Yoshi's Crafted World.

Standard library only.

Each profile is keyed by the main NSO Build ID (NSO0 header bytes 0x40..0x60, trailing NULs trimmed). Version-specific
patch and runtime offsets live behind the same Build ID in recomp/patches.py and runtime/frame_rate.c; this module is
the shared catalogue that both languages are checked against.
"""
import json
from pathlib import Path

GAME = 'yoshi'
TITLE_ID = '01006000040C2000'
UPDATE_ID = '01006000040C2800'
TITLE = "Yoshi's Crafted World"
DEFAULT_MODULES = 'main,sdk'

# main NSO Build ID of the verified active update (display version 1.0.1 / package version 65536).
VERIFIED_BUILD_ID = '44ae9fd12897c7028bdc393bb0d833d3'
# main NSO Build ID of the local base dump (display version 1.0.0 / package version 0). The profile is catalogued, but
# its version-specific addresses are not populated yet and it is refused at boot until they are located and verified.
BASE_BUILD_ID = '7253a3bbe715d0922d83a27f62b9e065'
ACTIVE_BUILD_ID = VERIFIED_BUILD_ID

PROFILE_SCHEMA = ('version', 'title_id', 'package_version', 'populated')

PROFILES = {
    VERIFIED_BUILD_ID: {
        'version': '1.0.1',
        'title_id': UPDATE_ID,
        'package_version': 65536,
        'populated': True,
    },
    BASE_BUILD_ID: {
        'version': '1.0.0',
        'title_id': TITLE_ID,
        'package_version': 0,
        'populated': False,
    },
}

# Field order of the versioned profile struct/table in runtime/frame_rate.c (checked by tests/game_profile_test.py).
RUNTIME_PROFILE_FIELDS = (
    'build_id', 'version', 'populated',
    'engine_ptr', 'engine_tick', 'engine_mode_fn',
    'app_fixed_dt_slot', 'app_dt_slot', 'app_benchmarking_slot', 'app_fixed_step_slot',
    'cvar_dof_data_slot',
    'cvar_bloom_data_slot', 'cvar_shadow_data_slot', 'cvar_post_aa_data_slot', 'cvar_screen_pct_data_slot',
    'cvar_feature_aa_data_slot', 'cvar_dyn_res_data_slot', 'cvar_tonemap_q_data_slot', 'cvar_sharpen_data_slot',
    'cvar_reg_post_fn', 'cvar_reg_drs_fn', 'cvar_reg_tonemap_fn',
)

# NSO0 header: magic at 0, Build ID occupies 0x40..0x60.
NSO_MAGIC = b'NSO0'
NSO_HEADER_SIZE = 0x60
NSO_BUILD_ID_OFFSET = 0x40
NSO_BUILD_ID_SIZE = 0x20


def parse_build_id(header, source='NSO header'):
    """Build ID hex string from the first 0x60 bytes of an NSO0 image (trailing NULs trimmed)."""
    header = bytes(header)
    if len(header) < NSO_HEADER_SIZE or header[:4] != NSO_MAGIC:
        raise ValueError(f'{source}: not an NSO0 header (need at least {NSO_HEADER_SIZE:#x} bytes starting with NSO0)')
    raw = header[NSO_BUILD_ID_OFFSET:NSO_BUILD_ID_OFFSET + NSO_BUILD_ID_SIZE].rstrip(b'\0')
    if not raw:
        raise ValueError(f'{source}: empty NSO Build ID')
    return raw.hex()


def read_build_id(path):
    """Build ID of an exefs/main NSO file, reading only its header."""
    path = Path(path)
    try:
        with path.open('rb') as f:
            header = f.read(NSO_HEADER_SIZE)
    except OSError as e:
        raise ValueError(f'{path}: cannot read NSO header: {e}') from e
    return parse_build_id(header, str(path))


def exefs_build_id(exefs_dir):
    """Build ID of exefs/main inside an ExeFS directory."""
    return read_build_id(Path(exefs_dir) / 'main')


def profile_info(build_id):
    """Metadata for a known main NSO Build ID; raises ValueError for an unknown Build ID."""
    key = str(build_id).lower()
    profile = PROFILES.get(key)
    if profile is None:
        known = ', '.join(f'{bid} ({p["version"]})' for bid, p in PROFILES.items())
        raise ValueError(f'unknown main NSO Build ID {build_id!r}; known profiles: {known}')
    return {'build_id': key, **profile}


def select_profile(build_id):
    """Metadata for a known and populated main NSO Build ID; rejects unknown or unpopulated Build IDs."""
    profile = profile_info(build_id)
    if not profile['populated']:
        raise ValueError(
            f'main NSO Build ID {profile["build_id"]} is {profile["version"]}, whose versioned addresses are not '
            f'populated yet (verified active profile: {ACTIVE_BUILD_ID})')
    return profile


def exefs_name(exefs):
    """<title id>-v<version> for a generated/ folder, from manifest.json beside exefs/, else the parent folder name."""
    exefs = Path(exefs)
    try:
        data = json.loads((exefs.parent / 'manifest.json').read_text(encoding='utf-8'))
        return f'{data["title_id"]}-v{data["version"]}'
    except (OSError, ValueError, KeyError, TypeError):
        return exefs.parent.name
