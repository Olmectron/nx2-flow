// From loader/: cc -Wall -Wextra -o nvnsettings_test tests/nvnsettings_test.c && ./nvnsettings_test
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *gpu;
static int native_present, opens;

static FILE *open_flag(const char *path, const char *mode) {
    assert(!strcmp(mode, "rb"));
    opens++;
    const char *value = gpu;
    if (!strcmp(path, "nvnnative"))
        value = native_present ? "" : NULL;
    else
        assert(!strcmp(path, "nogpu"));
    if (!value) return NULL;
    FILE *f = tmpfile();
    assert(f);
    fputs(value, f);
    rewind(f);
    return f;
}

#define fopen open_flag
#include "../runtime/nvnsettings.h"
#undef fopen

int main(void) {
    const char *flags[] = {NULL, "submit\n", "present\n", "", "other"};
    const int masks[] = {0, 1, 2, 3, 3};
    for (size_t i = 0; i < sizeof flags / sizeof *flags; i++) {
        gpu = flags[i];
        for (native_present = 0; native_present <= 1; native_present++) {
            for (int lock = 0; lock <= 1; lock++) {
                opens = 0;
                NvnSettings s = nvn_read_settings("nogpu", "nvnnative", lock);
                assert(s.nogpu == masks[i]);
                assert(s.native == (native_present && !lock && !gpu));
                assert(opens == 1 + (!lock && !gpu));
            }
        }
    }
    puts("NVN settings: 20 cases passed");
}
