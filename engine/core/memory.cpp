// Tracked heap, arenas and process-wide memory setup (see memory.h).
#include "engine/core/memory.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "engine/core/cmd.h"
#include "engine/core/cvar.h"
#include "engine/core/log.h"
#include "engine/core/os.h"

namespace grim {

static Cvar mem_assert_budgets("mem_assert_budgets", "0", CVAR_DEVELOPER,
                               "1 = assert when a memory tag exceeds its budget (dev builds)", 0.0f, 1.0f);
static Cvar mem_strict("mem_strict", "0", CVAR_DEVELOPER,
                       "1 = assert on heap allocations during steady-state frames", 0.0f, 1.0f);

namespace {

// ---------------------------------------------------------------------------
// Tag table
// ---------------------------------------------------------------------------

struct TagInfo {
    const char* name;
    usize default_budget;  // bytes, 0 = unbounded
};

// Budgets: PROJECT_PLAN 3.3 (client, minimum spec). Categories the plan does
// not list are carved from its "driver and miscellaneous" and headroom rows.
constexpr TagInfo kTagInfo[kMemTagCount] = {
    {"core", 28 * kMiB},             // engine core 32 MB, minus the console's share
    {"console", 4 * kMiB},
    {"map", 48 * kMiB},
    {"render.textures", 64 * kMiB},
    {"render.lightmaps", 32 * kMiB},
    {"render.buffers", 32 * kMiB},   // not in the plan table: from driver/misc 96 MB
    {"models", 64 * kMiB},
    {"effects", 24 * kMiB},
    {"audio.sfx", 48 * kMiB},        // audio 64 MB split: decoded SFX
    {"audio.stream", 16 * kMiB},     //                    streaming + VoIP
    {"ui", 16 * kMiB},
    {"network", 4 * kMiB},           // network + demo 8 MB split
    {"demo", 4 * kMiB},
    {"game", 16 * kMiB},             // not in the plan table: from headroom
    {"tools", 0},                    // offline tools: unbounded
    {"temp", 0},                     // transient load buffers: unbounded (must drain)
};

struct TagCounters {
    std::atomic<i64> current{0};
    std::atomic<i64> peak{0};
    std::atomic<i64> count{0};
    std::atomic<i64> total_allocs{0};
    std::atomic<u64> budget{0};
    std::atomic<bool> over_budget{false};
    std::atomic<bool> budget_set{false};
};

TagCounters g_tags[kMemTagCount];

std::atomic<u32> g_frame_allocs{0};
std::atomic<bool> g_steady_state{false};

// Block header stored immediately before every user pointer.
struct alignas(16) AllocHeader {
    u64 size;      // requested size
    u32 offset;    // user pointer - raw pointer
    u16 magic;
    u8 tag;
    u8 align_log2;
};
static_assert(sizeof(AllocHeader) == 16, "AllocHeader must stay 16 bytes");
constexpr u16 kAllocMagic = 0x6D47;  // "Gm"
constexpr u16 kFreedMagic = 0xDEAD;

usize budget_of(MemTag tag) {
    TagCounters& t = g_tags[static_cast<usize>(tag)];
    return t.budget_set.load(std::memory_order_relaxed) ? static_cast<usize>(t.budget.load(std::memory_order_relaxed))
                                                        : kTagInfo[static_cast<usize>(tag)].default_budget;
}

void account(MemTag tag, i64 delta, bool is_heap_alloc) {
    TagCounters& t = g_tags[static_cast<usize>(tag)];
    const i64 now = t.current.fetch_add(delta, std::memory_order_relaxed) + delta;
    if (delta > 0) {
        i64 peak = t.peak.load(std::memory_order_relaxed);
        while (now > peak && !t.peak.compare_exchange_weak(peak, now, std::memory_order_relaxed)) {
        }
    }
    if (is_heap_alloc) {
        t.count.fetch_add(1, std::memory_order_relaxed);
        t.total_allocs.fetch_add(1, std::memory_order_relaxed);
    }
    const usize budget = budget_of(tag);
    if (budget == 0) return;
    if (now > static_cast<i64>(budget)) {
        // Warn once per crossing (not on every allocation while over).
        if (!t.over_budget.exchange(true, std::memory_order_relaxed)) {
            log_warn("Memory tag '%s' over budget: %.2f MiB used, budget %.2f MiB", mem_tag_name(tag),
                     static_cast<f64>(now) / static_cast<f64>(kMiB), static_cast<f64>(budget) / static_cast<f64>(kMiB));
            GRIM_ASSERTF(mem_assert_budgets.i() == 0, "memory tag '%s' exceeded its budget", mem_tag_name(tag));
        }
    } else if (t.over_budget.load(std::memory_order_relaxed)) {
        t.over_budget.store(false, std::memory_order_relaxed);
    }
}

void steady_state_check(usize size, MemTag tag) {
    g_frame_allocs.fetch_add(1, std::memory_order_relaxed);
    if (g_steady_state.load(std::memory_order_relaxed)) {
        log_warn("Heap allocation during steady state: %zu bytes, tag '%s'", size, mem_tag_name(tag));
        GRIM_ASSERTF(mem_strict.i() == 0, "heap allocation of %zu bytes (tag '%s') in a steady-state frame", size,
                     mem_tag_name(tag));
    }
}

u8 log2_of(usize v) {
    u8 r = 0;
    while ((usize{1} << r) < v) ++r;
    return r;
}

AllocHeader* header_of(const void* ptr) {
    return reinterpret_cast<AllocHeader*>(const_cast<u8*>(static_cast<const u8*>(ptr)) - sizeof(AllocHeader));
}

// ---------------------------------------------------------------------------
// Heap allocator objects
// ---------------------------------------------------------------------------

class TaggedHeapAllocator final : public Allocator {
public:
    void* alloc(usize size, usize align) override { return mem_alloc(size, align, tag_); }
    void free(void* ptr) override { mem_free(ptr); }
    void set_tag(MemTag tag) { tag_ = tag; }

private:
    MemTag tag_ = MemTag::Core;
};

// ---------------------------------------------------------------------------
// Scratch arenas
// ---------------------------------------------------------------------------

std::atomic<usize> g_scratch_capacity{1 * kMiB};

struct ScratchHolder {
    Arena arena;
    ScratchHolder() = default;
    ScratchHolder(const ScratchHolder&) = delete;
    ScratchHolder& operator=(const ScratchHolder&) = delete;
    ~ScratchHolder() { arena.shutdown(); }
};
thread_local ScratchHolder t_scratch;

// ---------------------------------------------------------------------------
// Process-wide arenas
// ---------------------------------------------------------------------------

struct GlobalArenas {
    Arena permanent;
    Arena level;
    FrameArena frame;
    bool initialized = false;
};

GlobalArenas& global_arenas() {
    static GlobalArenas arenas;
    return arenas;
}

void report_line_to_log(const char* line, void* user) {
    GRIM_UNUSED(user);
    log_info("%s", line);
}

void cmd_mem_report(const CmdArgs& args) {
    GRIM_UNUSED(args);
    mem_write_report(report_line_to_log, nullptr);
}

ConCommand mem_report_cmd("mem_report", cmd_mem_report, "Prints memory usage per tag against its budget");

}  // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

const char* mem_tag_name(MemTag tag) {
    const usize i = static_cast<usize>(tag);
    return i < kMemTagCount ? kTagInfo[i].name : "invalid";
}

usize mem_default_budget(MemTag tag) {
    const usize i = static_cast<usize>(tag);
    return i < kMemTagCount ? kTagInfo[i].default_budget : 0;
}

void* mem_alloc(usize size, usize align, MemTag tag) {
    GRIM_ASSERTF(static_cast<usize>(tag) < kMemTagCount, "invalid MemTag %u", static_cast<unsigned>(tag));
    if (align < kMemMinAlign) align = kMemMinAlign;
    GRIM_ASSERTF(is_power_of_two(align), "alignment %zu is not a power of two", align);
    steady_state_check(size, tag);

    // Layout: [padding][AllocHeader][user bytes...], user pointer aligned.
    const usize overhead = sizeof(AllocHeader) + align - 1;
    if (size > static_cast<usize>(-1) - overhead) {
        log_error("mem_alloc: size %zu overflows (tag '%s')", size, mem_tag_name(tag));
        return nullptr;
    }
    u8* raw = static_cast<u8*>(std::malloc(size + overhead));
    if (!raw) {
        log_error("mem_alloc: out of memory allocating %zu bytes (tag '%s')", size, mem_tag_name(tag));
        return nullptr;
    }
    const usize user_addr = align_up(reinterpret_cast<usize>(raw) + sizeof(AllocHeader), align);
    u8* user = reinterpret_cast<u8*>(user_addr);
    AllocHeader* header = header_of(user);
    header->size = size;
    header->offset = static_cast<u32>(user - raw);
    header->magic = kAllocMagic;
    header->tag = static_cast<u8>(tag);
    header->align_log2 = log2_of(align);
    account(tag, static_cast<i64>(size), true);
    return user;
}

void mem_free(void* ptr) {
    if (!ptr) return;
    AllocHeader* header = header_of(ptr);
    GRIM_ASSERTF(header->magic == kAllocMagic, "mem_free: bad block %p (double free or foreign pointer)", ptr);
    if (header->magic != kAllocMagic) return;
    const MemTag tag = static_cast<MemTag>(header->tag);
    const i64 size = static_cast<i64>(header->size);
    TagCounters& t = g_tags[header->tag];
    t.count.fetch_sub(1, std::memory_order_relaxed);
    account(tag, -size, false);
    header->magic = kFreedMagic;
    std::free(static_cast<u8*>(ptr) - header->offset);
}

void* mem_realloc(void* ptr, usize new_size, usize align, MemTag tag) {
    if (!ptr) return mem_alloc(new_size, align, tag);
    const AllocHeader* header = header_of(ptr);
    GRIM_ASSERTF(header->magic == kAllocMagic, "mem_realloc: bad block %p", ptr);
    if (header->magic != kAllocMagic) return nullptr;
    const usize old_size = static_cast<usize>(header->size);
    const usize old_align = usize{1} << header->align_log2;
    void* fresh = mem_alloc(new_size, old_align > align ? old_align : align, static_cast<MemTag>(header->tag));
    if (!fresh) return nullptr;
    std::memcpy(fresh, ptr, old_size < new_size ? old_size : new_size);
    mem_free(ptr);
    return fresh;
}

usize mem_alloc_size(const void* ptr) { return ptr ? static_cast<usize>(header_of(ptr)->size) : 0; }

void mem_track_external(MemTag tag, i64 delta_bytes) {
    if (static_cast<usize>(tag) >= kMemTagCount || delta_bytes == 0) return;
    account(tag, delta_bytes, false);
}

MemStats mem_stats(MemTag tag) {
    MemStats stats;
    const usize i = static_cast<usize>(tag);
    if (i >= kMemTagCount) return stats;
    stats.current = g_tags[i].current.load(std::memory_order_relaxed);
    stats.peak = g_tags[i].peak.load(std::memory_order_relaxed);
    stats.count = g_tags[i].count.load(std::memory_order_relaxed);
    stats.total_allocs = g_tags[i].total_allocs.load(std::memory_order_relaxed);
    stats.budget = budget_of(tag);
    return stats;
}

usize mem_total_current() {
    i64 total = 0;
    for (usize i = 0; i < kMemTagCount; ++i) total += g_tags[i].current.load(std::memory_order_relaxed);
    return total > 0 ? static_cast<usize>(total) : 0;
}

void mem_set_budget(MemTag tag, usize bytes) {
    const usize i = static_cast<usize>(tag);
    if (i >= kMemTagCount) return;
    g_tags[i].budget.store(bytes, std::memory_order_relaxed);
    g_tags[i].budget_set.store(true, std::memory_order_relaxed);
}

void mem_write_report(void (*write_line)(const char* line, void* user), void* user) {
    char line[160];
    auto mib = [](i64 bytes) { return static_cast<f64>(bytes) / static_cast<f64>(kMiB); };
    write_line("tag                    current MiB    peak MiB  budget MiB   use%   allocs", user);
    write_line("---------------------- ----------- ----------- ----------- ------ --------", user);
    i64 total_current = 0;
    i64 total_budget = 0;
    for (usize i = 0; i < kMemTagCount; ++i) {
        const MemStats s = mem_stats(static_cast<MemTag>(i));
        total_current += s.current;
        total_budget += static_cast<i64>(s.budget);
        if (s.budget > 0) {
            const f64 pct = 100.0 * static_cast<f64>(s.current) / static_cast<f64>(s.budget);
            std::snprintf(line, sizeof(line), "%-22s %11.2f %11.2f %11.2f %5.1f%% %8lld%s", kTagInfo[i].name, mib(s.current),
                          mib(s.peak), mib(static_cast<i64>(s.budget)), pct, static_cast<long long>(s.count),
                          s.current > static_cast<i64>(s.budget) ? "  OVER BUDGET" : "");
        } else {
            std::snprintf(line, sizeof(line), "%-22s %11.2f %11.2f %11s %6s %8lld", kTagInfo[i].name, mib(s.current),
                          mib(s.peak), "-", "-", static_cast<long long>(s.count));
        }
        write_line(line, user);
    }
    write_line("---------------------- ----------- ----------- ----------- ------ --------", user);
    std::snprintf(line, sizeof(line), "%-22s %11.2f %11s %11.2f", "total tracked", mib(total_current), "", mib(total_budget));
    write_line(line, user);
    const usize resident = process_resident_bytes();
    if (resident > 0) {
        std::snprintf(line, sizeof(line), "%-22s %11.2f", "process resident", mib(static_cast<i64>(resident)));
        write_line(line, user);
    }
}

void mem_begin_frame() {
    g_frame_allocs.store(0, std::memory_order_relaxed);
    GlobalArenas& arenas = global_arenas();
    if (arenas.frame.initialized()) arenas.frame.begin_frame();
}

u32 mem_frame_alloc_count() { return g_frame_allocs.load(std::memory_order_relaxed); }

void mem_set_steady_state(bool enabled) { g_steady_state.store(enabled, std::memory_order_relaxed); }

bool mem_steady_state() { return g_steady_state.load(std::memory_order_relaxed); }

void mem_out_of_memory(usize size, MemTag tag) {
    log_fatal("Out of memory: failed to allocate %zu bytes (tag '%s')", size, mem_tag_name(tag));
}

Allocator& heap_allocator(MemTag tag) {
    struct Table {
        TaggedHeapAllocator allocators[kMemTagCount];
        Table() {
            for (usize i = 0; i < kMemTagCount; ++i) allocators[i].set_tag(static_cast<MemTag>(i));
        }
    };
    // Intentionally never destroyed: containers with static storage duration
    // free through these allocators during static destruction, possibly after
    // a normal function-local static would already be gone.
    alignas(Table) static unsigned char storage[sizeof(Table)];
    static Table* table = new (storage) Table();
    const usize i = static_cast<usize>(tag);
    return table->allocators[i < kMemTagCount ? i : 0];
}

// ---------------------------------------------------------------------------
// Arena
// ---------------------------------------------------------------------------

bool Arena::init(usize capacity, MemTag tag, const char* name) {
    shutdown();
    base_ = static_cast<u8*>(mem_alloc(capacity, 64, tag));
    if (!base_) return false;
    capacity_ = capacity;
    used_ = high_water_ = 0;
    name_ = name ? name : "arena";
    owns_memory_ = true;
    reported_exhausted_ = false;
    return true;
}

void Arena::init_from_buffer(void* buffer, usize capacity, const char* name) {
    shutdown();
    base_ = static_cast<u8*>(buffer);
    capacity_ = buffer ? capacity : 0;
    used_ = high_water_ = 0;
    name_ = name ? name : "arena";
    owns_memory_ = false;
    reported_exhausted_ = false;
}

void Arena::shutdown() {
    if (base_ && owns_memory_) mem_free(base_);
    base_ = nullptr;
    capacity_ = used_ = high_water_ = 0;
    owns_memory_ = false;
}

void* Arena::alloc(usize size, usize align) {
    GRIM_ASSERTF(is_power_of_two(align), "alignment %zu is not a power of two", align);
    if (!base_) {
        if (!reported_exhausted_) {
            log_error("Arena '%s': allocation of %zu bytes from an uninitialised arena", name_, size);
            reported_exhausted_ = true;
        }
        return nullptr;
    }
    const usize base_addr = reinterpret_cast<usize>(base_);
    const usize start = align_up(base_addr + used_, align) - base_addr;
    if (start > capacity_ || size > capacity_ - start) {
        if (!reported_exhausted_) {
            log_error("Arena '%s' exhausted: requested %zu bytes, %zu of %zu used", name_, size, used_, capacity_);
            reported_exhausted_ = true;
        }
        return nullptr;
    }
    used_ = start + size;
    if (used_ > high_water_) high_water_ = used_;
    return base_ + start;
}

void Arena::reset_to(ArenaMark mark) {
    GRIM_ASSERTF(mark.offset <= used_, "Arena '%s': reset_to a mark (%zu) beyond the used size (%zu)", name_, mark.offset,
                 used_);
    if (mark.offset > used_) return;
#if !defined(NDEBUG)
    // Debug builds poison released memory to expose use-after-reset.
    if (base_) std::memset(base_ + mark.offset, 0xCD, used_ - mark.offset);
#endif
    used_ = mark.offset;
    reported_exhausted_ = false;
}

// ---------------------------------------------------------------------------
// FrameArena
// ---------------------------------------------------------------------------

bool FrameArena::init(usize capacity_per_frame, MemTag tag) {
    if (!arenas_[0].init(capacity_per_frame, tag, "frame0")) return false;
    if (!arenas_[1].init(capacity_per_frame, tag, "frame1")) {
        arenas_[0].shutdown();
        return false;
    }
    index_ = 0;
    return true;
}

void FrameArena::shutdown() {
    arenas_[0].shutdown();
    arenas_[1].shutdown();
}

void FrameArena::begin_frame() {
    index_ ^= 1u;
    arenas_[index_].reset();
}

// ---------------------------------------------------------------------------
// BlockArena
// ---------------------------------------------------------------------------

void* BlockArena::alloc(usize size, usize align) {
    GRIM_ASSERTF(is_power_of_two(align), "alignment %zu is not a power of two", align);
    const usize header = align_up(sizeof(Block), kMemMinAlign);
    // header + size + align must not wrap: such a request can never be met
    // (without this check the block size wrapped to a tiny allocation).
    if (size > static_cast<usize>(-1) - header - align) mem_out_of_memory(size, tag_);
    if (head_) {
        u8* data = reinterpret_cast<u8*>(head_) + header;
        const usize data_addr = reinterpret_cast<usize>(data);
        const usize start = align_up(data_addr + head_->used, align) - data_addr;
        if (start <= head_->size && size <= head_->size - start) {
            head_->used = start + size;
            return data + start;
        }
    }
    // New block: regular size, or dedicated for large requests.
    usize block_size = block_size_;
    if (size + align > block_size) block_size = size + align;
    void* memory = mem_alloc(header + block_size, kMemMinAlign, tag_);
    if (!memory) mem_out_of_memory(header + block_size, tag_);
    Block* block = static_cast<Block*>(memory);
    block->next = head_;
    block->size = block_size;
    block->used = 0;
    reserved_ += header + block_size;
    // Keep a partially used regular block at the head when the new block is a
    // dedicated (oversized) one, so small allocations continue to fill it.
    if (head_ && block_size > block_size_) {
        block->next = head_->next;
        head_->next = block;
        u8* data = reinterpret_cast<u8*>(block) + header;
        const usize data_addr = reinterpret_cast<usize>(data);
        const usize start = align_up(data_addr, align) - data_addr;
        block->used = start + size;
        return data + start;
    }
    head_ = block;
    u8* data = reinterpret_cast<u8*>(block) + header;
    const usize data_addr = reinterpret_cast<usize>(data);
    const usize start = align_up(data_addr, align) - data_addr;
    block->used = start + size;
    return data + start;
}

void BlockArena::reset() {
    Block* block = head_;
    while (block) {
        Block* next = block->next;
        mem_free(block);
        block = next;
    }
    head_ = nullptr;
    reserved_ = 0;
}

// ---------------------------------------------------------------------------
// Scratch
// ---------------------------------------------------------------------------

void scratch_set_capacity(usize bytes) { g_scratch_capacity.store(bytes, std::memory_order_relaxed); }

Arena& scratch_arena() {
    Arena& arena = t_scratch.arena;
    if (!arena.initialized()) {
        if (!arena.init(g_scratch_capacity.load(std::memory_order_relaxed), MemTag::Temp, "scratch")) {
            mem_out_of_memory(g_scratch_capacity.load(std::memory_order_relaxed), MemTag::Temp);
        }
    }
    return arena;
}

// ---------------------------------------------------------------------------
// Process-wide setup
// ---------------------------------------------------------------------------

bool memory_init(const MemoryConfig& config) {
    GlobalArenas& arenas = global_arenas();
    if (arenas.initialized) memory_shutdown();
    for (usize i = 0; i < kMemTagCount; ++i) {
        if (config.budgets[i] != 0) mem_set_budget(static_cast<MemTag>(i), config.budgets[i]);
    }
    scratch_set_capacity(config.scratch_arena_bytes);
    bool ok = arenas.permanent.init(config.permanent_arena_bytes, MemTag::Core, "permanent");
    ok = ok && arenas.level.init(config.level_arena_bytes, MemTag::Map, "level");
    ok = ok && arenas.frame.init(config.frame_arena_bytes, MemTag::Core);
    if (!ok) {
        log_error("memory_init: failed to reserve the process arenas");
        arenas.permanent.shutdown();
        arenas.level.shutdown();
        arenas.frame.shutdown();
        return false;
    }
    arenas.initialized = true;
    return true;
}

void memory_shutdown() {
    GlobalArenas& arenas = global_arenas();
    arenas.permanent.shutdown();
    arenas.level.shutdown();
    arenas.frame.shutdown();
    arenas.initialized = false;
}

Arena& permanent_arena() { return global_arenas().permanent; }
Arena& level_arena() { return global_arenas().level; }
FrameArena& frame_arena() { return global_arenas().frame; }

}  // namespace grim
