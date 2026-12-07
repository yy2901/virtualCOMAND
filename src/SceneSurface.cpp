#include "SceneSurface.h"

#include <cmath>
#include <limits>

#if defined(ANDROID)
#include <android/log.h>
#define SURFACE_LOG(...) __android_log_print(ANDROID_LOG_INFO, "SceneSurface", __VA_ARGS__)
#else
#define SURFACE_LOG(...)
#endif

bool SceneSurface::Initialize(XrInstance instance, XrSession newSession) {
    session = newSession;
    auto get = [&](const char* name, PFN_xrVoidFunction* function) {
        return XR_SUCCEEDED(xrGetInstanceProcAddr(instance, name, function)) &&
               *function != nullptr;
    };
    available =
        get("xrQuerySpacesFB", reinterpret_cast<PFN_xrVoidFunction*>(&querySpaces)) &&
        get("xrRetrieveSpaceQueryResultsFB", reinterpret_cast<PFN_xrVoidFunction*>(&retrieveResults)) &&
        get("xrGetSpaceBoundingBox2DFB", reinterpret_cast<PFN_xrVoidFunction*>(&getBounds)) &&
        get("xrGetSpaceComponentStatusFB", reinterpret_cast<PFN_xrVoidFunction*>(&getStatus)) &&
        get("xrSetSpaceComponentStatusFB", reinterpret_cast<PFN_xrVoidFunction*>(&setStatus));
    return available;
}

void SceneSurface::RequestQuery(XrTime time) {
    if (!available || querying || !planes.empty() ||
        (lastQueryTime != 0 && time - lastQueryTime < 5000000000LL)) return;
    lastQueryTime = time;
    XrSpaceStorageLocationFilterInfoFB storage{
        XR_TYPE_SPACE_STORAGE_LOCATION_FILTER_INFO_FB, nullptr,
        XR_SPACE_STORAGE_LOCATION_LOCAL_FB};
    XrSpaceComponentFilterInfoFB bounded{
        XR_TYPE_SPACE_COMPONENT_FILTER_INFO_FB, &storage,
        XR_SPACE_COMPONENT_TYPE_BOUNDED_2D_FB};
    XrSpaceQueryInfoFB query{
        XR_TYPE_SPACE_QUERY_INFO_FB, nullptr, XR_SPACE_QUERY_ACTION_LOAD_FB,
        256, 0, reinterpret_cast<XrSpaceFilterInfoBaseHeaderFB*>(&bounded), nullptr};
    XrAsyncRequestIdFB requestId = 0;
    const XrResult result = querySpaces(session,
        reinterpret_cast<XrSpaceQueryInfoBaseHeaderFB*>(&query), &requestId);
    querying = XR_SUCCEEDED(result);
    SURFACE_LOG("Plane query result=%d", result);
}

void SceneSurface::HandleEvent(const XrEventDataBaseHeader* event) {
    if (!available) return;
    if (event->type == XR_TYPE_EVENT_DATA_SPACE_QUERY_RESULTS_AVAILABLE_FB) {
        const auto* resultEvent =
            reinterpret_cast<const XrEventDataSpaceQueryResultsAvailableFB*>(event);
        XrSpaceQueryResultsFB result{XR_TYPE_SPACE_QUERY_RESULTS_FB};
        const XrResult countResult =
            retrieveResults(session, resultEvent->requestId, &result);
        if (XR_FAILED(countResult)) {
            SURFACE_LOG("Plane result count failed=%d", countResult);
            return;
        }
        SURFACE_LOG("Plane query returned %u candidates", result.resultCountOutput);
        if (result.resultCountOutput == 0) return;
        std::vector<XrSpaceQueryResultFB> entries(result.resultCountOutput);
        result.resultCapacityInput = static_cast<uint32_t>(entries.size());
        result.results = entries.data();
        const XrResult retrieveResult =
            retrieveResults(session, resultEvent->requestId, &result);
        if (XR_FAILED(retrieveResult)) {
            SURFACE_LOG("Plane result retrieval failed=%d", retrieveResult);
            return;
        }
        for (uint32_t i = 0; i < result.resultCountOutput; ++i) {
            Plane plane;
            plane.space = entries[i].space;
            planes.push_back(plane);
        }
    } else if (event->type == XR_TYPE_EVENT_DATA_SPACE_QUERY_COMPLETE_FB) {
        const auto* completed =
            reinterpret_cast<const XrEventDataSpaceQueryCompleteFB*>(event);
        SURFACE_LOG("Plane query completed result=%d", completed->result);
        querying = false;
    }
}

