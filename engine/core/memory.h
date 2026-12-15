// Memory: tagged/tracked heap, allocator interface, arenas, frame and scratch
// memory (PROJECT_PLAN 3.3 and 5.6).
//
// Tracked heap
//   mem_alloc/mem_free/mem_realloc wrap the C heap and attribute every byte to
//   a MemTag. Each tag has a budget; crossing it logs a warning (and asserts
//   when the cvar `mem_assert_budgets` is 1). `mem_report` prints the table.
//   GPU resources are estimated and reported with mem_track_external().
//   All counters are atomic: the heap may be used from any thread.
//
// Steady-state guard
//   After a map has loaded the main loop calls mem_set_steady_state(true).
//   From then on every mem_alloc logs a warning naming its tag (and asserts
//   when `mem_strict` is 1). mem_begin_frame() resets the per-frame counter
//   read by mem_frame_alloc_count(), and swaps the global frame arena.
//
// Arenas
//   Arena       linear allocator over one fixed block (tracked heap or caller
//               buffer). mark()/reset_to() for nested lifetimes. Destructors
//               of objects placed in an arena are never run.
//   FrameArena  two arenas; begin_frame() flips them, so memory handed out in
//               frame N stays valid through frame N+1.
//   BlockArena  growable chain of blocks for loaders whose final size is not
//               known up front (GDF documents, tool data).
//   ScratchScope  RAII mark/reset of the calling thread's scratch arena.
//   permanent_arena() / level_arena() / frame_arena(): process-wide arenas
//   created by memory_init().
#pragma once

#include <atomic>
#include <cstring>
#include <new>
#include <utility>

#include "engine/core/types.h"

namespace grim {

// ---------------------------------------------------------------------------
// Tags and budgets
// ---------------------------------------------------------------------------

enum class MemTag : u8 {
    Core,             // engine core heaps, pools, entity storage
    Console,          // console scrollback, history, command buffers
    Map,              // BSP, PVS, collision, light grid, navmesh (level arena)
    RenderTextures,   // world/model textures on the GPU (estimated)
    RenderLightmaps,  // lightmap atlases on the GPU (estimated)
    RenderBuffers,    // vertex/index/uniform buffers on the GPU (estimated)
    Models,           // character, viewmodel and prop meshes and skeletons
    Effects,          // sprite atlases, particle and decal pools
    AudioSfx,         // decoded sound effects
    AudioStream,      // music/ambience streaming buffers, VoIP
    UI,               // UI and fonts
    Network,          // packet, snapshot and channel buffers
    Demo,             // demo recording/playback buffers
    Game,             // game-layer definitions and state (GDF data, rules)
    Tools,            // offline tools (unbounded)
    Temp,             // transient load-time buffers (unbounded; ~0 after load)
    Count
};

inline constexpr usize kMemTagCount = static_cast<usize>(MemTag::Count);

const char* mem_tag_name(MemTag tag);  // e.g. "render.textures"
usize mem_default_budget(MemTag tag);  // bytes; 0 = unbounded

struct MemStats {
    i64 current = 0;       // bytes currently attributed (heap + external)
    i64 peak = 0;          // high-water mark of `current`
    i64 count = 0;         // live heap allocations
    i64 total_allocs = 0;  // heap allocations ever made with this tag
    usize budget = 0;      // bytes; 0 = unbounded
};

// ---------------------------------------------------------------------------
// Tracked heap
// ---------------------------------------------------------------------------

inline constexpr usize kMemMinAlign = 16;

// Allocates `size` bytes aligned to max(align, 16). align must be a power of
// two. Returns nullptr (and logs an error) if the system heap is exhausted.
// A size of 0 returns a valid unique pointer.
void* mem_alloc(usize size, usize align, MemTag tag);
// Frees memory from mem_alloc/mem_realloc. nullptr is ignored.
void mem_free(void* ptr);
// Resizes keeping min(old, new) bytes; nullptr ptr behaves like mem_alloc.
// The tag and alignment of an existing block are preserved.
void* mem_realloc(void* ptr, usize new_size, usize align, MemTag tag);
// Size requested for a block from mem_alloc (0 for nullptr).
usize mem_alloc_size(const void* ptr);
// Adds `delta_bytes` (may be negative) to a tag without heap memory, for
// estimated GPU usage.
void mem_track_external(MemTag tag, i64 delta_bytes);

MemStats mem_stats(MemTag tag);
usize mem_total_current();
void mem_set_budget(MemTag tag, usize bytes);

// Writes a human-readable table (one call per line, no trailing newline).
// Also registered as the `mem_report` console command.
void mem_write_report(void (*write_line)(const char* line, void* user), void* user);

// Resident set size of the process in bytes, best effort (0 if unknown):
// /proc/self/statm on Linux, GetProcessMemoryInfo on Windows (os_*.cpp).
usize process_resident_bytes();

void mem_begin_frame();
u32 mem_frame_alloc_count();
void mem_set_steady_state(bool enabled);
bool mem_steady_state();

[[noreturn]] void mem_out_of_memory(usize size, MemTag tag);

template <typename T, typename... Args>
T* mem_new(MemTag tag, Args&&... args) {
    void* p = mem_alloc(sizeof(T), alignof(T), tag);
    if (!p) mem_out_of_memory(sizeof(T), tag);
    return new (p) T(std::forward<Args>(args)...);
}

template <typename T>
void mem_delete(T* object) {
    if (!object) return;
    object->~T();
    mem_free(object);
}

// ---------------------------------------------------------------------------
// Allocator interface (module seam: containers take an Allocator&)
// ---------------------------------------------------------------------------

struct Allocator {
    virtual void* alloc(usize size, usize align) = 0;
    virtual void free(void* ptr) = 0;
    virtual ~Allocator() = default;
};

// Process-wide allocator that forwards to mem_alloc with `tag`.
Allocator& heap_allocator(MemTag tag);

// ---------------------------------------------------------------------------
// Arena
// ---------------------------------------------------------------------------

struct ArenaMark {
    usize offset = 0;
};

inline usize align_up(usize value, usize align) { return (value + (align - 1)) & ~(align - 1); }
inline bool is_power_of_two(usize v) { return v != 0 && (v & (v - 1)) == 0; }

class Arena {
public:
    Arena() = default;
    ~Arena() { shutdown(); }
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    Arena(Arena&& other) noexcept { move_from(other); }
    Arena& operator=(Arena&& other) noexcept {
        if (this != &other) {
            shutdown();
            move_from(other);
        }
        return *this;
    }

