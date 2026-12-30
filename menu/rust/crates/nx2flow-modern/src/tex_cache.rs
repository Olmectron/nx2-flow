//! Fixed-capacity LRU GPU texture slot cache keyed by `u64`.
//!
//! Slot `0` is permanently reserved for the dynamic RGBA fallback blit surface
//! (FFmpeg video player, QuickJS style previews, etc.). Slots `1..=MAX_CACHED_TEXTURES`
//! hold persistent cover art, game icons, and folder images.

pub const FALLBACK_SLOT: usize = 0;
pub const MAX_CACHED_TEXTURES: usize = 96;
pub const TOTAL_TEXTURE_SLOTS: usize = MAX_CACHED_TEXTURES + 1;

#[derive(Copy, Clone, Debug, Default)]
struct CacheEntry {
    key: u64,
    last_used: u64,
    occupied: bool,
}

pub struct TextureCache {
    entries: [CacheEntry; MAX_CACHED_TEXTURES],
    tick: u64,
}

impl Default for TextureCache {
    fn default() -> Self {
        Self::new()
    }
}

impl TextureCache {
    pub const fn new() -> Self {
        Self {
            entries: [CacheEntry {
                key: 0,
                last_used: 0,
                occupied: false,
            }; MAX_CACHED_TEXTURES],
            tick: 1,
        }
    }

    fn next_tick(&mut self) -> u64 {
        let t = self.tick;
        self.tick = self.tick.wrapping_add(1).max(1);
        t
    }

    /// Looks up `key` without updating LRU recency.
    pub fn peek(&self, key: u64) -> Option<usize> {
        if key == 0 {
            return None;
        }
        for (i, e) in self.entries.iter().enumerate() {
            if e.occupied && e.key == key {
                return Some(i + 1);
            }
        }
        None
    }

    /// Looks up `key` and marks it most-recently-used.
    pub fn has(&mut self, key: u64) -> Option<usize> {
        if key == 0 {
            return None;
        }
        let idx = self.entries.iter().position(|e| e.occupied && e.key == key)?;
        let now = self.next_tick();
        self.entries[idx].last_used = now;
        Some(idx + 1)
    }

    /// Allocates or reuses a slot for `key`. Returns `(slot, evicted_key)`.
    pub fn allocate_slot(&mut self, key: u64) -> (usize, Option<u64>) {
        debug_assert!(key != 0);
        let now = self.next_tick();

        // Already present: reuse slot.
        if let Some(idx) = self.entries.iter().position(|e| e.occupied && e.key == key) {
            self.entries[idx].last_used = now;
            return (idx + 1, None);
        }

        // First empty slot.
        if let Some(idx) = self.entries.iter().position(|e| !e.occupied) {
            self.entries[idx] = CacheEntry {
                key,
                last_used: now,
                occupied: true,
            };
            return (idx + 1, None);
        }

        // Evict least-recently-used entry.
        let mut lru_idx = 0usize;
        let mut lru_tick = u64::MAX;
        for (i, e) in self.entries.iter().enumerate() {
            if e.last_used < lru_tick {
                lru_tick = e.last_used;
                lru_idx = i;
            }
        }
        let evicted = Some(self.entries[lru_idx].key);
        self.entries[lru_idx] = CacheEntry {
            key,
            last_used: now,
            occupied: true,
        };
        (lru_idx + 1, evicted)
    }

    /// Invalidates `key` and returns the slot that should be cleared, if any.
    pub fn invalidate(&mut self, key: u64) -> Option<usize> {
        if key == 0 {
            return None;
        }
        let idx = self.entries.iter().position(|e| e.occupied && e.key == key)?;
        self.entries[idx] = CacheEntry::default();
        Some(idx + 1)
    }

    pub fn clear(&mut self) {
        self.entries = [CacheEntry::default(); MAX_CACHED_TEXTURES];
        self.tick = 1;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reserves_slot_zero() {
        let mut cache = TextureCache::new();
        let (slot, evicted) = cache.allocate_slot(42);
        assert!(slot >= 1 && slot != FALLBACK_SLOT);
        assert_eq!(evicted, None);
        assert_eq!(cache.has(42), Some(slot));
        assert_eq!(cache.has(0), None);
    }

    #[test]
    fn lru_evicts_oldest_unused() {
        let mut cache = TextureCache::new();
        for k in 1..=(MAX_CACHED_TEXTURES as u64) {
            let (slot, evicted) = cache.allocate_slot(k);
            assert_eq!(slot, k as usize);
            assert_eq!(evicted, None);
        }
        // Touch key 1 so key 2 becomes LRU.
        assert_eq!(cache.has(1), Some(1));
        let (slot, evicted) = cache.allocate_slot(999);
        assert_eq!(slot, 2);
        assert_eq!(evicted, Some(2));
        assert_eq!(cache.has(2), None);
        assert_eq!(cache.has(999), Some(2));
    }

    #[test]
    fn invalidate_and_clear() {
        let mut cache = TextureCache::new();
        let (s, _) = cache.allocate_slot(7);
        assert_eq!(cache.invalidate(7), Some(s));
        assert_eq!(cache.has(7), None);
        let (s2, _) = cache.allocate_slot(8);
        assert_eq!(s2, s);
        cache.clear();
        assert_eq!(cache.has(8), None);
    }
}
