#pragma once

#include <algorithm>
#include <cmath>

// Measures fingertip rotation around the visible wheel center. The rendered
// wheel's clockwise direction maps to negative local polar angle.
class PlanarTurn {
public:
    void Reset() {
        hasPoint = false;
        remainingDegrees = 0.0f;
        arcTravel = 0.0f;
    }

    int Update(float x, float z, float wheelRadius) {
        const float distanceFromCenter = std::hypot(x, z);
        if (distanceFromCenter < std::max(0.015f, wheelRadius * 0.35f)) {
            Reset();
            return 0;
        }
        const float angle = std::atan2(x, z);
        if (!hasPoint) {
            lastX = x;
            lastZ = z;
            lastAngle = angle;
            hasPoint = true;
            return 0;
        }
        const float travel = std::hypot(x - lastX, z - lastZ);
        if (travel < 0.003f) return 0;
        const float delta = std::atan2(
            std::sin(angle - lastAngle), std::cos(angle - lastAngle)) * 57.2957795f;
        lastX = x;
        lastZ = z;
        lastAngle = angle;
        if (travel > 0.030f || std::fabs(delta) > 25.0f) {
            remainingDegrees = 0.0f;
            arcTravel = 0.0f;
            return 0;
        }
        if ((remainingDegrees > 0.0f && delta < -2.0f) ||
            (remainingDegrees < 0.0f && delta > 2.0f)) {
            remainingDegrees = 0.0f;
            arcTravel = 0.0f;
        }
        remainingDegrees += delta;
        arcTravel += travel;
        if (arcTravel < 0.018f) return 0;
        if (remainingDegrees >= 30.0f) {
            remainingDegrees -= 30.0f;
            arcTravel = 0.0f;
            return -1;
        }
        if (remainingDegrees <= -30.0f) {
            remainingDegrees += 30.0f;
            arcTravel = 0.0f;
            return 1;
        }
        return 0;
    }

private:
    bool hasPoint = false;
    float lastX = 0.0f, lastZ = 0.0f;
    float lastAngle = 0.0f;
    float remainingDegrees = 0.0f;
    float arcTravel = 0.0f;
};
