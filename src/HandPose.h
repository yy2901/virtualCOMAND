#pragma once

#include <cmath>

// Classifies the right hand's finger shape from XR_EXT_hand_tracking joints so
// surface gestures can be gated on it: only the index extended selects
// slide/turn/tap, only index + middle extended selects swipe. The thumb must be
// tucked for either. Joint indices follow XrHandJointEXT (26 joints).
namespace HandPose {

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

inline float Distance(const V3& a, const V3& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

constexpr int kJointCount = 26;
constexpr int kWrist = 1;
constexpr int kThumbTip = 5;
// First joint (metacarpal) of index, middle, ring, little; each finger has
// metacarpal, proximal, intermediate, distal, tip in order.
constexpr int kFingerBase[4] = {6, 11, 16, 21};

enum class Shape { Other, IndexOnly, IndexMiddle };

// Straight-line metacarpal->tip distance over the bone-chain length: ~1 for a
// straight finger, ~0.3 in a fist. Bending only at the knuckle also lowers it.
inline float Straightness(const V3* joints, int finger) {
    const int base = kFingerBase[finger];
    float chain = 0.0f;
    for (int i = 0; i < 4; ++i) chain += Distance(joints[base + i], joints[base + i + 1]);
    return chain > 1e-5f ? Distance(joints[base], joints[base + 4]) / chain : 0.0f;
}

// Thumb tip distance to the nearest index/middle/ring knuckle or phalanx,
// relative to palm length (wrist->middle knuckle). Small when the thumb rests
// on the side of the index or over the curled fingers.
inline float ThumbReach(const V3* joints) {
    const float palm = Distance(joints[kWrist], joints[kFingerBase[1] + 1]);
    if (palm < 1e-5f) return 1e9f;
    float nearest = 1e9f;
    for (int finger = 0; finger < 3; ++finger)
        for (int j = 1; j <= 3; ++j)
            nearest = std::fmin(nearest,
                Distance(joints[kThumbTip], joints[kFingerBase[finger] + j]));
    return nearest / palm;
}

struct Classifier {
    static constexpr float kExtendAbove = 0.85f;
    static constexpr float kCurlBelow = 0.75f;
    static constexpr float kThumbTuckBelow = 0.35f;
    static constexpr float kThumbOutAbove = 0.50f;

    bool known = false;
    bool extended[4]{};
    bool thumbOut = false;

    void Reset() { known = false; }

    // valid == false (any required joint untracked) yields Other and forgets
    // the hysteresis state.
    Shape Update(const V3* joints, bool valid) {
        if (!valid) {
            known = false;
            return Shape::Other;
        }
        for (int f = 0; f < 4; ++f) {
            const float s = Straightness(joints, f);
            if (!known) extended[f] = s >= 0.5f * (kExtendAbove + kCurlBelow);
            else if (s > kExtendAbove) extended[f] = true;
            else if (s < kCurlBelow) extended[f] = false;
        }
        const float reach = ThumbReach(joints);
        if (!known) thumbOut = reach >= 0.5f * (kThumbTuckBelow + kThumbOutAbove);
        else if (reach > kThumbOutAbove) thumbOut = true;
        else if (reach < kThumbTuckBelow) thumbOut = false;
        known = true;
        if (thumbOut || !extended[0] || extended[2] || extended[3]) return Shape::Other;
        return extended[1] ? Shape::IndexMiddle : Shape::IndexOnly;
    }
};

}  // namespace HandPose
