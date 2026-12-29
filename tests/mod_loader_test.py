"""Tests runtime/mod_loader.c: opt-in RomFS mod overlay and path security.

Creates temporary profiles with synthetic mods under <profile>/mods/<name>/romfs/
and compiles a small C harness against runtime/mod_loader.c with
-O2 -Wall -Wextra -Werror. Checks:
  - enabled=0 never scans mods/ and returns 0 overrides (zero overhead path)
  - lexicographic mod order with later-sorted mods overriding earlier ones
  - path traversal and Windows drive/backslash paths are rejected
  - files not overridden fall back to the base romfs/ directory
  - logs report loaded mods and the active mod count

    python tests/mod_loader_test.py
"""

import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_loader.h"

static int g_checks;
static int g_failures;
static char g_logs[16384];
static size_t g_logs_n;

#define CHECK(cond, ...) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); \
        printf("\n"); \
    } \
} while (0)

void rt_log(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    size_t len = (size_t)n < sizeof buf ? (size_t)n : sizeof buf - 1;
    if (g_logs_n + len + 2 >= sizeof g_logs) return;
    memcpy(g_logs + g_logs_n, buf, len);
    g_logs_n += len;
    g_logs[g_logs_n++] = '\n';
    g_logs[g_logs_n] = 0;
}

static void logs_reset(void) {
    g_logs_n = 0;
    g_logs[0] = 0;
}

static int has_log(const char *line) {
    size_t n = strlen(line);
    for (size_t i = 0; i + n < g_logs_n; i++) {
        if ((i == 0 || g_logs[i - 1] == '\n') && memcmp(g_logs + i, line, n) == 0 && g_logs[i + n] == '\n')
            return 1;
    }
    return 0;
}

static int read_all(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, cap - 1, f);
    int ok = !ferror(f);
    fclose(f);
    if (!ok) return 0;
    buf[n] = 0;
    return 1;
}

static int resolve_or_base(const char *profile, const char *rel, char *out, size_t cap, int *from_mod) {
    if (mod_loader_resolve(rel, out, cap)) {
        *from_mod = 1;
        return 1;
    }
    *from_mod = 0;
    int n = snprintf(out, cap, "%s/romfs/%s", profile, rel);
    return n >= 0 && (size_t)n < cap;
}

static void test_disabled(const char *profile) {
    logs_reset();
    mod_loader_init(profile, 0);
    CHECK(mod_loader_enabled() == 0, "disabled: mod_loader_enabled() != 0");
    CHECK(mod_loader_count() == 0, "disabled: count %d", mod_loader_count());
    CHECK(mod_loader_name(0) == NULL, "disabled: name(0) != NULL");
    char out[1024];
    snprintf(out, sizeof out, "sentinel");
    CHECK(mod_loader_resolve("content/shared.txt", out, sizeof out) == 0, "disabled: override returned");
    CHECK(strcmp(out, "sentinel") == 0, "disabled: resolve modified out_path");
    CHECK(g_logs_n == 0, "disabled: init or resolve logged: %s", g_logs);
}

