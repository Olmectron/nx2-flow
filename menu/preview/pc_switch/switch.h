// SPDX-License-Identifier: GPL-2.0-or-later
// What source/extract.cpp takes of libnx, for its test on a PC (preview/nsp_scan_test.cpp): AES, by the game loader's own test's
// (loader/tests/nsp_pc.h, through aes_pc.c); no SHA-256 and no game card slot (nothing the test runs asks for them).
#pragma once
#include <cstddef>
#include <cstdint>

using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;
using Result = u32;
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)

extern "C" {
struct Aes128Context { u8 k[11][16]; };
struct Aes128XtsContext { Aes128Context a, b; u8 tw[16]; };
struct Aes128CtrContext { Aes128Context a; u8 c[16]; };
void pc_aes(Aes128Context* c, const void* key);
void pc_aes_block(const Aes128Context* c, void* out, const void* in);
void pc_xts(Aes128XtsContext* c, const void* key, const void* tweak);
void pc_xts_sector(Aes128XtsContext* c, u64 sector);
void pc_xts_decrypt(Aes128XtsContext* c, void* out, const void* in, std::size_t n);
void pc_ctr(Aes128CtrContext* c, const void* key, const void* ctr);
void pc_ctr_crypt(Aes128CtrContext* c, void* out, const void* in, std::size_t n);
}
inline void aes128ContextCreate(Aes128Context* c, const void* key, bool) { pc_aes(c, key); }
inline void aes128DecryptBlock(const Aes128Context* c, void* out, const void* in) { pc_aes_block(c, out, in); }
inline void aes128XtsContextCreate(Aes128XtsContext* c, const void* key, const void* tweak, bool) { pc_xts(c, key, tweak); }
inline void aes128XtsContextResetSector(Aes128XtsContext* c, u64 sector, bool) { pc_xts_sector(c, sector); }
inline void aes128XtsDecrypt(Aes128XtsContext* c, void* out, const void* in, std::size_t n) { pc_xts_decrypt(c, out, in, n); }
inline void aes128CtrContextCreate(Aes128CtrContext* c, const void* key, const void* ctr) { pc_ctr(c, key, ctr); }
inline void aes128CtrCrypt(Aes128CtrContext* c, void* out, const void* in, std::size_t n) { pc_ctr_crypt(c, out, in, n); }

struct Sha256Context {};
inline void sha256ContextCreate(Sha256Context*) {}
inline void sha256ContextUpdate(Sha256Context*, const void*, std::size_t) {}
inline void sha256ContextGetHash(Sha256Context*, void*) {}

// (no game card slot, and no card file system of the console's: each says it failed)
struct Service {};
struct FsStorage { Service s; };
struct FsFileSystem {};
struct FsDeviceOperator {};
struct FsGameCardHandle { u32 value; };
enum { FsGameCardPartition_Secure = 2, FsCreateOption_BigFile = 1, Module_Libnx = 345, LibnxError_NotFound = 2 };
#define MAKERESULT(module, description) ((module) | (description) << 9)
#define R_MODULE(rc) ((rc) & 0x1FF)
#define R_DESCRIPTION(rc) ((rc) >> 9 & 0x1FFF)
#define serviceDispatchIn(...) (static_cast<void>(in), static_cast<void>(out), 1u)
inline Result fsOpenDeviceOperator(FsDeviceOperator*) { return 1; }
inline Result fsDeviceOperatorIsGameCardInserted(FsDeviceOperator*, bool*) { return 1; }
inline Result fsDeviceOperatorGetGameCardHandle(FsDeviceOperator*, FsGameCardHandle*) { return 1; }
inline Result fsOpenGameCardFileSystem(FsFileSystem*, const FsGameCardHandle*, int) { return 1; }
inline Result fsStorageGetSize(FsStorage*, s64*) { return 1; }
inline Result fsStorageRead(FsStorage*, s64, void*, u64) { return 1; }
inline void fsStorageClose(FsStorage*) {}
inline void fsFsClose(FsFileSystem*) {}
inline void fsDeviceOperatorClose(FsDeviceOperator*) {}
inline FsFileSystem* fsdevGetDeviceFileSystem(const char*) { return nullptr; }
inline Result fsFsCreateFile(FsFileSystem*, const char*, s64, u32) { return 1; }
