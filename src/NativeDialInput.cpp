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
    const Vector3f projectedMiddle = ProjectOnPlane(tips[2] - center, normal);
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

float SignedAngle(const Vector3f& a, const Vector3f& b, const Vector3f& normal) {
    return std::atan2(normal.Dot(a.Cross(b)), a.Dot(b)) * 180.0f / kPi;
}

float DeltaAngle(float previous, float current) {
    float result = std::fmod(current - previous + 180.0f, 360.0f);
    if (result < 0.0f) result += 360.0f;
    return result - 180.0f;
}
}

void NativeDialInput::Release() {
    touching = false;
    pressing = false;
    tilt = 0;
    rotationDegrees = 0.0f;
}

void NativeDialInput::Update(const XrHandJointLocationsEXT& hand, XrTime time) {
    tracked = hand.isActive;
    tipCount = 0;
    constexpr XrHandJointEXT tips[5] = {XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT};
    for (XrHandJointEXT tip : tips) tipCount += Valid(hand, tip);
    Vector3f center, normal, forward;
    float candidateRadius = radius;
    flatHand = FitTipPlane(hand, center, normal, forward, planeErrorMm, candidateRadius);

    if (flatHand) {
        Release();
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
        Release(); return;
    }
    const Vector3f palm = Point(hand, XR_HAND_JOINT_PALM_EXT);
    const Vector3f indexBase = Point(hand, XR_HAND_JOINT_INDEX_METACARPAL_EXT);
    const Vector3f littleBase = Point(hand, XR_HAND_JOINT_LITTLE_METACARPAL_EXT);
    const bool gripping = (Point(hand, XR_HAND_JOINT_INDEX_TIP_EXT) - palm).Length() < 0.105f &&
        (Point(hand, XR_HAND_JOINT_MIDDLE_TIP_EXT) - palm).Length() < 0.1155f;
    const Vector3f up = pose.Rotation.Rotate(Vector3f(0, 1, 0));
    const Vector3f right = pose.Rotation.Rotate(Vector3f(1, 0, 0));
    const Vector3f front = pose.Rotation.Rotate(Vector3f(0, 0, 1));
    const Vector3f offset = palm - pose.Translation;
    const Vector3f rawHeading = ProjectOnPlane(indexBase - littleBase, up);
    if (!gripping || ProjectOnPlane(offset, up).Length() > 0.16f ||
        std::fabs(offset.Dot(up)) > 0.12f || rawHeading.LengthSq() < 1e-8f) {
        Release(); return;
    }
    const Vector3f heading = rawHeading.Normalized();
    if (!touching) {
        touching = true;
        contactPalm = palm;
        contactHeading = heading;
        lastAngle = accumulatedAngle = 0.0f;
        lastContactStep = 0;
    }
    const Vector3f move = palm - contactPalm;
    const float depth = -move.Dot(up);
    pressing = depth >= 0.045f * (pressing ? 0.65f : 1.0f);
    const float x = move.Dot(right), y = move.Dot(front);
    const float planar = std::hypot(x, y);
    if (planar >= 0.065f) tilt = std::fabs(x) > std::fabs(y) ? (x > 0 ? 1 : -1) : (y > 0 ? 2 : -2);
    else if (planar < 0.065f * 0.65f) tilt = 0;
    const float angle = SignedAngle(contactHeading, heading, up);
    accumulatedAngle += DeltaAngle(lastAngle, angle);
    lastAngle = angle;
    rotationDegrees = accumulatedAngle;
    const int step = static_cast<int>(std::round(accumulatedAngle / 18.0f));
    rotationSteps += step - lastContactStep;
    lastContactStep = step;
}