static void test_enabled(const char *profile) {
    logs_reset();
    mod_loader_init(profile, 1);
    CHECK(mod_loader_enabled() == 1, "enabled: enabled() != 1");
    CHECK(mod_loader_count() == 3, "enabled: expected 3 mods, got %d", mod_loader_count());
    CHECK(has_log("mods: loaded alpha"), "missing log for alpha: %s", g_logs);
    CHECK(has_log("mods: loaded beta"), "missing log for beta: %s", g_logs);
    CHECK(has_log("mods: loaded zeta"), "missing log for zeta: %s", g_logs);
    CHECK(!has_log("mods: loaded broken"), "broken mod without romfs should not load");
    CHECK(has_log("mods: 3 active mod(s)"), "missing summary log: %s", g_logs);

    CHECK(mod_loader_name(0) && !strcmp(mod_loader_name(0), "alpha"), "name(0) = %s",
          mod_loader_name(0) ? mod_loader_name(0) : "(null)");
    CHECK(mod_loader_name(1) && !strcmp(mod_loader_name(1), "beta"), "name(1) = %s",
          mod_loader_name(1) ? mod_loader_name(1) : "(null)");
    CHECK(mod_loader_name(2) && !strcmp(mod_loader_name(2), "zeta"), "name(2) = %s",
          mod_loader_name(2) ? mod_loader_name(2) : "(null)");
    CHECK(mod_loader_name(-1) == NULL && mod_loader_name(3) == NULL, "out of range name not NULL");

    char out[1024], buf[256];
    // zeta sorts last, so it wins over beta and alpha for shared.txt.
    CHECK(mod_loader_resolve("content/shared.txt", out, sizeof out) == 1, "shared override not found");
    CHECK(strstr(out, "/mods/zeta/romfs/content/shared.txt") != NULL, "shared resolved to %s", out);
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "ZETA"), "shared override content %s", buf);
    // beta sorts after alpha, so beta wins for pair.txt.
    CHECK(mod_loader_resolve("content/pair.txt", out, sizeof out) == 1, "pair override not found");
    CHECK(strstr(out, "/mods/beta/romfs/content/pair.txt") != NULL, "pair resolved to %s", out);
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "BETA_PAIR"), "pair override content %s", buf);
    // Files only one mod has come from that mod.
    CHECK(mod_loader_resolve("content/only_alpha.txt", out, sizeof out) == 1, "alpha-only override not found");
    CHECK(strstr(out, "/mods/alpha/romfs/content/only_alpha.txt") != NULL, "alpha-only resolved to %s", out);
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "ALPHA_ONLY"), "alpha-only content %s", buf);
    CHECK(mod_loader_resolve("content/only_beta.txt", out, sizeof out) == 1, "beta-only override not found");
    CHECK(strstr(out, "/mods/beta/romfs/content/only_beta.txt") != NULL, "beta-only resolved to %s", out);
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "BETA_ONLY"), "beta-only content %s", buf);

    // The base RomFS stays untouched even when a mod overrides the same path.
    char base_shared[1024];
    snprintf(base_shared, sizeof base_shared, "%s/romfs/content/shared.txt", profile);
    CHECK(read_all(base_shared, buf, sizeof buf) && !strcmp(buf, "BASE_SHARED"), "base romfs shared changed: %s",
          buf);

    // A file only in base romfs falls back to base/romfs/.
    int from_mod = 1;
    CHECK(resolve_or_base(profile, "content/base_only.txt", out, sizeof out, &from_mod) == 1,
          "fallback path missing");
    CHECK(from_mod == 0, "base-only file resolved into a mod");
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "BASE_ONLY"), "base-only content %s", buf);
    CHECK(mod_loader_resolve("content/missing.txt", out, sizeof out) == 0, "missing file returned override");

    // Argument validation.
    CHECK(mod_loader_resolve("", out, sizeof out) == 0, "empty rel accepted");
    CHECK(mod_loader_resolve(NULL, out, sizeof out) == 0, "NULL rel accepted");
    CHECK(mod_loader_resolve("content/shared.txt", NULL, sizeof out) == 0, "NULL out accepted");
    CHECK(mod_loader_resolve("content/shared.txt", out, 0) == 0, "zero cap accepted");
    char tiny[8] = "x";
    CHECK(mod_loader_resolve("content/shared.txt", tiny, sizeof tiny) == 0, "too-small out accepted");
}

