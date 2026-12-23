// How brush movers carry their riders. Shared by the server (gw_movers.cpp push_mover) and client prediction
// (cl_predict.cpp PredictionWorld::advance_movers) so both stay bit-identical. A player standing on a mover moves by
// the difference of the mover's old and new offsets snapped to a 1/1024 unit grid.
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
