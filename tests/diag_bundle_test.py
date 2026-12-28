"""Privacy and integrity test for the Report a problem diagnostic bundle (runtime/diag_bundle.c).

Creates a temporary profile with decoy game files, saves, keys, a settings.ini with a Windows user path and a
logs/runtime.log with an AppData path, then compiles and runs a small C harness that calls diag_create_bundle().
Checks that the generated ZIP is valid, contains only the expected whitelist entries, excludes all sensitive
decoys and redacts the Windows user name to %USERPROFILE%.

    python tests/diag_bundle_test.py
"""

import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hostenv  # noqa: E402

USER_NAME = "TestUserName"
USER_PATH = "C:\\Users\\" + USER_NAME
APP_DATA_PATH = USER_PATH + "\\AppData\\Local\\CraftedRecomp\\logs\\runtime.log"
SETTINGS_PATH = USER_PATH + "\\Desktop\\secret"

HARNESS = r"""
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cfg.h"
#include "diag_bundle.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "host.h"
#include "ov.h"
#include "platform/platform.h"
#include "vk.h"

static RtConfig g_cfg;
const RtConfig *rt_config(void) { return &g_cfg; }
const char rt_port_version[] = "diag-bundle-test";
void rt_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}
void rt_logf(const char *fmt, ...) { (void)fmt; }
void rt_log_raw(const char *p, size_t n) { (void)p; (void)n; }
const char *rt_log_path(void) { return NULL; }

VkCtx *vk_ctx(void) { return NULL; }
int vk_mem_vram(uint64_t *used, uint64_t *budget, int *exact) {
    (void)used; (void)budget; (void)exact;
    return 0;
}
void vk_mem_vram_peaks(uint64_t *used_peak, uint64_t *budget_peak) { (void)used_peak; (void)budget_peak; }
int vk_mem_low_vram_profile(void) { return 0; }
int vk_mem_uma(void) { return 0; }
int vk_device_lost(void) { return 0; }
const char *vk_device_last_step(void) { return NULL; }
int vk_scene_view_rect(float *w, float *h) { (void)w; (void)h; return 0; }
void vk_texture_render_scale(float *out, float *scene) { (void)out; (void)scene; }
VkResult vkEnumerateInstanceVersion(uint32_t *version) { (void)version; return VK_ERROR_INITIALIZATION_FAILED; }

void wsys_client_size(int *w, int *h) { *w = 0; *h = 0; }
void gfx_cfg_window_size(int *w, int *h) { *w = 1280; *h = 720; }
double frame_limit_hz(void) { return 60.0; }
int game_native_hz(void) { return 60; }
double gfx_window_refresh_hz(void) { return 60.0; }
const char *gfx_window_mode_name(int mode) { (void)mode; return "windowed"; }
int gfx_cfg_window_mode(void) { return 0; }
const char *gfx_window_present_mode(void) { return "fifo"; }
double gfx_game_aspect(void) { return 16.0 / 9.0; }
float gfx_game_shape(void) { return 16.0f / 9.0f; }
float gfx_res_scene_scale(void) { return 1.0f; }
int ov_handheld(void) { return 0; }

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    g_cfg.profile = argv[1];
    cfg_load(argv[1]);
    char out[1024] = "";
    int rc = diag_create_bundle(out, sizeof out);
    printf("DIAG_RC=%d\nDIAG_PATH=%s\n", rc, out);
    return rc == 0 ? 0 : 1;
}
"""


def find_toolchain() -> Path | None:
    candidates = []
    env = os.environ.get("CRAFTED_TOOLCHAIN")
    if env:
        candidates.append(Path(env))
    if os.name == "nt":
        candidates.append(Path(r"C:\CraftedToolchain"))
    prefix = hostenv.toolchain_prefix()
    if prefix:
        candidates.append(Path(prefix))
    for candidate in candidates:
        exe = candidate / "bin" / ("clang.exe" if os.name == "nt" else "clang")
        if exe.is_file():
            return candidate
    return None


