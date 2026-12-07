#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "FingerRotation.h"

// Place from the plane fitted to five fingertips; use palm joints only for contact input.
struct NativeDialInput {
    bool tracked = false;
    bool flatHand = false;
    int tipCount = 0;
    int straightFingers = 0;
    float holdProgress = 0.0f;
    float planeErrorMm = 0.0f;
    bool placed = false;
    bool touching = false;
    bool rotating = false;
    int fingersInDial = 0;
    bool pressing = false;
    int pressCount = 0;
    int rotationSteps = 0;
    int tilt = 0; // -1/+1 horizontal, -2/+2 forward/back
    float displacementX = 0.0f;
    float displacementForward = 0.0f;
    float rotationDegrees = 0.0f;
    OVR::Posef pose = OVR::Posef::Identity();
    float radius = 0.055f;

    void Update(const XrHandJointLocationsEXT& hand, XrTime time);

private:
    bool armed = true;
    XrTime stableSince = 0;
    OVR::Vector3f stableCenter;
    OVR::Vector3f stableNormal;
    OVR::Vector3f stableForward;
    float stableRadius = 0.055f;
    OVR::Vector3f contactPalm;
    OVR::Vector3f lastPalm;
    XrTime lastPalmTime = 0;
    XrTime lastPressTime = 0;
    float filteredDownSpeed = 0.0f;
    float downTravel = 0.0f;
    FingerRotation fingerRotation;
    uint32_t fingersInDialMask = 0;
    void Release();
    void UpdateFingerRotation(const XrHandJointLocationsEXT& hand);
};