    // Reserves `capacity` bytes from the tracked heap. Returns false on failure.
    bool init(usize capacity, MemTag tag, const char* name = "arena");
    // Uses caller memory (not freed by shutdown).
    void init_from_buffer(void* buffer, usize capacity, const char* name = "arena");
    void shutdown();
    bool initialized() const { return base_ != nullptr; }

    // Returns nullptr (and logs once until the next reset) when exhausted.
    void* alloc(usize size, usize align = alignof(std::max_align_t));
    void* alloc_zeroed(usize size, usize align = alignof(std::max_align_t)) {
        void* p = alloc(size, align);
        if (p) std::memset(p, 0, size);
        return p;
    }

    // Storage for `count` default-initialised T (PODs are left uninitialised).
    template <typename T>
    T* alloc(usize count = 1) {
        if (count > (static_cast<usize>(-1) / sizeof(T))) return nullptr;
        void* p = alloc(sizeof(T) * count, alignof(T));
        if (!p) return nullptr;
        T* items = static_cast<T*>(p);
        for (usize i = 0; i < count; ++i) new (items + i) T;
        return items;
    }

    // Constructs one T. Its destructor is never run by the arena.
    template <typename T, typename... Args>
    T* make(Args&&... args) {
        void* p = alloc(sizeof(T), alignof(T));
        return p ? new (p) T(std::forward<Args>(args)...) : nullptr;
    }

    ArenaMark mark() const { return ArenaMark{used_}; }
    void reset_to(ArenaMark mark);
    void reset() { reset_to(ArenaMark{0}); }

    usize used() const { return used_; }
    usize capacity() const { return capacity_; }
    usize remaining() const { return capacity_ - used_; }
    usize high_water() const { return high_water_; }
    const char* name() const { return name_; }
    bool owns(const void* ptr) const {
        const u8* p = static_cast<const u8*>(ptr);
        return base_ && p >= base_ && p < base_ + capacity_;
    }

private:
    void move_from(Arena& other) {
        base_ = other.base_;
        capacity_ = other.capacity_;
        used_ = other.used_;
        high_water_ = other.high_water_;
        name_ = other.name_;
        owns_memory_ = other.owns_memory_;
        reported_exhausted_ = other.reported_exhausted_;
        other.base_ = nullptr;
        other.capacity_ = other.used_ = other.high_water_ = 0;
        other.owns_memory_ = false;
    }