static void test_traversal(const char *profile) {
    logs_reset();
    mod_loader_init(profile, 1);
    CHECK(mod_loader_enabled() == 1, "traversal: enabled() != 1");
    CHECK(mod_loader_count() == 1, "traversal: expected 1 mod, got %d", mod_loader_count());
    CHECK(mod_loader_name(0) && !strcmp(mod_loader_name(0), "evil"), "traversal: mod name wrong");

    static const char *const bad[] = {
        "../secret.txt",
        "a/../../secret.txt",
        "/abs/path",
        "C:\\Windows\\win.ini",
        "..\\escape.txt",
        "content/../../../secret.txt",
        "content/../secret.txt",
        "a//b.txt",
        "./good/file.txt",
        "content/",
        "foo:bar",
        "good/file.txt.",
        "good/file.txt ",
        NULL,
    };
    char out[1024], buf[256];
    for (int i = 0; bad[i]; i++) {
        snprintf(out, sizeof out, "sentinel%d", i);
        int r = mod_loader_resolve(bad[i], out, sizeof out);
        CHECK(r == 0, "bad path accepted: %s", bad[i]);
        CHECK(strncmp(out, "sentinel", 8) == 0, "bad path modified out_path: %s", bad[i]);
    }

    // Valid files inside the mod still resolve, and directories are not files.
    CHECK(mod_loader_resolve("good/file.txt", out, sizeof out) == 1, "valid mod file not found");
    CHECK(strstr(out, "/mods/evil/romfs/good/file.txt") != NULL, "valid path resolved to %s", out);
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "GOOD"), "valid mod file content %s", buf);
    CHECK(mod_loader_resolve("good", out, sizeof out) == 0, "directory accepted as override file");

    // Base fallback still works next to the malicious mod.
    int from_mod = 1;
    CHECK(resolve_or_base(profile, "base_only.txt", out, sizeof out, &from_mod) == 1, "traversal fallback missing");
    CHECK(from_mod == 0, "base file resolved into malicious mod");
    CHECK(read_all(out, buf, sizeof buf) && !strcmp(buf, "BASE"), "base fallback content %s", buf);
}

