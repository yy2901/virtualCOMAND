#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "HandlePlaneRig.h"
#include <algorithm>
#include <cmath>

enum class SurfaceMode : int {
    OriginalDial = 0,
    Wheel = 1,
    Pad = 2,
    MetaDpad = 3,
};
constexpr int kSurfaceModeCount = 4;

// Keep the surface normal while making its upper edge horizontal whenever
// the plane is steep enough to have a meaningful "up" direction.
inline OVR::Posef LevelSurfacePose(const OVR::Posef& pose) {
    using namespace OVR;
    const Vector3f normal = pose.Rotation.Rotate(Vector3f(0, 1, 0));
    // LookRotation maps local -Z to forward. Reusing local +Z here would
    // invert the pose on every frame when the surface is nearly horizontal.
    const Vector3f previousForward = pose.Rotation.Rotate(Vector3f(0, 0, -1));
    Vector3f levelForward = Vector3f(0, 1, 0) - normal * normal.y;
    const float levelStrength = std::clamp(
        (levelForward.LengthSq() - 0.02f) / 0.14f, 0.0f, 1.0f);
    if (levelForward.LengthSq() > 1e-6f) {
        levelForward = levelForward.Normalized();
        if (levelForward.Dot(previousForward) < 0.0f) levelForward = -levelForward;
    } else {
        levelForward = previousForward;
    }
    Vector3f forward = previousForward * (1.0f - levelStrength) +
                       levelForward * levelStrength;
    forward -= normal * forward.Dot(normal);
    if (forward.LengthSq() < 1e-6f) return pose;
    return Posef(Quatf::LookRotation(forward.Normalized(), normal), pose.Translation);
}

