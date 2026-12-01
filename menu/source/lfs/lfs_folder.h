// SPDX-License-Identifier: GPL-2.0-or-later

// The folder name kaiHEN's LayeredFS uses for a title (sdmc:/kaihen/contents/<folder>): every title of the earlier console (a 01
// id) runs in the 04 range, so its files are staged under a 0400 folder, whether it is an enhanced edition or a plain Switch 1
// game (#60: a plain 0100 donor was staged under 0100 where kaiHEN read 0400, so the donor started unmodified). A native title
// (04) keeps its own folder. Everything is one static function so it builds and checks on a PC (menu/preview/lfs_folder_test.cpp),
// like kaihen_ini.h. Included from lfs_run.c too (which is C): use stdint and plain uint64_t, not cstdint/std::.
#pragma once

#include <stdint.h>

/// A title's LayeredFS folder id: its own id with the high byte set to 04 when it is a 0100 title.
static uint64_t LayeredFolderId(uint64_t id) {
    return (id >> 56) == 0x01 ? ((id & 0x00FFFFFFFFFFFFFFull) | 0x0400000000000000ull) : id;
}
