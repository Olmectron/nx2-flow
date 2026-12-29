#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define NA_BLOCK 0x40000u
#define NA_BLOCKS 16u
#define NA_AT_ONCE 2u

typedef struct {
    char magic[4];
    uint32_t operation;
    uint64_t offset;
    uint32_t size, zero;
} NaRequest;
typedef struct {
    char magic[4];
    uint32_t status;
    uint64_t size;
} NaReply;

typedef struct {
    int (*send)(void *ctx, const void *bytes, size_t size);
    long (*recv)(void *ctx, void *bytes, size_t size);
    void *ctx;
    uint8_t *bounce;
    uint8_t *ring;
    int ring_file;
    uint64_t ring_at, ring_end;
    uint32_t first, count, full;
    uint32_t idle_for;
    int wanted;
    struct {
        int file;
        uint64_t next;
        uint32_t streak, seen;
    } rows[4];
    uint32_t clock;
    uint64_t from_ring;
} NetAhead;

static inline void na_reset(NetAhead *n) {
    n->ring_file = -1, n->first = n->count = n->full = 0, n->wanted = 0, n->idle_for = 0;
    for (int k = 0; k < 4; k++) n->rows[k].file = -1, n->rows[k].streak = n->rows[k].seen = 0, n->rows[k].next = 0;
}

static inline int na_take(NetAhead *n, void *to, uint64_t size) {
    uint8_t *p = (uint8_t *)to;
    while (size) {
        const long k = n->recv(n->ctx, p, (size_t)size);
        if (k <= 0) return -1;
        p += k, size -= (uint64_t)k;
    }
    return 0;
}
static inline int na_head(NetAhead *n, uint64_t size) {
    NaReply r;
    return na_take(n, &r, sizeof r) || memcmp(r.magic, "NXN1", 4) || r.status || r.size != size ? -1 : 0;
}
static inline NaRequest na_request(uint64_t at, uint32_t size) {
    NaRequest q = {{'N', 'X', 'N', '1'}, 2, at, size, 0};
    return q;
}

static inline uint32_t na_block_size(const NetAhead *n, uint32_t k) {
    const uint64_t left = n->ring_end - (n->ring_at + (uint64_t)k * NA_BLOCK);
    return left < NA_BLOCK ? (uint32_t)left : NA_BLOCK;
}
static inline uint8_t *na_block(const NetAhead *n, uint32_t k) {
    return n->ring + (uint64_t)((n->first + k) % NA_BLOCKS) * NA_BLOCK;
}
static inline int na_fill_one(NetAhead *n) {
    const uint32_t size = na_block_size(n, n->full);
    if (na_head(n, size) || na_take(n, na_block(n, n->full), size)) return -1;
    n->full++;
    return 0;
}
static inline int na_drain(NetAhead *n) {
    while (n->full < n->count)
        if (na_fill_one(n)) return -1;
    return 0;
}

static inline int na_direct(NetAhead *n, uint64_t at, uint8_t *to, uint64_t size) {
    uint64_t ask_at = at, ask_left = size;
    const uint32_t at_once = n->ring ? NA_AT_ONCE : 1;
    uint32_t sizes[NA_AT_ONCE], oldest = 0, waiting = 0;
    while (size) {
        NaRequest q[NA_AT_ONCE];
        uint32_t nq = 0;
        while (ask_left && waiting < at_once) {
            const uint32_t s = ask_left > NA_BLOCK ? NA_BLOCK : (uint32_t)ask_left;
            q[nq++] = na_request(ask_at, s);
            sizes[(oldest + waiting++) % NA_AT_ONCE] = s;
            ask_at += s, ask_left -= s;
        }
        if (nq && n->send(n->ctx, q, nq * sizeof q[0])) return -1;
        const uint32_t s = sizes[oldest];
        oldest = (oldest + 1) % NA_AT_ONCE, waiting--;
        if (na_head(n, s)) return -1;
        for (uint32_t got = 0; got < s;) {
            const long k = n->recv(n->ctx, n->bounce, s - got);
            if (k <= 0) return -1;
            memcpy(to + got, n->bounce, (size_t)k);
            got += (uint32_t)k;
        }
        to += s, size -= s;
    }
    return 0;
}

static inline int na_read(NetAhead *n, int file, uint64_t file_size, uint64_t at, void *to_, uint64_t size) {
    uint8_t *to = (uint8_t *)to_;
    if (!n->ring) return na_direct(n, at, to, size);
    const uint64_t end = at + size;
    int row = -1, old = 0;
    n->clock++;
    for (int k = 0; k < 4; k++) {
        if (n->rows[k].file == file && at >= n->rows[k].next && at - n->rows[k].next <= 0x10000) row = k;
        if (n->rows[k].seen < n->rows[old].seen) old = k;
    }
    if (row < 0) row = old, n->rows[row].file = file, n->rows[row].streak = 0;
    n->rows[row].streak++, n->rows[row].next = end, n->rows[row].seen = n->clock;
    int mine = 0;
    if (n->count && n->ring_file == file && at >= n->ring_at && at < n->ring_at + (uint64_t)n->count * NA_BLOCK && at < n->ring_end) {
        mine = 1;
        while (n->count) {
            const uint32_t have = na_block_size(n, 0);
            const uint64_t block_end = n->ring_at + have;
            if (!n->full && na_fill_one(n)) return -1;
            if (size && at < block_end) {
                const uint64_t in = at - n->ring_at, k = size < have - in ? size : have - in;
                memcpy(to, na_block(n, 0) + in, (size_t)k);
                to += k, at += k, size -= k, n->from_ring += k;
            }
            if (at < block_end) break;
            n->first = (n->first + 1) % NA_BLOCKS, n->ring_at += NA_BLOCK, n->count--, n->full--;
            if (!size) break;
        }
    }
    n->idle_for = mine ? 0 : n->idle_for + 1;
    if (size && (na_drain(n) || na_direct(n, at, to, size))) return -1;
    if (n->rows[row].streak >= 3 && (mine || !n->count || n->idle_for >= 8)) {
        if (!mine || !n->count) {
            if (na_drain(n)) return -1;
            n->ring_file = file, n->ring_at = end, n->ring_end = file_size, n->first = n->count = n->full = 0;
        }
        n->wanted = 1;
    }
    return 0;
}

static inline int na_idle(NetAhead *n, int file) {
    if (!n->wanted || !n->ring || file != n->ring_file) return 0;
    NaRequest q[NA_AT_ONCE];
    uint32_t nq = 0;
    while (n->count < NA_BLOCKS && n->count - n->full < NA_AT_ONCE && n->ring_at + (uint64_t)n->count * NA_BLOCK < n->ring_end) {
        q[nq++] = na_request(n->ring_at + (uint64_t)n->count * NA_BLOCK, na_block_size(n, n->count));
        n->count++;
    }
    if (nq && n->send(n->ctx, q, nq * sizeof q[0])) return -1;
    if (n->full == n->count) {
        n->wanted = 0;
        return 0;
    }
    return na_fill_one(n) ? -1 : 1;
}
