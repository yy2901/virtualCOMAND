#pragma once

#include <cmath>
#include <cstdint>

// Estimates the rotation of two or more fingertip points around their shared
// center. Removing the center prevents a hand translation from rotating UI focus.
struct FingerRotation {
    struct Point { float x = 0.0f, z = 0.0f; };
    struct Result { float degrees = 0.0f; int steps = 0; };

    void Reset() {
        previousMask = 0;
        remainingDegrees = 0.0f;
    }

    Result Update(uint32_t mask, const Point current[5]) {
        int count = 0;
        for (int i = 0; i < 5; ++i) count += (mask >> i) & 1u;
        if (count < 2) {
            Reset();
            return {};
        }
        Result result;
        if (mask == previousMask) {
            Point oldCenter, newCenter;
            for (int i = 0; i < 5; ++i) {
                if (!(mask & (1u << i))) continue;
                oldCenter.x += previous[i].x;
                oldCenter.z += previous[i].z;
                newCenter.x += current[i].x;
                newCenter.z += current[i].z;
            }
            oldCenter.x /= count; oldCenter.z /= count;
            newCenter.x /= count; newCenter.z /= count;
            float cross = 0.0f, dot = 0.0f, spread = 0.0f;
            for (int i = 0; i < 5; ++i) {
                if (!(mask & (1u << i))) continue;
                const float ox = previous[i].x - oldCenter.x;
                const float oz = previous[i].z - oldCenter.z;
                const float nx = current[i].x - newCenter.x;
                const float nz = current[i].z - newCenter.z;
                // In the dial's view convention, clockwise motion advances UI.
                cross += ox * nz - oz * nx;
                dot += ox * nx + oz * nz;
                spread += ox * ox + oz * oz;
            }
            if (spread >= 0.0002f) {
                const float delta = std::atan2(cross, dot) * 57.2957795f;
                // Large one-frame jumps are tracking glitches or changed contact.
                if (std::fabs(delta) <= 10.0f) {
                    result.degrees = delta;
                    remainingDegrees += delta;
                    while (remainingDegrees >= 18.0f) {
                        ++result.steps;
                        remainingDegrees -= 18.0f;
                    }
                    while (remainingDegrees <= -18.0f) {
                        --result.steps;
                        remainingDegrees += 18.0f;
                    }
                }
            }
        } else {
            remainingDegrees = 0.0f;
        }
        previousMask = mask;
        for (int i = 0; i < 5; ++i) previous[i] = current[i];
        return result;
    }

private:
    uint32_t previousMask = 0;
    Point previous[5]{};
    float remainingDegrees = 0.0f;
};
