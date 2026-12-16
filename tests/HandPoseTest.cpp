#include "../src/HandPose.h"

#include <cassert>
#include <cmath>

using HandPose::Shape;
using HandPose::V3;

namespace {

// Right hand, palm down, fingers along -Z, wrist at origin. bend is the
// per-joint flexion (radians) applied at the knuckle and both finger joints.
struct Hand {
    V3 j[HandPose::kJointCount];

    void Finger(int finger, float bend) {
        const int base = HandPose::kFingerBase[finger];
        const float x = -0.03f + 0.02f * finger;
        const float bones[4] = {0.07f, 0.045f, 0.025f, 0.02f};
        V3 p{x, 0.0f, -0.01f};
        float angle = 0.0f;
        j[base] = p;
        for (int i = 0; i < 4; ++i) {
            if (i > 0) angle += bend;
            p.y -= bones[i] * std::sin(angle);
            p.z -= bones[i] * std::cos(angle);
            j[base + i + 1] = p;
        }
    }
    void Thumb(bool tucked) {
        // Tucked: tip against the side of the index middle phalanx.
        // Out: an "L", tip far to the side of the hand.
        j[2] = {-0.035f, -0.01f, -0.02f};
        j[3] = {-0.05f, -0.01f, -0.05f};
        j[4] = {-0.055f, -0.01f, -0.075f};
        const V3 indexMid = j[HandPose::kFingerBase[0] + 2];
        j[HandPose::kThumbTip] = tucked ? V3{indexMid.x - 0.012f, indexMid.y - 0.005f, indexMid.z}
                                        : V3{-0.12f, 0.0f, -0.06f};
    }
};

Hand Make(bool index, bool middle, bool ring, bool little, bool thumbTucked) {
    constexpr float curl = 1.2f;
    Hand h;
    h.j[0] = {0.0f, 0.0f, -0.05f};
    h.j[HandPose::kWrist] = {0.0f, 0.0f, 0.0f};
    h.Finger(0, index ? 0.05f : curl);
    h.Finger(1, middle ? 0.05f : curl);
    h.Finger(2, ring ? 0.05f : curl);
    h.Finger(3, little ? 0.05f : curl);
    h.Thumb(thumbTucked);
    return h;
}

Shape Classify(const Hand& h) {
    HandPose::Classifier c;
    return c.Update(h.j, true);
}

}  // namespace

int main() {
    assert(Classify(Make(true, false, false, false, true)) == Shape::IndexOnly);
    assert(Classify(Make(true, true, false, false, true)) == Shape::IndexMiddle);

    // Thumb out, extra fingers, open hand, fist, or middle-only are rejected.
    assert(Classify(Make(true, false, false, false, false)) == Shape::Other);
    assert(Classify(Make(true, true, false, false, false)) == Shape::Other);
    assert(Classify(Make(true, true, true, false, true)) == Shape::Other);
    assert(Classify(Make(true, false, false, true, true)) == Shape::Other);
    assert(Classify(Make(true, true, true, true, false)) == Shape::Other);
    assert(Classify(Make(false, false, false, false, true)) == Shape::Other);
    assert(Classify(Make(false, true, false, false, true)) == Shape::Other);

    // Untracked joints never classify and drop hysteresis state.
    HandPose::Classifier c;
    const Hand pointing = Make(true, false, false, false, true);
    assert(c.Update(pointing.j, false) == Shape::Other);

    // Hysteresis: a middle finger hovering between the curl and extend
    // thresholds keeps its previous state instead of flickering.
    Hand half = pointing;
    float mid = 0.0f;
    for (float bend = 0.05f; bend < 1.2f; bend += 0.01f) {
        half.Finger(1, bend);
        const float s = HandPose::Straightness(half.j, 1);
        if (s < HandPose::Classifier::kExtendAbove && s > HandPose::Classifier::kCurlBelow) {
            mid = bend;
            break;
        }
    }
    assert(mid > 0.0f);
    half.Finger(1, mid);
    assert(c.Update(pointing.j, true) == Shape::IndexOnly);
    assert(c.Update(half.j, true) == Shape::IndexOnly);
    const Hand vee = Make(true, true, false, false, true);
    assert(c.Update(vee.j, true) == Shape::IndexMiddle);
    assert(c.Update(half.j, true) == Shape::IndexMiddle);
    assert(c.Update(pointing.j, true) == Shape::IndexOnly);

    // Straightness is scale invariant.
    Hand big = vee;
    for (auto& p : big.j) p = {p.x * 1.3f, p.y * 1.3f, p.z * 1.3f};
    assert(Classify(big) == Shape::IndexMiddle);
}