def build_harness(tmp: Path, prefix: Path | None) -> Path:
    clang = str(prefix / "bin" / ("clang.exe" if os.name == "nt" else "clang")) if prefix else "clang"
    exe = tmp / ("diag_harness.exe" if os.name == "nt" else "diag_harness")
    src = tmp / "diag_harness.c"
    src.write_text(HARNESS, encoding="utf-8")
    platform_dir = ROOT / "runtime" / "platform"
    platform_src = platform_dir / ("win32.c" if os.name == "nt" else "linux.c")
    cmd = [
        clang, "-std=gnu11", "-O1", "-Wall", "-Wno-unused-function", "-fno-strict-aliasing",
        "-D_WIN32_WINNT=0x0A00" if os.name == "nt" else "-D_GNU_SOURCE",
        "-DRT_CPU_LEVEL=3", f"-I{ROOT / 'runtime'}",
    ]
    if prefix:
        if os.name == "nt":
            cmd += [
                "-march=x86-64-v3",
                "-idirafter", str(prefix / "include"),
                "-idirafter", str(prefix / "include" / "vma"),
            ]
        else:
            cmd += [f"--sysroot={prefix}", f"-I{prefix / 'usr' / 'local' / 'include'}"]
    cmd += [
        str(src), str(ROOT / "runtime" / "diag_bundle.c"), str(ROOT / "runtime" / "cfg.c"),
        str(platform_src), str(platform_dir / "common.c"), "-o", str(exe),
    ]
    if os.name == "nt":
        cmd += ["-fuse-ld=lld"]
        if prefix:
            cmd += ["-L", str(prefix / "lib")]
        cmd += [
            "-l:libz.a", "-lbcrypt", "-lsynchronization", "-lntdll", "-lwinmm", "-luser32", "-ladvapi32",
            "-lshell32", "-lole32",
        ]
    else:
        if prefix:
            cmd += [f"-L{prefix / 'usr' / 'local' / 'lib'}"]
        cmd += ["-lz", "-lpthread", "-lm", "-ldl"]
    env = os.environ.copy()
    if prefix and os.name == "nt":
        env["PATH"] = str(prefix / "bin") + os.pathsep + env.get("PATH", "")
    subprocess.run(cmd, env=env, cwd=ROOT, check=True)
    return exe


def create_profile(tmp: Path) -> Path:
    profile = tmp / "profile"
    (profile / "save").mkdir(parents=True)
    (profile / "romfs").mkdir(parents=True)
    (profile / "logs").mkdir(parents=True)
    (profile / "prod.keys").write_text("DECOY_KEY_MATERIAL\n", encoding="utf-8")
    (profile / "save" / "Slot00").write_text("DECOY_SAVE_DATA\n", encoding="utf-8")
    (profile / "romfs" / "dummy.pak").write_text("DECOY_ROMFS_PAK\n", encoding="utf-8")
    (profile / "game.nsp").write_text("DECOY_NSP_CONTAINER\n", encoding="utf-8")
    (profile / "game.xci").write_text("DECOY_XCI_CONTAINER\n", encoding="utf-8")
    settings = (
        "# diagnostic bundle test profile\n"
        "fps_limit = 60\n"
        "window_mode = windowed\n"
        f"last_folder = {SETTINGS_PATH}\n"
        f"key_path = {USER_PATH}\\Desktop\\keys\n"
        f"# note for {USER_PATH}\\Desktop\\readme.txt\n"
    )
    (profile / "settings.ini").write_text(settings, encoding="utf-8", newline="\n")
    log = (
        "[host] starting CraftedRecomp\n"
        f"log: {APP_DATA_PATH}\n"
        f"profile: {SETTINGS_PATH}\n"
    )
    (profile / "logs" / "runtime.log").write_text(log, encoding="utf-8", newline="\n")
    return profile


