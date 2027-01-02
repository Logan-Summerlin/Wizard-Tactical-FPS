// What a client is told of the world: the entities, the part of their state and the events that its player may know.
// What a client never receives, no modified client can show, so this is the defence against wall hacks and everything
// else that reads the game's memory. Every fact is either seen, heard, shared by the team or public:
//   seen    entities the player could see within the next moments (the PVS, then CharacterSight for characters)
//   heard   sounds within their audible radius, from about where they come and without a name
//   shared  teammates, and enemies on the team's radar (about where they are)
//   public  the state of the round, kills, movers and Barriers (they are walls to predict)
#pragma once

#include "engine/bsp/cluster_cache.h"
#include "game/server/sv_sight.h"
#include "game/shared/net_snapshot.h"

namespace game {

// Whether clients are told of such an entity at all. Decoration that never changes is not sent: they read it from the
// map.
bool replicated_type(const EntityState& s);

// An event with the cluster of the map its place lies in: the same for every client, so it is looked up once.
struct PlacedEvent {
    GameEvent event;
    i32 cluster = -1;  // BspMap::cluster_for_point(event.position)
};

class Relevancy {
public:
    Relevancy();
    ~Relevancy();
    Relevancy(const Relevancy&) = delete;
    Relevancy& operator=(const Relevancy&) = delete;

    // A map was loaded.
    void reset(const GameWorld& w);
    // After a tick of the world, before the first view_as(): takes the state of every entity. `pvs` and `occlusion`
    // switch the two tests of what is seen (off: everything is).
    void begin_tick(const GameWorld& w, bool pvs, bool occlusion);
    CharacterSight& sight() { return sight_; }

    // Chooses whose client the following calls are about: the player `ps`, or a client without a player (nullptr).
    void view_as(const GameWorld& w, const PlayerState* ps);
    // The entities the client is told of, in the state it is told, sorted by number, without its own player.
    grim::Span<const SnapshotEntity> entities() const { return {told_, told_count_}; }
    // The event `e` as the client is told of it; false when it is not.
    bool tell_event(const GameWorld& w, const PlacedEvent& placed, GameEvent* out) const;

private:
    // How well the client knows an entity.
    enum class Tier : u8 { Unknown = 0, Radar, Seen };

    void add_eye(const GameWorld& w, u32 slot, Vec3 eye, Vec3 body);
    void find_eyes(const GameWorld& w, const PlayerState& ps);
    bool in_pvs(const GameWorld& w, u32 index);
    bool place_visible(const GameWorld& w, i32 cluster) const;
    f32 distance_to(Vec3 at) const;  // from the nearest eye
    Tier tier_of(const GameWorld& w, u32 index);
    bool knows(EntityHandle h) const;
    bool is_own(EntityHandle h) const { return own_ != 0 && h.index() == own_; }
    bool is_ally(EntityHandle h) const;
    // Entity `h` in an event, or nobody when the client does not know it.
    EntityHandle named(EntityHandle h) const { return knows(h) ? h : kNullEntity; }
    bool place_known(const GameWorld& w, const PlacedEvent& placed) const;
    bool hear(Vec3 at, f32 radius, GameEvent* e) const;
    // `e` begins as a copy of the event and becomes what is told.
    bool tell_mode_event(const GameWorld& w, const PlacedEvent& placed, GameEvent* e) const;
    bool tell_spell_event(const GameWorld& w, const PlacedEvent& placed, GameEvent* e) const;
    bool tell_damage(const GameWorld& w, const PlacedEvent& placed, GameEvent* e) const;
    bool tell_step(GameEvent* e) const;

    CharacterSight sight_;
    bool pvs_ = true;
    bool occlusion_ = true;

    // The world after the tick.
    EntityState* states_ = nullptr;  // [kMaxEntities]
    u8* valid_ = nullptr;            // [kMaxEntities]
    u32 high_ = 0;
    u16 present_[kMaxEntities] = {};  // the numbers i with valid_[i], ascending
    u32 present_count_ = 0;
    grim::ClusterCache* clusters_ = nullptr;  // [kMaxEntities]: where each entity can be seen from

    // The client: its own player, or for a dead one the living teammates it may watch (it changes between them without
    // asking the server).
    u32 own_ = 0;  // entity index
    u8 team_ = kTeamNone;
    u32 eye_count_ = 0;
    u32 eye_slot_[kMaxPlayers] = {};
    Vec3 eye_[kMaxPlayers];
    i32 cluster_[kMaxPlayers] = {};
    bool cull_pvs_ = false;
    Tier tier_[kMaxEntities] = {};
    SnapshotEntity told_[kMaxSnapshotEntities];
    u32 told_count_ = 0;
};

}  // namespace game
