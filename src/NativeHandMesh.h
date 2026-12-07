#pragma once

#if defined(ANDROID)
#include <jni.h>
#endif
#include "XrPassthrough.h"
#include <vector>
#include <cstdint>

// The runtime supplies a bind-pose mesh. Skin it against the tracked joint poses.
struct NativeHandMesh {
    bool loaded = false;
    bool visible = false;
    int snappedFingers = 0;
    std::vector<OVR::Vector3f> positions;
    std::vector<OVR::Vector3f> normals;
    std::vector<uint16_t> indices;

    bool Load(XrHandTrackerEXT tracker, PFN_xrGetHandMeshFB getHandMesh);
    void Update(const XrHandJointLocationsEXT& joints,
                const OVR::Posef* dialPose, float dialRadius);

private:
    std::vector<OVR::Vector3f> bindPositions;
    std::vector<OVR::Vector3f> bindNormals;
    std::vector<XrVector4sFB> blendIndices;
    std::vector<XrVector4f> blendWeights;
    std::vector<OVR::Matrix4f> inverseBind;
};
