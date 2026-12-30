// SPDX-License-Identifier: GPL-2.0-or-later
// The AES of the game loader's own test on a PC, for switch.h beside this.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../../../loader/tests/nsp_pc.h"
void pc_aes(Aes128Context *c, const void *key) { aes128ContextCreate(c, key, false); }
void pc_aes_block(const Aes128Context *c, void *out, const void *in) { aes128DecryptBlock(c, out, in); }
void pc_xts(Aes128XtsContext *c, const void *key, const void *tweak) { aes128XtsContextCreate(c, key, tweak, false); }
void pc_xts_sector(Aes128XtsContext *c, u64 sector) { aes128XtsContextResetSector(c, sector, true); }
void pc_xts_decrypt(Aes128XtsContext *c, void *out, const void *in, size_t n) { aes128XtsDecrypt(c, out, in, n); }
void pc_ctr(Aes128CtrContext *c, const void *key, const void *ctr) { aes128CtrContextCreate(c, key, ctr); }
void pc_ctr_crypt(Aes128CtrContext *c, void *out, const void *in, size_t n) { aes128CtrCrypt(c, out, in, n); }
