#include "ClickwheelInput.h"

#include <algorithm>
#include <cmath>

const char* WheelZoneName(WheelZone zone) {
    switch (zone) {
        case WheelZone::Up: return "UP";
        case WheelZone::Right: return "RIGHT";
        case WheelZone::Down: return "DOWN";
        case WheelZone::Left: return "LEFT";
        case WheelZone::Center: return "CENTER";
        default: return "NONE";
    }
}

void ClickwheelInput::Reset() {
    tap = WheelZone::None;
    scrollSteps = 0;
    contact = false;
    armed = false;
    ringActive = false;
    hadPrevious = false;
    remainingDegrees = 0.0f;
}

void ClickwheelInput::Update(const XrHandJointLocationsEXT& hand,
                             const OVR::Posef& pose, float radius, XrTime time) {
    tap = WheelZone::None;
    scrollSteps = 0;
    contact = false;
    constexpr XrHandJointEXT tip = XR_HAND_JOINT_INDEX_TIP_EXT;
    if (!hand.isActive ||
        !(hand.jointLocations[tip].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        Reset();
        return;
    }
    const OVR::Vector3f local = OVR::Matrix4f(pose).Inverted().Transform(
        OvrFromXr(hand.jointLocations[tip].pose.position));
    const float tipRadius = std::clamp(hand.jointLocations[tip].radius, 0.003f, 0.015f);
    const float surfaceY = 0.008f + tipRadius;
    const float radial = std::hypot(local.x, local.z);
    const WheelZone zone = WheelZoneAt(local.x, local.z, radius);
    if (local.y > surfaceY + 0.010f) armed = true;
    contact = zone != WheelZone::None && local.y <= surfaceY + 0.002f &&
              local.y >= -0.012f;
    if (contact && armed && hadPrevious && previousY > surfaceY + 0.002f &&
        (lastTapTime == 0 || time - lastTapTime >= 250000000)) {
        tap = lastTap = zone;
        ++clicks;
        lastTapTime = time;
        armed = false;
    }

    const bool onRing = contact && radial >= radius * 0.42f;
    if (onRing && ringActive) {
        const float cross = previousX * local.z - previousZ * local.x;
        const float dot = previousX * local.x + previousZ * local.z;
        const float delta = std::atan2(cross, dot) * 57.2957795f;
        if (std::fabs(delta) <= 12.0f) {
            remainingDegrees += delta;
            while (remainingDegrees >= 20.0f) {
                ++scrollSteps;
                remainingDegrees -= 20.0f;
            }
            while (remainingDegrees <= -20.0f) {
                --scrollSteps;
                remainingDegrees += 20.0f;
            }
        }
    } else if (!onRing) {
        remainingDegrees = 0.0f;
    }
    ringActive = onRing;
    previousX = local.x;
    previousZ = local.z;
    previousY = local.y;
    hadPrevious = true;
}
