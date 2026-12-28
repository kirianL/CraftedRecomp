// Diagnostic report bundle for the in-game "Report a problem" action.
// Creates <profile>/reports/craftedrecomp-report-YYYYMMDD-HHMMSS.zip with a strict whitelist of entries:
// system_info.txt, a sanitized settings.ini, recent log files (tail capped and redacted) and README_ATTACH.txt.
// Game files, saves, keys, large caches and Windows user names are never included.
#pragma once
#include <stddef.h>

// Builds the bundle under <profile>/reports and copies its full path into out_path when out_path is not NULL.
// out_cap is the size of out_path in bytes. Returns 0 on success, non-zero on error.
int diag_create_bundle(char *out_path, size_t out_cap);
