#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "HandPose.h"
#include "PlanarTurn.h"

struct ClickwheelInput {
    bool tapped = false;
    int clicks = 0;
    int scrollSteps = 0;
    int horizontalSteps = 0;
    int verticalSteps = 0;
    bool contact = false;

    void Reset();
    void Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& pose,
                XrTime time, float radius, bool onPalm);

private:
    HandPose::Classifier handPose;
    PlanarTurn turn;
    bool scrolled = false;
    bool sliding = false;
    bool armed = false;
    bool tapEligible = false;
    float startX = 0.0f, startZ = 0.0f;
    float maxTravel = 0.0f;
    float startY = 0.0f;
    float lowestY = 0.0f;
    bool pressed = false;
    bool multiGesture = false;
    bool multiSwipeDone = false;
    unsigned multiFingerMask = 0;
    unsigned fingerContactMask = 0;
    float multiStartX = 0.0f, multiStartZ = 0.0f;
    XrTime touchStart = 0;
    XrTime lastTapTime = 0;
};
