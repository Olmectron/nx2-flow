// Where nx2-flow keeps its files on the card. Shared by the game loader (runtime/game.c, main.c)
// and the menu, so that both find the same folders for a game's settings, saves and logs.
//
// A new card has no folder of ours at the root:
//   /config/nx2-flow/     the menu's settings, covers, cache, and the LayeredFS restore log
//   /switch/nx2-flow/     the two programs, the default games folder, and each game's folder
// A card that already has /nx2-flow/ with our files is left as it is: both programs keep using
// that folder, so nothing of the user's is left behind.
#ifndef NX2_PATHS_H
#define NX2_PATHS_H

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define NX2_FLOW_LEGACY "/nx2-flow"
#define NX2_FLOW_DATA   "/switch/nx2-flow"
#define NX2_FLOW_CONFIG "/config/nx2-flow"

#ifndef NX2_FLOW_PATH_MAX
#define NX2_FLOW_PATH_MAX 1024
#endif

// `prefix` is "sdmc:" on the console, or the pretend card's folder on a computer (no slash at the end).
// `card_path` begins with a slash. The two joined are what the C library takes.
static inline int nx2_flow_on_card(char *out, size_t n, const char *prefix, const char *card_path) {
    if (!out || n == 0 || !card_path) return -1;
    if (snprintf(out, n, "%s%s", prefix ? prefix : "", card_path) >= (int)n) return -1;
    return 0;
}

static inline int nx2_flow_is_title_id(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < 16; i++) {
        const char c = name[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return 0;
    }
    return name[16] == 0;
}

// Non-zero when /nx2-flow/ on the card already holds our files (the settings, the games, a
// game's folder, and the like): the old layout is kept. An empty leftover folder is not enough,
// and neither is /nx2-flow/.layered alone: that copy is only there so nx2-layered still sees
// that a game is in a title's place.
static inline int nx2_flow_legacy_used(const char *prefix) {
    char path[NX2_FLOW_PATH_MAX];
    struct stat st;
    static const char *const marks[] = {
        "/menu.cfg", "/games", "/covers", "/cache",
        "/layered-restore.txt", "/transfer.log", "/next.txt", NULL
    };
    int i;
    DIR *dir;
    struct dirent *ent;
    if (nx2_flow_on_card(path, sizeof path, prefix, NX2_FLOW_LEGACY) < 0) return 0;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return 0;
    for (i = 0; marks[i]; i++) {
        char item[NX2_FLOW_PATH_MAX];
        if (snprintf(item, sizeof item, "%s%s", path, marks[i]) >= (int)sizeof item) continue;
        if (stat(item, &st) == 0) return 1;
    }
    dir = opendir(path);
    if (!dir) return 0;
    while ((ent = readdir(dir))) {
        if (nx2_flow_is_title_id(ent->d_name)) {
            closedir(dir);
            return 1;
        }
    }
    closedir(dir);
    return 0;
}

// The game's folder as a path of the card ("/switch/nx2-flow/<id>", or "/nx2-flow/<id>" when
// that folder is already there, or when the old layout is in use). `id` is 16 hex digits.
static inline int nx2_flow_game_home(char *out, size_t n, const char *prefix, const char *id) {
    char old_at[NX2_FLOW_PATH_MAX];
    struct stat st;
    const char *root;
    if (!out || n == 0 || !id) return -1;
    char root_at[NX2_FLOW_PATH_MAX];
    if (nx2_flow_on_card(root_at, sizeof root_at, prefix, NX2_FLOW_LEGACY) < 0) return -1;
    if (snprintf(old_at, sizeof old_at, "%s/%s", root_at, id) >= (int)sizeof old_at) return -1;
    if (stat(old_at, &st) == 0 && S_ISDIR(st.st_mode)) root = NX2_FLOW_LEGACY;
    else root = nx2_flow_legacy_used(prefix) ? NX2_FLOW_LEGACY : NX2_FLOW_DATA;
    if (snprintf(out, n, "%s/%s", root, id) >= (int)n) return -1;
    return 0;
}

// next.txt, for starting the loader with no file named: the old place first, then the new one.
static inline FILE *nx2_flow_open_next(const char *prefix, const char *mode) {
    char path[NX2_FLOW_PATH_MAX];
    FILE *f;
    if (nx2_flow_on_card(path, sizeof path, prefix, NX2_FLOW_LEGACY "/next.txt") < 0) return NULL;
    f = fopen(path, mode);
    if (f) return f;
    if (nx2_flow_on_card(path, sizeof path, prefix, NX2_FLOW_CONFIG "/next.txt") < 0) return NULL;
    return fopen(path, mode);
}

#endif
