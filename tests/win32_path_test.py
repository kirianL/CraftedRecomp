"""Unit tests for runtime/platform/win32_path.h and UTF-8 / extended-length (>260 char) Win32 file I/O."""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "platform/platform.h"
#include "platform/win32_path.h"

static int fails;

#define CHECK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); fails++; } \
} while (0)

static void test_pure_helpers(void) {
    wchar_t out[1024];

    CHECK(plat_win32_format_ext_path(L"C:\\short\\file.bin", out, 1024) > 0, "short path format");
    CHECK(wcscmp(out, L"C:\\short\\file.bin") == 0, "short path unchanged");

    wchar_t long_drive[320];
    wcscpy(long_drive, L"C:\\");
    while (wcslen(long_drive) < 280) wcscat(long_drive, L"segment_0123456789\\");
    wcscat(long_drive, L"file.dat");
    CHECK(plat_win32_format_ext_path(long_drive, out, 1024) > 0, "long drive format");
    CHECK(wcsncmp(out, L"\\\\?\\C:\\", 7) == 0, "long drive prefixed");
    CHECK(wcscmp(out + 4, long_drive) == 0, "long drive payload preserved");

    wchar_t out2[1024];
    CHECK(plat_win32_format_ext_path(out, out2, 1024) > 0, "already \\\\?\\ format");
    CHECK(wcscmp(out, out2) == 0, "never double prefix \\\\?\\");

    const wchar_t *dev = L"\\\\.\\pipe\\crafted_test_pipe";
    CHECK(plat_win32_format_ext_path(dev, out2, 1024) > 0, "device path format");
    CHECK(wcscmp(dev, out2) == 0, "never prefix \\\\.\\");

    wchar_t long_unc[320];
    wcscpy(long_unc, L"\\\\server\\share\\");
    while (wcslen(long_unc) < 280) wcscat(long_unc, L"folder_abcdef0123\\");
    wcscat(long_unc, L"save.bin");
    CHECK(plat_win32_format_ext_path(long_unc, out, 1024) > 0, "long UNC format");
    CHECK(wcsncmp(out, L"\\\\?\\UNC\\server\\share\\", 21) == 0, "long UNC prefixed");
    CHECK(wcscmp(out + 8, long_unc + 2) == 0, "long UNC payload preserved");

    CHECK(plat_win32_root_prefix_len(L"C:\\a\\b") == 3, "root len X:\\");
    CHECK(plat_win32_root_prefix_len(L"\\\\?\\C:\\a\\b") == 7, "root len \\\\?\\X:\\");
    CHECK(plat_win32_root_prefix_len(L"\\\\srv\\shr\\a\\b") == 10, "root len UNC");
    CHECK(plat_win32_root_prefix_len(L"\\\\?\\UNC\\srv\\shr\\a\\b") == 16, "root len extended UNC");
}

static int list_cb(const char *name, void *ctx) {
    int *hits = (int *)ctx;
    if (!strcmp(name, "payload.bin")) (*hits)++;
    return 1;
}