inline bool LeftPalmFacesHead(const XrHandJointLocationsEXT& hand,
                             const OVR::Vector3f& head,
                             const OVR::Vector3f& headForward) {
    using namespace OVR;
    constexpr XrHandJointEXT palmId = XR_HAND_JOINT_PALM_EXT;
    if (!hand.isActive ||
        (hand.jointLocations[palmId].locationFlags &
         (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) !=
        (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT))
        return false;
    const Posef palmPose = OvrFromXr(hand.jointLocations[palmId].pose);
    const Vector3f toHead = head - palmPose.Translation;
    const float distance = toHead.Length();
    if (distance < 0.20f || distance > 0.85f) return false;
    const Vector3f palmFront = palmPose.Rotation.Rotate(Vector3f(0, -1, 0));
    return palmFront.Dot(toHead / distance) > 0.65f &&
           headForward.Dot(-toHead / distance) > 0.35f;
}

struct PalmSurface {
    bool tracked = false;
    OVR::Posef pose = OVR::Posef::Identity();
    float halfWidth = 0.038f;
    float halfLength = 0.040f;

    bool Update(const XrHandJointLocationsEXT& hand, const OVR::Vector3f& head) {
        using namespace OVR;
        constexpr XrHandJointEXT required[] = {
            XR_HAND_JOINT_PALM_EXT, XR_HAND_JOINT_WRIST_EXT,
            XR_HAND_JOINT_INDEX_METACARPAL_EXT,
            XR_HAND_JOINT_LITTLE_METACARPAL_EXT,
            XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT};
        if (!hand.isActive) return tracked = false;
        for (XrHandJointEXT joint : required)
            if (!(hand.jointLocations[joint].locationFlags &
                  XR_SPACE_LOCATION_POSITION_VALID_BIT)) return tracked = false;
        auto point = [&](XrHandJointEXT joint) {
            return OvrFromXr(hand.jointLocations[joint].pose.position);
        };
        const Vector3f palm = point(XR_HAND_JOINT_PALM_EXT);
        const Vector3f wrist = point(XR_HAND_JOINT_WRIST_EXT);
        const Vector3f index = point(XR_HAND_JOINT_INDEX_METACARPAL_EXT);
        const Vector3f little = point(XR_HAND_JOINT_LITTLE_METACARPAL_EXT);
        const float measuredHalfWidth = std::clamp((index - little).Length() * 0.48f,
                                                   0.027f, 0.045f);
        const float measuredHalfLength = std::clamp(
            (point(XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT) - wrist).Length() * 0.40f,
            0.028f, 0.050f);
        halfWidth = halfWidth * 0.85f + measuredHalfWidth * 0.15f;
        halfLength = halfLength * 0.85f + measuredHalfLength * 0.15f;
        Vector3f forward = point(XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT) - wrist;
        Vector3f lateral = index - little;
        Vector3f normal = lateral.Cross(forward);
        if (normal.LengthSq() < 1e-6f) return tracked = false;
        normal = normal.Normalized();
        if (normal.Dot(head - palm) < 0) normal = -normal;
        forward -= normal * forward.Dot(normal);
        if (forward.LengthSq() < 1e-6f) return tracked = false;
        const Posef candidate = LevelSurfacePose(Posef(
            Quatf::LookRotation(forward.Normalized(), normal), palm + normal * 0.009f));
        pose = candidate;
        return tracked = true;
    }
};

inline float FingertipSurfaceGap(const XrHandJointLocationsEXT& hand,
                                 const OVR::Vector3f& thumb,
                                 const OVR::Vector3f& index) {
    const float thumbRadius = std::clamp(
        hand.jointLocations[XR_HAND_JOINT_THUMB_TIP_EXT].radius, 0.004f, 0.012f);
    const float indexRadius = std::clamp(
        hand.jointLocations[XR_HAND_JOINT_INDEX_TIP_EXT].radius, 0.004f, 0.012f);
    return (thumb - index).Length() - thumbRadius - indexRadius;
}

struct HandleManipulator {
    bool dragging = false;
    OVR::Quatf startHand = OVR::Quatf();
    OVR::Quatf startSurface = OVR::Quatf();
    OVR::Posef lastTarget = OVR::Posef::Identity();
    OVR::Vector3f grabLocal;

    void Reset() { dragging = false; }

    bool Update(const XrHandJointLocationsEXT& hand, OVR::Posef& control,
                const OVR::Vector3f& handleLocal) {
        using namespace OVR;
        constexpr XrHandJointEXT thumbId = XR_HAND_JOINT_THUMB_TIP_EXT;
        constexpr XrHandJointEXT indexId = XR_HAND_JOINT_INDEX_TIP_EXT;
        constexpr XrHandJointEXT palmId = XR_HAND_JOINT_PALM_EXT;
        if (!hand.isActive ||
            !(hand.jointLocations[thumbId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
            !(hand.jointLocations[indexId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
            !(hand.jointLocations[palmId].locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
            dragging = false;
            return false;
        }
        const Vector3f thumb = OvrFromXr(hand.jointLocations[thumbId].pose.position);
        const Vector3f index = OvrFromXr(hand.jointLocations[indexId].pose.position);
        const Vector3f pinch = (thumb + index) * 0.5f;
        const float gap = FingertipSurfaceGap(hand, thumb, index);
        const Quatf handRotation = OvrFromXr(hand.jointLocations[palmId].pose.orientation);
        if (!dragging) {
            if (gap > 0.004f ||
                (pinch - Matrix4f(control).Transform(handleLocal)).Length() > 0.032f)
                return false;
            // Pin the master handle's base exactly to the tracked index tip.
            grabLocal = handleLocal;
            startHand = handRotation;
            startSurface = control.Rotation;
            dragging = true;
        } else if (gap > 0.010f) {
            dragging = false;
            control = lastTarget;
            return false;
        }
        const Quatf delta = handRotation * startHand.Inverted();
        const Quatf targetRotation = delta * startSurface;
        const Vector3f targetPosition = index - targetRotation.Rotate(grabLocal);
        const Posef target(targetRotation, targetPosition);
        lastTarget = target;
        control = target;
        return true;
    }
};

struct PlanePointHandle {
    bool dragging = false;
    OVR::Vector3f tip = OVR::Vector3f(0);

    void Reset() { dragging = false; }

    bool Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& control,
                const OVR::Vector3f& handleLocal) {
        using namespace OVR;
        constexpr XrHandJointEXT thumbId = XR_HAND_JOINT_THUMB_TIP_EXT;
        constexpr XrHandJointEXT indexId = XR_HAND_JOINT_INDEX_TIP_EXT;
        if (!hand.isActive ||
            !(hand.jointLocations[thumbId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
            !(hand.jointLocations[indexId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
            Reset();
            return false;
        }
        const Vector3f thumb = OvrFromXr(hand.jointLocations[thumbId].pose.position);
        const Vector3f index = OvrFromXr(hand.jointLocations[indexId].pose.position);
        const float gap = FingertipSurfaceGap(hand, thumb, index);
        const Vector3f pinch = (thumb + index) * 0.5f;
        if (!dragging) {
            if (gap > 0.004f ||
                (pinch - Matrix4f(control).Transform(handleLocal)).Length() > 0.030f)
                return false;
            dragging = true;
        } else if (gap > 0.010f) {
            Reset();
            return false;
        }
        tip = index;
        return true;
    }
};

struct SurfaceResizer {
    bool dragging = false;
    OVR::Vector3f tip = OVR::Vector3f(0);

    void Reset() { dragging = false; }

    bool Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& control,
                const OVR::Vector3f& handleLocal) {
        using namespace OVR;
        constexpr XrHandJointEXT thumbId = XR_HAND_JOINT_THUMB_TIP_EXT;
        constexpr XrHandJointEXT indexId = XR_HAND_JOINT_INDEX_TIP_EXT;
        if (!hand.isActive ||
            !(hand.jointLocations[thumbId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
            !(hand.jointLocations[indexId].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
            Reset();
            return false;
        }
        const Vector3f thumb = OvrFromXr(hand.jointLocations[thumbId].pose.position);
        const Vector3f index = OvrFromXr(hand.jointLocations[indexId].pose.position);
        tip = index;
        const float gap = FingertipSurfaceGap(hand, thumb, index);
        const Vector3f localPinch = Matrix4f(control).Inverted().Transform((thumb + index) * 0.5f);
        if (!dragging) {
            if (gap > 0.004f || (localPinch - handleLocal).Length() > 0.026f)
                return false;
            dragging = true;
        } else if (gap > 0.010f) {
            Reset();
            return false;
        }
        return true;
    }
};
