// View angles and camera helpers. Engine space: +X forward, +Y left, +Z up.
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

// Angles that look along `dir`: yaw in (-180, 180], pitch in [-90, 90] (positive = down), roll 0. A zero vector yields
// zero angles; a vertical vector yields yaw 0.
Angles vec_to_angles(Vec3 dir);

// Rotation matrix whose columns are forward, left, up in engine space
// (model-to-world rotation for an entity with these angles).
Mat3 angles_to_mat3(const Angles& angles);
Quat angles_to_quat(const Angles& angles);

// View matrix for a camera at `eye` looking along `angles`: maps engine space to right-handed GL-style view space (+X
// right, +Y up, camera looks down -Z). Points in front of the camera get negative view-space Z.
Mat4 view_matrix(Vec3 eye, const Angles& angles);

}  // namespace grim
