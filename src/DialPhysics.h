#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Knob physics for Dial 5, modelled on a car's rotary controller. The dial is
// a rigid body on a spring mount: it turns about its axis (with detents),
// presses down along it and slides in four directions on a "+" gate; it never
// tilts. Hand joints and bone midpoints are spheres; everything is expressed
// in the dial's base frame (+Y is the dial axis, +X right, -Z forward/away
// from the wrist).
namespace DialPhysics {

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    V3() = default;
    V3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(float s) const { return {x * s, y * s, z * s}; }
    V3& operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    float Dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
    V3 Cross(const V3& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
    float Length() const { return std::sqrt(Dot(*this)); }
};

constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfHeight = 0.008f;
// An invisible mounting column below the disc keeps fingers that push deeper
// than half the disc thickness on the top side instead of popping through.
constexpr float kStalkDepth = 0.05f;

// Signed distance from a body-local point to the dial: a flat cap of radius
// 0.86R, a quarter-ellipse bevel down to the rim (the rendered profile) and a
// vertical wall down to the stalk bottom. The profile is convex in (r, y).
inline float SignedDistance(const V3& p, float radius, V3* normal = nullptr) {
    constexpr int kBevelSteps = 8;
    constexpr int kVertexCount = kBevelSteps + 4;
    const float capRadius = radius * 0.86f;
    const float bevelRadius = radius * 0.14f;
    float vr[kVertexCount], vy[kVertexCount];
    vr[0] = 0.0f; vy[0] = kHalfHeight;
    vr[1] = capRadius; vy[1] = kHalfHeight;
    for (int k = 1; k <= kBevelSteps; ++k) {
        const float theta = 0.5f * kPi * k / kBevelSteps;
        vr[k + 1] = capRadius + bevelRadius * std::sin(theta);
        vy[k + 1] = kHalfHeight * std::cos(theta);
    }
    vr[kBevelSteps + 2] = radius; vy[kBevelSteps + 2] = -kStalkDepth;
    vr[kBevelSteps + 3] = 0.0f; vy[kBevelSteps + 3] = -kStalkDepth;

    const float radial = std::hypot(p.x, p.z);
    bool inside = true;
    float insideDepth = 1e9f, insideNr = 0.0f, insideNy = 1.0f;
    float bestSq = 1e18f, bestR = 0.0f, bestY = 0.0f, faceNr = 0.0f, faceNy = 1.0f;
    for (int i = 0; i + 1 < kVertexCount; ++i) {
        const float dr = vr[i + 1] - vr[i], dy = vy[i + 1] - vy[i];
        const float length = std::hypot(dr, dy);
        const float nr = -dy / length, ny = dr / length;
        const float side = (radial - vr[i]) * nr + (p.y - vy[i]) * ny;
        if (side > 0.0f) inside = false;
        // Never resolve an inside point through the stalk bottom.
        if (i != kVertexCount - 2 && -side < insideDepth) {
            insideDepth = -side; insideNr = nr; insideNy = ny;
        }
        const float t = std::clamp(
            ((radial - vr[i]) * dr + (p.y - vy[i]) * dy) / (length * length), 0.0f, 1.0f);
        const float cr = vr[i] + t * dr, cy = vy[i] + t * dy;
        const float sq = (radial - cr) * (radial - cr) + (p.y - cy) * (p.y - cy);
        if (sq < bestSq) {
            bestSq = sq; bestR = cr; bestY = cy; faceNr = nr; faceNy = ny;
        }
    }
    float distance, nr, ny;
    if (inside) {
        distance = -insideDepth; nr = insideNr; ny = insideNy;
    } else {
        distance = std::sqrt(bestSq);
        if (distance > 1e-6f) {
            nr = (radial - bestR) / distance; ny = (p.y - bestY) / distance;
        } else {
            nr = faceNr; ny = faceNy;
        }
    }
    if (normal) {
        const float dx = radial > 1e-6f ? p.x / radial : 1.0f;
        const float dz = radial > 1e-6f ? p.z / radial : 0.0f;
        *normal = {nr * dx, ny, nr * dz};
    }
    return distance;
}

// Dial body displacement relative to its base: pressed `press` metres down
// its axis and slid by (offsetX, offsetZ) in its plane. It never tilts.
struct Body {
    float press = 0.0f, offsetX = 0.0f, offsetZ = 0.0f;

