"""Windows environment defaults for the build scripts.

Some shells (a bare agent harness, a scheduled task, a minimal CI step) start Python with only a handful of
environment variables. The Windows toolchain this project drives reads the standard ones and fails in obscure ways
when they are missing:

  TEMP / TMP                 clang: "unable to make temporary file: No such file or directory"
  ProgramFiles(x86)         NuGet: "Value cannot be null. (Parameter 'path1')" while restoring
  ProgramData                NuGet machine-wide settings directory (same restore error)
  OS=Windows_NT              NativeAOT: "Cross-OS native compilation is not supported."
  USERPROFILE / APPDATA      NuGet, .NET SDK and vswhere (VS 18 is not found without them)
  LOCALAPPDATA               NuGet HTTP cache and the dotnet CLI home

ensure() fills in only the variables that are missing (it never overwrites a value the shell already has) and puts
them in os.environ so every child process inherits them: Ninja, clang, dotnet, vswhere. Standard library only.

    import hostenv; hostenv.ensure()
"""
import os
from pathlib import Path


def _home() -> Path:
    for key in ('USERPROFILE', 'HOME'):
        value = os.environ.get(key)
        if value:
            return Path(value)
    return Path.home()


def defaults() -> dict:
    """The standard Windows variables the build tools expect, with this machine's values."""
    if os.name != 'nt':
        return {}
    home = _home()
    local = home / 'AppData' / 'Local'
    roaming = home / 'AppData' / 'Roaming'
    temp = local / 'Temp'
    drive = home.drive or 'C:'
    return {
        'TEMP': str(temp),
        'TMP': str(temp),
        'USERPROFILE': str(home),
        'APPDATA': str(roaming),
        'LOCALAPPDATA': str(local),
        'HOMEDRIVE': drive,
        'HOMEPATH': str(home)[len(drive):] if str(home).lower().startswith(drive.lower()) else str(home),
        'ProgramData': drive + r'\ProgramData',
        'ALLUSERSPROFILE': drive + r'\ProgramData',
        'PUBLIC': drive + r'\Users\Public',
        'ProgramFiles': drive + r'\Program Files',
        'ProgramFiles(x86)': drive + r'\Program Files (x86)',
        'CommonProgramFiles': drive + r'\Program Files\Common Files',
        'SystemDrive': drive,
        'SystemRoot': drive + r'\Windows',
        'windir': drive + r'\Windows',
        'ComSpec': drive + r'\Windows\system32\cmd.exe',
        'OS': 'Windows_NT',
    }


def ensure() -> dict:
    """Sets the missing Windows variables in os.environ and returns the ones it added."""
    added = {}
    for name, value in defaults().items():
        if not os.environ.get(name):
            os.environ[name] = value
            added[name] = value
    if os.name == 'nt':
        Path(os.environ['TEMP']).mkdir(parents=True, exist_ok=True)
    return added


# MSYS2 CLANG64 prefix: one folder with clang, lld, libc++ (what the runtime links) and ninja, like the launcher's
# toolchain (installer/toolchain.py, a pinned set of CLANG64 packages).
MSYS2_CLANG64 = Path(r'C:\msys64\clang64')


def toolchain_prefix():
    """The toolchain prefix tools/build_game.py compiles and links with, or None.

    CRAFTED_TOOLCHAIN when set (the launcher passes it). On Windows, when it is not set and C:\\msys64\\clang64 has
    clang.exe, that CLANG64 prefix is used: the runtime links libc++, which the UCRT64 clang does not use. None
    otherwise: clang and Ninja come from PATH."""
    value = os.environ.get('CRAFTED_TOOLCHAIN')
    if value:
        return Path(value)
    if os.name == 'nt' and (MSYS2_CLANG64 / 'bin' / 'clang.exe').is_file():
        return MSYS2_CLANG64
    return None
