#include "TouchpadInput.h"

#include "HandPoseXr.h"
#include "SurfaceContact.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr float kSlideStartDistance = 0.010f;
}

void TouchpadInput::Reset() {
    contact = false;
    tapped = false;
    horizontalSteps = 0;
    verticalSteps = 0;
    swipeHorizontalSteps = 0;
    swipeVerticalSteps = 0;
    moved = false;
    armed = true;
    tapEligible = false;
    maxTravel = 0.0f;
    pressed = false;
    multiGesture = false;
    multiSwipeDone = false;
    multiFingerMask = 0;
    fingerContactMask = 0;
    handPose.Reset();
    touchStart = 0;
}

void TouchpadInput::Update(const XrHandJointLocationsEXT& hand,
                           const OVR::Posef& pose, XrTime time,
                           float halfExtent, bool onPalm) {
    tapped = false;
    horizontalSteps = 0;
    verticalSteps = 0;
    swipeHorizontalSteps = 0;
    swipeVerticalSteps = 0;
    if (!hand.isActive) {
        Reset();
        return;
    }
    const SurfaceContact::Gaps gaps = SurfaceContact::For(onPalm);
    const HandPose::Shape shape = ClassifyHand(handPose, hand);
    const OVR::Matrix4f inversePose = OVR::Matrix4f(pose).Inverted();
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
        if (halfExtent > 0.0f && std::fabs(point.x) <= halfExtent &&
            std::fabs(point.z) <= halfExtent && point.y >= -0.060f &&
            SurfaceContact::Touching(gaps, (fingerContactMask >> i) & 1u, point.y, fingerRadius)) {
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
        moved = false;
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
                swipeHorizontalSteps = dx > 0.0f ? 1 : -1;
                multiSwipeDone = true;
            } else if (std::fabs(dz) >= swipeDistance &&
                       std::fabs(dz) >= std::fabs(dx) * axisRatio) {
                swipeVerticalSteps = dz > 0.0f ? -1 : 1;
                multiSwipeDone = true;
            }
        }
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
        moved = false;
        touchStart = 0;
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
    const bool inside = halfExtent > 0.0f &&
        std::fabs(local.x) <= halfExtent && std::fabs(local.z) <= halfExtent;
    if (SurfaceContact::Lifted(gaps, local.y, tipRadius)) armed = true;
    if (!inside || local.y < -0.060f) {
        // Side exit cancels the stroke; allow realistic finger penetration.
        contact = false;
        tapEligible = false;
        moved = false;
        touchStart = 0;
        return;
    }
    const bool touching = SurfaceContact::Touching(gaps, contact, local.y, tipRadius);

    if (touching && !contact) {
        startX = stepX = local.x;
        startZ = stepZ = local.z;
        maxTravel = 0.0f;
        startY = lowestY = local.y;
        pressed = false;
        moved = false;
        tapEligible = armed;
        armed = false;
        touchStart = time;
        sliding = false;
    } else if (touching) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        // The step anchor follows the tip inside a small start zone, so
        // landing drift is not counted toward the first step.
        if (!sliding) {
            sliding = maxTravel >= kSlideStartDistance;
            stepX = local.x;
            stepZ = local.z;
        }
        lowestY = std::min(lowestY, local.y);
        pressed |= startY - lowestY >= 0.004f;
        // A stroke changes one grid cell per 20 mm along its dominant axis.
        constexpr float stepDistance = 0.020f;
        const float dx = local.x - stepX;
        const float dz = local.z - stepZ;
        if (std::max(std::fabs(dx), std::fabs(dz)) >= stepDistance) {
            if (std::fabs(dx) > std::fabs(dz)) {
                horizontalSteps = dx > 0 ? 1 : -1;
            } else {
                verticalSteps = dz > 0 ? -1 : 1;
            }
            stepX = local.x;
            stepZ = local.z;
            moved = true;
        }
        const XrTime duration = time - touchStart;
        if (tapEligible && pressed && local.y - lowestY >= 0.005f &&
            !moved && maxTravel < 0.012f &&
            duration >= 30000000LL && duration <= 800000000LL &&
            (!lastTapTime || time - lastTapTime > 250000000LL)) {
            tapped = true;
            ++taps;
            lastTapTime = time;
            tapEligible = false;
        }
    } else if (contact) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        const XrTime duration = time - touchStart;
        if (tapEligible && !moved && maxTravel < 0.012f &&
            duration >= 30000000LL && duration <= 800000000LL &&
            (!lastTapTime || time - lastTapTime > 250000000LL)) {
            tapped = true;
            ++taps;
            lastTapTime = time;
        }
        tapEligible = false;
        armed = true;
    }
    contact = touching;
}
