#ifndef GGPU_OFFSET_H
#define GGPU_OFFSET_H

// Offset allocator, which gives [offset, offset + size) from 0..capacity.
// Thing uses a free list by offset and then merges w/ neighbors if necessary
// (to reduce fragmentation :3)

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define GPU_OFFSET_NONE 0xFFFFFFFFu

typedef struct GpuOffsetRange {
    uint32_t offset;
    uint32_t size;
} GpuOffsetRange;

typedef struct GpuOffsetAllocator {
    GpuOffsetRange* free; // sorted
    uint32_t freeCount;
    uint32_t maxRanges;
    uint32_t capacity;
    uint32_t used;
} GpuOffsetAllocator;

static inline void gpuOffsetInit(GpuOffsetAllocator* a, uint32_t capacity, GpuOffsetRange* storage, uint32_t maxRanges) {
    a->free = storage;
    a->maxRanges = maxRanges;
    a->capacity = capacity;
    a->used = 0;
    a->freeCount = capacity > 0 && maxRanges > 0 ? 1 : 0;
    if (a->freeCount) {
        a->free[0] = (GpuOffsetRange) { 0, capacity };
    }
}

// Returns the offset, or GPU_OFFSET_NONE if free range insufifcent
static inline uint32_t gpuOffsetAlloc(GpuOffsetAllocator* a, uint32_t size) {
    uint32_t best = GPU_OFFSET_NONE;
    for (uint32_t i = 0; i < a->freeCount && size > 0; i++) {
        if (a->free[i].size < size) {
            continue;
        }

        if (best == GPU_OFFSET_NONE || a->free[i].size < a->free[best].size) {
            best = i;
        }

        if (a->free[i].size == size) {
            break;
        }
    }

    if (best == GPU_OFFSET_NONE) {
        return GPU_OFFSET_NONE;
    }

    GpuOffsetRange* range = &a->free[best];
    uint32_t offset = range->offset;
    range->offset += size;
    range->size -= size;
    if (range->size == 0) {
        memmove(range, range + 1, (a->freeCount - best - 1) * sizeof(GpuOffsetRange));
        a->freeCount--;
    }

    a->used += size;
    return offset;
}

// Gets a range back, false if a double free error occurs or the free list full
static inline bool gpuOffsetFree(GpuOffsetAllocator* a, uint32_t offset, uint32_t size) {
    if (size == 0 || offset > a->capacity || size > a->capacity - offset) {
        return false;
    }

    // first free range past it
    uint32_t lo = 0, hi = a->freeCount;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (a->free[mid].offset < offset) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }

    GpuOffsetRange* prev = lo > 0 ? &a->free[lo - 1] : NULL;
    GpuOffsetRange* next = lo < a->freeCount ? &a->free[lo] : NULL;
    if (prev && prev->offset + prev->size > offset) {
        return false;
    }

    if (next && offset + size > next->offset) {
        return false;
    }

    bool joinPrev = prev && prev->offset + prev->size == offset;
    bool joinNext = next && offset + size == next->offset;

    if (joinPrev && joinNext) {
        // cool we can combine both
        prev->size += size + next->size;
        memmove(next, next + 1, (a->freeCount - lo - 1) * sizeof(GpuOffsetRange));
        a->freeCount--;
    } else if (joinPrev) {
        // cool join prev
        prev->size += size;
    } else if (joinNext) {
        // cool join next
        next->offset = offset;
        next->size += size;
    } else {
        // get something from free list
        if (a->freeCount == a->maxRanges) {
            return false;
        }

        memmove(&a->free[lo + 1], &a->free[lo], (a->freeCount - lo) * sizeof(GpuOffsetRange));
        a->free[lo] = (GpuOffsetRange) { offset, size };
        a->freeCount++;
    }

    a->used -= size;
    return true;
}

// One past the last used unit (0 when nothing is allocated)
static inline uint32_t gpuOffsetEnd(const GpuOffsetAllocator* a) {
    if (a->freeCount == 0) {
        return a->capacity;
    }

    const GpuOffsetRange* last = &a->free[a->freeCount - 1];
    return last->offset + last->size == a->capacity ? last->offset : a->capacity;
}

#endif // GGPU_OFFSET_H
