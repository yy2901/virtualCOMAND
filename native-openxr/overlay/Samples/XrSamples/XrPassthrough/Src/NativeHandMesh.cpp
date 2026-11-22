#include "NativeHandMesh.h"

#include <limits>

bool NativeHandMesh::Load(XrHandTrackerEXT tracker, PFN_xrGetHandMeshFB getHandMesh) {
    if (!getHandMesh || tracker == XR_NULL_HANDLE) return false;
    XrHandTrackingMeshFB mesh{XR_TYPE_HAND_TRACKING_MESH_FB};
    if (XR_FAILED(getHandMesh(tracker, &mesh)) ||
        mesh.jointCountOutput < XR_HAND_JOINT_COUNT_EXT ||
        mesh.vertexCountOutput == 0 || mesh.indexCountOutput == 0 ||
        mesh.vertexCountOutput > std::numeric_limits<uint16_t>::max()) return false;

    std::vector<XrPosef> bindPoses(mesh.jointCountOutput);
    std::vector<float> radii(mesh.jointCountOutput);
    std::vector<XrHandJointEXT> parents(mesh.jointCountOutput);
    std::vector<XrVector3f> vertices(mesh.vertexCountOutput);
    std::vector<XrVector3f> normals(mesh.vertexCountOutput);
    std::vector<XrVector2f> uvs(mesh.vertexCountOutput);
    blendIndices.resize(mesh.vertexCountOutput);
    blendWeights.resize(mesh.vertexCountOutput);
    std::vector<int16_t> meshIndices(mesh.indexCountOutput);
    mesh.jointCapacityInput = mesh.jointCountOutput;
    mesh.vertexCapacityInput = mesh.vertexCountOutput;
    mesh.indexCapacityInput = mesh.indexCountOutput;
    mesh.jointBindPoses = bindPoses.data();
    mesh.jointRadii = radii.data();
    mesh.jointParents = parents.data();
    mesh.vertexPositions = vertices.data();
    mesh.vertexNormals = normals.data();
    mesh.vertexUVs = uvs.data();
    mesh.vertexBlendIndices = blendIndices.data();
    mesh.vertexBlendWeights = blendWeights.data();
    mesh.indices = meshIndices.data();
    if (XR_FAILED(getHandMesh(tracker, &mesh))) return false;

    bindPositions.reserve(mesh.vertexCountOutput);
    positions.resize(mesh.vertexCountOutput);
    for (const XrVector3f& vertex : vertices)
        bindPositions.emplace_back(vertex.x, vertex.y, vertex.z);
    inverseBind.reserve(mesh.jointCountOutput);
    for (const XrPosef& pose : bindPoses)
        inverseBind.push_back(OVR::Matrix4f(OvrFromXr(pose)).Inverted());
    indices.reserve(mesh.indexCountOutput);
    for (int16_t index : meshIndices) {
        const uint16_t vertexIndex = static_cast<uint16_t>(index);
        if (vertexIndex >= mesh.vertexCountOutput) return false;
        indices.push_back(vertexIndex);
    }
    loaded = true;
    return true;
}

void NativeHandMesh::Update(const XrHandJointLocationsEXT& joints) {
    visible = loaded && joints.isActive;
    if (!visible) return;
    OVR::Matrix4f skin[XR_HAND_JOINT_COUNT_EXT];
    for (int i = 0; i < XR_HAND_JOINT_COUNT_EXT; ++i) {
        constexpr XrSpaceLocationFlags poseValid =
            XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((joints.jointLocations[i].locationFlags & poseValid) != poseValid) {
            visible = false;
            return;
        }
        skin[i] = OVR::Matrix4f(OvrFromXr(joints.jointLocations[i].pose)) * inverseBind[i];
    }
    for (size_t i = 0; i < positions.size(); ++i) {
        const XrVector4sFB& bones = blendIndices[i];
        const XrVector4f& weights = blendWeights[i];
        const int ids[4] = {bones.x, bones.y, bones.z, bones.w};
        const float influence[4] = {weights.x, weights.y, weights.z, weights.w};
        OVR::Vector3f result(0);
        float total = 0;
        for (int k = 0; k < 4; ++k) {
            if (influence[k] <= 0 || ids[k] < 0 || ids[k] >= XR_HAND_JOINT_COUNT_EXT) continue;
            result += skin[ids[k]].Transform(bindPositions[i]) * influence[k];
            total += influence[k];
        }
        positions[i] = total > 0 ? result * (1.0f / total) : bindPositions[i];
    }
}
