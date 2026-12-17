#include "ClickwheelInput.h"

#include "HandPoseXr.h"
#include "SurfaceContact.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kSlideStartDistance = 0.010f;
}

void ClickwheelInput::Reset() {
    tapped = false;
    scrollSteps = 0;
    horizontalSteps = 0;
    verticalSteps = 0;
    contact = false;
    touchStart = 0;
    maxTravel = 0.0f;
    pressed = false;
    multiGesture = false;
    multiSwipeDone = false;
    multiFingerMask = 0;
    fingerContactMask = 0;
    handPose.Reset();
    scrolled = false;
    armed = true;
    tapEligible = false;
    turn.Reset();
}

void ClickwheelInput::Update(const XrHandJointLocationsEXT& hand,
                             const OVR::Posef& pose, XrTime time, float radius, bool onPalm) {
    tapped = false;
    scrollSteps = 0;
    horizontalSteps = 0;
    verticalSteps = 0;
    if (!hand.isActive) {
        Reset();
        return;
    }
    const SurfaceContact::Gaps gaps = SurfaceContact::For(onPalm);
    const HandPose::Shape shape = ClassifyHand(handPose, hand);
    const OVR::Matrix4f inversePose = OVR::Matrix4f(pose).Inverted();
    // Keep the same fingertips throughout a swipe so entering/leaving fingers
    // cannot jump the centroid and create a false direction.
    constexpr XrHandJointEXT fingers[] = {
        XR_HAND_JOINT_INDEX_TIP_EXT, XR_HAND_JOINT_MIDDLE_TIP_EXT,
        XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
    unsigned touchingMask = 0;
    float fingerX[4]{}, fingerZ[4]{};
    for (unsigned i = 0; i < 4; ++i) {
        const auto& joint = hand.jointLocations[fingers[i]];
        if (!(joint.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) continue;
        const OVR::Vector3f point = inversePose.Transform(OvrFromXr(joint.pose.position));
        const float fingerRadius = std::clamp(joint.radius, 0.003f, 0.015f);
        if (radius > 0.0f && point.x * point.x + point.z * point.z <= radius * radius &&
            point.y >= -0.060f && SurfaceContact::Touching(gaps, (fingerContactMask >> i) & 1u, point.y, fingerRadius)) {
            touchingMask |= 1u << i;
            fingerX[i] = point.x;
            fingerZ[i] = point.z;
        }
    }
    fingerContactMask = touchingMask;
    const int touchingCount = __builtin_popcount(touchingMask);
    // Swipe needs exactly index + middle extended (thumb tucked) and both
    // tips on the surface; slide/turn/tap need only the index extended.
    constexpr unsigned swipeMask = 0b11;
    if (multiGesture ||
        (shape == HandPose::Shape::IndexMiddle && (touchingMask & swipeMask) == swipeMask)) {
        contact = false;
        tapEligible = false;
        scrolled = false;
        turn.Reset();
        if (!multiGesture) {
            multiGesture = true;
            multiSwipeDone = false;
            multiFingerMask = swipeMask;
            multiStartX = multiStartZ = 0.0f;
            for (unsigned i = 0; i < 4; ++i) if (multiFingerMask & (1u << i)) {
                multiStartX += fingerX[i];
                multiStartZ += fingerZ[i];
            }
            multiStartX /= 2.0f;
            multiStartZ /= 2.0f;
        } else if (!multiSwipeDone && shape == HandPose::Shape::IndexMiddle &&
                   (touchingMask & multiFingerMask) == multiFingerMask) {
            float centerX = 0.0f, centerZ = 0.0f;
            for (unsigned i = 0; i < 4; ++i) if (multiFingerMask & (1u << i)) {
                centerX += fingerX[i];
                centerZ += fingerZ[i];
            }
            const float count = static_cast<float>(__builtin_popcount(multiFingerMask));
            const float dx = centerX / count - multiStartX;
            const float dz = centerZ / count - multiStartZ;
            constexpr float swipeDistance = 0.018f;
            constexpr float axisRatio = 1.25f;
            if (std::fabs(dx) >= swipeDistance &&
                std::fabs(dx) >= std::fabs(dz) * axisRatio) {
                horizontalSteps = dx > 0.0f ? 1 : -1;
                multiSwipeDone = true;
            } else if (std::fabs(dz) >= swipeDistance &&
                       std::fabs(dz) >= std::fabs(dx) * axisRatio) {
                verticalSteps = dz > 0.0f ? -1 : 1;
                multiSwipeDone = true;
            }
        }
        // Wait for every finger to leave before permitting another tap/turn.
        if (touchingCount == 0) {
            multiGesture = false;
            multiFingerMask = 0;
            armed = true;
        }
        return;
    }
    if (shape != HandPose::Shape::IndexOnly) {
        contact = false;
        tapEligible = false;
        scrolled = false;
        touchStart = 0;
        turn.Reset();
        return;
    }
    constexpr XrHandJointEXT tip = XR_HAND_JOINT_INDEX_TIP_EXT;
    if (!(hand.jointLocations[tip].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        Reset();
        return;
    }
    const OVR::Vector3f local = inversePose.Transform(
        OvrFromXr(hand.jointLocations[tip].pose.position));
    const float tipRadius = std::clamp(hand.jointLocations[tip].radius, 0.003f, 0.015f);
    const bool inside = radius > 0.0f &&
        local.x * local.x + local.z * local.z <= radius * radius;
    if (SurfaceContact::Lifted(gaps, local.y, tipRadius)) armed = true;
    if (!inside || local.y < -0.060f) {
        // Side exit cancels the gesture; allow realistic finger penetration.
        contact = false;
        tapEligible = false;
        scrolled = false;
        touchStart = 0;
        turn.Reset();
        return;
    }
    const bool touching = SurfaceContact::Touching(gaps, contact, local.y, tipRadius);
    if (touching && !contact) {
        startX = local.x;
        startZ = local.z;
        maxTravel = 0.0f;
        startY = lowestY = local.y;
        pressed = false;
        scrolled = false;
        tapEligible = armed;
        armed = false;
        touchStart = time;
        sliding = false;
        turn.Reset();
    } else if (touching) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        // Turning starts only after the tip leaves a small start zone, so
        // landing drift is not counted.
        sliding |= maxTravel >= kSlideStartDistance;
        if (sliding) scrollSteps = turn.Update(local.x, local.z, radius);
        scrolled |= scrollSteps != 0;
        lowestY = std::min(lowestY, local.y);
        pressed |= startY - lowestY >= 0.004f;
        const XrTime duration = time - touchStart;
        if (tapEligible && pressed && local.y - lowestY >= 0.005f &&
            !scrolled && maxTravel < 0.012f &&
            duration >= 30000000LL && duration <= 800000000LL &&
            (!lastTapTime || time - lastTapTime > 250000000LL)) {
            tapped = true;
            ++clicks;
            lastTapTime = time;
            tapEligible = false;
        }
    } else if (contact) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        const XrTime duration = time - touchStart;
        if (tapEligible && !scrolled && maxTravel < 0.012f &&
            duration >= 30000000LL && duration <= 800000000LL &&
            (!lastTapTime || time - lastTapTime > 250000000LL)) {
            tapped = true;
            ++clicks;
            lastTapTime = time;
        }
        turn.Reset();
        tapEligible = false;
        armed = true;
    }
    contact = touching;
}
