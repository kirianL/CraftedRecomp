"""Audit an ExeFS directory (NSO modules + main.npdm) for the Yoshi's Crafted World port.

Reads only the files given and prints a report (optionally written as JSON):

  - module list, sizes, build ids, NSO flags, LZ4 compression per segment and the zbic flag
  - main.npdm: Title ID, process name, main thread priority, core and stack size (META + ACI0)
  - imports of every module, classified the way runtime/loader.c binds them:
      observer (runtime/*.c HOST_OBSERVER), override (runtime/*.c HOST_OVERRIDE), defined by another
      module (guest), weak unresolved, strong unresolved (calling one is a fatal in the runtime)
  - nn:: imports per module (demangled with llvm-cxxfilt when available), grouped by submodule
  - strings that identify the NintendoSDK, Unreal Engine 4 and common middleware
  - runtime overrides that no module of this ExeFS uses

Usage: python tools/audit_exefs.py EXEFS [--json OUT.json] [--runtime DIR]
"""
import argparse
import json
import re
import shutil
import struct
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'recomp'))
from nso import Nso  # noqa: E402

NOT_MODULES = {'main.npdm'}
MARKERS = {
    'NintendoSDK': 'NintendoSDK',
    'UnrealEngine': 'UnrealEngine',
    'UE4_build': '++UE4+',
    'EpicGames': 'Epic Games',
    'Wwise': 'Wwise',
    'Audiokinetic': 'Audiokinetic',
    'Scaleform': 'Scaleform',
    'CRIWARE': 'CRIWARE',
    'NVN': 'nvn',
}
PRINTABLE = re.compile(rb'[\x20-\x7e]{6,}')
MAX_SAMPLES = 8
HOST_RE = re.compile(r'HOST_(OVERRIDE|OBSERVER)\(\s*([A-Za-z_][A-Za-z0-9_]*|"[^"]+")\s*,')
DEFINE_RE = re.compile(r'^\s*#define\s+([A-Za-z_][A-Za-z0-9_]*)\s+"([^"]*)"\s*$', re.M)
NINTENDO_SDK_RE = re.compile(r'NintendoSDK[-\w. ]*')
UE4_VERSION_RE = re.compile(r'(?:\+\+UE4\+Release-|\+UnrealEngine-)([0-9_.]+)')
NN_RE = re.compile(r'nn::([A-Za-z0-9_]+)::')


def find_cxxfilt():
    for p in (shutil.which('llvm-cxxfilt'), r'C:\msys64\clang64\bin\llvm-cxxfilt.exe',
              r'C:\msys64\ucrt64\bin\llvm-cxxfilt.exe', '/usr/bin/llvm-cxxfilt'):
        if p and Path(p).is_file():
            return str(p)
    return None


def demangle(names):
    """{mangled: demangled}; llvm-cxxfilt when found, else the names as they are."""
    tool = find_cxxfilt()
    if not tool or not names:
        return {n: n for n in names}
    r = subprocess.run([tool], input='\n'.join(names) + '\n', capture_output=True, text=True)
    out = r.stdout.splitlines()
    return dict(zip(names, out)) if len(out) == len(names) else {n: n for n in names}


def runtime_host_symbols(runtime_dir):
    """(overrides, observers): {symbol: file name} from the HOST_OVERRIDE / HOST_OBSERVER tables of runtime/*.c.

    The symbol may be a string literal or a macro that expands to one (fs_host.c S_OPEN_FILE and friends,
    kernel.h KERN_SYM_*); the string macros of the runtime are collected first."""
    overrides, observers = {}, {}
    files = sorted(list(Path(runtime_dir).glob('*.c')) + list(Path(runtime_dir).glob('*.h')) +
                   list((Path(runtime_dir) / 'platform').glob('*.c')))
    texts, defines = {}, {}
    for p in files:
        text = p.read_text(encoding='utf-8', errors='replace')
        texts[p] = text
        defines.update(DEFINE_RE.findall(text))
    for p, text in texts.items():
        if p.name == 'hostfn.c':
            continue
        for line in text.splitlines():
            stripped = line.strip()
            if stripped.startswith('#') or stripped.startswith('//'):
                continue   # macro definitions (host.h) and comments
            for kind, arg in HOST_RE.findall(line):
                if arg.startswith('"'):
                    symbol = arg[1:-1]
                elif arg in defines:
                    symbol = defines[arg]
                else:
                    raise SystemExit(f'{p.name}: cannot resolve the host symbol macro {arg}')
                (overrides if kind == 'OVERRIDE' else observers)[symbol] = p.name
    return overrides, observers


