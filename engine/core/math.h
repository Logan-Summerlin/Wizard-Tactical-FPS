// Umbrella header for engine math.
//
//   math_scalar.h  constants (kPi, kDegToRad...), min/max/clamp/lerp,
//                  deterministic trig (det_*), angle wrapping, quantisation
//   math_vec.h     Vec2, Vec3, Vec4
//   math_mat.h     Mat3, Mat4 (column-major), Quat, projections, look_at
//   math_angles.h  Angles (degrees, Quake conventions), angle_vectors,
//                  vec_to_angles, view_matrix
//   math_geom.h    Plane, Bounds, Frustum
//
// Conventions: 1 unit = 1 inch; +X forward, +Y left, +Z up; positive pitch
// looks down; matrices are column-major with column vectors.
#pragma once

#include "engine/core/math_angles.h"
#include "engine/core/math_geom.h"
#include "engine/core/math_mat.h"
#include "engine/core/math_scalar.h"
#include "engine/core/math_vec.h"