def main() -> int:
    hostenv.ensure()
    prefix = find_toolchain()
    failures: list[str] = []
    with tempfile.TemporaryDirectory(prefix="crafted-diag-") as temp:
        tmp = Path(temp)
        exe = build_harness(tmp, prefix)
        profile = create_profile(tmp)
        env = os.environ.copy()
        if prefix and os.name == "nt":
            env["PATH"] = str(prefix / "bin") + os.pathsep + env.get("PATH", "")
        res = subprocess.run([str(exe), str(profile.resolve())], env=env, cwd=ROOT, capture_output=True, text=True,
                             timeout=60)
        lines = res.stdout.splitlines()
        rc = next((int(line.split("=", 1)[1]) for line in lines if line.startswith("DIAG_RC=")), None)
        out_path = next((line.split("=", 1)[1] for line in lines if line.startswith("DIAG_PATH=")), "")
        if (res.returncode != 0 or rc != 0) and res.stderr.strip():
            sys.stderr.write(res.stderr)
        if res.returncode != 0 or rc != 0:
            failures.append(f"harness failed: returncode={res.returncode} rc={rc}")
        zip_path = Path(out_path) if out_path else None
        if zip_path and not zip_path.is_file():
            alt = profile / zip_path
            zip_path = alt if alt.is_file() else zip_path
        if not zip_path or not zip_path.is_file():
            reports = sorted((profile / "reports").glob("*.zip")) if (profile / "reports").is_dir() else []
            zip_path = reports[-1] if reports else None
        if not zip_path or not zip_path.is_file():
            failures.append("no diagnostic zip was generated under profile/reports")
        else:
            with zipfile.ZipFile(zip_path) as zf:
                bad = zf.testzip()
                if bad is not None:
                    failures.append(f"zip integrity check failed at {bad}")
                names = zf.namelist()
                required = {"system_info.txt", "settings.ini", "README_ATTACH.txt", "logs/runtime.log"}
                for name in sorted(required):
                    if name not in names:
                        failures.append(f"missing required entry: {name}")
                forbidden_parts = ("prod.keys", "slot00", "romfs", ".nsp", ".xci")
                for name in names:
                    low = name.lower()
                    for part in forbidden_parts:
                        if part in low:
                            failures.append(f"forbidden entry name in zip: {name}")
                decoy_markers = (
                    "DECOY_KEY_MATERIAL", "DECOY_SAVE_DATA", "DECOY_ROMFS_PAK",
                    "DECOY_NSP_CONTAINER", "DECOY_XCI_CONTAINER",
                )
                contents = {}
                for name in names:
                    data = zf.read(name)
                    contents[name] = data
                    if USER_NAME.encode("utf-8") in data or USER_NAME.lower().encode("utf-8") in data.lower():
                        failures.append(f"unredacted user name found in {name}")
                    if USER_NAME.encode("utf-16le") in data:
                        failures.append(f"unredacted UTF-16 user name found in {name}")
                    for marker in decoy_markers:
                        if marker.encode("ascii") in data:
                            failures.append(f"decoy content {marker} leaked in {name}")
                if "settings.ini" in contents:
                    text = contents["settings.ini"].decode("utf-8", "replace")
                    if "%USERPROFILE%" not in text:
                        failures.append("settings.ini was not redacted to %USERPROFILE%")
                    if "key_path" in text:
                        failures.append("sensitive settings line key_path was not dropped")
                if "logs/runtime.log" in contents:
                    text = contents["logs/runtime.log"].decode("utf-8", "replace")
                    if "%USERPROFILE%" not in text:
                        failures.append("logs/runtime.log was not redacted to %USERPROFILE%")
                raw = zip_path.read_bytes()
                if USER_NAME.encode("utf-8") in raw or USER_NAME.encode("utf-16le") in raw:
                    failures.append("unredacted user name found in raw zip bytes")
            if not failures:
                print(f"ok   diagnostic bundle: {zip_path.name} ({len(names)} entries)")
                for name in names:
                    print(f"     {name}")
    if failures:
        for failure in failures:
            print(f"FAIL {failure}")
        return 1
    print("Diagnostic bundle privacy and integrity test passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
