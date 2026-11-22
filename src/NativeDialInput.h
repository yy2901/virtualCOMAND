#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"

// Place from the plane fitted to five fingertips; use palm joints only for contact input.
struct NativeDialInput {
    bool tracked = false;
    bool flatHand = false;
    int tipCount = 0;
    float holdProgress = 0.0f;
    float planeErrorMm = 0.0f;
    bool placed = false;
    bool touching = false;
    bool pressing = false;
    int rotationSteps = 0;
    int tilt = 0; // -1/+1 horizontal, -2/+2 forward/back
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
    OVR::Vector3f contactHeading;
    float lastAngle = 0.0f;
    float accumulatedAngle = 0.0f;
    int lastContactStep = 0;
    void Release();
};
