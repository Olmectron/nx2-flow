// The modules kept whole (tools/relink.py --whole), put in memory as the console's loader puts them: each one's code, read-only
// data, data and bss in one stretch, at the distances they were built with, and each part with the access it has on the console
// (code that runs, data that is read, data that is written).
//
// Why: with a module's data kept apart from its code (the other way, relink.py's first), every place in the code that reaches the
// data has to be found and rewritten at build time, and one the relinker doesn't know (a compiler's newer forms: tables of
// distances to data) reads or writes somewhere else, now and then. A Switch 2 game's SDK also looks for its own modules in the
// memory map, by where a stretch of code begins. Whole, a module is as it was built, and is found.
//
// How, on a Switch 2 (kaiHEN): a homebrew program may not map code itself (the kernel's calls for it are not this process's to
// make: tried, and the program was ended at once, 2026-11-24). kaiHEN's own loader service does it for the programs it starts, and
// hands each one its session (the service "ldr:ro", as an override): the same request that loaded this program loads an image of
// the game's module. The image is an NRO: a page of this port's first (an NRO's header is at bytes 0x10 to 0x80 of its code, and a
// game's module has code of its own there), then the module. So a module's first byte is one page after where the image is mapped.
// That first page has, besides the header:
//   - at its start, what the SDK reads at the start of a stretch of code to find the module's own header (three words: the module's
//     first, and where its two headers are, from here);
//   - the thunks: a system call in the code becomes a branch to one, which calls nx2_svc_entry (svc_entry.s) with the call's number
//     in w16, as the relinker's thunks do, and goes back. A branch reaches 128 MB either way: a module with more code than that
//     has the thunks of its far system calls after its code, in what is left of the code's last page.
//
// How, on a Switch 1 (the game loader there, under Atmosphere's homebrew loader): the program maps the same image itself, as the
// homebrew loader maps an NRO. Its process may (hbl's own description lets it), with its own handle, which the homebrew loader hands
// over: svcMapProcessCodeMemory puts the image and its bss after it at a place for code, and svcSetProcessMemoryPermission gives
// each part its access, read from the image's own header (the code's end, the read-only data, the data), as the loader service
// reads it on a Switch 2. nx2_ro_map below: one call for both.
#if defined(__SWITCH2__) || defined(NX2_LOADER)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "nx2.h"
#include "xmod.h"
void nx2_log(const char *fmt, ...);
void nx2_log_flush(void);
extern char nx2_svc_entry[];

static u64 whole_mapped[16];
static unsigned whole_mapped_count;

