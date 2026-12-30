// The game loader on a Switch 1: the imports it answers itself. On a Switch 2 that is gl2.c's, which also puts the host's own
// graphics in a game's place; here a game's graphics, sound and system are all its own SDK's, made for this console, and what is
// answered is what the loader adds to a game, as on a Switch 2 with a game of its own SDK:
//   the overlay (nvnwatch.c: NVN's driver as the game asks for it, and the system's calls it watches),
//   the saves kept on the card (rom.c: a cache storage and a save's size answered there, and reads of a save filled),
//   <folder>/vam and <folder>/debug (vam.c, peek.c), and the process's name (the game's id).
#if !defined(__SWITCH2__) && defined(NX2_LOADER)
#include <string.h>
#include <switch.h>

#include "nx2.h"

u32 nx2_main_handle;  // (the game's main thread, loader.c: the overlay's meters and netwatch.c look at it)

static void process_name(const char **name, u64 *length) { *name = nx2_game_id, *length = strlen(nx2_game_id); }

static u32 (*real_get_save_data_size)(s64 *, s64 *, const void *);
static u32 get_save_data_size_watched(s64 *out_data, s64 *out_journal, const void *uid) {
    return nx2_get_save_data_size(out_data, out_journal, uid, real_get_save_data_size);
}
static u32 (*real_get_device_save_data_size)(s64 *, s64 *);
static u32 get_device_save_data_size_watched(s64 *out_data, s64 *out_journal) {
    return nx2_get_device_save_data_size(out_data, out_journal, real_get_device_save_data_size);
}
// (a save on the card may give fewer bytes in one read than were asked for: a game expects all of them, short of the end)
static u32 (*real_read_file)(u64 *, u64, s64, void *, u64);
static u32 read_file_for_sd_saves(u64 *out_read, u64 handle, s64 offset, void *buffer, u64 size) {
    if (!nx2_has_sd_save_fs() || size == 0) return real_read_file(out_read, handle, offset, buffer, size);
    u64 total = 0;
    u32 rc = 0;
    while (total < size) {
        u64 got = 0;
        rc = real_read_file(&got, handle, offset + (s64)total, (u8 *)buffer + total, size - total);
        if (rc || got == 0) break;
        total += got;
    }
    if (out_read) *out_read = total;
    return rc;
}

void *nx2_override(const char *name) {
    void *v = nx2_vam_override(name);
    if (v) return v;
    v = nx2_peek_override(name);
    if (v) return v;
    if (!strcmp(name, "_ZN2nn4diag6detail21GetProcessNamePointerEPPKcPm")) return process_name;
    extern void *nx2_nvn_watch(const char *name);  // (nvnwatch.c)
    v = nx2_nvn_watch(name);
    if (v) return v;
    if (!strcmp(name, "_ZN2nn2fs18CreateCacheStorageEill") && nx2_has_sd_save_fs()) return nx2_create_cache_storage;
    if (!strcmp(name, "_ZN2nn2fs14ExtendSaveDataERKNS_7account3UidEll")) return nx2_extend_save_data;
    if (!strcmp(name, "_ZN2nn2fs15GetSaveDataSizeEPlS1_RKNS_7account3UidE")) {
        real_get_save_data_size = (u32 (*)(s64 *, s64 *, const void *))nx2_symbol(name);
        if (real_get_save_data_size) return get_save_data_size_watched;
    }
    if (!strcmp(name, "_ZN2nn2fs20ExtendDeviceSaveDataEll")) return nx2_extend_device_save_data;
    if (!strcmp(name, "_ZN2nn2fs21GetDeviceSaveDataSizeEPlS1_")) {
        real_get_device_save_data_size = (u32 (*)(s64 *, s64 *))nx2_symbol(name);
        if (real_get_device_save_data_size) return get_device_save_data_size_watched;
    }
    if (!strcmp(name, "_ZN2nn2fs8ReadFileEPmNS0_10FileHandleElPvm")) {
        real_read_file = (u32 (*)(u64 *, u64, s64, void *, u64))nx2_symbol(name);
        if (real_read_file) return read_file_for_sd_saves;
    }
    return NULL;
}

// (nogpu and nvnnative read now: a module loaded as the game runs asks on a thread of the game's, where fopen ends the program)
void nx2_override_ready(void) {
    extern void nx2_nvn_files(void);  // (nvnwatch.c)
    nx2_nvn_files();
}
#endif
