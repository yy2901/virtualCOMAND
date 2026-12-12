#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"

// Thin DJ-style knob: only the right thumb and index fingertip participate.
struct ThumbIndexDialInput {
    bool tracked = false;
    bool placed = false;
    bool touching = false;
    bool rotating = false;
    bool pressing = false;
    int fingersInDial = 0;
    int pressCount = 0;
    int rotationSteps = 0;
    int tilt = 0; // -1/+1 left/right, -2/+2 back/forward
    float displacementX = 0.0f;
    float displacementForward = 0.0f;
    float rotationDegrees = 0.0f;
    OVR::Posef pose = OVR::Posef::Identity();
    float radius = 0.047f;

    void Update(const XrHandJointLocationsEXT& hand, XrTime time,
                const OVR::Posef& surfacePose, bool surfaceAvailable);
    void ResetContact();

private:
    OVR::Vector3f contactMidpoint;
    OVR::Vector3f lastMidpoint;
    OVR::Vector3f lastPinchAxis;
    XrTime lastTime = 0;
    XrTime lastPressTime = 0;
    float remainingDegrees = 0.0f;
};