#ifdef __SWITCH2__
static Service ro;
static int ro_open(void) {
    static int opened;
    if (opened) return 0;
    const Handle session = smGetServiceOverride(smEncodeName("ldr:ro"));
    if (session == INVALID_HANDLE) {
        nx2_log("[load] the loader service's session (ldr:ro) wasn't handed to this program: the modules can't be mapped whole\n");
        return -1;
    }
    serviceCreate(&ro, session);
    ro.own_handle = 0;
    opened = 1;
    return 0;
}
// An image (an NRO's header in its first page) and its bss, mapped by the loader service: where it is now, in *at.
Result nx2_ro_map(u8 *nro, u64 nro_size, u8 *bss, u64 bss_size, u64 *at) {
    if (ro_open()) return MAKERESULT(Module_Libnx, LibnxError_NotInitialized);
    const struct {
        u64 pid, nro_address, nro_size, bss_address, bss_size;
    } in = {0, (u64)nro, nro_size, (u64)bss, bss_size};
    *at = 0;
    const Result rc = serviceDispatchInOut(&ro, 0, in, *at, .in_send_pid = true);
    return R_SUCCEEDED(rc) && !*at ? MAKERESULT(Module_Libnx, LibnxError_BadInput) : rc;
}
#else
// What was mapped so, to be undone before this program goes back to the homebrew loader: the pages it came from are in the
// heap, which the loader hands the next program as it is (nx2_ro_unmap_all, from main.c's heap_back).
static struct {
    u64 dst, nro, nro_size, bss, bss_size;
    VirtmemReservation *rv;
} mapped[16];
static unsigned mapped_count;
static void unmap_one(Handle self, u64 dst, u64 nro, u64 nro_size, u64 bss, u64 bss_size, VirtmemReservation *rv) {
    Result rc = 0;
    if (bss_size) rc = svcUnmapProcessCodeMemory(self, dst + nro_size, bss, bss_size);
    const Result rn = svcUnmapProcessCodeMemory(self, dst, nro, nro_size);
    if (R_FAILED(rc) || R_FAILED(rn)) nx2_log("[load] an image at %p taken out of memory: %x, its bss %x\n", dst, (u64)rn, (u64)rc);
    if (rv) {
        virtmemLock();
        virtmemRemoveReservation(rv);
        virtmemUnlock();
    }
}
static Handle self_handle(void) {
    const Handle given = envGetOwnProcessHandle();
    return given != INVALID_HANDLE ? given : CUR_PROCESS_HANDLE;
}
void nx2_ro_unmap_all(void) {
    const Handle self = self_handle();
    while (mapped_count) {
        const unsigned k = --mapped_count;
        unmap_one(self, mapped[k].dst, mapped[k].nro, mapped[k].nro_size, mapped[k].bss, mapped[k].bss_size, mapped[k].rv);
    }
}
// The same image mapped by this program itself: the image's pages, then the bss's, at a free place for code, each part with its
// access. The memory it came from is the image's own after that (the kernel's: the program can't reach it there any more).
Result nx2_ro_map(u8 *nro, u64 nro_size, u8 *bss, u64 bss_size, u64 *at) {
    const u64 page = 0x1000;
    *at = 0;
    const u32 *w = (const u32 *)nro;
    const u64 code_end = w[9], ro_at = w[10], ro_size = w[11], data_at = w[12];
    if (((u64)nro | nro_size | (u64)bss | bss_size | code_end | ro_at | ro_size | data_at) & (page - 1) || w[4] != 0x304F524E ||
        code_end != ro_at || ro_at + ro_size != data_at || data_at > nro_size || !code_end) {
        nx2_log("[load] an image not of the shape mapped here: code to %x, read-only data %x+%x, data from %x, of %x\n", code_end, ro_at, ro_size, data_at,
                nro_size);
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    }
    const Handle given = envGetOwnProcessHandle(), self = self_handle();
    static int said;
    if (!said++)
        nx2_log("[load] modules mapped by this program itself, with %s\n", given != INVALID_HANDLE ? "its own process handle (the homebrew loader's)" :
                                                                                                    "the current process's handle (none was handed over)");
    // (what was written through the processor's cache reaches memory before the pages are code)
    armDCacheFlush(nro, nro_size);
    if (bss_size) armDCacheFlush(bss, bss_size);
    virtmemLock();
    void *dst = virtmemFindCodeMemory(nro_size + bss_size, page);
    Result rc = dst ? svcMapProcessCodeMemory(self, (u64)dst, (u64)nro, nro_size) : MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    if (R_SUCCEEDED(rc) && bss_size) {
        rc = svcMapProcessCodeMemory(self, (u64)dst + nro_size, (u64)bss, bss_size);
        if (R_FAILED(rc)) svcUnmapProcessCodeMemory(self, (u64)dst, (u64)nro, nro_size);
    }
    VirtmemReservation *rv = R_SUCCEEDED(rc) ? virtmemAddReservation(dst, nro_size + bss_size) : NULL;
    virtmemUnlock();
    if (R_FAILED(rc)) {
        nx2_log("[load] mapping an image of %u KB as code: %x (at %p)\n", (nro_size + bss_size) >> 10, (u64)rc, (u64)dst);
        return rc;
    }
    Result p = svcSetProcessMemoryPermission(self, (u64)dst, code_end, Perm_Rx);
    if (R_SUCCEEDED(p) && ro_size) p = svcSetProcessMemoryPermission(self, (u64)dst + ro_at, ro_size, Perm_R);
    if (R_SUCCEEDED(p) && nro_size - data_at + bss_size) p = svcSetProcessMemoryPermission(self, (u64)dst + data_at, nro_size - data_at + bss_size, Perm_Rw);
    if (R_FAILED(p) || mapped_count >= sizeof mapped / sizeof mapped[0]) {
        nx2_log("[load] the image's parts given their access: %x (%u mapped)\n", (u64)p, mapped_count);
        unmap_one(self, (u64)dst, (u64)nro, nro_size, (u64)bss, bss_size, rv);
        return R_FAILED(p) ? p : MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    }
    mapped[mapped_count].dst = (u64)dst, mapped[mapped_count].nro = (u64)nro, mapped[mapped_count].nro_size = nro_size;
    mapped[mapped_count].bss = (u64)bss, mapped[mapped_count].bss_size = bss_size, mapped[mapped_count].rv = rv;
    mapped_count++;
    armICacheInvalidate(dst, code_end);
    *at = (u64)dst;
    return 0;
}
#endif

