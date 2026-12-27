// Cache a late symbol only for the lifetime of the current nn::ro module set.
// The short lock protects the address/generation pair; it is never held
// across the SDK's lookup, which may itself acquire a module lock.
#pragma once
#include <stdint.h>
#include "spinlock.h"

typedef struct {
    uintptr_t target;
    uint64_t generation;
    uint32_t lock;
} Nx2LateCache;

static inline uintptr_t nx2_late_cached(Nx2LateCache *cache, const uint64_t *generation, uint64_t *seen) {
    nx2_spin_lock(&cache->lock);
    *seen = __atomic_load_n(generation, __ATOMIC_ACQUIRE);
    uintptr_t target = cache->generation == *seen ? cache->target : 0;
    nx2_spin_unlock(&cache->lock);
    return __atomic_load_n(generation, __ATOMIC_ACQUIRE) == *seen ? target : 0;
}

static inline int nx2_late_publish(Nx2LateCache *cache, const uint64_t *generation, uint64_t seen, uintptr_t target, uintptr_t *previous) {
    nx2_spin_lock(&cache->lock);
    int valid = target && __atomic_load_n(generation, __ATOMIC_ACQUIRE) == seen;
    if (valid) {
        *previous = cache->target;
        cache->target = target;
        cache->generation = seen;
    }
    nx2_spin_unlock(&cache->lock);
    return valid && __atomic_load_n(generation, __ATOMIC_ACQUIRE) == seen;
}
