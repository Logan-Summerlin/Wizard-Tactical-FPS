// Lag compensation history and rewind.
#include "game/server/sv_lagcomp.h"

#include <cmath>

#include "game/shared/entity_state.h"

namespace game {

namespace {

const LagCompRecord* find_record(const LagCompFrame& f, u32 entity, u32 handle) {
    // Binary search on the ascending entity index.
    u32 lo = 0, hi = f.count;
    while (lo < hi) {
        const u32 mid = (lo + hi) / 2;
        if (f.records[mid].entity < entity) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo < f.count && f.records[lo].entity == entity && f.records[lo].handle == handle) return &f.records[lo];
    return nullptr;
}

f32 lerp_yaw(f32 a, f32 b, f32 t) {
    f32 d = b - a;
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return a + d * t;
}

void place(const CharacterHitboxModel& model, const LagCompRecord& r, CharacterHitboxSet& out) {
    model.place(static_cast<HitboxPose>(r.pose < kHitboxPoseCount ? r.pose : 0), r.feet, r.yaw, out);
}

// Whether something solid is between the eye and the middle of every box.
bool hidden(const CharacterHitboxSet& boxes, const LagCompCover& cover) {
    for (u32 i = 0; i < boxes.count; ++i) {
        const Vec3 to = boxes.boxes[i].center;
        if (!cover.world->trace_brushes(cover.eye, to, Vec3(), Vec3(), grim::gbsp::kMaskShot).hit()) return false;
    }
    return true;
}

}  // namespace

void LagCompHistory::clear() {
    head_ = 0;
    count_ = 0;
    for (LagCompFrame& f : frames_) {
        f.tick = 0;
        f.count = 0;
    }
}

u32 LagCompHistory::newest_tick() const {
    if (count_ == 0) return 0;
    return frames_[(head_ + kLagCompHistoryTicks - 1) % kLagCompHistoryTicks].tick;
}

u32 LagCompHistory::oldest_tick() const {
    if (count_ == 0) return 0;
    return frames_[(head_ + kLagCompHistoryTicks - count_) % kLagCompHistoryTicks].tick;
}

void LagCompHistory::record(u32 tick, const LagCompRecord* records, u32 count) {
    if (count_ > 0 && tick <= newest_tick()) clear();
    LagCompFrame& f = frames_[head_];
    f.tick = tick;
    f.count = count < kLagCompMaxCharacters ? count : kLagCompMaxCharacters;
    for (u32 i = 0; i < f.count; ++i) f.records[i] = records[i];
    head_ = (head_ + 1) % kLagCompHistoryTicks;
    if (count_ < kLagCompHistoryTicks) ++count_;
}

const LagCompFrame* LagCompHistory::frame_at(u32 tick) const {
    if (count_ == 0) return nullptr;
    const u32 newest = newest_tick();
    const u32 oldest = oldest_tick();
    if (tick > newest || tick < oldest) return nullptr;
    // Frames are consecutive ticks unless a tick was skipped; search backwards from the newest.
    for (u32 k = 0; k < count_; ++k) {
        const LagCompFrame& f = frames_[(head_ + kLagCompHistoryTicks - 1 - k) % kLagCompHistoryTicks];
        if (f.tick == tick) return &f;
        if (f.tick < tick) break;
    }
    return nullptr;
}

bool LagCompHistory::sample(u32 entity, u32 handle, f64 t, LagCompRecord* out) const {
    if (count_ == 0 || !std::isfinite(t) || t < 0.0) return false;
    const u32 newest = newest_tick();
    const u32 oldest = oldest_tick();
    if (t > static_cast<f64>(newest) || t < static_cast<f64>(oldest)) return false;
    const u32 t0 = static_cast<u32>(t);  // floor (t >= 0)
    const f32 frac = static_cast<f32>(t - static_cast<f64>(t0));
    const LagCompFrame* fa = frame_at(t0);
    const LagCompFrame* fb = frac > 0.0f ? frame_at(t0 + 1) : fa;
    const LagCompRecord* a = fa ? find_record(*fa, entity, handle) : nullptr;
    const LagCompRecord* b = fb ? find_record(*fb, entity, handle) : nullptr;
    if (!a && !b) return false;
    if (!a || !b) {
        // Only one side known (spawned or removed in between): use it when it is the nearer frame.
        const LagCompRecord* only = a ? a : b;
        if ((a && frac > 0.5f) || (b && frac < 0.5f)) return false;
        *out = *only;
        return true;
    }
    if (a->alive != b->alive || grim::length(b->feet - a->feet) > kLagCompSnapDistance) {
        *out = frac < 0.5f ? *a : *b;
        return true;
    }
    *out = frac < 0.5f ? *a : *b;  // pose and flags from the nearer frame
    out->feet = a->feet + (b->feet - a->feet) * frac;
    out->yaw = lerp_yaw(a->yaw, b->yaw, frac);
    return true;
}

f64 LagCompensator::target_time(const UserCmd& cmd, u32 now_tick, f32 max_unlag_seconds, u64 shot_time) {
    const f64 now = now_tick;
    const f64 fraction = static_cast<f64>(shot_time % kSubTicks) / static_cast<f64>(kSubTicks);
    f64 t = usercmd_view_time(cmd) + fraction;
    const f32 max_unlag = grim::clamp(grim::is_finite(max_unlag_seconds) ? max_unlag_seconds : 0.0f, 0.0f, 1.0f);
    const f64 earliest = now - static_cast<f64>(max_unlag * static_cast<f32>(grim::kTickRate));
    if (!(t >= earliest)) t = earliest;
    if (t > now) t = now;
    return t;
}

bool LagCompensator::rewind(const LagCompHistory& history, const CharacterHitboxModel& model, f64 t, u32 shooter_entity,
                            const LagCompCover& cover) {
    restore();
    if (history.frame_count() == 0 || !std::isfinite(t)) return false;
    // The present needs no rewind (within 1/256 tick of the newest frame).
    if (t >= static_cast<f64>(history.newest_tick()) - 1.0 / kSubTicks) return false;
    if (t < static_cast<f64>(history.oldest_tick())) t = history.oldest_tick();
    const u32 t0 = static_cast<u32>(t);
    const LagCompFrame* fa = history.frame_at(t0);
    const LagCompFrame* fb = history.frame_at(t0 + 1);
    if (!fa && !fb) return false;
    // Candidates: every entity of either neighbouring frame (both ascending; merge).
    u32 ia = 0, ib = 0;
    const u32 na = fa ? fa->count : 0, nb = fb ? fb->count : 0;
    while ((ia < na || ib < nb) && count_ < kLagCompMaxCharacters) {
        const LagCompRecord* ra = ia < na ? &fa->records[ia] : nullptr;
        const LagCompRecord* rb = ib < nb ? &fb->records[ib] : nullptr;
        const LagCompRecord* r = nullptr;
        if (ra && (!rb || ra->entity <= rb->entity)) {
            r = ra;
            ++ia;
            if (rb && rb->entity == ra->entity) ++ib;
        } else {
            r = rb;
            ++ib;
        }
        if (r->entity == shooter_entity) continue;
        LagCompRecord s;
        if (!history.sample(r->entity, r->handle, t, &s) || !s.alive) continue;
        place(model, s, sets_[count_]);
        LagCompRecord later;
        if (t < cover.time && history.sample(r->entity, r->handle, cover.time, &later) && later.alive) {
            CharacterHitboxSet boxes;
            place(model, later, boxes);
            if (hidden(boxes, cover)) {
                sets_[count_] = boxes;
                ++covered_;
            }
        }
        entities_[count_] = s.entity;
        ++count_;
    }
    active_ = true;
    time_ = t;
    return true;
}

void LagCompensator::restore() {
    active_ = false;
    count_ = 0;
    covered_ = 0;
    time_ = 0.0;
}

}  // namespace game