    V3 Offset() const { return {offsetX, -press, offsetZ}; }
    V3 ToLocal(const V3& base) const { return base - Offset(); }
    // Signed distance and outward normal, both in the base frame.
    float Distance(const V3& base, float radius, V3* normal = nullptr) const {
        return SignedDistance(ToLocal(base), radius, normal);
    }
};

// How a sphere last reached the dial, judged from its last position clear
// of it: straight down onto the flat cap it rests on it (and may press it);
// anything else (sliding in sideways over the rim, from the side or from
// below) grips or merely passes through and never presses.
enum class Approach : uint8_t { Top, Side };

inline Approach ClassifyApproach(const Body& body, float radius, const V3& center) {
    const V3 local = body.ToLocal(center);
    return local.y >= kHalfHeight && std::hypot(local.x, local.z) <= radius * 0.86f
        ? Approach::Top : Approach::Side;
}

// Distance to lift a sphere along the dial axis until it clears the body.
inline float LiftOut(const Body& body, float radius, const V3& center, float sphereRadius) {
    if (sphereRadius <= 0.0f || body.Distance(center, radius) >= sphereRadius) return 0.0f;
    float inside = 0.0f;
    float outside = std::max(0.0f, kHalfHeight + sphereRadius + 0.001f -
                                   body.ToLocal(center).y);
    for (int i = 0; i < 18; ++i) {
        const float mid = 0.5f * (inside + outside);
        if (body.Distance(center + V3(0, mid, 0), radius) >= sphereRadius) outside = mid;
        else inside = mid;
    }
    return outside;
}

struct Sphere {
    V3 center;
    float radius = 0.0f;
};

struct Events {
    int steps = 0;
    int horizontal = 0; // +1 right, -1 left
    int vertical = 0;   // +1 forward (away from the wrist), -1 back
    bool pressed = false;
};

class Knob {
public:
    static constexpr int kMaxSpheres = 64;
    static constexpr float kDetentDegrees = 18.0f;
    static constexpr float kDetentHysteresis = 1.5f;
    // Quest 3 fingertip depth jitters by a few millimetres (more when the
    // tip is occluded), so a press needs a deliberate 6.5 mm push.
    static constexpr float kPressTravel = 0.010f;
    static constexpr float kPressFire = 0.0065f;
    static constexpr float kPressRelease = 0.003f;
    static constexpr float kSlideTravel = 0.014f;
    static constexpr float kSlideFire = 0.010f;
    static constexpr float kSlideRelease = 0.004f;
    // Resistance of the slide spring relative to free rotation: a single
    // finger's tangential motion turns the dial, its radial motion slides it.
    static constexpr float kSlideResistance = 0.2f;
    // Rotating this far during one contact disables press/slide until release.
    static constexpr float kTurnLatchDegrees = 6.0f;
    static constexpr float kClearMargin = 0.010f;

    Body body;               // rendered and used for hand collision
    float angle = 0.0f;      // degrees following the fingers
    float displayAngle = 0.0f;
    int detent = 0;
    int contacts = 0;
    bool collisionReady = false; // false until the hand has cleared the dial
    bool turning = false;
    bool pressLatched = false;
    int slideLatched = 0;    // ±1 horizontal, ±2 vertical
    // Direction of this contact's slide event. Until every finger lifts the
    // dial stays on that half-axis and cannot slide again, so pulling the
    // hand back past center does not bounce into the opposite direction.
    int slideGate = 0;

    float SlideDistance() const { return std::hypot(body.offsetX, body.offsetZ); }
    const Approach* Approaches() const { return approach; }

    // Lost tracking or re-placement: the hand may start inside the dial.
    void Suspend() {
        collisionReady = false;
        ReleaseContacts();
    }

    void ResetPose() {
        Suspend();
        body = Body{};
        angle = displayAngle = 0.0f;
        detent = 0;
        pressLatched = false;
        slideLatched = 0;
    }

