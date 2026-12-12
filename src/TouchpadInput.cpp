#include "TouchpadInput.h"

#include <algorithm>
#include <cmath>

void TouchpadInput::Reset() {
    contact = false;
    tapped = false;
    horizontalSteps = 0;
    verticalSteps = 0;
    moved = false;
    armed = true;
    tapEligible = tapCommitted = false;
    maxTravel = 0.0f;
    touchStart = 0;
}

void TouchpadInput::Update(const XrHandJointLocationsEXT& hand,
                           const OVR::Posef& pose, XrTime time,
                           float halfExtent) {
    tapped = false;
    horizontalSteps = 0;
    verticalSteps = 0;
    constexpr XrHandJointEXT tip = XR_HAND_JOINT_INDEX_TIP_EXT;
    if (!hand.isActive ||
        !(hand.jointLocations[tip].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        Reset();
        return;
    }

    const OVR::Vector3f local = OVR::Matrix4f(pose).Inverted().Transform(
        OvrFromXr(hand.jointLocations[tip].pose.position));
    const float tipRadius = std::clamp(hand.jointLocations[tip].radius, 0.003f, 0.015f);
    const bool inside = halfExtent > 0.0f &&
        std::fabs(local.x) <= halfExtent && std::fabs(local.z) <= halfExtent;
    if (local.y > tipRadius + 0.012f) armed = true;
    if (!inside || local.y < -tipRadius - 0.008f) {
        // Crossing the square edge or underside cancels the stroke.
        contact = false;
        tapEligible = false;
        tapCommitted = false;
        moved = false;
        touchStart = 0;
        return;
    }
    const bool touching = local.y <= tipRadius + 0.008f &&
                          local.y >= -tipRadius - 0.008f;

    if (touching && !contact) {
        startX = stepX = local.x;
        startZ = stepZ = local.z;
        maxTravel = 0.0f;
        moved = false;
        tapEligible = armed;
        tapCommitted = false;
        armed = false;
        touchStart = time;
    } else if (touching) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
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
        if (tapEligible && !tapCommitted && !moved &&
            maxTravel < 0.008f && time - touchStart >= 70000000LL) {
            tapped = tapCommitted = true;
            ++taps;
        }
    } else if (contact) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        const XrTime duration = time - touchStart;
        if (tapEligible && !tapCommitted && !moved && maxTravel < 0.010f &&
            duration >= 30000000LL && duration <= 350000000LL) {
            tapped = true;
            ++taps;
        }
        tapEligible = false;
    }
    contact = touching;
}
