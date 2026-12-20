// Entity table: slot allocation with generations (docs/design/game.md 2).
#include "game/shared/entity.h"

namespace game {

namespace {

constexpr u16 kNoIndex = 0xFFFFu;

u32 next_generation(u32 generation) {
    const u32 next = (generation + 1u) & EntityHandle::kGenerationMask;
    return next == 0 ? 1u : next;  // 0 is reserved for "invalid"
}

}  // namespace

const char* entity_type_name(EntityType type) {
    switch (type) {
        case EntityType::None: return "none";
        case EntityType::World: return "world";
        case EntityType::Player: return "player";
        case EntityType::Projectile: return "projectile";
        case EntityType::AreaField: return "area_field";
        case EntityType::Minion: return "minion";
        case EntityType::Barrier: return "barrier";
        case EntityType::DroppedItem: return "dropped_item";
        case EntityType::RiftSeed: return "rift_seed";
        case EntityType::Corpse: return "corpse";
        case EntityType::Mover: return "mover";
        case EntityType::Trigger: return "trigger";
        case EntityType::Info: return "info";
        case EntityType::Dummy: return "dummy";
        case EntityType::Brush: return "brush";
        case EntityType::Light: return "light";
        case EntityType::Sound: return "sound";
        case EntityType::Effect: return "effect";
        case EntityType::Prop: return "prop";
        case EntityType::Count: break;
    }
    return "?";
}

const char* team_name(u8 team) {
    switch (team) {
        case kTeamNone: return "none";
        case kTeamCovenant: return "covenant";
        case kTeamWardens: return "wardens";
        default: return "?";
    }
}

const char* player_action_name(u8 action) {
    switch (static_cast<PlayerAction>(action)) {
        case PlayerAction::Give: return "give";
        case PlayerAction::Drop: return "drop";
        case PlayerAction::Buy: return "buy";
        case PlayerAction::Sell: return "sell";
        case PlayerAction::JoinTeam: return "jointeam";
        case PlayerAction::Ready: return "ready";
        case PlayerAction::Unready: return "unready";
        case PlayerAction::Archetype: return "archetype";
        case PlayerAction::None:
        case PlayerAction::Count: break;
    }
    return "?";
}

const char* hit_group_name(u8 group) {
    switch (group) {
        case kHitGeneric: return "generic";
        case kHitHead: return "head";
        case kHitChest: return "chest";
        case kHitStomach: return "stomach";
        case kHitArm: return "arm";
        case kHitLeg: return "leg";
        default: return "?";
    }
}

void EntityTable::clear() {
    for (u32 i = 0; i < kMaxEntities; ++i) {
        entities_[i] = EntityCore{};
        entities_[i].generation = 1;
        next_free_[i] = kNoIndex;
    }
    // FIFO free list over the dynamic indices, in ascending order.
    free_head_ = static_cast<u16>(kFirstDynamicIndex);
    free_tail_ = static_cast<u16>(kMaxEntities - 1);
    for (u32 i = kFirstDynamicIndex; i + 1 < kMaxEntities; ++i) next_free_[i] = static_cast<u16>(i + 1);
    next_free_[kMaxEntities - 1] = kNoIndex;
    free_count_ = kMaxEntities - kFirstDynamicIndex;
    live_count_ = 0;
    high_water_ = 0;
    spawn_counter_ = 0;
}

void EntityTable::reset_core(u32 index, EntityType type) {
    const u32 generation = entities_[index].generation;
    entities_[index] = EntityCore{};
    entities_[index].generation = generation;
    entities_[index].type = type;
    entities_[index].spawn_index = spawn_counter_++;
    ++live_count_;
    if (index + 1 > high_water_) high_water_ = index + 1;
}

EntityHandle EntityTable::alloc(EntityType type) {
    if (type == EntityType::None || type >= EntityType::Count) return kNullEntity;
    if (free_head_ == kNoIndex || free_count_ == 0) return kNullEntity;
    const u32 index = free_head_;
    free_head_ = next_free_[index];
    if (free_head_ == kNoIndex) free_tail_ = kNoIndex;
    next_free_[index] = kNoIndex;
    --free_count_;
    reset_core(index, type);
    return EntityHandle::make(index, entities_[index].generation);
}

EntityHandle EntityTable::alloc_reserved(u32 index, EntityType type) {
    if (index >= kFirstDynamicIndex) return kNullEntity;
    if (type == EntityType::None || type >= EntityType::Count) return kNullEntity;
    if (entities_[index].type != EntityType::None) return kNullEntity;
    reset_core(index, type);
    return EntityHandle::make(index, entities_[index].generation);
}

bool EntityTable::free(EntityHandle handle) {
    EntityCore* e = core(handle);
    if (!e) return false;
    const u32 index = handle.index();
    const u32 generation = next_generation(e->generation);
    *e = EntityCore{};
    e->generation = generation;
    --live_count_;
    if (index >= kFirstDynamicIndex) {
        next_free_[index] = kNoIndex;
        if (free_tail_ == kNoIndex) {
            free_head_ = free_tail_ = static_cast<u16>(index);
        } else {
            next_free_[free_tail_] = static_cast<u16>(index);
            free_tail_ = static_cast<u16>(index);
        }
        ++free_count_;
    }
    return true;
}

EntityCore* EntityTable::core(EntityHandle handle) {
    if (!handle.valid()) return nullptr;
    EntityCore& e = entities_[handle.index()];
    if (e.type == EntityType::None || e.generation != handle.generation()) return nullptr;
    return &e;
}

const EntityCore* EntityTable::core(EntityHandle handle) const {
    if (!handle.valid()) return nullptr;
    const EntityCore& e = entities_[handle.index()];
    if (e.type == EntityType::None || e.generation != handle.generation()) return nullptr;
    return &e;
}

EntityHandle EntityTable::handle_of(u32 index) const {
    if (index >= kMaxEntities || entities_[index].type == EntityType::None) return kNullEntity;
    return EntityHandle::make(index, entities_[index].generation);
}

}  // namespace game
