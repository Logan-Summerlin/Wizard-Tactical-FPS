// Entity system properties (QA principles section 6, "Entity system"):
// EntityTable and ComponentPool against simple std:: reference models under
// long seeded random sequences of alloc / alloc_reserved / free / lookup /
// clear: generations, the 21-bit generation wrap, stale handle rejection,
// FIFO reuse of dynamic indices, player slot reservation, counters and
// fresh cores; dense pools with swap-remove keep every component attached to
// its entity.
#include <doctest.h>

#include <deque>
#include <map>
#include <memory>
#include <vector>

#include "engine/core/rng.h"
#include "game/shared/entity.h"

using namespace game;

namespace {

constexpr u32 kGenMask = EntityHandle::kGenerationMask;

u32 next_gen(u32 g) {
    const u32 n = (g + 1u) & kGenMask;
    return n == 0 ? 1u : n;
}

// Reference model of EntityTable: a slot array and a std::deque free list.
struct TableModel {
    struct Slot {
        bool live = false;
        u32 generation = 1;
        EntityType type = EntityType::None;
    };
    std::vector<Slot> slots;
    std::deque<u32> free_list;
    u32 high_water = 0;
    u32 live = 0;

    TableModel() { clear(); }
    void clear() {
        slots.assign(kMaxEntities, Slot{});
        free_list.clear();
        for (u32 i = EntityTable::kFirstDynamicIndex; i < kMaxEntities; ++i) free_list.push_back(i);
        high_water = 0;
        live = 0;
    }
    static bool valid_type(EntityType t) { return t != EntityType::None && t < EntityType::Count; }
    EntityHandle alloc(EntityType t) {
        if (!valid_type(t) || free_list.empty()) return kNullEntity;
        const u32 i = free_list.front();
        free_list.pop_front();
        return take(i, t);
    }
    EntityHandle alloc_reserved(u32 i, EntityType t) {
        if (i >= EntityTable::kFirstDynamicIndex || !valid_type(t) || slots[i].live) return kNullEntity;
        return take(i, t);
    }
    EntityHandle take(u32 i, EntityType t) {
        slots[i].live = true;
        slots[i].type = t;
        ++live;
        if (i + 1 > high_water) high_water = i + 1;
        return EntityHandle::make(i, slots[i].generation);
    }
    bool resolves(EntityHandle h) const {
        return h.valid() && slots[h.index()].live && slots[h.index()].generation == h.generation();
    }
    bool free(EntityHandle h) {
        if (!resolves(h)) return false;
        Slot& s = slots[h.index()];
        s.live = false;
        s.type = EntityType::None;
        s.generation = next_gen(s.generation);
        --live;
        if (h.index() >= EntityTable::kFirstDynamicIndex) free_list.push_back(h.index());
        return true;
    }
};

EntityType random_type(grim::Rng& rng) {
    // Includes the invalid None and Count values (must be refused).
    return static_cast<EntityType>(rng.range_i32(0, static_cast<i32>(EntityType::Count)));
}

// Every observable of the table equals the model.
void check_table(const EntityTable& t, const TableModel& m) {
    REQUIRE(t.live_count() == m.live);
    REQUIRE(t.free_count() == m.free_list.size());
    REQUIRE(t.high_water() == m.high_water);
    for (u32 i = 0; i < kMaxEntities; ++i) {
        const TableModel::Slot& s = m.slots[i];
        REQUIRE(t.live(i) == s.live);
        if (s.live) {
            REQUIRE(t.handle_of(i) == EntityHandle::make(i, s.generation));
            REQUIRE(t.at(i).type == s.type);
            REQUIRE(t.at(i).generation == s.generation);
        } else {
            REQUIRE_FALSE(t.handle_of(i).valid());
        }
    }
}

}  // namespace

