// Which faces with animated light are recomputed in a frame. Only faces in view are: a hidden face keeps waiting and is
// brought up to date in the frame that shows it. Faces in view for longer share a budget of light pixels per frame and
// take turns.
#pragma once

#include "engine/core/array.h"
#include "engine/core/types.h"

namespace grim {

class LightmapQueue {
public:
    void reset(u32 count) {
        items_.clear();
        items_.resize(count);
        cursor_ = 0;
        waiting_ = 0;
        frame_ = 1;  // nothing was seen in the frame before the first
    }
    u32 count() const { return static_cast<u32>(items_.size()); }

    // The item's light changed.
    void mark(u32 item) { items_[item].pending = true; }
    bool pending(u32 item) const { return items_[item].pending; }

    // Per frame: begin_frame, see for everything in view, then run_waiting. `work(item)` recomputes an item and returns
    // its light pixels.
    void begin_frame() {
        ++frame_;
        waiting_ = 0;
    }
    // An item that just came into view shows its old light if it has to wait, so its work is done here and now.
    template <typename Work>
    u32 see(u32 item, const Work& work) {
        Item& it = items_[item];
        if (it.seen == frame_) return 0;
        const bool was_in_view = it.seen + 1 == frame_;
        it.seen = frame_;
        if (!it.pending) return 0;
        if (was_in_view) {
            ++waiting_;
            return 0;
        }
        it.pending = false;
        return work(item);
    }
    // The other items in view, going on where the last frame stopped, until `budget` light pixels are done.
    template <typename Work>
    u32 run_waiting(u64 budget, const Work& work) {
        u32 done = 0;
        const u32 n = count();
        for (u32 visited = 0; visited < n && waiting_ > 0 && done < budget; ++visited) {
            Item& it = items_[cursor_];
            if (it.pending && it.seen == frame_) {
                it.pending = false;
                --waiting_;
                done += work(cursor_);
            }
            cursor_ = cursor_ + 1 < n ? cursor_ + 1 : 0;
        }
        return done;
    }
    // Everything, in view or not (after a map load).
    template <typename Work>
    u32 run_all(const Work& work) {
        u32 done = 0;
        for (u32 i = 0; i < count(); ++i) {
            items_[i].pending = false;
            done += work(i);
        }
        waiting_ = 0;
        return done;
    }

private:
    struct Item {
        u64 seen = 0;  // the last frame that had it in view
        bool pending = false;
    };
    Array<Item> items_{MemTag::RenderLightmaps};
    u64 frame_ = 1;
    u32 cursor_ = 0;
    u32 waiting_ = 0;  // pending items of this frame that were in view before
};

}  // namespace grim