def module_report(path):
    n = Nso(str(path))
    raw = path.read_bytes()
    flags = struct.unpack_from('<I', raw, 0x0C)[0]
    imports = [s[0] for s in n.imports()]
    exports = [s[0] for s in n.exports()]
    strings = [m.group().decode('ascii', 'replace') for m in PRINTABLE.finditer(bytes(n.image))]
    markers = {}
    for label, needle in MARKERS.items():
        hits = [s for s in strings if needle.lower() in s.lower()]
        if hits:
            markers[label] = {'count': len(hits), 'samples': hits[:MAX_SAMPLES]}
    sdk_paths = sorted({s for s in strings if 'NintendoSDK' in s or 'NDIEnv' in s})
    ue4 = sorted({m.group(0) for s in strings for m in [UE4_VERSION_RE.search(s)] if m})
    return {
        'file': path.name,
        'file_size': len(raw),
        'build_id': n.build_id,
        'flags': f'{flags:#x}',
        'compressed': [bool(flags & (1 << i)) for i in range(3)],
        'zbic': bool(flags & 0x80),
        'image_size': n.size,
        'text': [n.text[0], n.text[1]],
        'rodata': [n.rodata[0], n.rodata[1]],
        'data': [n.data[0], n.data[1]],
        'bss_size': n.bss_size,
        'needed': n.needed,
        'syms': len(n.syms),
        'imports_total': len(imports),
        'exports_total': len(exports),
        'exports': exports,
        'imports': imports,
        'markers': markers,
        'sdk_paths': sdk_paths[:MAX_SAMPLES],
        'ue4_versions': ue4[:MAX_SAMPLES],
    }


def npdm_report(path):
    raw = path.read_bytes()
    out = {'file': path.name, 'file_size': len(raw), 'magic': raw[:4].decode('ascii', 'replace')}
    if raw[:4] != b'META' or len(raw) < 0x100:
        return out
    stack, = struct.unpack_from('<I', raw, 0x1C)
    out.update({
        'priority': raw[0x0E],
        'core': raw[0x0F],
        'stack_size': stack,
        'process_name': raw[0x20:0x30].split(b'\0', 1)[0].decode('ascii', 'replace'),
        'has_ACID': raw.find(b'ACID') >= 0,
        'has_ACI0': raw.find(b'ACI0') >= 0,
    })
    aci0 = raw.find(b'ACI0')
    if aci0 >= 0 and aci0 + 0x18 <= len(raw):
        out['title_id'] = f'{struct.unpack_from("<Q", raw, aci0 + 0x10)[0]:016X}'
    return out


def classify(mods, overrides, observers):
    """Per module, the loader's binding result for each undefined named symbol (runtime/loader.c resolve)."""
    exports = {name: {s[0] for s in n.syms if s[0] and s[2] != 0} for name, n in mods.items()}
    result = {}
    for name, n in mods.items():
        by_category = defaultdict(list)
        for s in n.syms:
            sym, info = s[0], s[1]
            if not sym or s[2] != 0:
                continue
            other = [m for m in mods if m != name and sym in exports[m]]
            if sym in observers:
                cat = 'observer'
            elif sym in overrides:
                cat = 'override'
            elif other:
                cat = 'guest:' + ','.join(other)
            elif (info >> 4) == 2:
                cat = 'weak_unresolved'
            else:
                cat = 'strong_unresolved'
            by_category[cat].append(sym)
        result[name] = {k: sorted(v) for k, v in by_category.items()}
    return result, exports


