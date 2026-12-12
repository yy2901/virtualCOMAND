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
    tapEligible = false;
    maxTravel = 0.0f;
    pressed = false;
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
    if (!inside || local.y < -0.060f) {
        // Side exit cancels the stroke; allow realistic finger penetration.
        contact = false;
        tapEligible = false;
        moved = false;
        touchStart = 0;
        return;
    }
    const bool touching = local.y <= tipRadius + 0.010f;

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
    } else if (touching) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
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
