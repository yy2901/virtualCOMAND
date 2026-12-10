#pragma once

#include "XrPassthrough.h"
#include <algorithm>

// A local tangent estimated only from the four supporting fingertips. No scene/depth API.
struct FingertipSurface {
    bool fitted = false;
    OVR::Posef pose = OVR::Posef::Identity();

    bool Update(const XrHandJointLocationsEXT& hand) {
        using namespace OVR;
        constexpr XrHandJointEXT ids[] = {
            XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_MIDDLE_TIP_EXT,
            XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
        if (!hand.isActive) return fitted = false;
        Vector3f points[4], center(0);
        for (int i = 0; i < 4; ++i) {
            const auto& joint = hand.jointLocations[ids[i]];
            if (!(joint.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT))
                return fitted = false;
            points[i] = OvrFromXr(joint.pose.position);
            center += points[i];
        }
        center *= 0.25f;
        // The thumb and little fingertip span two non-collinear directions
        // around the middle fingertip. Adjacent fingers alone are almost a line.
        Vector3f normal = (points[0] - points[1]).Cross(points[3] - points[1]);
        if (normal.LengthSq() < 1e-7f) return fitted = false;
        normal = normal.Normalized();
        const auto& palmJoint = hand.jointLocations[XR_HAND_JOINT_PALM_EXT];
        if (palmJoint.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) {
            const Vector3f palm = OvrFromXr(palmJoint.pose.position);
            if (normal.Dot(palm - center) < 0) normal = -normal;
        } else if (normal.y < 0) normal = -normal;
        const auto& middleBase = hand.jointLocations[XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT];
        if (!(middleBase.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT))
            return fitted = false;
        Vector3f forward = points[1] - OvrFromXr(middleBase.pose.position);
        forward -= normal * forward.Dot(normal);
        if (forward.LengthSq() < 1e-6f) return fitted = false;
        const Posef candidate(Quatf::LookRotation(forward.Normalized(), normal),
                              center - normal * 0.004f);
        if (fitted && pose.Rotation.Rotate(Vector3f(0, 1, 0)).Dot(normal) > 0.75f &&
            (pose.Translation - candidate.Translation).Length() < 0.10f)
            pose = pose.Lerp(candidate, 0.16f);
        else
            pose = candidate;
        fitted = true;
        return true;
    }
};