TEST_CASE("entity property: EntityTable matches a reference model under random operations") {
    for (u64 seed : {1ull, 2ull, 3ull, 0xC0FFEEull}) {
        CAPTURE(seed);
        grim::Rng rng(seed, 11);
        auto table = std::make_unique<EntityTable>();
        TableModel model;
        std::vector<EntityHandle> issued;  // every handle ever returned (most become stale)
        u32 mismatches = 0;
        for (u32 op = 0; op < 60000; ++op) {
            const u32 kind = rng.next_below(100);
            if (kind < 40) {
                const EntityType type = random_type(rng);
                const EntityHandle h = table->alloc(type);
                const EntityHandle e = model.alloc(type);
                mismatches += h == e ? 0u : 1u;
                if (h.valid()) {
                    REQUIRE(h.index() >= EntityTable::kFirstDynamicIndex);  // never a reserved slot
                    // A fresh core: defaults with the type set, whatever the slot held before.
                    const EntityCore* c = table->core(h);
                    REQUIRE(c);
                    CHECK(c->type == type);
                    CHECK(c->flags == 0);
                    CHECK(c->origin.x == 0.0f);
                    CHECK(c->next_think == 0);
                    CHECK(c->brush_model == -1);
                    CHECK_FALSE(c->owner.valid());
                    issued.push_back(h);
                    // Dirty the core so a later reuse must reset it.
                    EntityCore* w = table->core(h);
                    w->flags = 0xFFFF;
                    w->origin = grim::Vec3(1.0f, 2.0f, 3.0f);
                    w->next_think = 77;
                    w->brush_model = 5;
                    w->owner = h;
                }
            } else if (kind < 48) {
                const u32 index = rng.next_below(EntityTable::kFirstDynamicIndex + 8);  // some are not reserved
                const EntityType type = random_type(rng);
                const EntityHandle h = table->alloc_reserved(index, type);
                const EntityHandle e = model.alloc_reserved(index, type);
                mismatches += h == e ? 0u : 1u;
                if (h.valid()) issued.push_back(h);
            } else if (kind < 85 && !issued.empty()) {
                // Free a handle seen before (often stale: double frees must be ignored).
                const EntityHandle h = issued[rng.next_below(static_cast<u32>(issued.size()))];
                mismatches += table->free(h) == model.free(h) ? 0u : 1u;
            } else if (kind < 97) {
                // Lookups: issued handles and random garbage resolve exactly when the model says so.
                for (int k = 0; k < 4; ++k) {
                    EntityHandle h;
                    if (!issued.empty() && rng.next_bool()) {
                        h = issued[rng.next_below(static_cast<u32>(issued.size()))];
                    } else {
                        h = EntityHandle::from_packed(rng.next_u32());
                    }
                    const bool live = table->core(h) != nullptr;
                    mismatches += live == model.resolves(h) ? 0u : 1u;
                    mismatches += table->valid(h) == live ? 0u : 1u;
                    const EntityTable& ct = *table;
                    mismatches += (ct.core(h) != nullptr) == live ? 0u : 1u;
                }
            } else if (kind < 98) {
                table->clear();
                model.clear();
                issued.clear();
            } else {
                check_table(*table, model);
            }
            if (issued.size() > 20000) issued.erase(issued.begin(), issued.begin() + 10000);
        }
        CHECK(mismatches == 0);
        check_table(*table, model);
    }
}

