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
    radius = std::clamp(span / 2.6f, 0.040f, 0.085f);
    return maxError < 0.015f &&
        (tips[0] - tips[4]).Length() > 0.10f &&
        (tips[1] - tips[4]).Length() > 0.055f;
}

}

void NativeDialInput::ResetContact() {
    gesture.Reset();
    fingersInDial = 0;
    fingersInDialMask = 0;
    rotating = false;
    tapContact = false;
    tapEligible = false;
    multiGesture = false;
}

void NativeDialInput::UpdateContact(const XrHandJointLocationsEXT& hand, XrTime time) {
    constexpr XrHandJointEXT tips[5] = {
        XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT,
        XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT,
        XR_HAND_JOINT_LITTLE_TIP_EXT};
    constexpr int kIndex = 1;
    constexpr float kHalfHeight = 0.008f;
    FingerRotation::Point points[5]{};
    Vector3f locals[5];
    float tipRadii[5]{};
    uint32_t mask = 0;
    uint32_t validMask = 0;
    if (placed && hand.isActive) {
        const OVR::Matrix4f inverse = OVR::Matrix4f(pose).Inverted();
        for (int i = 0; i < 5; ++i) {
            if (!Valid(hand, tips[i])) continue;
            validMask |= 1u << i;
            locals[i] = inverse.Transform(Point(hand, tips[i]));
            tipRadii[i] = std::clamp(hand.jointLocations[tips[i]].radius, 0.003f, 0.015f);
            const float contactMargin =
                (fingersInDialMask & (1u << i)) ? 0.004f : 0.0015f;
            if (!FingertipTouchesDial(locals[i].x, locals[i].y, locals[i].z,
                                      radius, tipRadii[i], contactMargin)) continue;
            points[i] = {locals[i].x, locals[i].z};
            mask |= 1u << i;
        }
    }
    fingersInDial = 0;
    for (int i = 0; i < 5; ++i) fingersInDial += (mask >> i) & 1u;
    fingersInDialMask = mask;

    const DialGesture::Result result = gesture.Update(mask, points);
    rotationDegrees += result.degrees;
    rotationSteps += result.steps;
    scrollSteps = result.steps;
    swipeHorizontalSteps = result.horizontal;
    swipeVerticalSteps = result.vertical;
    if (result.horizontal || result.vertical) ++swipes;
    rotating = gesture.state == DialGesture::State::Rotate && fingersInDial >= 2;

    // Index-finger tap. Other fingertips grazing the dial are tolerated; any
    // contact that became a turn or swipe never taps.
    const bool indexValid = (validMask >> kIndex) & 1u;
    const bool indexTouch = (mask >> kIndex) & 1u;
    const Vector3f& index = locals[kIndex];
    if (indexValid && index.y > kHalfHeight + tipRadii[kIndex] + 0.006f) tapArmed = true;
    if (gesture.state == DialGesture::State::Rotate ||
        gesture.state == DialGesture::State::Swipe) {
        multiGesture = true;
        tapEligible = false;
    } else if (fingersInDial == 0) {
        multiGesture = false;
    }
    const auto tapAllowed = [&]() {
        const XrTime duration = time - tapStart;
        return tapEligible && !multiGesture && tapMaxTravel < 0.015f &&
            duration >= 20000000LL && duration <= 900000000LL &&
            (!lastTapTime || time - lastTapTime > 200000000LL);
    };
    if (indexTouch && !tapContact) {
        tapStartX = index.x;
        tapStartZ = index.z;
        tapStartY = tapLowestY = index.y;
        tapMaxTravel = 0.0f;
        tapPressed = false;
        tapEligible = tapArmed && !multiGesture;
        tapArmed = false;
        tapStart = time;
    } else if (indexTouch) {
        tapMaxTravel = std::max(tapMaxTravel,
            std::hypot(index.x - tapStartX, index.z - tapStartZ));
        tapLowestY = std::min(tapLowestY, index.y);
        tapPressed |= tapStartY - tapLowestY >= 0.003f;
        if (tapPressed && index.y - tapLowestY >= 0.004f && tapAllowed()) {
            tapped = true;
            ++taps;
            lastTapTime = time;
            tapEligible = false;
        }
    } else if (tapContact) {
        // Lifting off the dial completes a tap; sliding off its side cancels it.
        const bool lifted = indexValid &&
            std::hypot(index.x, index.z) <= radius + 0.010f;
        if (lifted) {
            tapMaxTravel = std::max(tapMaxTravel,
                std::hypot(index.x - tapStartX, index.z - tapStartZ));
            if (tapAllowed()) {
                tapped = true;
                ++taps;
                lastTapTime = time;
            }
        }
        tapEligible = false;
        tapArmed = true;
    }
    tapContact = indexTouch;
}

void NativeDialInput::Update(const XrHandJointLocationsEXT& hand, XrTime time) {
    scrollSteps = 0;
    swipeHorizontalSteps = 0;
    swipeVerticalSteps = 0;
    tapped = false;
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
        ResetContact();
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
    UpdateContact(hand, time);
}
