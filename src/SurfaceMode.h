#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include <algorithm>
#include <cmath>

enum class SurfaceMode : int {
    OriginalDial = 0,
    DialHandle = 1, DialPalm = 2,
    WheelHandle = 3, WheelPalm = 4,
    PadHandle = 5, PadPalm = 6,
    MetaDpad = 7,
};

inline bool IsPalmMode(SurfaceMode mode) {
    return mode == SurfaceMode::DialPalm || mode == SurfaceMode::WheelPalm ||
           mode == SurfaceMode::PadPalm;
}
inline bool IsDialMode(SurfaceMode mode) {
    return mode == SurfaceMode::DialHandle || mode == SurfaceMode::DialPalm;
}
inline bool IsWheelMode(SurfaceMode mode) {
    return mode == SurfaceMode::WheelHandle || mode == SurfaceMode::WheelPalm;
}
inline bool IsPadMode(SurfaceMode mode) {
    return mode == SurfaceMode::PadHandle || mode == SurfaceMode::PadPalm;
}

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

struct LeftHandMenuGesture {
    XrTime stableSince = 0;
    bool armed = true;

    bool Update(const XrHandJointLocationsEXT& hand, const OVR::Vector3f& head,
                const OVR::Vector3f& headForward, XrTime time,
                XrTime holdDuration = 1000000000LL) {
        using namespace OVR;
        bool ready = hand.isActive != XR_FALSE;
        constexpr XrHandJointEXT palmId = XR_HAND_JOINT_PALM_EXT;
        if (ready) ready =
            (hand.jointLocations[palmId].locationFlags &
             (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) ==
            (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
        if (ready) {
            const Posef palmPose = OvrFromXr(hand.jointLocations[palmId].pose);
            const Vector3f toHead = head - palmPose.Translation;
            const float distance = toHead.Length();
            const Vector3f palmFront = palmPose.Rotation.Rotate(Vector3f(0, -1, 0));
            ready = distance > 0.20f && distance < 0.85f &&
                    palmFront.Dot(toHead / distance) > 0.65f &&
                    headForward.Dot(-toHead / distance) > 0.35f;
            constexpr XrHandJointEXT proximal[] = {
                XR_HAND_JOINT_THUMB_PROXIMAL_EXT, XR_HAND_JOINT_INDEX_PROXIMAL_EXT,
                XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT, XR_HAND_JOINT_RING_PROXIMAL_EXT,
                XR_HAND_JOINT_LITTLE_PROXIMAL_EXT};
            constexpr XrHandJointEXT distal[] = {
                XR_HAND_JOINT_THUMB_DISTAL_EXT, XR_HAND_JOINT_INDEX_DISTAL_EXT,
                XR_HAND_JOINT_MIDDLE_DISTAL_EXT, XR_HAND_JOINT_RING_DISTAL_EXT,
                XR_HAND_JOINT_LITTLE_DISTAL_EXT};
            constexpr XrHandJointEXT tip[] = {
                XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
                XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT,
                XR_HAND_JOINT_LITTLE_TIP_EXT};
            for (int i = 0; ready && i < 5; ++i) {
                if (!(hand.jointLocations[proximal[i]].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
                    !(hand.jointLocations[distal[i]].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) ||
                    !(hand.jointLocations[tip[i]].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
                    ready = false;
                    break;
                }
                const Vector3f p = OvrFromXr(hand.jointLocations[proximal[i]].pose.position);
                const Vector3f d = OvrFromXr(hand.jointLocations[distal[i]].pose.position);
                const Vector3f t = OvrFromXr(hand.jointLocations[tip[i]].pose.position);
                const Vector3f a = d - p, b = t - d;
                ready = a.LengthSq() > 1e-6f && b.LengthSq() > 1e-6f &&
                        a.Normalized().Dot(b.Normalized()) > (i == 0 ? 0.65f : 0.78f) &&
                        (t - palmPose.Translation).Length() >
                            (p - palmPose.Translation).Length() + (i == 0 ? 0.015f : 0.028f);
            }
        }
        if (!ready) {
            stableSince = 0;
            armed = true;
            return false;
        }
        if (!stableSince) stableSince = time;
        if (armed && time - stableSince >= holdDuration) {
            armed = false;
            return true;
        }
        return false;
    }
};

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
        if (tracked && pose.Rotation.Rotate(Vector3f(0, 1, 0)).Dot(normal) > 0.5f &&
            (pose.Translation - candidate.Translation).Length() < 0.12f)
            pose = pose.Lerp(candidate, 0.32f);
        else
            pose = candidate;
        return tracked = true;
    }
};

struct HandleManipulator {
    bool dragging = false;
    OVR::Posef startHand = OVR::Posef::Identity();
    OVR::Posef startControl = OVR::Posef::Identity();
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
        const float separation = (thumb - index).Length();
        const Posef handPose = OvrFromXr(hand.jointLocations[palmId].pose);
        if (!dragging) {
            if (separation > 0.025f ||
                (pinch - Matrix4f(control).Transform(handleLocal)).Length() > 0.065f)
                return false;
            startHand = handPose;
            startControl = control;
            grabLocal = Matrix4f(control).Inverted().Transform(pinch);
            dragging = true;
        } else if (separation > 0.050f) {
            dragging = false;
            return false;
        }
        const Quatf delta = handPose.Rotation * startHand.Rotation.Inverted();
        const Quatf targetRotation = delta * startControl.Rotation;
        const Vector3f targetPosition = pinch - targetRotation.Rotate(grabLocal);
        const Posef target(targetRotation, targetPosition);
        if ((control.Translation - targetPosition).Length() < 0.10f)
            control = control.Lerp(target, 0.25f);
        else
            control = target;
        return true;
    }
};

struct SurfaceResizer {
    bool dragging = false;
    float startSize = 0.0f;
    float startTipZ = 0.0f;

    void Reset() { dragging = false; }

    bool Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& control,
                float& halfSize) {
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
        const float separation = (thumb - index).Length();
        const Vector3f tip = Matrix4f(control).Inverted().Transform((thumb + index) * 0.5f);
        if (!dragging) {
            const Vector3f knob(0, 0.025f, halfSize + 0.030f);
            if (separation > 0.025f || (tip - knob).Length() > 0.040f)
                return false;
            startSize = halfSize;
            startTipZ = tip.z;
            dragging = true;
        } else if (separation > 0.050f) {
            Reset();
            return false;
        }
        const float target = std::clamp(startSize + tip.z - startTipZ, 0.025f, 0.20f);
        if (std::fabs(target - halfSize) > 0.002f)
            halfSize = halfSize * 0.75f + target * 0.25f;
        return true;
    }
};
