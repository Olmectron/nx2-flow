// Experimental per-game GPU recovery setting, shared by the menu and loader.
#ifndef NX2_GPU_SHARED_CONFIG_H
#define NX2_GPU_SHARED_CONFIG_H

#include <string.h>

// An explicit setting takes precedence over the marker used by early test builds.
// Unknown nonempty values fail closed; absent/empty settings keep the old opt-in.
static inline int nx2_gpu_shared_enabled(const char *setting, int legacy_marker) {
    return *setting ? strcmp(setting, "on") == 0 : legacy_marker != 0;
}

#endif