TEST_CASE("entity property: FIFO reuse, stale handles and the generation wrap period of one slot") {
    // Only three dynamic indices stay free: they are reused in strict FIFO
    // order, each reuse bumps the generation by one, the previous handles of
    // the slot never resolve, and a handle only resolves again after its slot
    // has been reused exactly 2^21 - 1 times (the documented wrap: generations
    // run 1 .. 2^21-1, never 0).
    auto table = std::make_unique<EntityTable>();
    std::vector<EntityHandle> all;
    for (u32 i = EntityTable::kFirstDynamicIndex; i < kMaxEntities; ++i) all.push_back(table->alloc(EntityType::Info));
    REQUIRE(table->free_count() == 0);
    const u32 order[3] = {1500, 40, 900};
    for (u32 idx : order) REQUIRE(table->free(all[idx - EntityTable::kFirstDynamicIndex]));
    std::deque<u32> fifo(order, order + 3);
    struct SlotTrack {
        EntityHandle first;  // the handle freed above
        EntityHandle prev;   // the latest handle
        EntityHandle prev2;  // the one before
        u32 reuses = 0;
        u32 aliased_at = 0;  // reuse count at which `first` resolved again (0 = never)
    };
    std::map<u32, SlotTrack> track;
    for (u32 idx : order) {
        const EntityHandle h = all[idx - EntityTable::kFirstDynamicIndex];
        track[idx] = SlotTrack{h, h, kNullEntity, 0, 0};
    }
    grim::Rng rng(5, 5);
    constexpr u32 kPeriod = kGenMask;  // 2^21 - 1 distinct generations
    u32 failures = 0;
    std::vector<EntityHandle> live;
    auto min_reuses = [&] {
        u32 m = 0xFFFFFFFFu;
        for (const auto& kv : track) m = kv.second.reuses < m ? kv.second.reuses : m;
        return m;
    };
    u64 guard = 0;
    while (min_reuses() <= kPeriod && ++guard < 20000000ull) {
        const EntityHandle h = table->alloc(EntityType::Projectile);
        const u32 want = fifo.front();
        fifo.pop_front();
        failures += (h.valid() && h.index() == want) ? 0u : 1u;  // strict FIFO
        SlotTrack& t = track[want];
        ++t.reuses;
        failures += h.generation() == next_gen(t.prev.generation()) ? 0u : 1u;
        failures += table->core(t.prev) == nullptr ? 0u : 1u;
        if (t.prev2.valid()) failures += table->core(t.prev2) == nullptr ? 0u : 1u;
        const bool first_resolves = table->core(t.first) != nullptr;
        if (t.reuses % kPeriod == 0) {
            failures += first_resolves ? 0u : 1u;  // the wrap: same generation again
            if (!t.aliased_at) t.aliased_at = t.reuses;
        } else {
            failures += first_resolves ? 1u : 0u;
        }
        t.prev2 = t.prev;
        t.prev = h;
        live.push_back(h);
        const u32 pick = rng.next_below(static_cast<u32>(live.size()));
        const EntityHandle victim = live[pick];
        live.erase(live.begin() + pick);
        failures += table->free(victim) ? 0u : 1u;
        failures += table->free(victim) ? 1u : 0u;  // double free refused
        fifo.push_back(victim.index());
    }
    CHECK(failures == 0);
    for (const auto& kv : track) {
        CAPTURE(kv.first);
        CHECK(kv.second.aliased_at == kPeriod);
    }
}

TEST_CASE("entity property: reserved player slots are never handed out by alloc()") {
    auto table = std::make_unique<EntityTable>();
    grim::Rng rng(9, 1);
    // Reserve some player slots, then churn dynamic entities to exhaustion repeatedly.
    u32 reserved = 0;
    for (u32 s = 0; s < kMaxPlayers; s += 3) {
        REQUIRE(table->alloc_reserved(EntityTable::kFirstPlayerIndex + s, EntityType::Player).valid());
        ++reserved;
    }
    u32 bad = 0;
    for (int round = 0; round < 5; ++round) {
        std::vector<EntityHandle> got;
        const u32 free_before = table->free_count();
        for (;;) {
            const EntityHandle h = table->alloc(EntityType::Info);
            if (!h) break;
            bad += h.index() < EntityTable::kFirstDynamicIndex ? 1u : 0u;
            got.push_back(h);
        }
        CHECK(got.size() == free_before);  // exactly the free dynamic indices
        CHECK(table->free_count() == 0);
        CHECK(table->live_count() == kMaxEntities - EntityTable::kFirstDynamicIndex + reserved);
        // Re-collect every live dynamic handle for the random frees below.
        got.clear();
        for (u32 i = EntityTable::kFirstDynamicIndex; i < kMaxEntities; ++i) got.push_back(table->handle_of(i));
        // Free a random half.
        for (const EntityHandle h : got) {
            if (rng.next_bool()) CHECK(table->free(h));
        }
        // Reserved slots: freeing one does not feed the dynamic free list.
        const u32 before = table->free_count();
        const EntityHandle p = table->handle_of(EntityTable::kFirstPlayerIndex);
        REQUIRE(p.valid());
        CHECK(table->free(p));
        CHECK(table->free_count() == before);
        const EntityHandle again = table->alloc_reserved(EntityTable::kFirstPlayerIndex, EntityType::Player);
        CHECK(again.valid());
        CHECK(again.generation() == next_gen(p.generation()));
        CHECK(table->core(p) == nullptr);
    }
    CHECK(bad == 0);
}

