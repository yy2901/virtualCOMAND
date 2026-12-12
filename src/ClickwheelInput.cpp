#include "ClickwheelInput.h"

#include <algorithm>
#include <cmath>

void ClickwheelInput::Reset() {
    tapped = false;
    scrollSteps = 0;
    contact = false;
    touchStart = 0;
    maxTravel = 0.0f;
    pressed = false;
    scrolled = false;
    armed = true;
    tapEligible = false;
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
    if (!inside || local.y < -0.060f) {
        // Side exit cancels the gesture; allow realistic finger penetration.
        contact = false;
        tapEligible = false;
        scrolled = false;
        touchStart = 0;
        turn.Reset();
        return;
    }
    const bool touching = local.y <= tipRadius + 0.010f;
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
        turn.Reset();
        turn.Update(local.x, local.z, radius);
    } else if (touching) {
        maxTravel = std::max(maxTravel,
            std::hypot(local.x - startX, local.z - startZ));
        scrollSteps = turn.Update(local.x, local.z, radius);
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
