#include "NativeDialInput.h"

#include <cmath>
#include <algorithm>

namespace {
using OVR::Vector3f;
constexpr float kPi = 3.14159265358979323846f;

bool Valid(const XrHandJointLocationsEXT& hand, XrHandJointEXT joint) {
    return hand.isActive &&
        (hand.jointLocations[joint].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
}

Vector3f Point(const XrHandJointLocationsEXT& hand, XrHandJointEXT joint) {
    return OvrFromXr(hand.jointLocations[joint].pose.position);
}

Vector3f ProjectOnPlane(const Vector3f& value, const Vector3f& normal) {
    return value - normal * value.Dot(normal);
}

bool FingerExtended(const XrHandJointLocationsEXT& hand, XrHandJointEXT a,
                    XrHandJointEXT b, XrHandJointEXT c, XrHandJointEXT tip,
                    float minRatio, float minOutward) {
    if (!Valid(hand, a) || !Valid(hand, b) || !Valid(hand, c) ||
        !Valid(hand, tip) || !Valid(hand, XR_HAND_JOINT_PALM_EXT)) return false;
    const Vector3f p0 = Point(hand, a), p1 = Point(hand, b);
    const Vector3f p2 = Point(hand, c), p3 = Point(hand, tip);
    const float path = (p1-p0).Length() + (p2-p1).Length() + (p3-p2).Length();
    if (path < 0.01f) return false;
    const Vector3f reach = p3-p0;
    const Vector3f outward = p0-Point(hand, XR_HAND_JOINT_PALM_EXT);
    return reach.Length() / path > minRatio &&
        (outward.LengthSq() < 1e-8f ||
         reach.Normalized().Dot(outward.Normalized()) > minOutward);
}

int CountStraightFingers(const XrHandJointLocationsEXT& hand) {
    const Vector3f palm = Valid(hand, XR_HAND_JOINT_PALM_EXT)
        ? Point(hand, XR_HAND_JOINT_PALM_EXT) : Vector3f(0);
    const float palmWidth = Valid(hand, XR_HAND_JOINT_INDEX_METACARPAL_EXT) &&
        Valid(hand, XR_HAND_JOINT_LITTLE_METACARPAL_EXT)
        ? (Point(hand, XR_HAND_JOINT_INDEX_METACARPAL_EXT) -
           Point(hand, XR_HAND_JOINT_LITTLE_METACARPAL_EXT)).Length() : 0.0f;
    int count = 0;
    if (FingerExtended(hand, XR_HAND_JOINT_THUMB_METACARPAL_EXT,
        XR_HAND_JOINT_THUMB_PROXIMAL_EXT, XR_HAND_JOINT_THUMB_DISTAL_EXT,
        XR_HAND_JOINT_THUMB_TIP_EXT, 0.72f, -1.0f) &&
        Valid(hand, XR_HAND_JOINT_THUMB_TIP_EXT) && palmWidth > 0.01f &&
        (Point(hand, XR_HAND_JOINT_THUMB_TIP_EXT)-palm).Length() > palmWidth * 0.65f) ++count;
    if (FingerExtended(hand, XR_HAND_JOINT_INDEX_PROXIMAL_EXT,
        XR_HAND_JOINT_INDEX_INTERMEDIATE_EXT, XR_HAND_JOINT_INDEX_DISTAL_EXT,
        XR_HAND_JOINT_INDEX_TIP_EXT, 0.82f, 0.0f)) ++count;
    if (FingerExtended(hand, XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT,
        XR_HAND_JOINT_MIDDLE_INTERMEDIATE_EXT, XR_HAND_JOINT_MIDDLE_DISTAL_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, 0.82f, 0.0f)) ++count;
    if (FingerExtended(hand, XR_HAND_JOINT_RING_PROXIMAL_EXT,
        XR_HAND_JOINT_RING_INTERMEDIATE_EXT, XR_HAND_JOINT_RING_DISTAL_EXT,
        XR_HAND_JOINT_RING_TIP_EXT, 0.82f, 0.0f)) ++count;
    if (FingerExtended(hand, XR_HAND_JOINT_LITTLE_PROXIMAL_EXT,
        XR_HAND_JOINT_LITTLE_INTERMEDIATE_EXT, XR_HAND_JOINT_LITTLE_DISTAL_EXT,
        XR_HAND_JOINT_LITTLE_TIP_EXT, 0.82f, 0.0f)) ++count;
    return count;
}

bool FitTipPlane(const XrHandJointLocationsEXT& hand, Vector3f& center,
                 Vector3f& normal, Vector3f& forward, float& errorMm) {
    constexpr XrHandJointEXT ids[5] = {
        XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT,
        XR_HAND_JOINT_LITTLE_TIP_EXT};
    Vector3f tips[5];
    center = Vector3f(0);
    for (int i = 0; i < 5; ++i) {
        if (!Valid(hand, ids[i])) return false;
        tips[i] = Point(hand, ids[i]);
        center += tips[i];
    }
    center *= 0.2f;

    // Smallest covariance eigenvector is the least-squares plane normal.
    float a[3][3]{};
    float v[3][3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (const Vector3f& tip : tips) {
        const Vector3f d = tip - center;
        const float xyz[3]{d.x, d.y, d.z};
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col) a[row][col] += xyz[row] * xyz[col];
    }
    for (int iteration = 0; iteration < 12; ++iteration) {
        int p = 0, q = 1;
        float largest = std::fabs(a[0][1]);
        for (int row = 0; row < 3; ++row)
            for (int col = row + 1; col < 3; ++col)
                if (std::fabs(a[row][col]) > largest) {
                    largest = std::fabs(a[row][col]); p = row; q = col;
                }
        if (largest < 1e-9f) break;
        const float angle = 0.5f * std::atan2(2 * a[p][q], a[q][q] - a[p][p]);
        const float c = std::cos(angle), s = std::sin(angle);
        const float app = a[p][p], aqq = a[q][q], apq = a[p][q];
        for (int k = 0; k < 3; ++k) {
            if (k != p && k != q) {
                const float akp = a[k][p], akq = a[k][q];
                a[k][p] = a[p][k] = c * akp - s * akq;
                a[k][q] = a[q][k] = s * akp + c * akq;
            }
            const float vkp = v[k][p], vkq = v[k][q];
            v[k][p] = c * vkp - s * vkq;
            v[k][q] = s * vkp + c * vkq;
        }
        a[p][p] = c*c*app - 2*s*c*apq + s*s*aqq;
        a[q][q] = s*s*app + 2*s*c*apq + c*c*aqq;
        a[p][q] = a[q][p] = 0;
    }
    int least = a[1][1] < a[0][0] ? 1 : 0;
    if (a[2][2] < a[least][least]) least = 2;
    normal = Vector3f(v[0][least], v[1][least], v[2][least]).Normalized();
    if (normal.y < 0) normal = -normal;
    // Use the middle finger's own axis as dial forward. The fingertip
    // centroid is offset by the thumb and must not define this heading.
    const Vector3f projectedMiddle = ProjectOnPlane(
        tips[2] - Point(hand, XR_HAND_JOINT_MIDDLE_PROXIMAL_EXT), normal);
    if (projectedMiddle.LengthSq() < 1e-8f) return false;
    forward = projectedMiddle.Normalized();
    float maxError = 0;
    for (const Vector3f& tip : tips)
        maxError = std::max(maxError, std::fabs((tip - center).Dot(normal)));
    errorMm = maxError * 1000.0f;
    return maxError < 0.015f &&
        (tips[0] - tips[4]).Length() > 0.10f &&
        (tips[1] - tips[4]).Length() > 0.055f;
}

}

static DialPhysics::V3 ToPhysics(const Vector3f& v) { return {v.x, v.y, v.z}; }
static Vector3f FromPhysics(const DialPhysics::V3& v) { return {v.x, v.y, v.z}; }

void NativeDialInput::UpdateKnob(const XrHandJointLocationsEXT& hand, float dt) {
    using namespace DialPhysics;
    constexpr XrSpaceLocationFlags poseValid =
        XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    bool valid = placed && hand.isActive;
    for (int j = 0; valid && j < kJointCount; ++j)
        valid = (hand.jointLocations[j].locationFlags & poseValid) == poseValid;

    const OVR::Matrix4f inverse = OVR::Matrix4f(pose).Inverted();
    V3 joints[kJointCount];
    float radii[kJointCount];
    Sphere spheres[kJointCount + kBoneCount];
    int sphereCount = 0;
    if (valid) {
        for (int j = 0; j < kJointCount; ++j) {
            joints[j] = ToPhysics(inverse.Transform(
                Point(hand, static_cast<XrHandJointEXT>(j))));
            radii[j] = std::clamp(hand.jointLocations[j].radius, 0.004f, 0.025f);
        }
        sphereCount = BuildSpheres(joints, radii, spheres);
    }
    const Events events = knob.Step(spheres, sphereCount, radius, dt);
    scrollSteps = events.steps;
    slideHorizontalSteps = events.horizontal;
    slideVerticalSteps = events.vertical;
    pressed = events.pressed;
    rotationSteps += events.steps;
    presses += events.pressed;
    slides += events.horizontal != 0 || events.vertical != 0;
    contacts = knob.contacts;
    collisionLive = knob.collisionReady;
    rotationDegrees = knob.displayAngle;
    pressMm = knob.body.press * 1000.0f;
    slideMm = knob.SlideDistance() * 1000.0f;

    // Positive degrees turn (x, z) from +x toward +z: a negative yaw about +Y.
    bodyPose.Rotation = pose.Rotation *
        OVR::Quatf(Vector3f(0, 1, 0), -rotationDegrees * 0.01745329252f);
    bodyPose.Translation = pose.Translation +
        pose.Rotation.Rotate(FromPhysics(knob.body.Offset()));

    visualAdjusted = false;
    if (!valid || !knob.collisionReady) return;
    const Vector3f lift = pose.Rotation.Rotate(FromPhysics(
        LiftHand(joints, radii, radius, knob.body, knob.Approaches())));
    for (int j = 0; j < kJointCount; ++j) {
        visualJoints[j] = hand.jointLocations[j];
        visualJoints[j].pose.position.x += lift.x;
        visualJoints[j].pose.position.y += lift.y;
        visualJoints[j].pose.position.z += lift.z;
    }
    visualAdjusted = true;
}

void NativeDialInput::RequestPlacement() {
    placed = false;
    placementEnabled = true;
    armed = true;
    stableSince = 0;
    holdProgress = 0;
    knob.ResetPose();
    visualAdjusted = false;
}

void NativeDialInput::Update(const XrHandJointLocationsEXT& hand, XrTime time) {
    const float dt = lastTime && time > lastTime
        ? std::min(0.1f, float(time - lastTime) * 1e-9f) : 0.0f;
    lastTime = time;
    tracked = hand.isActive;
    tipCount = 0;
    constexpr XrHandJointEXT tips[5] = {XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
    for (XrHandJointEXT tip : tips) tipCount += Valid(hand, tip);
    straightFingers = CountStraightFingers(hand);
    Vector3f center, normal, forward;
    planeErrorMm = 0.0f;
    flatHand = straightFingers == 5 &&
        FitTipPlane(hand, center, normal, forward, planeErrorMm);

    if (flatHand && placementEnabled) {
        const bool moved = stableSince == 0 || (center - stableCenter).Length() > 0.025f ||
            normal.Dot(stableNormal) < std::cos(12.0f * kPi / 180.0f) ||
            forward.Dot(stableForward) < std::cos(12.0f * kPi / 180.0f);
        if (moved) {
            stableSince = time;
            stableCenter = center;
            stableNormal = normal;
            stableForward = forward;
        }
        holdProgress = std::min(1.0f, float(time - stableSince) / 1000000000.0f);
        if (armed && time - stableSince >= 1000000000) {
            // Keep the plane fitted exclusively from the five tips, then place
            // its center over the palm rather than above the fingers.
            Vector3f dialCenter = center;
            if (Valid(hand, XR_HAND_JOINT_PALM_EXT)) {
                const Vector3f palm = Point(hand, XR_HAND_JOINT_PALM_EXT);
                dialCenter = palm - normal * (palm - center).Dot(normal);
            }
            // Tracked fingertips resting on a desk float above it, so the
            // dial floats too: its bottom sits 8 mm above the fingertip plane
            // and resting fingers do not poke into it.
            pose = OVR::Posef(OVR::Quatf::LookRotation(forward, normal),
                dialCenter + normal * 0.016f);
            // The placing hand starts inside the new dial: ghost it until clear.
            knob.ResetPose();
            placed = true;
            armed = false;
            placementEnabled = false;
            holdProgress = 0;
        }
    } else {
        armed = true;
        stableSince = 0;
        holdProgress = 0;
    }
    UpdateKnob(hand, dt);
}
