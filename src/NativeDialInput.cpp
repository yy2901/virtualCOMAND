#include "NativeDialInput.h"
#include "DialContact.h"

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
                 Vector3f& normal, Vector3f& forward, float& errorMm,
                 float& radius) {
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
    float span = 0.0f;
    for (int i = 0; i < 5; ++i)
        for (int j = i + 1; j < 5; ++j)
            span = std::max(span, (tips[i] - tips[j]).Length());
    radius = std::clamp(span / 3.0f, 0.035f, 0.075f);
    return maxError < 0.015f &&
        (tips[0] - tips[4]).Length() > 0.10f &&
        (tips[1] - tips[4]).Length() > 0.055f;
}

}

void NativeDialInput::Release() {
    touching = false;
    pressing = false;
    tilt = 0;
    displacementX = displacementForward = 0;
    lastPalmTime = 0;
    filteredDownSpeed = downTravel = 0;
}

void NativeDialInput::UpdateFingerRotation(const XrHandJointLocationsEXT& hand) {
    constexpr XrHandJointEXT tips[5] = {
        XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT,
        XR_HAND_JOINT_LITTLE_TIP_EXT};
    FingerRotation::Point points[5]{};
    uint32_t mask = 0;
    if (placed && hand.isActive) {
        OVR::Posef interactionPose = pose;
        if (touching) {
            interactionPose.Translation += pose.Rotation.Rotate(
                Vector3f(displacementX, 0, displacementForward));
            if (pressing) interactionPose.Translation -= pose.Rotation.Rotate(
                Vector3f(0, 0.01f, 0));
        }
        const OVR::Matrix4f inverse = OVR::Matrix4f(interactionPose).Inverted();
        for (int i = 0; i < 5; ++i) {
            if (!Valid(hand, tips[i])) continue;
            const Vector3f local = inverse.Transform(Point(hand, tips[i]));
            const float tipRadius = std::clamp(
                hand.jointLocations[tips[i]].radius, 0.003f, 0.015f);
            const float contactMargin =
                (fingersInDialMask & (1u << i)) ? 0.004f : 0.0015f;
            if (!FingertipTouchesDial(local.x, local.y, local.z,
                                      radius, tipRadius, contactMargin)) continue;
            points[i] = {local.x, local.z};
            mask |= 1u << i;
        }
    }
    fingersInDial = 0;
    for (int i = 0; i < 5; ++i) fingersInDial += (mask >> i) & 1u;
    fingersInDialMask = mask;
    rotating = fingersInDial >= 2;
    const FingerRotation::Result result = fingerRotation.Update(mask, points);
    rotationDegrees += result.degrees;
    rotationSteps += result.steps;
}

