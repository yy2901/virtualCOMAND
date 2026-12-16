#pragma once

#include "XrPassthrough.h"
#include "HandPose.h"

static_assert(XR_HAND_JOINT_COUNT_EXT == HandPose::kJointCount, "joint layout");
static_assert(XR_HAND_JOINT_WRIST_EXT == HandPose::kWrist, "joint layout");
static_assert(XR_HAND_JOINT_THUMB_TIP_EXT == HandPose::kThumbTip, "joint layout");
static_assert(XR_HAND_JOINT_INDEX_METACARPAL_EXT == 6 &&
              XR_HAND_JOINT_MIDDLE_METACARPAL_EXT == 11 &&
              XR_HAND_JOINT_RING_METACARPAL_EXT == 16 &&
              XR_HAND_JOINT_LITTLE_METACARPAL_EXT == 21, "joint layout");

inline HandPose::Shape ClassifyHand(HandPose::Classifier& classifier,
                                    const XrHandJointLocationsEXT& hand) {
    HandPose::V3 joints[HandPose::kJointCount];
    bool valid = hand.isActive && hand.jointCount >= XR_HAND_JOINT_COUNT_EXT;
    for (int i = 1; valid && i < HandPose::kJointCount; ++i) {
        const auto& joint = hand.jointLocations[i];
        valid = (joint.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
        joints[i] = {joint.pose.position.x, joint.pose.position.y, joint.pose.position.z};
    }
    return classifier.Update(joints, valid);
}