static void roundtrip_dir(const char *dir, const char *label) {
    char file[2048], atomic[2048];
    plat_file_mkdir_p(dir);
    CHECK(plat_dir_exists(dir), label);

    snprintf(file, sizeof file, "%s/payload.bin", dir);
    snprintf(atomic, sizeof atomic, "%s/atomic.bin", dir);

    const char *msg = "crafted-utf8-longpath-ok\n";
    FILE *wf = plat_fopen(file, "wb");
    CHECK(wf != NULL, "plat_fopen wb");
    if (wf) {
        size_t n = fwrite(msg, 1, strlen(msg), wf);
        CHECK(n == strlen(msg), "plat_fopen write bytes");
        CHECK(fclose(wf) == 0, "plat_fopen close write");
    }
    CHECK(plat_file_exists(file), "plat_file_exists");
    CHECK(plat_file_size(file) == (int64_t)strlen(msg), "plat_file_size");

    char buf[128] = {0};
    FILE *rf = plat_fopen(file, "rb");
    CHECK(rf != NULL, "plat_fopen rb");
    if (rf) {
        size_t n = fread(buf, 1, sizeof buf - 1, rf);
        CHECK(n == strlen(msg) && !strcmp(buf, msg), "plat_fopen read match");
        fclose(rf);
    }

    CHECK(plat_file_write_atomic(atomic, msg, strlen(msg)) == 1, "plat_file_write_atomic");
    uint64_t sz = 0;
    uint8_t *ab = plat_file_read(atomic, &sz);
    CHECK(ab != NULL && sz == strlen(msg) && !memcmp(ab, msg, sz), "plat_file_read atomic");
    free(ab);

    int hits = 0;
    CHECK(plat_file_list(dir, ".bin", list_cb, &hits) == 1 && hits == 1, "plat_file_list");

    plat_file_delete(file);
    plat_file_delete(atomic);
    CHECK(!plat_file_exists(file) && !plat_file_exists(atomic), "plat_file_delete");
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "missing base dir\n"); return 2; }
    test_pure_helpers();

    char utf8_dir[2048];
    snprintf(utf8_dir, sizeof utf8_dir, "%s/espa\xc3\xb1ol_\xc3\xb1_\xe3\x83\x86\xe3\x82\xb9\xe3\x83\x88", argv[1]);
    roundtrip_dir(utf8_dir, "utf8 dir exists");

    char long_dir[2048];
    snprintf(long_dir, sizeof long_dir, "%s", argv[1]);
    for (int i = 0; i < 8; i++) {
        size_t cur = strlen(long_dir);
        snprintf(long_dir + cur, sizeof long_dir - cur, "/deep_segment_%02d_abcdefghijklmnopqrstuvwxyz", i);
    }
    CHECK(strlen(long_dir) > 300, "long dir > 300 chars");
    roundtrip_dir(long_dir, "long dir exists");

    /* Tear down long nested directories deepest-first via extended-length win32 helpers. */
    char cur_dir[2048];
    strcpy(cur_dir, long_dir);
    for (int i = 0; i < 8; i++) {
        plat_fs_rmdir(cur_dir);
        char *sl = strrchr(cur_dir, '/');
        if (!sl) break;
        *sl = 0;
    }
    plat_fs_rmdir(utf8_dir);

    if (fails) { fprintf(stderr, "win32_path_test: %d failures\n", fails); return 1; }
    printf("win32_path_test: passed (0 failures)\n");
    return 0;
}
"""


def find_clang() -> Path:
    tc = os.environ.get("CRAFTED_TOOLCHAIN")
    if tc:
        p = Path(tc) / "bin" / ("clang.exe" if os.name == "nt" else "clang")
        if p.is_file():
            return p
    if os.name == "nt":
        p = Path(r"C:\CraftedToolchain\bin\clang.exe")
        if p.is_file():
            return p
    w = shutil.which("clang")
    if w:
        return Path(w)
    sys.exit("clang not found (set CRAFTED_TOOLCHAIN)")


def main() -> None:
    if os.name != "nt":
        print("win32_path_test: skipped (non-Windows)")
        return
    cc = find_clang()
    with tempfile.TemporaryDirectory(prefix="crafted_wpath_") as td:
        tdir = Path(td)
        src = tdir / "win32_path_test.c"
        exe = tdir / "win32_path_test.exe"
        src.write_text(HARNESS, encoding="utf-8", newline="\n")
        tc_root = cc.parent.parent
        obj_dir = tdir / "obj"
        obj_dir.mkdir()
        common_flags = ["-std=gnu11", "-O1", "-D_WIN32_WINNT=0x0A00", "-I", str(ROOT / "runtime"),
                        "-idirafter", str(tc_root / "include")]
        for csrc, oname, wflags in (
            (src, "test.o", ["-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter"]),
            (ROOT / "runtime" / "platform" / "win32.c", "win32.o", ["-Wall", "-Wno-unused-function"]),
            (ROOT / "runtime" / "platform" / "common.c", "common.o", ["-Wall", "-Wno-unused-function"]),
        ):
            r = subprocess.run([str(cc), *common_flags, *wflags, "-c", str(csrc), "-o", str(obj_dir / oname)],
                               capture_output=True, text=True)
            if r.returncode:
                sys.stderr.write(r.stdout + r.stderr)
                sys.exit(r.returncode)
        cmd = [
            str(cc), str(obj_dir / "test.o"), str(obj_dir / "win32.o"), str(obj_dir / "common.o"),
            "-L", str(tc_root / "lib"), "-o", str(exe),
            "-lbcrypt", "-lsynchronization", "-lntdll", "-lwinmm", "-luser32", "-lole32",
        ]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            sys.stderr.write(r.stdout + r.stderr)
            sys.exit(r.returncode)
        base = tdir / "base"
        base.mkdir()
        r2 = subprocess.run([str(exe), str(base).replace("\\", "/")], capture_output=True, text=True)
        sys.stdout.write(r2.stdout)
        sys.stderr.write(r2.stderr)
        sys.exit(r2.returncode)


if __name__ == "__main__":
    main()
