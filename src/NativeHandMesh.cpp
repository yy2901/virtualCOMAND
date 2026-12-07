#include "NativeHandMesh.h"

#include <algorithm>
#include <cmath>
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
    this->normals.resize(mesh.vertexCountOutput);
    for (const XrVector3f& vertex : vertices)
        bindPositions.emplace_back(vertex.x, vertex.y, vertex.z);
    for (const XrVector3f& normal : normals)
        bindNormals.emplace_back(normal.x, normal.y, normal.z);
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

void NativeHandMesh::Update(const XrHandJointLocationsEXT& joints,
                            const OVR::Posef* dialPose, float dialRadius) {
    snappedFingers = 0;
    visible = loaded && joints.isActive;
    if (!visible) return;
    OVR::Posef visualPoses[XR_HAND_JOINT_COUNT_EXT];
    for (int i = 0; i < XR_HAND_JOINT_COUNT_EXT; ++i) {
        constexpr XrSpaceLocationFlags poseValid =
            XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((joints.jointLocations[i].locationFlags & poseValid) != poseValid) {
            visible = false;
            return;
        }
        visualPoses[i] = OvrFromXr(joints.jointLocations[i].pose);
    }
    if (dialPose && dialRadius > 0.02f) {
        const OVR::Matrix4f dialMatrix(*dialPose);
        const OVR::Matrix4f dialInverse = dialMatrix.Inverted();
        constexpr XrHandJointEXT fingerJoints[5][3] = {
            {XR_HAND_JOINT_THUMB_PROXIMAL_EXT, XR_HAND_JOINT_THUMB_DISTAL_EXT,
             XR_HAND_JOINT_THUMB_TIP_EXT},
            {XR_HAND_JOINT_INDEX_INTERMEDIATE_EXT, XR_HAND_JOINT_INDEX_DISTAL_EXT,
             XR_HAND_JOINT_INDEX_TIP_EXT},
            {XR_HAND_JOINT_MIDDLE_INTERMEDIATE_EXT, XR_HAND_JOINT_MIDDLE_DISTAL_EXT,
             XR_HAND_JOINT_MIDDLE_TIP_EXT},
            {XR_HAND_JOINT_RING_INTERMEDIATE_EXT, XR_HAND_JOINT_RING_DISTAL_EXT,
             XR_HAND_JOINT_RING_TIP_EXT},
            {XR_HAND_JOINT_LITTLE_INTERMEDIATE_EXT, XR_HAND_JOINT_LITTLE_DISTAL_EXT,
             XR_HAND_JOINT_LITTLE_TIP_EXT}};
        // Match the rendered cylinder: its local half-height is 8 mm and its
        // rounded side has an elliptical profile from 0.86R to R.
        constexpr float halfHeight = 0.008f;
        for (const auto& finger : fingerJoints) {
            const OVR::Vector3f tip = dialInverse.Transform(
                visualPoses[finger[2]].Translation);
            const float radial = std::hypot(tip.x, tip.z);
            if (std::fabs(tip.y) > halfHeight) {
                continue;
            }
            const float vertical = tip.y / halfHeight;
            const float edgeRadius = dialRadius *
                (0.86f + 0.14f * std::sqrt(std::max(0.0f, 1.0f - vertical * vertical)));
            if (radial >= edgeRadius) continue;

            OVR::Vector3f direction(tip.x, 0, tip.z);
            if (radial < 0.002f) {
                const OVR::Vector3f distal = dialInverse.Transform(
                    visualPoses[finger[1]].Translation);
                direction = OVR::Vector3f(distal.x, 0, distal.z);
            }
            if (direction.LengthSq() < 1e-8f) continue;
            direction = direction.Normalized();
            // OpenXR's joint radius approximates the distance to the skin.
            // Keep the fingertip center one radius outside the dial surface.
            const float tipRadius = std::clamp(
                joints.jointLocations[finger[2]].radius, 0.003f, 0.015f);
            const float contactRadius = edgeRadius + tipRadius + 0.001f;
            const OVR::Vector3f target = dialMatrix.Transform(
                OVR::Vector3f(direction.x * contactRadius,
                              tip.y, direction.z * contactRadius));
            const OVR::Vector3f delta = target - visualPoses[finger[2]].Translation;
            visualPoses[finger[0]].Translation += delta * 0.20f;
            visualPoses[finger[1]].Translation += delta * 0.55f;
            visualPoses[finger[2]].Translation += delta;
            ++snappedFingers;
        }
    }
    OVR::Matrix4f skin[XR_HAND_JOINT_COUNT_EXT];
    for (int i = 0; i < XR_HAND_JOINT_COUNT_EXT; ++i) {
        skin[i] = OVR::Matrix4f(visualPoses[i]) * inverseBind[i];
    }
    for (size_t i = 0; i < positions.size(); ++i) {
        const XrVector4sFB& bones = blendIndices[i];
        const XrVector4f& weights = blendWeights[i];
        const int ids[4] = {bones.x, bones.y, bones.z, bones.w};
        const float influence[4] = {weights.x, weights.y, weights.z, weights.w};
        OVR::Vector3f result(0);
        OVR::Vector3f normalResult(0);
        float total = 0;
        for (int k = 0; k < 4; ++k) {
            if (influence[k] <= 0 || ids[k] < 0 || ids[k] >= XR_HAND_JOINT_COUNT_EXT) continue;
            result += skin[ids[k]].Transform(bindPositions[i]) * influence[k];
            const auto& m = skin[ids[k]].M;
            const OVR::Vector3f& n = bindNormals[i];
            normalResult += OVR::Vector3f(
                m[0][0] * n.x + m[0][1] * n.y + m[0][2] * n.z,
                m[1][0] * n.x + m[1][1] * n.y + m[1][2] * n.z,
                m[2][0] * n.x + m[2][1] * n.y + m[2][2] * n.z) * influence[k];
            total += influence[k];
        }
        positions[i] = total > 0 ? result * (1.0f / total) : bindPositions[i];
        normals[i] = normalResult.LengthSq() > 1e-8f
            ? normalResult.Normalized() : bindNormals[i];
    }
}