namespace {

struct Comp {
    u32 entity = 0xFFFFFFFFu;  // value-initialised marker
    u32 payload = 0;
};

template <u32 N>
void pool_model_run(u64 seed, u32 ops) {
    CAPTURE(seed);
    CAPTURE(N);
    grim::Rng rng(seed, 3);
    auto pool = std::make_unique<ComponentPool<Comp, N>>();
    std::map<u32, u32> model;  // entity -> payload
    u32 mismatches = 0;
    for (u32 op = 0; op < ops; ++op) {
        const u32 kind = rng.next_below(100);
        // Entities in a small range so adds, duplicates and removes collide often;
        // a few are out of range.
        const u32 range = rng.next_below(10) == 0 ? kMaxEntities + 64 : 3 * N;
        const u32 e = rng.next_below(range);
        if (kind < 45) {
            Comp* c = pool->add(e);
            const bool can = e < kMaxEntities && (model.contains(e) || model.size() < N);
            mismatches += (c != nullptr) == can ? 0u : 1u;
            if (c) {
                if (model.contains(e)) {
                    mismatches += (c->entity == e && c->payload == model[e]) ? 0u : 1u;  // existing returned
                } else {
                    mismatches += c->entity == 0xFFFFFFFFu ? 0u : 1u;  // value-initialised
                    c->entity = e;
                    c->payload = rng.next_u32();
                    model[e] = c->payload;
                }
            }
        } else if (kind < 80) {
            pool->remove(e);
            model.erase(e);
        } else if (kind < 99) {
            const Comp* c = pool->get(e);
            const bool has = model.contains(e) != 0;
            mismatches += pool->has(e) == has ? 0u : 1u;
            mismatches += (c != nullptr) == has ? 0u : 1u;
            if (c && has) mismatches += (c->entity == e && c->payload == model[e]) ? 0u : 1u;
        } else {
            pool->clear();
            model.clear();
        }
        // Dense view == model keys, each component still attached to its entity.
        if (op % 64 == 0 || kind >= 99) {
            mismatches += pool->size() == model.size() ? 0u : 1u;
            mismatches += pool->full() == (model.size() >= N) ? 0u : 1u;
            std::map<u32, u32> dense;
            for (u32 i = 0; i < pool->size(); ++i) {
                const u32 ent = pool->dense_entity(i);
                dense[ent] = pool->dense(i).payload;
                mismatches += pool->dense(i).entity == ent ? 0u : 1u;
            }
            mismatches += dense == model ? 0u : 1u;
        }
    }
    CHECK(mismatches == 0);
}

}  // namespace

TEST_CASE("entity property: ComponentPool matches std::map under random add/remove/get/clear") {
    for (u64 seed : {1ull, 77ull, 4242ull}) {
        pool_model_run<1>(seed, 20000);
        pool_model_run<7>(seed, 40000);
        pool_model_run<128>(seed, 60000);
    }
}

TEST_CASE("entity property: ComponentPool dense order depends only on the operation sequence") {
    auto a = std::make_unique<ComponentPool<Comp, 64>>();
    auto b = std::make_unique<ComponentPool<Comp, 64>>();
    grim::Rng ra(31, 1);
    grim::Rng rb(31, 1);
    for (int i = 0; i < 5000; ++i) {
        const u32 ka = ra.next_below(3);
        const u32 ea = ra.next_below(200);
        const u32 kb = rb.next_below(3);
        const u32 eb = rb.next_below(200);
        if (ka == 0) a->remove(ea);
        else a->add(ea);
        if (kb == 0) b->remove(eb);
        else b->add(eb);
    }
    REQUIRE(a->size() == b->size());
    for (u32 i = 0; i < a->size(); ++i) CHECK(a->dense_entity(i) == b->dense_entity(i));
}
