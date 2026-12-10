#pragma once

#include <cmath>

// Tracks curvature of a fingertip path, independent of where the circle is drawn.
class PlanarTurn {
public:
    void Reset() {
        hasPoint = false;
        hasSegment = false;
        remainingDegrees = 0.0f;
        travel = 0.0f;
        turnSign = 0;
    }

    int Update(float x, float z) {
        if (!hasPoint) {
            lastX = x;
            lastZ = z;
            hasPoint = true;
            return 0;
        }
        const float dx = x - lastX, dz = z - lastZ;
        if (std::hypot(dx, dz) < 0.006f) return 0;
        lastX = x;
        lastZ = z;
        int steps = 0;
        if (hasSegment) {
            const float cross = segmentX * dz - segmentZ * dx;
            const float dot = segmentX * dx + segmentZ * dz;
            const float angle = std::atan2(cross, dot) * 57.2957795f;
            if (std::fabs(angle) <= 75.0f) {
                const int sign = angle > 4.0f ? 1 : angle < -4.0f ? -1 : 0;
                if (sign != 0 && turnSign != 0 && sign != turnSign) {
                    remainingDegrees = 0.0f;
                    travel = 0.0f;
                }
                if (sign != 0) turnSign = sign;
                travel += std::hypot(dx, dz);
                remainingDegrees += angle;
                while (travel >= 0.025f && remainingDegrees >= 30.0f) {
                    ++steps;
                    remainingDegrees -= 30.0f;
                }
                while (travel >= 0.025f && remainingDegrees <= -30.0f) {
                    --steps;
                    remainingDegrees += 30.0f;
                }
            } else {
                remainingDegrees = 0.0f;
                travel = 0.0f;
                turnSign = 0;
            }
        }
        segmentX = dx;
        segmentZ = dz;
        hasSegment = true;
        return steps;
    }

private:
    bool hasPoint = false;
    bool hasSegment = false;
    float lastX = 0.0f, lastZ = 0.0f;
    float segmentX = 0.0f, segmentZ = 0.0f;
    float remainingDegrees = 0.0f;
    float travel = 0.0f;
    int turnSign = 0;
};
