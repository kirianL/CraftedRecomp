"""Target game metadata for Yoshi's Crafted World (1.0.1 / v65536).

Standard library only.
"""
import json
from pathlib import Path

GAME = 'yoshi'
TITLE_ID = '01006000040C2000'
UPDATE_ID = '01006000040C2800'
TITLE = "Yoshi's Crafted World"
DEFAULT_MODULES = 'main,sdk'


def exefs_name(exefs):
    """<title id>-v<version> for a generated/ folder, from manifest.json beside exefs/, else the parent folder name."""
    exefs = Path(exefs)
    try:
        data = json.loads((exefs.parent / 'manifest.json').read_text(encoding='utf-8'))
        return f'{data["title_id"]}-v{data["version"]}'
    except (OSError, ValueError, KeyError, TypeError):
        return exefs.parent.name
