// Umbrella header for the engine containers.
//
//   Span<T>            std::span alias
//   Array<T>           growable, allocator-backed, move-only        (array.h)
//   FixedArray<T, N>   inline storage, never allocates               (fixed_array.h)
//   Pool<T>            fixed-capacity object pool                     (pool.h)
//   Handle, HandleMap<T>  generation-checked stable slots             (handle_map.h)
//   HashMap<K, V>      open addressing, linear probing, tombstones    (hash_map.h)
//   RingBuffer<T, N>   fixed FIFO                                     (ring_buffer.h)
//   BitArray           dynamic bitset                                 (bit_array.h)
//   FixedString<N>     inline NUL-terminated string                   (fixed_string.h)
#pragma once

#include "engine/core/array.h"
#include "engine/core/bit_array.h"
#include "engine/core/fixed_array.h"
#include "engine/core/fixed_string.h"
#include "engine/core/handle_map.h"
#include "engine/core/hash_map.h"
#include "engine/core/pool.h"
#include "engine/core/ring_buffer.h"
