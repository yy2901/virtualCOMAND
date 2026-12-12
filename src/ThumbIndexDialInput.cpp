#include "ThumbIndexDialInput.h"
#include "DialContact.h"

#include <algorithm>
#include <cmath>

void ThumbIndexDialInput::ResetContact() {
    touching = rotating = pressing = false;
    fingersInDial = 0;
    tilt = 0;
    displacementX = displacementForward = 0.0f;
    remainingDegrees = 0.0f;
    lastTime = 0;
}

void ThumbIndexDialInput::Update(const XrHandJointLocationsEXT& hand, XrTime time,
                             const OVR::Posef& surfacePose, bool surfaceAvailable) {
    using namespace OVR;
    pose = surfacePose;
    placed = surfaceAvailable;
    tracked = hand.isActive;
    constexpr XrHandJointEXT thumbId = XR_HAND_JOINT_THUMB_TIP_EXT;
    constexpr XrHandJointEXT indexId = XR_HAND_JOINT_INDEX_TIP_EXT;
    if (!placed || !tracked ||
        !(hand.jointLocations[thumbId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
        !(hand.jointLocations[indexId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
        ResetContact();
        return;
    }
    const Matrix4f inverse = Matrix4f(pose).Inverted();
    const Vector3f thumb = inverse.Transform(
        OvrFromXr(hand.jointLocations[thumbId].pose.position));
    const Vector3f index = inverse.Transform(
        OvrFromXr(hand.jointLocations[indexId].pose.position));
    const float thumbRadius = std::clamp(hand.jointLocations[thumbId].radius, 0.003f, 0.015f);
    const float indexRadius = std::clamp(hand.jointLocations[indexId].radius, 0.003f, 0.015f);
    const float margin = touching ? 0.005f : 0.002f;
    const bool thumbTouch = FingertipTouchesDial(
        thumb.x, thumb.y, thumb.z, radius, thumbRadius, margin, 0.0025f);
    const bool indexTouch = FingertipTouchesDial(
        index.x, index.y, index.z, radius, indexRadius, margin, 0.0025f);
    fingersInDial = int(thumbTouch) + int(indexTouch);
    const Vector3f axis = index - thumb;
    const Vector3f planarAxis(axis.x, 0, axis.z);
    const bool pairTouch = fingersInDial == 2 && planarAxis.Length() > 0.016f &&
                           planarAxis.Length() < 0.11f;
    if (!pairTouch) {
        ResetContact();
        fingersInDial = int(thumbTouch) + int(indexTouch);
        return;
    }
    const Vector3f midpoint = (thumb + index) * 0.5f;
    if (!touching) {
        touching = true;
        rotating = false;
        contactMidpoint = lastMidpoint = midpoint;
        lastPinchAxis = planarAxis.Normalized();
        lastTime = time;
        remainingDegrees = 0;
        return;
    }

    const Vector3f currentAxis = planarAxis.Normalized();
    const float degrees = std::atan2(
        lastPinchAxis.x * currentAxis.z - lastPinchAxis.z * currentAxis.x,
        lastPinchAxis.x * currentAxis.x + lastPinchAxis.z * currentAxis.z) *
        57.2957795f;
    if (std::fabs(degrees) < 18.0f) {
        rotationDegrees += degrees;
        remainingDegrees += degrees;
        rotating = std::fabs(degrees) > 0.15f;
        while (remainingDegrees >= 15.0f) {
            ++rotationSteps;
            remainingDegrees -= 15.0f;
        }
        while (remainingDegrees <= -15.0f) {
            --rotationSteps;
            remainingDegrees += 15.0f;
        }
    }
    lastPinchAxis = currentAxis;

    const Vector3f move = midpoint - contactMidpoint;
    const float x = move.x, z = move.z;
    const float travel = std::hypot(x, z);
    if (travel > 0.020f)
        tilt = std::fabs(x) > std::fabs(z) ? (x > 0 ? 1 : -1) : (z > 0 ? 2 : -2);
    else if (travel < 0.012f) tilt = 0;
    displacementX = tilt == 1 || tilt == -1 ? std::clamp(x, -0.045f, 0.045f) : 0;
    displacementForward = tilt == 2 || tilt == -2 ? std::clamp(z, -0.045f, 0.045f) : 0;

    if (lastTime && time > lastTime) {
        const float dt = float(time - lastTime) * 1e-9f;
        if (dt > 0.005f && dt < 0.08f &&
            (lastMidpoint.y - midpoint.y) > 0.009f &&
            (lastMidpoint.y - midpoint.y) / dt > 0.25f &&
            (lastPressTime == 0 || time - lastPressTime > 300000000LL)) {
            lastPressTime = time;
            ++pressCount;
        }
    }
    lastMidpoint = midpoint;
    lastTime = time;
    pressing = lastPressTime && time - lastPressTime < 160000000LL;
}
