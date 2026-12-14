// View angles and camera helpers (architecture.md section 5).
//
// Engine space: +X forward, +Y left, +Z up. Angles are in DEGREES:
//   yaw    0 looks down +X, grows counter-clockwise seen from above (toward +Y)
//   pitch  POSITIVE LOOKS DOWN (Quake convention); players are clamped to +-89
//   roll   positive rolls the view clockwise (right side down)
//
// angle_vectors() at (pitch 0, yaw 0, roll 0): forward (1,0,0), right
// (0,-1,0), up (0,0,1). It uses deterministic trigonometry, so game/shared
// code may call it.
#pragma once

#include "engine/core/math_mat.h"
#include "engine/core/math_vec.h"
#include "engine/core/types.h"

namespace grim {

struct Angles {
    f32 pitch = 0.0f;
    f32 yaw = 0.0f;
    f32 roll = 0.0f;

    constexpr Angles() = default;
    constexpr Angles(f32 pitch_, f32 yaw_, f32 roll_) : pitch(pitch_), yaw(yaw_), roll(roll_) {}
    constexpr bool operator==(const Angles&) const = default;
};

constexpr Angles operator+(Angles a, Angles b) { return Angles(a.pitch + b.pitch, a.yaw + b.yaw, a.roll + b.roll); }
constexpr Angles operator-(Angles a, Angles b) { return Angles(a.pitch - b.pitch, a.yaw - b.yaw, a.roll - b.roll); }
constexpr Angles operator*(Angles a, f32 s) { return Angles(a.pitch * s, a.yaw * s, a.roll * s); }

// Any output pointer may be null.
void angle_vectors(const Angles& angles, Vec3* forward, Vec3* right, Vec3* up);
inline Vec3 angles_forward(const Angles& angles) {
    Vec3 f;
    angle_vectors(angles, &f, nullptr, nullptr);
    return f;
}

// Angles that look along `dir`: yaw in (-180, 180], pitch in [-90, 90]
// (positive = down), roll 0. A zero vector yields zero angles; a vertical
// vector yields yaw 0.
Angles vec_to_angles(Vec3 dir);

// Each component wrapped to (-180, 180].
Angles angles_normalize180(const Angles& a);
// Component-wise shortest-arc interpolation.
Angles angles_lerp(const Angles& from, const Angles& to, f32 t);

// Rotation matrix whose columns are forward, left, up in engine space
// (model-to-world rotation for an entity with these angles).
Mat3 angles_to_mat3(const Angles& angles);
Quat angles_to_quat(const Angles& angles);

// View matrix for a camera at `eye` looking along `angles`: maps engine space
// to right-handed GL-style view space (+X right, +Y up, camera looks down -Z).
// Points in front of the camera get negative view-space Z.
Mat4 view_matrix(Vec3 eye, const Angles& angles);

}  // namespace grim
