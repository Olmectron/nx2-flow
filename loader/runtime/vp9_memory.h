// TIPC initialization layouts for the VP9 decoder compatibility path.
#ifndef NX2_VP9_MEMORY_H
#define NX2_VP9_MEMORY_H
#include <stdint.h>
#include <stddef.h>

#define NX2_VP9_WORK_BYTES (80ull << 20)

static inline uint32_t nx2_vp9_word(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static inline void nx2_vp9_put(uint8_t *p, uint32_t v) {
    for (unsigned i=0; i<4; i++) p[i]=(uint8_t)(v>>(8*i));
}

// Command 210, VP9 / color policy 3 / NV12 / output mode 1.
// nnCompat sends one copied handle. Accept the equivalent no-handle and PID
// variants too, but never consume a request with move handles or map aliases.
static inline int nx2_vp9_remote_init(const uint8_t *p, size_t n) {
    if (!p || n<8 || nx2_vp9_word(p)!=226 || (nx2_vp9_word(p+4)&1023)!=4) return 0;
    size_t at=8;
    if (nx2_vp9_word(p+4)>>31) {
        if (n<12) return 0;
        const uint32_t special=nx2_vp9_word(p+8);
        if (((special>>5)&15) || ((special>>1)&15)>1) return 0;
        at=12+8*(special&1)+4*((special>>1)&15);
    }
    if (at>n || n-at<16) return 0;
    return nx2_vp9_word(p+at)==1 && nx2_vp9_word(p+at+4)==3 &&
        nx2_vp9_word(p+at+8)==3 && nx2_vp9_word(p+at+12)==1;
}

// Command 201: a copied transfer-memory handle, u64 size, then the same
// four decoder parameters. The service owns its copied reference.
static inline int nx2_vp9_transfer_init(uint8_t *p, size_t n, uint32_t handle) {
    if (!p || n<40 || !handle) return 0;
    for (size_t i=0; i<n; i++) p[i]=0;
    nx2_vp9_put(p,217); nx2_vp9_put(p+4,0x80000006u);
    nx2_vp9_put(p+8,2); nx2_vp9_put(p+12,handle);
    nx2_vp9_put(p+16,(uint32_t)NX2_VP9_WORK_BYTES);
    nx2_vp9_put(p+24,1); nx2_vp9_put(p+28,3); nx2_vp9_put(p+32,3); nx2_vp9_put(p+36,1);
    return 1;
}
#endif