bool SceneSurface::Fit(XrSpace baseSpace, XrTime time,
                       const OVR::Posef& handPose, float wheelRadius,
                       OVR::Posef& fittedPose) {
    if (!available) return false;
    float bestScore = std::numeric_limits<float>::infinity();
    bool found = false;
    XrSpace bestPlane = XR_NULL_HANDLE;
    for (Plane& plane : planes) {
        if (!plane.boundsReady) {
            XrSpaceComponentStatusFB bounded{XR_TYPE_SPACE_COMPONENT_STATUS_FB};
            if (XR_FAILED(getStatus(plane.space, XR_SPACE_COMPONENT_TYPE_BOUNDED_2D_FB,
                                    &bounded)) || !bounded.enabled ||
                XR_FAILED(getBounds(session, plane.space, &plane.bounds))) continue;
            plane.boundsReady = true;
        }
        if (!plane.locatableReady) {
            XrSpaceComponentStatusFB locatable{XR_TYPE_SPACE_COMPONENT_STATUS_FB};
            if (XR_FAILED(getStatus(plane.space, XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB,
                                    &locatable))) continue;
            if (locatable.enabled) plane.locatableReady = true;
        }
        if (!plane.locatableReady) {
            if (!plane.locatableRequested) {
                XrSpaceComponentStatusSetInfoFB enable{
                    XR_TYPE_SPACE_COMPONENT_STATUS_SET_INFO_FB, nullptr,
                    XR_SPACE_COMPONENT_TYPE_LOCATABLE_FB, XR_TRUE, 0};
                XrAsyncRequestIdFB requestId = 0;
                const XrResult result = setStatus(plane.space, &enable, &requestId);
                plane.locatableRequested = XR_SUCCEEDED(result) ||
                    result == XR_ERROR_SPACE_COMPONENT_STATUS_ALREADY_SET_FB;
            }
            continue;
        }
        const XrRect2Df& bounds = plane.bounds;
        XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
        constexpr XrSpaceLocationFlags valid =
            XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (XR_FAILED(xrLocateSpace(plane.space, baseSpace, time, &location)) ||
            (location.locationFlags & valid) != valid) continue;
        const OVR::Posef anchor = OvrFromXr(location.pose);
        OVR::Vector3f normal = anchor.Rotation.Rotate(OVR::Vector3f(0, 0, 1));
        if (std::fabs(normal.y) < 0.85f) continue;
        if (normal.y < 0) normal = -normal;
        const OVR::Vector3f local =
            OVR::Matrix4f(anchor).Inverted().Transform(handPose.Translation);
        const float inset = wheelRadius + 0.01f;
        if (local.x < bounds.offset.x + inset ||
            local.x > bounds.offset.x + bounds.extent.width - inset ||
            local.y < bounds.offset.y + inset ||
            local.y > bounds.offset.y + bounds.extent.height - inset) continue;
        const float distance = std::fabs(local.z);
        const float score = distance - (plane.space == selectedPlane ? 0.05f : 0.0f);
        if (distance > 0.35f || score >= bestScore) continue;
        OVR::Vector3f forward = handPose.Rotation.Rotate(OVR::Vector3f(0, 0, 1));
        forward -= normal * forward.Dot(normal);
        if (forward.LengthSq() < 1e-6f) continue;
        forward = forward.Normalized();
        const OVR::Vector3f surface = OVR::Matrix4f(anchor).Transform(
            OVR::Vector3f(local.x, local.y, 0));
        fittedPose = OVR::Posef(OVR::Quatf::LookRotation(forward, normal),
                                surface + normal * 0.003f);
        bestScore = score;
        bestPlane = plane.space;
        found = true;
    }
    const XrSpace previous = selectedPlane;
    selectedPlane = found ? bestPlane : XR_NULL_HANDLE;
    if (selectedPlane != previous)
        SURFACE_LOG("Plane selection %s", found ? "fitted" : "none");
    return found;
}

void SceneSurface::Shutdown() {
    for (const Plane& plane : planes)
        if (plane.space != XR_NULL_HANDLE) xrDestroySpace(plane.space);
    planes.clear();
    available = false;
    querying = false;
    selectedPlane = XR_NULL_HANDLE;
}