    Events Step(const Sphere* spheres, int count, float radius, float dt) {
        Events events;
        count = std::min(count, kMaxSpheres);
        const float keep = std::exp(-std::max(0.0f, dt) / 0.04f);
        if (count <= 0 || !collisionReady) {
            if (count <= 0) {
                Suspend();
            } else {
                bool clear = true;
                for (int i = 0; i < count && clear; ++i)
                    clear = body.Distance(spheres[i].center, radius) >
                        spheres[i].radius + kClearMargin;
                if (clear) {
                    collisionReady = true;
                    for (int i = 0; i < count; ++i) {
                        approach[i] = ClassifyApproach(body, radius, spheres[i].center);
                        previous[i] = spheres[i].center;
                        wasTouching[i] = false;
                    }
                }
            }
            SpringBack(keep, true);
            UpdateLatches();
            Settle(dt);
            return events;
        }

        for (int i = 0; i < count; ++i)
            if (body.Distance(spheres[i].center, radius) >= spheres[i].radius)
                approach[i] = ClassifyApproach(body, radius, spheres[i].center);

        // Press: spheres resting on the flat cap push it down along its axis.
        // Fingers curled over the bevel to grip it never press.
        Body unpressed = body;
        unpressed.press = 0.0f;
        float press = 0.0f;
        for (int i = 0; i < count; ++i) {
            const V3 local = unpressed.ToLocal(spheres[i].center);
            if (approach[i] == Approach::Top &&
                std::hypot(local.x, local.z) <= radius * 0.86f)
                press = std::max(press, LiftOut(unpressed, radius,
                    spheres[i].center, spheres[i].radius));
        }
        press = std::min(press, kPressTravel);
        body.press = press >= body.press ? press : press + (body.press - press) * keep;

        // Friction: fit the touching spheres' motion to a turn about the dial
        // axis plus a spring-resisted slide, d_i = theta * w_i + t, where
        // w_i = (-z_i, x_i) is the tangential lever arm.
        int touching = 0;
        float sww = 0.005f * 0.005f; // contacts at the axis barely turn it
        float swx = 0.0f, swz = 0.0f, swd = 0.0f, sdx = 0.0f, sdz = 0.0f;
        int moving = 0;
        for (int i = 0; i < count; ++i) {
            const Sphere& sphere = spheres[i];
            const float margin = wasTouching[i] ? 0.006f : 0.003f;
            const bool onDisc = body.ToLocal(sphere.center).y >=
                -kHalfHeight - sphere.radius - 0.004f;
            const bool touch = onDisc &&
                body.Distance(sphere.center, radius) <= sphere.radius + margin;
            if (touch) ++touching;
            if (touch && wasTouching[i]) {
                const float ax = previous[i].x - body.offsetX, az = previous[i].z - body.offsetZ;
                const float dx = sphere.center.x - previous[i].x;
                const float dz = sphere.center.z - previous[i].z;
                if (std::hypot(dx, dz) <= 0.02f) {
                    const float wx = -az, wz = ax;
                    sww += wx * wx + wz * wz;
                    swx += wx; swz += wz;
                    swd += wx * dx + wz * dz;
                    sdx += dx; sdz += dz;
                    ++moving;
                }
            }
            nowTouching[i] = touch;
        }
        for (int i = 0; i < count; ++i) {
            wasTouching[i] = nowTouching[i];
            previous[i] = spheres[i].center;
        }
        for (int i = count; i < kMaxSpheres; ++i) wasTouching[i] = false;
        contacts = touching;

        float theta = 0.0f, tx = 0.0f, tz = 0.0f;
        if (moving) {
            // Normal equations [sww swx swz; swx m 0; swz 0 m] with
            // m = n + resistance, solved by eliminating t.
            const float m = moving + kSlideResistance * moving;
            const float denominator = sww - (swx * swx + swz * swz) / m;
            theta = denominator > 1e-12f
                ? (swd - (swx * sdx + swz * sdz) / m) / denominator : 0.0f;
            tx = (sdx - swx * theta) / m;
            tz = (sdz - swz * theta) / m;
        }

        if (moving && !pressLatched && !slideLatched) {
            const float delta = std::clamp(theta * 180.0f / kPi, -10.0f, 10.0f);
            angle += delta;
            contactTurn += delta;
            if (std::fabs(contactTurn) >= kTurnLatchDegrees) turning = true;
            float relative = angle - detent * kDetentDegrees;
            constexpr float edge = kDetentDegrees * 0.5f + kDetentHysteresis;
            while (relative > edge) { ++detent; ++events.steps; relative -= kDetentDegrees; }
            while (relative < -edge) { --detent; --events.steps; relative += kDetentDegrees; }
        }
        if (touching == 0) {
            angle = detent * kDetentDegrees;
            turning = false;
            contactTurn = 0.0f;
            slideGate = 0;
        }

        // Slide on a "+" gate: held where the fingers drag it, sprung back
        // to center when released or turned.
        if (touching && !turning && !pressLatched) {
            float x = body.offsetX + tx, z = body.offsetZ + tz;
            if (slideGate == 1 || slideGate == -1) {
                x = slideGate * std::max(0.0f, slideGate * x);
                z = 0.0f;
            } else if (slideGate) {
                // Vertical +1 is forward, i.e. -z.
                z = -(slideGate / 2) * std::max(0.0f, -(slideGate / 2) * z);
                x = 0.0f;
            } else if (std::fabs(x) >= std::fabs(z)) {
                z = 0.0f;
            } else {
                x = 0.0f;
            }
            body.offsetX = std::clamp(x, -kSlideTravel, kSlideTravel);
            body.offsetZ = std::clamp(z, -kSlideTravel, kSlideTravel);
        } else {
            SpringBack(keep, false);
        }

        UpdateLatches();
        if (!turning && !pressLatched && !slideLatched) {
            if (!slideGate && SlideDistance() >= kSlideFire) {
                if (std::fabs(body.offsetX) >= std::fabs(body.offsetZ)) {
                    events.horizontal = body.offsetX > 0.0f ? 1 : -1;
                    slideLatched = events.horizontal;
                } else {
                    events.vertical = body.offsetZ < 0.0f ? 1 : -1;
                    slideLatched = 2 * events.vertical;
                }
                slideGate = slideLatched;
            } else if (body.press >= kPressFire) {
                events.pressed = true;
                pressLatched = true;
            }
        }
        Settle(dt);
        return events;
    }

private:
    V3 previous[kMaxSpheres];
    Approach approach[kMaxSpheres]{};
    bool wasTouching[kMaxSpheres]{};
    bool nowTouching[kMaxSpheres]{};
    float contactTurn = 0.0f;

