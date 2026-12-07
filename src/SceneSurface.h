#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"

#include <vector>

// Finds a previously captured horizontal Scene plane near the hand placement.
// The Scene Model is supplied by Quest Space Setup; it is not camera depth.
class SceneSurface {
public:
    bool Initialize(XrInstance instance, XrSession session);
    void RequestQuery(XrTime time);
    void HandleEvent(const XrEventDataBaseHeader* event);
    bool Fit(XrSpace baseSpace, XrTime time, const OVR::Posef& handPose,
             float wheelRadius, OVR::Posef& fittedPose);
    void Shutdown();

    bool Available() const { return available; }
    int PlaneCount() const { return static_cast<int>(planes.size()); }

private:
    struct Plane {
        XrSpace space = XR_NULL_HANDLE;
        bool locatableRequested = false;
        bool locatableReady = false;
        bool boundsReady = false;
        XrRect2Df bounds{};
    };
    XrSession session = XR_NULL_HANDLE;
    bool available = false;
    bool querying = false;
    XrSpace selectedPlane = XR_NULL_HANDLE;
    XrTime lastQueryTime = 0;
    std::vector<Plane> planes;
    PFN_xrQuerySpacesFB querySpaces = nullptr;
    PFN_xrRetrieveSpaceQueryResultsFB retrieveResults = nullptr;
    PFN_xrGetSpaceBoundingBox2DFB getBounds = nullptr;
    PFN_xrGetSpaceComponentStatusFB getStatus = nullptr;
    PFN_xrSetSpaceComponentStatusFB setStatus = nullptr;
};
