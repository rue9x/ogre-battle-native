// Small portable file-system helpers (POSIX and Windows). All return 0 on success.
#pragma once
#include <stddef.h>

int fs_exists(const char *path);
int fs_is_dir(const char *path);
int fs_mkdir_p(const char *path);          // create path and missing parents; ok if it exists
int fs_rmtree(const char *path);           // remove a directory and everything in it; ok if absent
// Make `src` become `dst`, replacing an existing dst directory. Falls back safely: the old dst is
// moved aside first and only deleted after the new one is in place.
int fs_replace_dir(const char *src, const char *dst);
// Directory containing the running executable (no trailing slash). Returns 0 on success.
int fs_exe_dir(char *out, size_t n);
