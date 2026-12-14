#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "DialGesture.h"

// Place from the plane fitted to five fingertips. Touching fingertips turn the
// dial; Wheel/Pad-style multi-finger swipes and single index taps replace the
// former tilt and press detection.
struct NativeDialInput {
    bool tracked = false;
    bool flatHand = false;
    int tipCount = 0;
    int straightFingers = 0;
    float holdProgress = 0.0f;
    float planeErrorMm = 0.0f;
    bool placed = false;
    bool rotating = false;
    int fingersInDial = 0;
    int rotationSteps = 0;
    float rotationDegrees = 0.0f;
    OVR::Posef pose = OVR::Posef::Identity();
    float radius = 0.070f;

    // Per-frame events, matching ClickwheelInput/TouchpadInput conventions.
    int scrollSteps = 0;
    int swipeHorizontalSteps = 0;
    int swipeVerticalSteps = 0;
    bool tapped = false;
    int taps = 0;
    int swipes = 0;

    void Update(const XrHandJointLocationsEXT& hand, XrTime time);

private:
    bool armed = true;
    XrTime stableSince = 0;
    OVR::Vector3f stableCenter;
    OVR::Vector3f stableNormal;
    OVR::Vector3f stableForward;
    float stableRadius = 0.070f;
    DialGesture gesture;
    uint32_t fingersInDialMask = 0;
    bool tapContact = false;
    bool tapArmed = true;
    bool tapEligible = false;
    bool multiGesture = false;
    float tapStartX = 0.0f, tapStartZ = 0.0f;
    float tapStartY = 0.0f, tapLowestY = 0.0f;
    float tapMaxTravel = 0.0f;
    bool tapPressed = false;
    XrTime tapStart = 0;
    XrTime lastTapTime = 0;
    void ResetContact();
    void UpdateContact(const XrHandJointLocationsEXT& hand, XrTime time);
};