static void test_empty(const char *profile) {
    logs_reset();
    mod_loader_init(profile, 1);
    CHECK(mod_loader_enabled() == 1, "empty: enabled() != 1");
    CHECK(mod_loader_count() == 0, "empty: expected 0 mods, got %d", mod_loader_count());
    CHECK(mod_loader_name(0) == NULL, "empty: name(0) != NULL");
    char out[1024];
    CHECK(mod_loader_resolve("content/shared.txt", out, sizeof out) == 0, "empty: override returned");
    CHECK(has_log("mods: 0 active mod(s)"), "empty: missing summary log: %s", g_logs);
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: %s PROFILE TRAVERSAL_PROFILE EMPTY_PROFILE\n", argv[0]);
        return 2;
    }
    test_disabled(argv[1]);
    test_enabled(argv[1]);
    test_traversal(argv[2]);
    test_empty(argv[3]);
    printf("%s: %d checks, %d failures\n", g_failures ? "FAIL" : "ok", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
"""


def find_clang() -> str:
    candidates = []
    if os.name == "nt":
        candidates += [
            Path(r"C:\CraftedToolchain\bin\clang.exe"),
            Path(r"C:\msys64\clang64\bin\clang.exe"),
        ]
    env = os.environ.get("CRAFTED_TOOLCHAIN")
    if env:
        candidates.append(Path(env) / "bin" / ("clang.exe" if os.name == "nt" else "clang"))
    for c in candidates:
        if c.is_file():
            return str(c)
    found = shutil.which("clang")
    if found:
        return found
    raise SystemExit("clang not found (expected C:\\CraftedToolchain\\bin\\clang.exe)")


def write_file(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="")


def create_profiles(tmp: Path) -> tuple[Path, Path, Path]:
    profile = tmp / "profile"
    write_file(profile / "romfs" / "content" / "base_only.txt", "BASE_ONLY")
    write_file(profile / "romfs" / "content" / "shared.txt", "BASE_SHARED")

    alpha = profile / "mods" / "alpha" / "romfs" / "content"
    write_file(alpha / "shared.txt", "ALPHA")
    write_file(alpha / "pair.txt", "ALPHA_PAIR")
    write_file(alpha / "only_alpha.txt", "ALPHA_ONLY")

    beta = profile / "mods" / "beta" / "romfs" / "content"
    write_file(beta / "shared.txt", "BETA")
    write_file(beta / "pair.txt", "BETA_PAIR")
    write_file(beta / "only_beta.txt", "BETA_ONLY")

    zeta = profile / "mods" / "zeta" / "romfs" / "content"
    write_file(zeta / "shared.txt", "ZETA")

    (profile / "mods" / "broken").mkdir(parents=True)
    write_file(profile / "mods" / "not_a_dir.txt", "not a mod")

    traversal = tmp / "traversal_profile"
    write_file(traversal / "romfs" / "base_only.txt", "BASE")
    write_file(traversal / "secret.txt", "DECOY_PROFILE")
    write_file(traversal / "mods" / "evil" / "secret.txt", "DECOY_SECRET")
    write_file(traversal / "mods" / "evil" / "escape.txt", "DECOY_ESCAPE")
    evil = traversal / "mods" / "evil" / "romfs"
    write_file(evil / "good" / "file.txt", "GOOD")
    (evil / "a").mkdir(parents=True, exist_ok=True)
    (evil / "content").mkdir(parents=True, exist_ok=True)
    write_file(evil / "secret.txt", "DECOY_ROOT_SECRET")

    empty = tmp / "empty_profile"
    empty.mkdir(parents=True, exist_ok=True)
    return profile, traversal, empty


def main() -> int:
    clang = find_clang()
    exe_suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory(prefix="crafted-mod-loader-") as temp:
        tmp = Path(temp)
        harness = tmp / "harness.c"
        harness.write_text(HARNESS, encoding="utf-8")

        env = os.environ.copy()
        env["PATH"] = str(Path(clang).parent) + os.pathsep + env.get("PATH", "")
        platform_dir = ROOT / "runtime" / "platform"
        platform_src = platform_dir / ("win32.c" if os.name == "nt" else "linux.c")
        common_src = platform_dir / "common.c"
        os_flags = ["-D_WIN32_WINNT=0x0A00"] if os.name == "nt" else ["-D_GNU_SOURCE"]

        mod_obj = tmp / "mod_loader.o"
        subprocess.run(
            [
                clang, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *os_flags,
                "-I", str(ROOT / "runtime"), "-c", str(ROOT / "runtime" / "mod_loader.c"),
                "-o", str(mod_obj),
            ],
            cwd=ROOT, env=env, check=True,
        )
        print("ok runtime compile: runtime/mod_loader.c with -O2 -Wall -Wextra -Werror")

        harness_obj = tmp / "harness.o"
        subprocess.run(
            [
                clang, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *os_flags,
                "-I", str(ROOT / "runtime"), "-c", str(harness), "-o", str(harness_obj),
            ],
            cwd=ROOT, env=env, check=True,
        )

        platform_obj = tmp / "platform.o"
        common_obj = tmp / "common.o"
        platform_flags = [
            "-std=gnu11", "-O1", "-Wall", "-Wno-unused-function", "-fno-strict-aliasing",
            *os_flags, "-DRT_CPU_LEVEL=3", "-I", str(ROOT / "runtime"),
        ]
        if os.name == "nt":
            platform_flags += ["-march=x86-64-v3"]
        subprocess.run(
            [clang, *platform_flags, "-c", str(platform_src), "-o", str(platform_obj)],
            cwd=ROOT, env=env, check=True,
        )
        subprocess.run(
            [clang, *platform_flags, "-c", str(common_src), "-o", str(common_obj)],
            cwd=ROOT, env=env, check=True,
        )

        exe = tmp / ("mod_loader_harness" + exe_suffix)
        link = [clang, str(mod_obj), str(harness_obj), str(platform_obj), str(common_obj), "-o", str(exe)]
        if os.name == "nt":
            link += [
                "-fuse-ld=lld", "-lbcrypt", "-lsynchronization", "-lntdll", "-lwinmm", "-luser32",
                "-ladvapi32", "-lshell32", "-lole32",
            ]
        else:
            link += ["-lpthread", "-lm", "-ldl"]
        subprocess.run(link, cwd=ROOT, env=env, check=True)

        profile, traversal, empty = create_profiles(tmp)
        res = subprocess.run(
            [str(exe), str(profile.resolve()), str(traversal.resolve()), str(empty.resolve())],
            cwd=ROOT, env=env, capture_output=True, text=True, timeout=60,
        )
        sys.stdout.write(res.stdout)
        sys.stderr.write(res.stderr)
        if res.returncode != 0 or " 0 failures" not in res.stdout:
            print("Mod loader harness failed")
            return 1
    print("All mod loader tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