void NativeDialInput::Update(const XrHandJointLocationsEXT& hand, XrTime time) {
    tracked = hand.isActive;
    tipCount = 0;
    constexpr XrHandJointEXT tips[5] = {XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
    for (XrHandJointEXT tip : tips) tipCount += Valid(hand, tip);
    straightFingers = CountStraightFingers(hand);
    Vector3f center, normal, forward;
    float candidateRadius = radius;
    planeErrorMm = 0.0f;
    flatHand = straightFingers == 5 &&
        FitTipPlane(hand, center, normal, forward, planeErrorMm, candidateRadius);

    if (flatHand) {
        Release();
        fingerRotation.Reset();
        rotating = false;
        fingersInDial = 0;
        fingersInDialMask = 0;
        const bool moved = stableSince == 0 || (center - stableCenter).Length() > 0.025f ||
            normal.Dot(stableNormal) < std::cos(12.0f * kPi / 180.0f) ||
            forward.Dot(stableForward) < std::cos(12.0f * kPi / 180.0f);
        if (moved) {
            stableSince = time;
            stableCenter = center;
            stableNormal = normal;
            stableForward = forward;
            stableRadius = candidateRadius;
        }
        holdProgress = std::min(1.0f, float(time - stableSince) / 1000000000.0f);
        if (!armed) return;
        if (time - stableSince >= 1000000000) {
            // Keep the plane fitted exclusively from the five tips, then place
            // its center over the palm rather than above the fingers.
            Vector3f dialCenter = center;
            if (Valid(hand, XR_HAND_JOINT_PALM_EXT)) {
                const Vector3f palm = Point(hand, XR_HAND_JOINT_PALM_EXT);
                dialCenter = palm - normal * (palm - center).Dot(normal);
            }
            pose = OVR::Posef(OVR::Quatf::LookRotation(forward, normal),
                dialCenter + normal * 0.006f);
            radius = stableRadius;
            rotationDegrees = 0.0f;
            placed = true;
            armed = false;
        }
        return;
    }

    armed = true;
    stableSince = 0;
    holdProgress = 0;
    if (!placed || !Valid(hand, XR_HAND_JOINT_PALM_EXT) ||
        !Valid(hand, XR_HAND_JOINT_INDEX_METACARPAL_EXT) ||
        !Valid(hand, XR_HAND_JOINT_LITTLE_METACARPAL_EXT) ||
        !Valid(hand, XR_HAND_JOINT_INDEX_TIP_EXT) || !Valid(hand, XR_HAND_JOINT_MIDDLE_TIP_EXT)) {
        Release(); UpdateFingerRotation(hand); return;
    }
    const Vector3f palm = Point(hand, XR_HAND_JOINT_PALM_EXT);
    const Vector3f indexBase = Point(hand, XR_HAND_JOINT_INDEX_METACARPAL_EXT);
    const Vector3f littleBase = Point(hand, XR_HAND_JOINT_LITTLE_METACARPAL_EXT);
    const bool gripping = straightFingers <= 3 &&
        (Point(hand, XR_HAND_JOINT_INDEX_TIP_EXT) - palm).Length() < 0.13f &&
        (Point(hand, XR_HAND_JOINT_MIDDLE_TIP_EXT) - palm).Length() < 0.14f;
    const Vector3f up = pose.Rotation.Rotate(Vector3f(0, 1, 0));
    const Vector3f right = pose.Rotation.Rotate(Vector3f(1, 0, 0));
    const Vector3f front = pose.Rotation.Rotate(Vector3f(0, 0, 1));
    const Vector3f offset = palm - pose.Translation;
    const Vector3f rawHeading = ProjectOnPlane(indexBase - littleBase, up);
    if (!gripping || ProjectOnPlane(offset, up).Length() > 0.16f ||
        std::fabs(offset.Dot(up)) > 0.12f || rawHeading.LengthSq() < 1e-8f) {
        Release(); UpdateFingerRotation(hand); return;
    }
    if (!touching) {
        touching = true;
        contactPalm = palm;
        lastPalm = palm;
        lastPalmTime = time;
        filteredDownSpeed = downTravel = 0;
    }
    const Vector3f move = palm - contactPalm;
    if (lastPalmTime != 0 && time > lastPalmTime) {
        const float dt = float(time - lastPalmTime) * 1e-9f;
        if (dt >= 0.005f && dt <= 0.08f) {
            const float drop = lastPalm.y - palm.y;
            const float speed = std::clamp(drop / dt, -2.0f, 2.0f);
            filteredDownSpeed = 0.65f * filteredDownSpeed + 0.35f * speed;
            downTravel = speed > 0.15f
                ? std::min(0.06f, downTravel + std::max(0.0f, drop)) : 0.0f;
            if (filteredDownSpeed > 0.45f && downTravel > 0.012f &&
                (lastPressTime == 0 || time - lastPressTime > 300000000)) {
                lastPressTime = time;
                ++pressCount;
                downTravel = 0;
            }
        } else {
            filteredDownSpeed = downTravel = 0;
        }
    }
    lastPalm = palm;
    lastPalmTime = time;
    pressing = lastPressTime != 0 && time - lastPressTime < 180000000;
    const float x = move.Dot(right), y = move.Dot(front);
    const float planar = std::hypot(x, y);
    if (planar >= 0.025f) tilt = std::fabs(x) > std::fabs(y)
        ? (x > 0 ? 1 : -1) : (y > 0 ? 2 : -2);
    else if (planar < 0.015f) tilt = 0;
    // Quantize movement to the dominant axis: no diagonal dial positions.
    displacementX = displacementForward = 0.0f;
    if (tilt == 1) displacementX = std::clamp(x, 0.0f, 0.06f);
    else if (tilt == -1) displacementX = std::clamp(x, -0.06f, 0.0f);
    else if (tilt == 2) displacementForward = std::clamp(y, 0.0f, 0.06f);
    else if (tilt == -2) displacementForward = std::clamp(y, -0.06f, 0.0f);
    UpdateFingerRotation(hand);
}