    void ReleaseContacts() {
        for (bool& touching : wasTouching) touching = false;
        contacts = 0;
        turning = false;
        contactTurn = 0.0f;
        slideGate = 0;
        angle = detent * kDetentDegrees;
    }

    // The mount springs return in ~40 ms.
    void SpringBack(float keep, bool includingPress) {
        if (includingPress) body.press *= keep;
        body.offsetX *= keep;
        body.offsetZ *= keep;
    }

    void UpdateLatches() {
        if (slideLatched && SlideDistance() < kSlideRelease) slideLatched = 0;
        if (pressLatched && body.press < kPressRelease) pressLatched = false;
    }

    // While touched the dial follows the fingers; released, it snaps into
    // its detent.
    void Settle(float dt) {
        if (contacts > 0) {
            displayAngle = angle;
        } else {
            const float keep = std::exp(-std::max(0.0f, dt) / 0.05f);
            displayAngle = angle + (displayAngle - angle) * keep;
        }
    }
};

// XR_EXT_hand_tracking joint indices.
enum Joint : int {
    kPalm = 0, kWrist = 1,
    kThumbMetacarpal = 2, kThumbProximal = 3, kThumbDistal = 4, kThumbTip = 5,
    kIndexMetacarpal = 6, kMiddleMetacarpal = 11, kRingMetacarpal = 16,
    kLittleMetacarpal = 21, kJointCount = 26,
};

// Bones as (parent, child) joint pairs, root to tip per finger.
constexpr int kBoneCount = 19;
constexpr int kBones[kBoneCount][2] = {
    {2, 3}, {3, 4}, {4, 5},
    {6, 7}, {7, 8}, {8, 9}, {9, 10},
    {11, 12}, {12, 13}, {13, 14}, {14, 15},
    {16, 17}, {17, 18}, {18, 19}, {19, 20},
    {21, 22}, {22, 23}, {23, 24}, {24, 25},
};

// Collision spheres: every joint (index = joint), then every bone midpoint
// (index = kJointCount + bone).
inline int BuildSpheres(const V3 joints[kJointCount], const float radii[kJointCount],
                        Sphere out[kJointCount + kBoneCount]) {
    int n = 0;
    for (int j = 0; j < kJointCount; ++j) out[n++] = {joints[j], radii[j]};
    for (const auto& bone : kBones)
        out[n++] = {(joints[bone[0]] + joints[bone[1]]) * 0.5f,
                    0.5f * (radii[bone[0]] + radii[bone[1]])};
    return n;
}

// A rendered hand pressing from above stops on the cap: the whole hand is
// lifted along the dial axis until no sphere that came from above penetrates
// it. Joints are never bent, and spheres that came from the side (gripping
// the rim) are left alone. `approaches` is indexed like BuildSpheres.
inline V3 LiftHand(const V3 joints[kJointCount], const float radii[kJointCount],
                   float radius, const Body& body, const Approach* approaches) {
    float total = 0.0f;
    for (int iteration = 0; iteration < 4; ++iteration) {
        const V3 offset(0, total, 0);
        float lift = 0.0f;
        for (int j = 0; j < kJointCount; ++j)
            if (approaches[j] == Approach::Top)
                lift = std::max(lift, LiftOut(body, radius, joints[j] + offset, radii[j]));
        for (int b = 0; b < kBoneCount; ++b) {
            if (approaches[kJointCount + b] != Approach::Top) continue;
            const int p = kBones[b][0], c = kBones[b][1];
            lift = std::max(lift, LiftOut(body, radius, (joints[p] + joints[c]) * 0.5f + offset,
                                          0.5f * (radii[p] + radii[c])));
        }
        if (lift < 1e-5f) break;
        total += lift;
    }
    return {0.0f, total, 0.0f};
}

} // namespace DialPhysics
