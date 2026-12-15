#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "DialPhysics.h"

// Place from the plane fitted to five fingertips. The placed dial is a
// physical knob: hand joint spheres collide with it to turn it (detents),
// press it and slide it in four directions. A rendered hand pressing from
// above stops on the cap.
struct NativeDialInput {
    bool tracked = false;
    bool flatHand = false;
    int tipCount = 0;
    int straightFingers = 0;
    float holdProgress = 0.0f;
    float planeErrorMm = 0.0f;
    bool placed = false;
    int contacts = 0;
    bool collisionLive = false;
    int rotationSteps = 0;
    float rotationDegrees = 0.0f;
    float pressMm = 0.0f;
    float slideMm = 0.0f;
    OVR::Posef pose = OVR::Posef::Identity();     // fixed base
    OVR::Posef bodyPose = OVR::Posef::Identity(); // pressed, slid and turned
    float radius = 0.035f; // fixed 7 cm diameter

    // Per-frame events, matching ClickwheelInput conventions.
    int scrollSteps = 0;
    int slideHorizontalSteps = 0;
    int slideVerticalSteps = 0;
    bool pressed = false;
    int presses = 0;
    int slides = 0;

    // Rendered hand joints, lifted onto the cap; valid when visualAdjusted.
    bool visualAdjusted = false;
    XrHandJointLocationEXT visualJoints[XR_HAND_JOINT_COUNT_EXT]{};

    void Update(const XrHandJointLocationsEXT& hand, XrTime time);
    // The plane is fitted once; RESET hides the dial and fits it again.
    void RequestPlacement();

private:
    bool armed = true;
    bool placementEnabled = true;
    XrTime stableSince = 0;
    XrTime lastTime = 0;
    OVR::Vector3f stableCenter;
    OVR::Vector3f stableNormal;
    OVR::Vector3f stableForward;
    DialPhysics::Knob knob;
    void UpdateKnob(const XrHandJointLocationsEXT& hand, float dt);
};
