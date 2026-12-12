#include "ClickwheelInput.h"

#include <algorithm>
#include <cmath>

void ClickwheelInput::Reset() {
    tapped = false;
    scrollSteps = 0;
    contact = false;
    touchStart = 0;
    maxTravel = 0.0f;
    scrolled = false;
    armed = true;
    tapEligible = tapCommitted = false;
    turn.Reset();
}

void ClickwheelInput::Update(const XrHandJointLocationsEXT& hand,
                             const OVR::Posef& pose, XrTime time, float radius) {
    tapped = false;
    scrollSteps = 0;
    constexpr XrHandJointEXT tip = XR_HAND_JOINT_INDEX_TIP_EXT;
    if (!hand.isActive ||
        !(hand.jointLocations[tip].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        Reset();
        return;
    }
    const OVR::Vector3f local = OVR::Matrix4f(pose).Inverted().Transform(
        OvrFromXr(hand.jointLocations[tip].pose.position));
    const float tipRadius = std::clamp(hand.jointLocations[tip].radius, 0.003f, 0.015f);
    const bool inside = radius > 0.0f &&
        local.x * local.x + local.z * local.z <= radius * radius;
    if (local.y > tipRadius + 0.012f) armed = true;
    if (!inside || local.y < -tipRadius - 0.008f) {
        // Leaving the circle or passing through its underside is not a tap.
        contact = false;
        tapEligible = false;
        tapCommitted = false;
        scrolled = false;
        touchStart = 0;
        turn.Reset();
        return;
    }
    const bool touching = local.y <= tipRadius + 0.008f &&
                          local.y >= -tipRadius - 0.008f;
    if (touching && !contact) {
        startX = local.x;
        startZ = local.z;
        maxTravel = 0.0f;
        scrolled = false;
        tapEligible = armed;
        tapCommitted = false;
        armed = false;
        touchStart = time;
        turn.Reset();
        turn.Update(local.x, local.z);
    } else if (touching) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        scrollSteps = turn.Update(local.x, local.z);
        scrolled |= scrollSteps != 0;
        if (tapEligible && !tapCommitted && !scrolled &&
            maxTravel < 0.008f && time - touchStart >= 70000000LL) {
            tapped = tapCommitted = true;
            ++clicks;
        }
    } else if (contact) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        const XrTime duration = time - touchStart;
        if (tapEligible && !tapCommitted && !scrolled &&
            maxTravel < 0.010f && duration >= 30000000LL &&
            duration <= 350000000LL) {
            tapped = true;
            ++clicks;
        }
        turn.Reset();
        tapEligible = false;
    }
    contact = touching;
}
