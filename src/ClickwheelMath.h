#pragma once

#include <cmath>

enum class WheelZone { None, Up, Right, Down, Left, Center };

inline WheelZone WheelZoneAt(float x, float z, float radius) {
    const float radial = std::hypot(x, z);
    if (radial > radius * 0.82f) return WheelZone::None;
    if (radial < radius * 0.31f) return WheelZone::Center;
    if (std::fabs(z) >= std::fabs(x)) return z >= 0 ? WheelZone::Down : WheelZone::Up;
    return x >= 0 ? WheelZone::Right : WheelZone::Left;
}