    u8* base_ = nullptr;
    usize capacity_ = 0;
    usize used_ = 0;
    usize high_water_ = 0;
    const char* name_ = "arena";
    bool owns_memory_ = false;
    bool reported_exhausted_ = false;
};

// Double-buffered per-frame arena.
class FrameArena {
public:
    bool init(usize capacity_per_frame, MemTag tag);
    void shutdown();
    bool initialized() const { return arenas_[0].initialized(); }
    // Flips buffers and resets the new current one.
    void begin_frame();
    void* alloc(usize size, usize align = alignof(std::max_align_t)) { return current().alloc(size, align); }
    template <typename T>
    T* alloc(usize count = 1) {
        return current().alloc<T>(count);
    }
    Arena& current() { return arenas_[index_]; }
    Arena& previous() { return arenas_[index_ ^ 1u]; }

private:
    Arena arenas_[2];
    u32 index_ = 0;
};

// Growable arena: a chain of blocks of `block_size` bytes (larger requests get
// a dedicated block). Pointers stay valid until reset()/shutdown().
class BlockArena {
public:
    BlockArena() = default;
    ~BlockArena() { shutdown(); }
    BlockArena(const BlockArena&) = delete;
    BlockArena& operator=(const BlockArena&) = delete;
    BlockArena(BlockArena&& other) noexcept { move_from(other); }
    BlockArena& operator=(BlockArena&& other) noexcept {
        if (this != &other) {
            shutdown();
            move_from(other);
        }
        return *this;
    }

    void init(usize block_size, MemTag tag) {
        block_size_ = block_size < 256 ? 256 : block_size;
        tag_ = tag;
    }
    void* alloc(usize size, usize align = alignof(std::max_align_t));
    template <typename T, typename... Args>
    T* make(Args&&... args) {
        void* p = alloc(sizeof(T), alignof(T));
        return p ? new (p) T(std::forward<Args>(args)...) : nullptr;
    }
    // Frees every block.
    void reset();
    void shutdown() { reset(); }
    usize bytes_reserved() const { return reserved_; }

private:
    struct Block {
        Block* next;
        usize size;
        usize used;
    };
    void move_from(BlockArena& other) {
        head_ = other.head_;
        block_size_ = other.block_size_;
        reserved_ = other.reserved_;
        tag_ = other.tag_;
        other.head_ = nullptr;
        other.reserved_ = 0;
    }

    Block* head_ = nullptr;
    usize block_size_ = 64 * kKiB;
    usize reserved_ = 0;
    MemTag tag_ = MemTag::Core;
};

// ---------------------------------------------------------------------------
// Scratch memory (one arena per thread, created on first use)
// ---------------------------------------------------------------------------

// Size of scratch arenas created after this call (default 1 MiB).
void scratch_set_capacity(usize bytes);
Arena& scratch_arena();

// Marks the calling thread's scratch arena; everything allocated through it
// after construction is released when the scope ends. Scopes nest.
class ScratchScope {
public:
    ScratchScope() : arena_(scratch_arena()), mark_(arena_.mark()) {}
    ~ScratchScope() { arena_.reset_to(mark_); }
    ScratchScope(const ScratchScope&) = delete;
    ScratchScope& operator=(const ScratchScope&) = delete;

    void* alloc(usize size, usize align = alignof(std::max_align_t)) { return arena_.alloc(size, align); }
    template <typename T>
    T* alloc(usize count = 1) {
        return arena_.alloc<T>(count);
    }
    Arena& arena() { return arena_; }

private:
    Arena& arena_;
    ArenaMark mark_;
};

// ---------------------------------------------------------------------------
// Process-wide memory setup
// ---------------------------------------------------------------------------

struct MemoryConfig {
    usize permanent_arena_bytes = 4 * kMiB;  // tag Core
    usize level_arena_bytes = 32 * kMiB;     // tag Map
    usize frame_arena_bytes = 2 * kMiB;      // per buffer (x2), tag Core
    usize scratch_arena_bytes = 1 * kMiB;    // per thread, tag Temp
    // Budget overrides in bytes; 0 keeps the default for that tag.
    usize budgets[kMemTagCount] = {};
};

// Creates the process-wide arenas. The tracked heap works without it.
bool memory_init(const MemoryConfig& config);
void memory_shutdown();

Arena& permanent_arena();
Arena& level_arena();
FrameArena& frame_arena();

}  // namespace grim
