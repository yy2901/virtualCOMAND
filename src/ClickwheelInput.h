#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "ClickwheelMath.h"

struct ClickwheelInput {
    WheelZone tap = WheelZone::None;
    WheelZone lastTap = WheelZone::None;
    int clicks = 0;
    int scrollSteps = 0;
    bool contact = false;

    void Reset();
    void Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& pose,
                float radius, XrTime time);

private:
    bool armed = false;
    bool ringActive = false;
    float previousX = 0.0f;
    float previousZ = 0.0f;
    float previousY = 0.0f;
    bool hadPrevious = false;
    float remainingDegrees = 0.0f;
    XrTime lastTapTime = 0;
};

const char* WheelZoneName(WheelZone zone);
