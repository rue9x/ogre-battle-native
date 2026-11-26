#include "res/fsutil.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define MKDIR(p) _mkdir(p)
#else
#include <dirent.h>
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0777)
#endif
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif

int fs_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

int fs_is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int fs_mkdir_p(const char *path) {
    char buf[1024];
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof buf) return -1;
    memcpy(buf, path, n + 1);
    while (n > 1 && (buf[n - 1] == '/' || buf[n - 1] == '\\')) buf[--n] = 0;
    for (size_t i = 1; i <= n; i++) {
        if (buf[i] != '/' && buf[i] != '\\' && buf[i] != 0) continue;
        char c = buf[i];
        buf[i] = 0;
        // skip a Windows drive prefix such as "C:"
        if (!(i == 2 && buf[1] == ':') && MKDIR(buf) != 0 && errno != EEXIST && !fs_is_dir(buf)) return -1;
        buf[i] = c;
    }
    return 0;
}

#ifdef _WIN32
int fs_rmtree(const char *path) {
    char pat[1100];
    snprintf(pat, sizeof pat, "%s\\*", path);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return fs_exists(path) ? -1 : 0;
    int rc = 0;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char sub[1100];
        snprintf(sub, sizeof sub, "%s\\%s", path, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) rc |= fs_rmtree(sub);
        else rc |= DeleteFileA(sub) ? 0 : -1;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return rc | (RemoveDirectoryA(path) ? 0 : -1);
}
#else
int fs_rmtree(const char *path) {
    DIR *d = opendir(path);
    if (!d) return errno == ENOENT ? 0 : -1;
    int rc = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char sub[1100];
        snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
        if (fs_is_dir(sub)) rc |= fs_rmtree(sub);
        else rc |= unlink(sub);
    }
    closedir(d);
    return rc | rmdir(path);
}
#endif

int fs_replace_dir(const char *src, const char *dst) {
    char old[1100];
    snprintf(old, sizeof old, "%s.old", dst);
    fs_rmtree(old);
    int had = fs_exists(dst);
    if (had && rename(dst, old) != 0) return -1;
    if (rename(src, dst) != 0) {
        if (had) rename(old, dst);   // put the previous pack back
        return -1;
    }
    if (had) fs_rmtree(old);
    return 0;
}

int fs_exe_dir(char *out, size_t n) {
    char p[1100];
#ifdef _WIN32
    DWORD len = GetModuleFileNameA(NULL, p, sizeof p);
    if (len == 0 || len >= sizeof p) return -1;
#else
    ssize_t len = readlink("/proc/self/exe", p, sizeof p - 1);
    if (len <= 0) return -1;
    p[len] = 0;
#endif
    char *s = strrchr(p, '/');
    char *b = strrchr(p, '\\');
    if (b > s) s = b;
    if (!s) return -1;
    *s = 0;
    if (strlen(p) >= n) return -1;
    strcpy(out, p);
    return 0;
}
