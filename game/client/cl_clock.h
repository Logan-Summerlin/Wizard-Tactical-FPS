// The speed of the world for whoever looks closely: slow motion, a held world and single ticks, in demos and in local
// games with sv_cheats 1. Everything that runs on world time follows, also the effects and the local network clock.
#pragma once

#include "engine/core/types.h"

namespace game {

class WorldClock {
public:
    // World seconds that pass in a frame of `dt` real seconds.
    grim::f64 advance(grim::f64 dt, grim::f64 speed);
    void hold(bool held);
    bool held() const { return held_; }
    // Lets a held world run `ticks` more ticks, one per frame.
    void step(grim::u32 ticks) { steps_ += ticks; }

private:
    bool held_ = false;
    grim::u32 steps_ = 0;
};

// The world's clock in the client: pause, step and timescale. `allowed`: this is a demo or a local game with cheats;
// where it is false the world runs at its own speed.
void clock_init();
grim::f64 clock_advance(grim::f64 dt, bool allowed);
// For the HUD: "" at normal speed.
const char* clock_status();

}  // namespace game
