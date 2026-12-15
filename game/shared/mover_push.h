// How brush movers carry their riders (docs/design/game.md 5.6). Shared by
// the server (gw_movers.cpp push_mover) and client prediction
// (cl_predict.cpp PredictionWorld::advance_movers) so both stay bit-identical.
//
// A player standing on a mover moves by the difference of the mover's old and
// new offsets snapped to a 1/1024 unit grid. Adding the raw float difference
// (origin += new - old) has a rounding bias: a player riding a lift sank about
// 6e-5 u per up-and-down cycle and, after about 500 continuous cycles, ended
// inside the lift, which then could no longer move (blocked, crushing it).
// (pmove re-snaps a grounded player that is a little too high but not one
// that is a little too low, so the rounding errors ratcheted downward.) Grid
// deltas telescope: the rider's total displacement is exactly the difference
// of the snapped offsets once its coordinates have no bits below the grid at
// their magnitude (|coordinate| < 16384, the world limit), which happens
// during the first cycle at the latest. Its offset to the mover then stays
// within one grid step (1/1024 u) of where it was, forever
// (tests/unit/game/mover_stress_test.cpp). Players merely overlapped by a
// moving mover are still pushed by the exact difference.
#pragma once

#include <cmath>

#include "engine/core/math.h"

namespace game {

inline constexpr float kMoverRiderGrid = 1024.0f;  // grid steps per unit (a power of two: exact)

inline float mover_rider_snap(float v) { return std::round(v * kMoverRiderGrid) / kMoverRiderGrid; }

// Displacement of a rider when its mover goes from offset `from` to `to`.
inline grim::Vec3 mover_rider_delta(grim::Vec3 from, grim::Vec3 to) {
    return grim::Vec3(mover_rider_snap(to.x) - mover_rider_snap(from.x),
                      mover_rider_snap(to.y) - mover_rider_snap(from.y),
                      mover_rider_snap(to.z) - mover_rider_snap(from.z));
}

}  // namespace game