def bind_report(name, r, cls, exports, overrides, observers, dm):
    """Adds the loader-binding results (runtime/loader.c resolve) and the nn:: import summary to a module report."""
    r['resolution'] = {k: len(v) for k, v in cls.items()}
    r['strong_unresolved'] = [dm.get(s, s) for s in cls.get('strong_unresolved', [])]
    r['weak_unresolved'] = [dm.get(s, s) for s in cls.get('weak_unresolved', [])]
    # A function template's demangled name carries its return type first ("void nn::hid::GetTouchScreenState..."),
    # so a name counts as nn:: when "nn::" appears anywhere in it.
    nn = sorted(s for s in r['imports'] if 'nn::' in dm.get(s, s))
    subs = Counter(m.group(1) for s in nn for m in [NN_RE.search(dm[s])] if m)
    r['nn_imports'] = {'count': len(nn), 'by_submodule': dict(subs.most_common()), 'names': [dm[s] for s in nn]}
    r['nn_imports_by_resolution'] = {
        'override': sorted(dm[s] for s in nn if s in overrides),
        'observer': sorted(dm[s] for s in nn if s in observers),
        'guest': sorted(dm[s] for s in nn if s not in overrides and s not in observers),
    }
    r['exports_count'] = len(exports.get(name, set()))
    r['exports_sample'] = sorted(exports.get(name, set()))[:40]
    r.pop('imports', None)
    r.pop('exports', None)
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('exefs', type=Path)
    ap.add_argument('--json', type=Path, help='write the whole report as JSON to this file')
    ap.add_argument('--runtime', type=Path, default=ROOT / 'runtime',
                     help='runtime directory whose HOST_OVERRIDE/HOST_OBSERVER tables are matched (default runtime/)')
    args = ap.parse_args()

    entries = sorted(p for p in args.exefs.iterdir() if p.is_file())
    report = {'exefs': str(args.exefs), 'files': [{'name': p.name, 'size': p.stat().st_size} for p in entries],
              'npdm': None, 'modules': []}
    mods, reports = {}, {}
    for p in entries:
        if p.name in NOT_MODULES:
            report['npdm'] = npdm_report(p)
            continue
        if p.read_bytes()[:4] != b'NSO0':
            continue
        mods[p.name] = Nso(str(p))
        reports[p.name] = module_report(p)

    overrides, observers = runtime_host_symbols(args.runtime)
    classification, exports = classify(mods, overrides, observers)

    all_names = sorted({sym for n in mods.values() for sym in (s[0] for s in n.syms) if sym})
    dm = demangle(all_names)

    used_overrides, used_observers = set(), set()
    print(f'ExeFS: {args.exefs}')
    for p in entries:
        print(f'  {p.name:16} {p.stat().st_size:>12,} bytes')
    if report['npdm']:
        n = report['npdm']
        print(f'NPDM {n["file"]}: title id {n.get("title_id", "?")}  process name {n.get("process_name", "?")!r}')
        print(f'  main thread: priority {n.get("priority")}  core {n.get("core")}  stack {n.get("stack_size", 0):#x} '
              f'({n.get("stack_size", 0)} bytes)')

    print(f'\nRuntime host functions ({args.runtime}): {len(overrides)} overrides, {len(observers)} observers')
    for name, r in reports.items():
        cls = classification[name]
        for cat in ('observer', 'override'):
            (used_observers if cat == 'observer' else used_overrides).update(cls.get(cat, []))
        bind_report(name, r, cls, exports, overrides, observers, dm)
        report['modules'].append(r)

        print(f'\n== {name}: {r["file_size"]:,} bytes, build {r["build_id"]}, image {r["image_size"]:#x}, '
              f'flags {r["flags"]}, zbic={r["zbic"]}, lz4={r["compressed"]}')
        print(f'   text {r["text"][0]:#x}+{r["text"][1]:#x}  rodata {r["rodata"][0]:#x}+{r["rodata"][1]:#x}  '
              f'data {r["data"][0]:#x}+{r["data"][1]:#x}  bss {r["bss_size"]:#x}')
        print(f'   needed: {r["needed"]}')
        print(f'   symbols {r["syms"]}: imports {r["imports_total"]}  exports {r["exports_total"]}')
        print(f'   binding: ' + ', '.join(f'{k}={v}' for k, v in sorted(r['resolution'].items())))
        print(f'   nn:: imports: {r["nn_imports"]["count"]}; by submodule: {r["nn_imports"]["by_submodule"]}')
        if r['strong_unresolved']:
            print(f'   STRONG UNRESOLVED ({len(r["strong_unresolved"])}):')
            for s in r['strong_unresolved']:
                print(f'     {s}')
        if r['weak_unresolved']:
            print(f'   weak unresolved ({len(r["weak_unresolved"])}): {r["weak_unresolved"]}')
        for label, m in r['markers'].items():
            print(f'   [{label}] x{m["count"]}: {m["samples"][:3]}')
        if r['sdk_paths']:
            print(f'   [SDK path] {r["sdk_paths"][:2]}')
        if r['ue4_versions']:
            print(f'   [UE4 version] {r["ue4_versions"][:6]}')

    unused_observers = sorted(f'{dm.get(s, s)} ({observers[s]})' for s in set(observers) - used_observers)
    report['runtime'] = {
        'dir': str(args.runtime),
        'overrides_total': len(overrides),
        'observers_total': len(observers),
        'overrides_used': sorted(dm.get(s, s) for s in used_overrides),
        'observers_used': sorted(dm.get(s, s) for s in used_observers),
        'overrides_unused': sorted(dm.get(s, s) for s in set(overrides) - used_overrides),
        'observers_unused': sorted(dm.get(s, s) for s in set(observers) - used_observers),
    }
    print(f'\nRuntime overrides used: {len(used_overrides)} of {len(overrides)}; observers used: '
          f'{len(used_observers)} of {len(observers)}')
    if unused_observers:
        print(f'  observers not used: {unused_observers}')
    if args.json:
        args.json.write_text(json.dumps(report, indent=1), encoding='utf-8')
        print(f'JSON written to {args.json}')


if __name__ == '__main__':
    main()