// (A static hook's target in a module not mapped yet when main is, one the loader merges into one image after the modules kept whole:
// its veneer reads the address from one of these, filled once that image is mapped; 2026-12-22)
static struct {
    u64 at;  // (the address the veneer reads)
    u64 offset;
    unsigned module;
} *xmod_pending;
static unsigned xmod_pending_count;

int nx2_map_modules(void) {
    const u64 page = 0x1000;
    // (with a mod's own modules, main last: where the other modules are is known by then, for the static hooks' branches of main
    // into them, below. Without one, in their order, as always)
    extern int nx2_mod_modules;  // (loader.c)
    for (unsigned pass = 0; pass < nx2_module_count; pass++) {
        const unsigned k = nx2_mod_modules ? (pass + 1) % nx2_module_count : pass;
        Nx2Module *m = &nx2_modules[k];
        const Nx2Image *im = &nx2_images[k];
        if (!im->image) continue;  // (a module that was relinked: it is in the program's own code and data)
        const u64 thunks_end = 0x80 + im->nsvcs * 24ull + 8;
        const u64 shift = im->prefix ? im->prefix : ((thunks_end + page - 1) & ~(page - 1));
        const u64 rw_end = (im->image_size + page - 1) & ~(page - 1);  // (where the data ends and the bss begins, in the module)
        const u64 nro_size = shift + rw_end;
        const u64 bss_size = (m->end > rw_end ? m->end - rw_end : 0) + page;  // (and a page of zeros: the program's arguments' place)
        if (thunks_end > shift || thunks_end >= 0x100000 || (im->ro_off & (page - 1)) || (m->data_off & (page - 1))) {
            nx2_log("[load] %s: not of a shape this maps (%u system calls, read-only data at %x, data at %x)\n", m->name, (u64)im->nsvcs, im->ro_off, m->data_off);
            return -1;
        }
#ifdef NX2_LOADER
        // (the game loader unpacked the module where it is to be mapped from, a page after the start of memory of its own, so that
        // it is never in memory twice: game.c's module_load. Its bss comes from that same stretch too: a module's bss can be larger
        // than the host library's 128 MB heap.)
        u8 *nro = (u8 *)im->image - shift, *bss = nx2_big_alloc(bss_size, 1);
        if (!bss) bss = aligned_alloc(page, bss_size);
#else
        u8 *nro = aligned_alloc(page, nro_size), *bss = aligned_alloc(page, bss_size);
#endif
        if (!nro || !bss) {
            nx2_log("[load] %s: no memory for its %u KB\n", m->name, (nro_size + bss_size) >> 10);
            return -1;
        }
        memset(nro, 0, shift);
#ifndef NX2_LOADER
        memcpy(nro + shift, im->image, im->image_size);
#endif
        memset(nro + shift + im->image_size, 0, rw_end - im->image_size);
        memset(bss, 0, bss_size);
        // the first page: what the SDK reads to find the module's headers, the NRO's header, the thunks
        u32 *w = (u32 *)nro;
        const u32 *first = (const u32 *)im->image;
        w[0] = first[0];
        w[1] = (u32)(shift + first[1]);  // (the module's header, MOD0)
        // (+8 is a later SDK's second header only where it points into the module: a mod's module of exlaunch's or another
        // homebrew maker's has an instruction there, the NOP after its `b _start`, 0xD503201F, and what walks the modules read it
        // as an offset; 2026-12-21. Looked at only with a mod's module: a game without one has its words as they always were)
        if (!nx2_mod_modules) {
            w[2] = first[2] ? (u32)(shift + first[2]) : 0;
        } else if (first[2] >= 0x10 && first[2] + 4 <= im->image_size && !(first[2] & 3)) {
            w[2] = (u32)(shift + first[2]);
        } else {
            const u32 was = first[2];
            w[2] = 0;
            if (was) {
                if ((first[0] & 0xFC000000u) == 0x14000000u && (first[0] & 0x3FFFFFFu) >= 3)
                    *(u32 *)(nro + shift + 8) = 0;  // (never run: `b _start` jumps over it. 0 there too)
                nx2_log("[load] %s: cleared non-offset header word +0x8 (%x)\n", m->name, (u64)was);
            }
        }
        // A module not of an SDK's make (exlaunch's subsdk9: its first word is `b _start`, 0x14000008) has no second header. The
        // SDK's module walk (nnCompat's, for nn::diag::GetAllModuleInfo) takes a first word of 0, 0x14000002 or
        // 0xEA000000 for "an older module, no second header", and any other for "the second header is at +8's offset": with
        // +8 at 0 it read the module's own start as that header, its version as 0x14000008, and ended in a data abort
        // (2168-0002; a game with a mod of exlaunch's, 2026-12-21). This page is never run: the word says only what the module is.
        if (nx2_mod_modules && first[0] > 1 && first[0] != 0x14000002u && first[0] != 0xEA000000u && !w[2]) {
            w[0] = 0;
            nx2_log("[load] %s: not of an SDK's make (first word %x): said to be an older module, with no second header\n", m->name, (u64)first[0]);
        }
        w[4] = 0x304F524E;  // "NRO0"
        w[6] = (u32)nro_size;
        w[8] = 0, w[9] = (u32)(shift + im->ro_off);                          // the code
        w[10] = (u32)(shift + im->ro_off), w[11] = (u32)(m->data_off - im->ro_off);  // the read-only data
        w[12] = (u32)(shift + m->data_off), w[13] = (u32)(rw_end - m->data_off);     // the data
        w[14] = (u32)bss_size;
        memcpy(nro + 0x40, "nx2-recomp:", 11), strncpy((char *)nro + 0x40 + 11, m->name, 20);  // (a name of its own where an NRO has its number)
        // A branch reaches 128 MB either way, and the thunks are in the image's first page: a system call further into a module's
        // code than that had its branch wrap, and the game jumped to the wrong place (a main of 192 MB of code: an instruction abort
        // at its start, with nothing in the log; nx2-relink's pull request 24, whose change this is). Such a call's thunk is put
        // after the code instead, in what is left of the code's last page before the read-only data, which is mapped with the code.
        // A module with less code than the reach has every thunk where it was.
        // (<folder>/farthunks: a try, the reach taken as 1 MB, so that a module of the usual size has thunks of the far kind.)
        s64 reach = 0x8000000;
        {
            FILE *t = fopen(NX2_F("farthunks"), "rb");
            if (t) fclose(t), reach = 0x100000;
        }
        u32 far_count = 0;
        for (u32 i = 0; i < im->nsvcs; i++)
            if ((s64)(shift + im->svcs[2 * i]) - 0x80 >= reach) far_count++;
        const u64 far_base = (shift + im->text_size + 7) & ~7ull, far_literal = far_base + far_count * 24ull;
        if (far_count && far_literal + 8 > shift + im->ro_off) {
            nx2_log("[load] %s: %u system calls are further into its code than a branch reaches, and the code's last page has no room for "
                    "their thunks (%x bytes left)\n", m->name, (u64)far_count, shift + im->ro_off - far_base);
            return -1;
        }
        const u32 near_count = im->nsvcs - far_count;
        const u64 near_literal = 0x80 + near_count * 24ull;
        u32 near_at = 0, far_at = 0;
        for (u32 i = 0; i < im->nsvcs; i++) {
            const u64 site = shift + im->svcs[2 * i], n = im->svcs[2 * i + 1];
            const int far = (s64)site - 0x80 >= reach;
            const u64 here = far ? far_base + far_at++ * 24ull : 0x80 + near_at++ * 24ull, literal = far ? far_literal : near_literal;
            if (far && (s64)(here - site) >= 0x8000000) {  // (more than 256 MB of code: neither place is within a branch of it)
                nx2_log("[load] %s: a system call at %x is out of a branch's reach from both ends of its code\n", m->name, site - shift);
                return -1;
            }
            u32 *t = (u32 *)(nro + here);
            t[0] = 0xA9BF7BF0;                                             // stp x16, x30, [sp, #-16]!
            t[1] = 0x52800010 | (u32)n << 5;                               // mov w16, #n
            t[2] = 0x5800001E | (u32)((literal - (here + 8)) / 4) << 5;    // ldr x30, <nx2_svc_entry's address, after the thunks>
            t[3] = 0xD63F03C0;                                             // blr x30
            t[4] = 0xA8C17BF0;                                             // ldp x16, x30, [sp], #16
            t[5] = 0x14000000 | (u32)(((s64)(site + 4) - (s64)(here + 20)) / 4 & 0x3FFFFFF);  // b <after the call>
            // (SynchronizePreemptionState is left as it is, see tools/relink.py: it is the one call the kernel lets a thread make
            // in the state it is made in, and anything the runtime did around it, a line in the log, ended the program)
            if (n != 0x36) *(u32 *)(nro + site) = 0x14000000 | (u32)(((s64)here - (s64)site) / 4 & 0x3FFFFFF);
        }
        *(u64 *)(nro + near_literal) = (u64)nx2_svc_entry;
        if (far_count) {
            *(u64 *)(nro + far_literal) = (u64)nx2_svc_entry;
            nx2_log("[load] %s: %u of its %u system calls are further into its code than a branch reaches: their thunks are after the code\n", m->name,
                    (u64)far_count, (u64)im->nsvcs);
        }
        // (A mod's static hooks, exlaunch's EXL_STATIC_HOOKS: its IPS patch writes branches into main that go to its own module, as
        // far from main as the console's loader puts it, the modules one after the other in the order of the game's exefs. The
        // loader service maps each module where it can: such a branch is sent to a veneer of 16 bytes in main's first page,
        // `ldr x16, .+8; br x16` and the module's address. A branch of main's own goes no further than main's code; 2026-12-21. The
        // same for a hook's bridge to a module out of a branch's reach, adrp/add/br x16; 2026-12-22)
        if (k == 0 && nx2_mod_modules && nx2_module_count > 1) {
            u64 console_off[16] = {0};
            u64 running = (m->end + page - 1) & ~(page - 1);
            const unsigned console_count = nx2_module_count < sizeof console_off / sizeof *console_off ? nx2_module_count : sizeof console_off / sizeof *console_off;
            for (unsigned j = 1; j < console_count; j++) {
                if (!strncmp(nx2_modules[j].name, "compat", 6)) continue;
                console_off[j] = running;
                running += (nx2_modules[j].end + page - 1) & ~(page - 1);
            }
            u64 veneer_at = (near_literal + 8 + 7) & ~7ull;
            u32 xmod_count = 0;
            const u64 pending_room = shift > veneer_at ? (shift - veneer_at) / 24 : 0;  // (as many as there can be veneers for)
            xmod_pending = calloc(pending_room + 1, sizeof *xmod_pending), xmod_pending_count = 0;
            if (!xmod_pending) {
                nx2_log("[load] no memory for the static hooks' %u places\n", pending_room);
                return -1;
            }
            for (u64 a = 0; a + 4 <= im->text_size; a += 4) {
                // (a branch, a call, or a bridge to a module further than a branch reaches: a main with a bss of gigabytes puts the
                // modules after it that far, as one game's 3 GB; the bridge's adrp is made the branch to the veneer. xmod.h)
                s64 tgt;
                int link;
                if (!nx2_code_goes_to(nro + shift, a, im->text_size, &tgt, &link) || tgt < (s64)im->text_size) continue;
                for (unsigned j = 1; j < console_count; j++) {
                    const u64 mod_text_sz = nx2_images[j].text_size;
                    if (!strncmp(nx2_modules[j].name, "compat", 6) || !mod_text_sz) continue;
                    if ((u64)tgt >= console_off[j] && (u64)tgt < console_off[j] + mod_text_sz) {
                        const u64 cb = (u64)tgt - console_off[j];
                        const s64 dist = (s64)veneer_at - (s64)(shift + a);
                        const int later = !nx2_modules[j].text;  // (merged after the modules kept whole: its address isn't known yet)
                        const u64 size = later ? 24 : 16;
                        if (veneer_at + size > shift || dist < -(s64)0x8000000 || dist >= (s64)0x8000000 ||
                            (later && xmod_pending_count >= pending_room)) {
                            nx2_log("[load] %s: no veneer room or out of range for static-hook branch at %x -> %s+%x\n", m->name, a, nx2_modules[j].name, cb);
                            return -1;
                        }
                        u32 *v = (u32 *)(nro + veneer_at);
                        if (later) {
                            v[0] = 0x58000090u;  // ldr x16, .+16 (the slot's address)
                            v[1] = 0xF9400210u;  // ldr x16, [x16] (the target, written there once the module is mapped)
                            v[2] = 0xD61F0200u;  // br x16
                            v[3] = 0xD503201Fu;  // nop
                            *(u64 *)(v + 4) = (u64)&xmod_pending[xmod_pending_count].at;
                            xmod_pending[xmod_pending_count].module = j, xmod_pending[xmod_pending_count].offset = cb;
                            xmod_pending_count++;
                        } else {
                            v[0] = 0x58000050u;  // ldr x16, .+8
                            v[1] = 0xD61F0200u;  // br x16
                            *(u64 *)(v + 2) = (u64)nx2_modules[j].text + cb;
                        }
                        *(u32 *)(nro + shift + a) = (link ? 0x94000000u : 0x14000000u) | (u32)((dist / 4) & 0x3FFFFFFu);
                        veneer_at += size;
                        xmod_count++;
                        break;
                    }
                }
            }
            if (xmod_count)
                nx2_log("[load] %s: rewrote %u cross-module static-hook branch(es) via veneers (%u bytes used in prefix page)\n",
                        m->name, (u64)xmod_count, veneer_at - ((near_literal + 8 + 7) & ~7ull));
        }
        nx2_log("[load] %s: to be mapped whole by the loader service: an image of %u KB at %p, %u KB of bss at %p\n", m->name, nro_size >> 10, (u64)nro, bss_size >> 10,
                (u64)bss);
        nx2_log_flush();
        u64 at = 0;
        const Result rc = nx2_ro_map(nro, nro_size, bss, bss_size, &at);
        if (R_FAILED(rc) || !at) {
            nx2_log("[load] %s: the loader service refused it (%x)\n", m->name, (u64)rc);
            nx2_log_flush();
            return -1;
        }
        if (nx2_mpa_enabled && whole_mapped_count < 16) whole_mapped[whole_mapped_count++] = at;
        m->text = (u8 *)at + shift, m->data = m->text + m->data_off;
        nx2_log("[load] %s: whole, at %p (its image at %p): code %x bytes, read-only data from %x, data from %x, bss from %x, ends at %x; %u system calls\n", m->name,
                (u64)m->text, at, im->ro_off, im->ro_off, m->data_off, rw_end, m->end, (u64)im->nsvcs);
        nx2_log_flush();
    }
#ifdef NX2_LOADER
    if (nx2_merge_map()) return -1;
#endif
    for (unsigned i = 0; i < xmod_pending_count; i++) {  // (the static hooks' targets in the merged modules, now that they are mapped)
        const Nx2Module *t = &nx2_modules[xmod_pending[i].module];
        if (!t->text) {
            nx2_log("[load] %s isn't mapped: a static hook into it can't be sent there\n", t->name);
            return -1;
        }
        xmod_pending[i].at = (u64)t->text + xmod_pending[i].offset;
    }
    if (xmod_pending_count) nx2_log("[load] %u static-hook target(s) in merged modules filled in\n", (u64)xmod_pending_count);
#ifdef __SWITCH2__
    {
        // <folder>/rocount: how many images the loader service takes for one program, measured: three-page images of nothing are
        // asked for until one is refused, and all of them are taken away again.
        FILE *probe = fopen(NX2_F("rocount"), "rb");
        if (probe) {
            fclose(probe);
            static u64 put_at[64];
            unsigned taken = 0;
            Result last = 0;
            for (; taken < 64; taken++) {
                u8 *nro = aligned_alloc(page, 3 * page);
                if (!nro) break;
                memset(nro, 0, 3 * page);
                u32 *w = (u32 *)nro;
                w[4] = 0x304F524E, w[6] = (u32)(3 * page);
                w[8] = 0, w[9] = (u32)page, w[10] = (u32)page, w[11] = (u32)page, w[12] = (u32)(2 * page), w[13] = (u32)page;
                memcpy(nro + 0x40, &taken, sizeof taken);  // (a number of its own each: a module is known by this)
                const struct {
                    u64 pid, nro_address, nro_size, bss_address, bss_size;
                } in = {0, (u64)nro, 3 * page, 0, 0};
                u64 at = 0;
                last = serviceDispatchInOut(&ro, 0, in, at, .in_send_pid = true);
                if (R_FAILED(last)) break;
                put_at[taken] = at;
            }
            nx2_log("[load] the loader service took %u more images after the game's %u, and refused the next with %x\n", (u64)taken, (u64)nx2_module_count, (u64)last);
            for (unsigned k = 0; k < taken; k++) {
                const struct {
                    u64 pid, address;
                } in = {0, put_at[k]};
                const Result rc = serviceDispatchIn(&ro, 1, in, .in_send_pid = true);
                if (R_FAILED(rc)) nx2_log("[load]   image %u not taken away again: %x\n", (u64)k, (u64)rc);
            }
            nx2_log_flush();
        }
    }
#endif
    return 0;
}

void nx2_unmap_modules(void) {
    free(xmod_pending);
    xmod_pending = NULL;
    xmod_pending_count = 0;
#ifdef __SWITCH2__
    if (ro_open()) return;
    for (unsigned k = whole_mapped_count; k-- > 0;) {
        if (!whole_mapped[k]) continue;
        const struct {
            u64 pid, address;
        } in = {0, whole_mapped[k]};
        const Result rc = serviceDispatchIn(&ro, 1, in, .in_send_pid = true);
        nx2_log("[mpa] unmap whole module %u at %p -> %x\n", (u64)k, whole_mapped[k], (u64)rc);
        whole_mapped[k] = 0;
    }
    whole_mapped_count = 0;
#ifdef NX2_LOADER
    nx2_merge_unmap(&ro);
#endif
#else
    nx2_ro_unmap_all();
    whole_mapped_count = 0;
#ifdef NX2_LOADER
    nx2_merge_unmap(NULL);
#endif
#endif
}
#else
int nx2_map_modules(void) { return -1; }
void nx2_unmap_modules(void) {}
#endif
