// Host test of the setting policy shared by the menu and loader.
#include <assert.h>
#include <stdio.h>
#include "gpu_shared_config.h"

int main(void) {
    assert(!nx2_gpu_shared_enabled("", 0));
    assert(nx2_gpu_shared_enabled("", 1));
    assert(nx2_gpu_shared_enabled("on", 0));
    assert(nx2_gpu_shared_enabled("on", 1));
    assert(!nx2_gpu_shared_enabled("off", 0));
    assert(!nx2_gpu_shared_enabled("off", 1));
    assert(!nx2_gpu_shared_enabled("invalid", 0));
    assert(!nx2_gpu_shared_enabled("invalid", 1));
    puts("PASS: default Off, explicit On/Off, legacy fallback and invalid values.");
    return 0;
}
