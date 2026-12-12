#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include "PlanarTurn.h"

struct ClickwheelInput {
    bool tapped = false;
    int clicks = 0;
    int scrollSteps = 0;
    bool contact = false;

    void Reset();
    void Update(const XrHandJointLocationsEXT& hand, const OVR::Posef& pose,
                XrTime time, float radius);

private:
    PlanarTurn turn;
    bool scrolled = false;
    bool armed = false;
    bool tapEligible = false;
    bool tapCommitted = false;
    float startX = 0.0f, startZ = 0.0f;
    float maxTravel = 0.0f;
    XrTime touchStart = 0;
};
