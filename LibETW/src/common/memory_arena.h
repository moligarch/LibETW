/*
 * libetw - High Performance ETW Library for Windows
 *
 * File: src/common/memory_arena.h
 * Purpose: A simple linear allocator (Arena) for zero-overhead temporary allocations.
 * Used extensively in the hot path to avoid HeapAlloc/malloc.
 */

#pragma once

#ifndef LIBETW_MEMORY_ARENA_H
#define LIBETW_MEMORY_ARENA_H

#include <windows.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

    typedef struct _MemoryArena {
        uint8_t* Base;      // Start of the memory block
        size_t   Capacity;  // Total size
        size_t   Offset;    // Current allocation point
    } MemoryArena;

    // Initialize an arena with a pre-allocated buffer
    static inline void ArenaInit(MemoryArena* arena, void* buffer, size_t size) {
        arena->Base = (uint8_t*)buffer;
        arena->Capacity = size;
        arena->Offset = 0;
    }

    // Reset the arena (effectively freeing all allocations at once)
    static inline void ArenaReset(MemoryArena* arena) {
        arena->Offset = 0;
    }

    // Allocate 'size' bytes from the arena
    // Returns NULL if out of memory
    static inline void* ArenaAlloc(MemoryArena* arena, size_t size) {
        // Align to 8 bytes (64-bit safe)
        size_t aligned_size = (size + 7) & ~7;

        if (arena->Offset + aligned_size > arena->Capacity) {
            return NULL; // Out of memory
        }

        void* ptr = arena->Base + arena->Offset;
        arena->Offset += aligned_size;
        return ptr;
    }

    // Helper to get the remaining space
    static inline size_t ArenaRemaining(MemoryArena* arena) {
        return arena->Capacity - arena->Offset;
    }

#ifdef __cplusplus
}
#endif

#endif // LIBETW_MEMORY_ARENA_H