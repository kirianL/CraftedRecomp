// Diagnostic report bundle for the in-game "Report a problem" action.
// Creates <profile>/reports/craftedrecomp-report-YYYYMMDD-HHMMSS.zip with a strict whitelist of entries:
// system_info.txt, a sanitized settings.ini, recent log files (tail capped and redacted) and README_ATTACH.txt.
// Game files, saves, keys, large caches and Windows user names are never included.
#pragma once
#include <stddef.h>

// Builds the bundle under <profile>/reports and copies its full path into out_path when out_path is not NULL.
// out_cap is the size of out_path in bytes. Returns 0 on success, non-zero on error.
int diag_create_bundle(char *out_path, size_t out_cap);

// Checks <profile_dir>/reports/.session for a dead previous session, logs it, and removes the stale marker.
void diag_session_check(const char *profile_dir);
// Creates/updates <profile_dir>/reports/.session for the current process (hidden on Windows).
void diag_session_begin(const char *profile_dir);
// Removes the current process's .session marker. Safe and idempotent if called multiple times.
void diag_session_end(void);
