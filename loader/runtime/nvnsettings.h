#pragma once

#include <stdio.h>
#include <string.h>

// Read once on the loader thread. Runtime lookups can run with the game's
// thread-local storage, where newlib file operations can abort.
typedef struct {
    int nogpu;
    int native;
} NvnSettings;

static inline NvnSettings nvn_read_settings(const char *gpu_path, const char *native_path, int locked) {
    NvnSettings settings = {0};
    FILE *f = fopen(gpu_path, "rb");
    // (the file says which: "submit", "present", or anything else for both)
    if (f) {
        char what[16] = {0};
        fread(what, 1, sizeof what - 1, f);
        fclose(f);
        settings.nogpu = !strncmp(what, "submit", 6) ? 1 : !strncmp(what, "present", 7) ? 2 : 3;
    }
    // Disabling the watcher would also disable submission filtering and locking.
    if (!settings.nogpu && !locked) {
        f = fopen(native_path, "rb");
        if (f) {
            fclose(f);
            settings.native = 1;
        }
    }
    return settings;
}
