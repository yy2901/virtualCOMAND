#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "HandPose.h"

struct TouchpadInput {
    bool contact = false;
    bool tapped = false;
    int horizontalSteps = 0;
    int verticalSteps = 0;
    int swipeHorizontalSteps = 0;
    int swipeVerticalSteps = 0;
    int taps = 0;

    void Reset();
    void Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& pose,
                XrTime time, float halfExtent, bool onPalm);

private:
    HandPose::Classifier handPose;
    bool moved = false;
    bool sliding = false;
    bool armed = false;
    bool tapEligible = false;
    float startX = 0.0f;
    float startZ = 0.0f;
    float stepX = 0.0f;
    float stepZ = 0.0f;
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
