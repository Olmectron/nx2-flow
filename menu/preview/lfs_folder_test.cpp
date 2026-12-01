// SPDX-License-Identifier: GPL-2.0-or-later

// Host unit tests for LayeredFolderId (menu/source/lfs/lfs_folder.h): the folder name a title's game is staged under in kaiHEN's
// LayeredFS. Every 0100 title runs in the 04 range, so its files are staged under a 0400 folder (#60: a plain 0100 donor was
// staged under 0100 where kaiHEN read 0400, so the donor started unmodified). A native 04 title keeps its own folder.

#include <cstdio>
#include <string>

#include "lfs/lfs_folder.h"

namespace {

int g_checked = 0;
int g_failed = 0;

void Check(bool held, const std::string& what) {
    ++g_checked;
    if (!held) {
        ++g_failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

}  // namespace

int main() {
    // #60, Smash Ultimate as a compatibility-mode game: a plain 0100 title stages under 0400, not 0100.
    Check(LayeredFolderId(0x01006a800016e000ull) == 0x04006a800016e000ull, "plain SW1 0100: staged under 0400");

    // A big-brain-style donor: a 0100 id, low word kept, high byte becomes 04.
    Check(LayeredFolderId(0x0100620012d6e000ull) == 0x0400620012d6e000ull, "0100 donor: 0400 folder");

    // An enhanced edition already had an 04 beside it; its own 0100 base still stages under 0400.
    Check(LayeredFolderId(0x0100f2c0115b6000ull) == 0x0400f2c0115b6000ull, "enhanced 0100 base: 0400 folder");

    // A native 04 title keeps its own folder (not double-shifted to 0800).
    Check(LayeredFolderId(0x04008a90274ec000ull) == 0x04008a90274ec000ull, "native 04 title: unchanged");

    // A system program (0400 with low bits): unchanged.
    Check(LayeredFolderId(0x0400000000001000ull) == 0x0400000000001000ull, "native system program: unchanged");

    // Only the high byte changes: the low 56 bits are preserved exactly.
    Check((LayeredFolderId(0x01abcdef01234567ull) & 0x00FFFFFFFFFFFFFFull) == (0x01abcdef01234567ull & 0x00FFFFFFFFFFFFFFull),
          "low 56 bits preserved");

    std::printf("%d checks, %d failed\n", g_checked, g_failed);
    return g_failed ? 1 : 0;
}
