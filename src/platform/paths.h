// Where the game finds its data and keeps the player's files.
//   install dir = root containing data/ , user/ , mods/   (--data, else the executable's directory)
//   user dir    = saves, save states, screenshots         (--user, else <install>/user)
#pragma once
#include <stddef.h>

void paths_init(const char *data_override, const char *user_override);
const char *paths_install(void);
const char *paths_pack(void);   // <install>/data/base
const char *paths_user(void);
// Write "<user>/<name>" into out, creating the user directory if needed (for files to be written).
void paths_user_file(char *out, size_t n, const char *name);
