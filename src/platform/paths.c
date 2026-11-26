#include "paths.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include "res/fsutil.h"

static char install[1024], pack[1100], user[1100];

// Drop a trailing slash left by SDL_GetBasePath().
static void set_dir(char *dst, size_t n, const char *src) {
    snprintf(dst, n, "%s", src);
    size_t l = strlen(dst);
    while (l > 1 && (dst[l - 1] == '/' || dst[l - 1] == '\\')) dst[--l] = 0;
}

void paths_init(const char *data_override, const char *user_override) {
    if (data_override) set_dir(install, sizeof install, data_override);
    else {
        char *base = SDL_GetBasePath();
        set_dir(install, sizeof install, base ? base : ".");
        if (base) SDL_free(base);
    }
    snprintf(pack, sizeof pack, "%s/data/base", install);
    if (user_override) set_dir(user, sizeof user, user_override);
    else snprintf(user, sizeof user, "%s/user", install);
}

const char *paths_install(void) { return install; }
const char *paths_pack(void) { return pack; }
const char *paths_user(void) { return user; }

void paths_user_file(char *out, size_t n, const char *name) {
    fs_mkdir_p(user);
    snprintf(out, n, "%s/%s", user, name);
}
