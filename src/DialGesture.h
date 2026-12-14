#pragma once

#include "FingerRotation.h"

#include <cmath>
#include <cstdint>

// Separates a multi-finger dial turn from a Wheel/Pad-style multi-finger swipe.
// A turn rotates the touching fingertips rigidly; a swipe translates them with
// almost no rotation. Each multi-finger contact produces either turn steps or
// at most one swipe, never both, until every fingertip has left the dial.
struct DialGesture {
    enum class State { Idle, Undecided, Rotate, Swipe };
    struct Result {
        float degrees = 0.0f;
        int steps = 0;
        int horizontal = 0; // +1 right, -1 left
        int vertical = 0;   // +1 forward (away from the wrist), -1 back
    };

    static constexpr float kSwipeDistance = 0.018f;
    static constexpr float kAxisRatio = 1.25f;
    // Turning wins early: 10 degrees of rigid rotation is only ~9 mm of
    // centroid travel at a 5 cm radius, well before a swipe could trigger.
    static constexpr float kRotateDegrees = 10.0f;
    static constexpr float kSwipeMaxRigidDegrees = 6.0f;
    static constexpr float kMinRotateSpread = 0.012f;
    static constexpr float kFallbackRotateDegrees = 25.0f;

    State state = State::Idle;

    void Reset() {
        state = State::Idle;
        rotation.Reset();
        startMask = 0;
        pendingSteps = 0;
        undecidedDegrees = 0.0f;
    }

    Result Update(uint32_t mask, const FingerRotation::Point points[5]) {
        Result result;
        const int count = Count(mask);
        if (count == 0) {
            Reset();
            return result;
        }
        const FingerRotation::Result turn = rotation.Update(mask, points);
        if (state == State::Swipe) return result;
        if (state == State::Rotate) {
            result.degrees = turn.degrees;
            result.steps = turn.steps;
            return result;
        }
        if (count < 2) {
            // A single finger never starts a turn or swipe; restart once a
            // second finger joins.
            startMask = 0;
            pendingSteps = 0;
            undecidedDegrees = 0.0f;
            return result;
        }
        // Fingers often graze on or off the dial mid-swipe; keep measuring
        // with the fingertips present since the start instead of restarting.
        const uint32_t common = mask & startMask;
        if (state == State::Idle || startMask == 0 || Count(common) < 2) {
            Begin(mask, points);
            return result;
        }
        result.degrees = turn.degrees;
        pendingSteps += turn.steps;
        undecidedDegrees += turn.degrees;

        float ax = 0, az = 0, bx = 0, bz = 0;
        for (int i = 0; i < 5; ++i) if (common & (1u << i)) {
            ax += start[i].x; az += start[i].z;
            bx += points[i].x; bz += points[i].z;
        }
        const float n = static_cast<float>(Count(common));
        ax /= n; az /= n; bx /= n; bz /= n;
        float cross = 0, dot = 0, spread = 0;
        for (int i = 0; i < 5; ++i) if (common & (1u << i)) {
            const float x0 = start[i].x - ax, z0 = start[i].z - az;
            const float x1 = points[i].x - bx, z1 = points[i].z - bz;
            cross += x0 * z1 - z0 * x1;
            dot += x0 * x1 + z0 * z1;
            spread += x0 * x0 + z0 * z0;
        }
        // Rigid rotation about the fingertip centroid; meaningless when the
        // fingertips are bunched together.
        const bool rigidMeasurable = spread >= kMinRotateSpread * kMinRotateSpread;
        const float rigidDegrees = rigidMeasurable
            ? std::atan2(cross, dot) * 57.2957795f : 0.0f;
        const float dx = bx - ax, dz = bz - az;
        const bool straight = std::fabs(rigidDegrees) < kSwipeMaxRigidDegrees;
        if (std::fabs(rigidDegrees) >= kRotateDegrees) {
            state = State::Rotate;
        } else if ((!rigidMeasurable || !straight) &&
                   std::fabs(undecidedDegrees) >= kFallbackRotateDegrees) {
            // Bunched or partly rotated fingertips: use their angle around
            // the dial axis instead.
            state = State::Rotate;
        } else if (!straight) {
            // Partly rotated: never a swipe.
        } else if (std::fabs(dx) >= kSwipeDistance &&
                   std::fabs(dx) >= std::fabs(dz) * kAxisRatio) {
            state = State::Swipe;
            result.horizontal = dx > 0.0f ? 1 : -1;
        } else if (std::fabs(dz) >= kSwipeDistance &&
                   std::fabs(dz) >= std::fabs(dx) * kAxisRatio) {
            state = State::Swipe;
            result.vertical = dz > 0.0f ? -1 : 1;
        }
        if (state == State::Rotate) {
            result.steps = pendingSteps;
            pendingSteps = 0;
        } else if (state == State::Swipe) {
            result.degrees = 0.0f;
            pendingSteps = 0;
        }
        return result;
    }

private:
    FingerRotation rotation;
    FingerRotation::Point start[5]{};
    uint32_t startMask = 0;
    int pendingSteps = 0;
    float undecidedDegrees = 0.0f;

    static int Count(uint32_t mask) {
        int count = 0;
        for (int i = 0; i < 5; ++i) count += (mask >> i) & 1u;
        return count;
    }

    void Begin(uint32_t mask, const FingerRotation::Point points[5]) {
        state = State::Undecided;
        startMask = mask;
        pendingSteps = 0;
        undecidedDegrees = 0.0f;
        for (int i = 0; i < 5; ++i) start[i] = points[i];
    }
};
