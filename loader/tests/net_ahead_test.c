#include <stdio.h>
#include <stdlib.h>
#include "../runtime/net_ahead.h"

#define CHECK(x) do { if (!(x)) { printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static uint32_t seed = 1;
static uint32_t rnd(uint32_t most) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % most; }

#define QUEUE 64
static uint64_t file_size[3] = {9000001, 3 * NA_BLOCK, 100};
static int opened = -1;
static struct { int file; uint64_t at; uint32_t size, sent; } owes[QUEUE];
static uint32_t owe_first, owe_count, owe_most;
static long budget = -1;
static uint8_t byte_of(int file, uint64_t at) { return (uint8_t)((at * 2654435761u >> 13) + (uint64_t)file * 77 + at); }
static int pc_send(void *ctx, const void *b, size_t n) {
    (void)ctx;
    CHECK(n % sizeof(NaRequest) == 0);
    const NaRequest *q = b;
    for (size_t k = 0; k < n / sizeof *q; k++) {
        CHECK(!memcmp(q[k].magic, "NXN1", 4) && q[k].operation == 2 && q[k].size && q[k].size <= NA_BLOCK);
        CHECK(q[k].offset + q[k].size <= file_size[opened]);
        CHECK(owe_count < QUEUE);
        const uint32_t w = (owe_first + owe_count++) % QUEUE;
        owes[w].file = opened, owes[w].at = q[k].offset, owes[w].size = q[k].size, owes[w].sent = 0;
        if (owe_count > owe_most) owe_most = owe_count;
    }
    return 0;
}
static long pc_recv(void *ctx, void *b, size_t n) {
    (void)ctx;
    CHECK(owe_count);
    if (!budget) return -1;
    const uint32_t w = owe_first % QUEUE, whole = 16 + owes[w].size;
    NaReply r = {{'N', 'X', 'N', '1'}, 0, owes[w].size};
    size_t k = 0, most = 1 + rnd(200000);
    for (; k < n && k < most && owes[w].sent < whole && budget; k++, owes[w].sent++) {
        ((uint8_t *)b)[k] = owes[w].sent < 16 ? ((uint8_t *)&r)[owes[w].sent] : byte_of(owes[w].file, owes[w].at + owes[w].sent - 16);
        if (budget > 0) budget--;
    }
    if (owes[w].sent == whole) owe_first++, owe_count--;
    return k ? (long)k : -1;
}
static uint8_t bounce[NA_BLOCK], ring[NA_BLOCK * NA_BLOCKS], out[5000000];
static NetAhead net(int fast) {
    NetAhead n = {0};
    n.send = pc_send, n.recv = pc_recv, n.bounce = bounce, n.ring = fast ? ring : NULL;
    na_reset(&n);
    owe_first = owe_count = 0, opened = 0, budget = -1;
    return n;
}
static void read_right(NetAhead *n, int file, uint64_t at, uint64_t size) {
    if (opened != file) {
        CHECK(!na_drain(n) && !owe_count);
        opened = file;
    }
    memset(out, 0xAA, size + 1);
    CHECK(!na_read(n, file, file_size[file], at, out, size));
    for (uint64_t k = 0; k < size; k++) CHECK(out[k] == byte_of(file, at + k));
    CHECK(out[size] == 0xAA);
}

static void pretend(void) {
    for (int fast = 0; fast < 2; fast++) {
        NetAhead n = net(fast);
        for (int round = 0; round < 2; round++) {
            const uint32_t step = round ? 1500000 : 65536;
            for (uint64_t at = 0; at < file_size[0]; at += step) {
                const uint64_t left = file_size[0] - at;
                read_right(&n, 0, at, left < step ? left : step);
                for (int k = (int)rnd(4); k-- && na_idle(&n, opened) > 0;) {}
            }
        }
        if (fast) CHECK(n.from_ring > file_size[0] / 2);
        else CHECK(!n.from_ring);
        uint64_t next[2] = {0, 4000000};
        for (int k = 0; k < 400; k++) {
            const int file = rnd(12) ? 0 : 1 + (int)rnd(2), who = (int)rnd(2);
            uint64_t size = 1 + rnd(rnd(3) ? 70000 : 900000), at;
            if (size > file_size[file]) size = file_size[file];
            if (file || !rnd(6)) at = rnd((uint32_t)(file_size[file] - size + 1));
            else at = next[who] + size > file_size[0] ? 0 : next[who], next[who] = at + size;
            read_right(&n, file, at, size);
            for (int j = (int)rnd(5); j-- && na_idle(&n, opened) > 0;) {}
        }
        CHECK(!na_drain(&n) && !owe_count);
        CHECK(owe_most <= (fast ? NA_AT_ONCE : 1));
        opened = 0, na_reset(&n);
        for (int k = 0; k < 60; k++) {
            budget = rnd(3000000);
            uint64_t at = 0;
            int broke = 0;
            while (!broke && at + 100000 <= file_size[0]) {
                broke = na_read(&n, 0, file_size[0], at, out, 100000) != 0;
                for (uint64_t j = 0; !broke && j < 100000; j += 97) CHECK(out[j] == byte_of(0, at + j));
                at += 100000;
                while (!broke && rnd(3)) {
                    const int more = na_idle(&n, 0);
                    broke = more < 0;
                    if (more <= 0) break;
                }
            }
            CHECK(broke);
            na_reset(&n), owe_first = owe_count = 0, budget = -1;
            read_right(&n, 0, rnd(5000000), 300000);
        }
        owe_most = 0;
    }
    printf("net_ahead: all right\n");
}

int main(void) {
    pretend();
    return 0;
}
