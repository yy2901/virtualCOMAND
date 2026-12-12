#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"

struct TouchpadInput {
    bool contact = false;
    bool tapped = false;
    int horizontalSteps = 0;
    int verticalSteps = 0;
    int taps = 0;

    void Reset();
    void Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& pose,
                XrTime time, float halfExtent);

private:
    bool moved = false;
    bool armed = false;
    bool tapEligible = false;
    bool tapCommitted = false;
    float startX = 0.0f;
    float startZ = 0.0f;
    float stepX = 0.0f;
    float stepZ = 0.0f;
    float maxTravel = 0.0f;
    XrTime touchStart = 0;
};
