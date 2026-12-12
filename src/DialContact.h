#pragma once

#include <algorithm>
#include <cmath>

// Fingertip sphere against the dial's actual rounded radial profile.
// Coordinates are in dial-local meters; the renderer uses this same profile.
inline bool FingertipTouchesDial(float x, float y, float z,
                                 float dialRadius, float fingertipRadius,
                                 float margin = 0.0015f,
                                 float halfHeight = 0.008f) {
    constexpr int bevelSteps = 10;
    constexpr float pi = 3.14159265358979323846f;
    const float radial = std::hypot(x, z);
    const float capRadius = dialRadius * 0.86f;
    const float bevelRadius = dialRadius * 0.14f;
    if (std::fabs(y) <= halfHeight) {
        const float vertical = y / halfHeight;
        const float edge = capRadius +
            bevelRadius * std::sqrt(std::max(0.0f, 1.0f - vertical * vertical));
        if (radial <= edge) return true;
    }
    const float capGap = std::max(0.0f, radial - capRadius);
    float distanceSquared = std::min(
        capGap * capGap + (y - halfHeight) * (y - halfHeight),
        capGap * capGap + (y + halfHeight) * (y + halfHeight));
    float previousR = capRadius, previousY = halfHeight;
    for (int step = 1; step <= bevelSteps; ++step) {
        const float theta = pi * step / bevelSteps;
        const float nextR = capRadius + bevelRadius * std::sin(theta);
        const float nextY = halfHeight * std::cos(theta);
        const float dr = nextR - previousR, dy = nextY - previousY;
        const float lengthSquared = dr * dr + dy * dy;
        const float t = std::clamp(
            ((radial - previousR) * dr + (y - previousY) * dy) / lengthSquared,
            0.0f, 1.0f);
        const float gapR = radial - (previousR + t * dr);
        const float gapY = y - (previousY + t * dy);
        distanceSquared = std::min(distanceSquared, gapR * gapR + gapY * gapY);
        previousR = nextR;
        previousY = nextY;
    }
    const float allowed = fingertipRadius + margin;
    return distanceSquared <= allowed * allowed;
}
