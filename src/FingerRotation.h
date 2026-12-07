#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Measures the angular movement of every touching fingertip around the dial's
// fixed vertical axis. Points are already expressed in dial-local coordinates.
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
        const uint32_t continuous = mask & previousMask;
        float weightedDegrees = 0.0f, totalWeight = 0.0f;
        int measuredFingers = 0;
        if (continuous) {
            for (int i = 0; i < 5; ++i) {
                if (!(continuous & (1u << i))) continue;
                const Point& old = previous[i];
                const Point& now = current[i];
                const float oldRadiusSquared = old.x * old.x + old.z * old.z;
                const float newRadiusSquared = now.x * now.x + now.z * now.z;
                // Angular position is noisy at the axis. Other touching points
                // still contribute, weighted by their distance from that axis.
                const float weight = std::min(oldRadiusSquared, newRadiusSquared);
                if (weight < 0.012f * 0.012f) continue;
                const float cross = old.x * now.z - old.z * now.x;
                const float dot = old.x * now.x + old.z * now.z;
                const float delta = std::atan2(cross, dot) * 57.2957795f;
                if (std::fabs(delta) > 10.0f) continue;
                weightedDegrees += weight * delta;
                totalWeight += weight;
                ++measuredFingers;
            }
        }
        if (measuredFingers >= 2) {
            result.degrees = weightedDegrees / totalWeight;
            remainingDegrees += result.degrees;
            while (remainingDegrees >= 18.0f) {
                ++result.steps;
                remainingDegrees -= 18.0f;
            }
            while (remainingDegrees <= -18.0f) {
                --result.steps;
                remainingDegrees += 18.0f;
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
