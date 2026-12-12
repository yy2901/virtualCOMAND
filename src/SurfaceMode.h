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
    OVR::Quatf startHand = OVR::Quatf();
    OVR::Quatf startSurface = OVR::Quatf();
    OVR::Posef lastTarget = OVR::Posef::Identity();
    OVR::Vector3f grabLocal;
    OVR::Vector3f tip = OVR::Vector3f(0);
    float radius = 0.008f;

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
        tip = index;
        radius = std::clamp(hand.jointLocations[indexId].radius, 0.004f, 0.015f);
        const Vector3f pinch = (thumb + index) * 0.5f;
        const float separation = (thumb - index).Length();
        const Quatf handRotation = OvrFromXr(hand.jointLocations[palmId].pose.orientation);
        if (!dragging) {
            if (separation > 0.025f ||
                (pinch - Matrix4f(control).Transform(handleLocal)).Length() > 0.032f)
                return false;
            // Preserve the near-edge grab point in the surface plane. The
            // tracked index joint is a sphere center; its radius reaches the
            // physical surface beneath the finger.
            grabLocal = Matrix4f(control).Inverted().Transform(index);
            grabLocal.y = radius;
            startHand = handRotation;
            startSurface = control.Rotation;
            dragging = true;
        } else if (separation > 0.050f) {
            dragging = false;
            control = lastTarget;
            return false;
        }
        const Quatf delta = handRotation * startHand.Inverted();
        const Quatf targetRotation = LevelSurfacePose(
            Posef(delta * startSurface, control.Translation)).Rotation;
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
    float radius = 0.008f;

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
        const float separation = (thumb - index).Length();
        const Vector3f pinch = (thumb + index) * 0.5f;
        if (!dragging) {
            if (separation > 0.025f ||
                (pinch - Matrix4f(control).Transform(handleLocal)).Length() > 0.030f)
                return false;
            dragging = true;
        } else if (separation > 0.050f) {
            Reset();
            return false;
        }
        tip = index;
        radius = std::clamp(hand.jointLocations[indexId].radius, 0.004f, 0.015f);
        return true;
    }
};

struct SurfacePlaneAnchors {
    bool valid[3]{};
    OVR::Vector3f point[3];
    float radius[3]{};

    int Count() const { return int(valid[0]) + int(valid[1]) + int(valid[2]); }

    void Set(int i, const OVR::Vector3f& fingertip, float tipRadius) {
        valid[i] = true;
        point[i] = fingertip;
        radius[i] = std::clamp(tipRadius, 0.004f, 0.015f);
        if (i == 0) valid[1] = valid[2] = false;
    }

    bool Fit(OVR::Posef& surface) const {
        using namespace OVR;
        if (!valid[0] || !valid[1] || !valid[2]) return false;
        const Vector3f ab = point[1] - point[0];
        const Vector3f ac = point[2] - point[0];
        Vector3f normal = ab.Cross(ac);
        const float area = normal.Length();
        if (ab.Length() < 0.040f || ac.Length() < 0.040f ||
            area < 0.0008f || area < ab.Length() * ac.Length() * 0.20f)
            return false;
        normal /= area;
        const Vector3f oldNormal = surface.Rotation.Rotate(Vector3f(0, 1, 0));
        if (normal.Dot(oldNormal) < 0) normal = -normal;
        Vector3f forward = surface.Rotation.Rotate(Vector3f(0, 0, -1));
        forward -= normal * forward.Dot(normal);
        if (forward.LengthSq() < 1e-4f) return false;
        const Vector3f contact = point[0] - normal * radius[0];
        const Vector3f position = surface.Translation +
            normal * normal.Dot(contact - surface.Translation);
        surface = LevelSurfacePose(Posef(
            Quatf::LookRotation(forward.Normalized(), normal), position));
        return true;
    }
};

struct SurfaceResizer {
    bool dragging = false;
    float startSize = 0.0f;
    float startTipZ = 0.0f;
    OVR::Vector3f tip = OVR::Vector3f(0);
    float radius = 0.008f;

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
        tip = index;
        radius = std::clamp(hand.jointLocations[indexId].radius, 0.004f, 0.015f);
        const float separation = (thumb - index).Length();
        const Vector3f tip = Matrix4f(control).Inverted().Transform((thumb + index) * 0.5f);
        if (!dragging) {
            const Vector3f knob(0, 0.025f, halfSize + 0.030f);
            if (separation > 0.025f || (tip - knob).Length() > 0.026f)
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
