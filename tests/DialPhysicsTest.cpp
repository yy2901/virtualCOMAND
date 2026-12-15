#include "../src/DialPhysics.h"

#include <cassert>
#include <cmath>
#include <cstdio>

using namespace DialPhysics;

namespace {
constexpr float kR = 0.04f;
constexpr float kTip = 0.008f;
constexpr float kDt = 1.0f / 72.0f;

bool Near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }

void Accumulate(Events& total, const Events& e) {
    total.steps += e.steps;
    total.horizontal += e.horizontal;
    total.vertical += e.vertical;
    total.pressed |= e.pressed;
}

// Moves every sphere far away until the knob settles and collisions go live.
void Release(Knob& knob, int count = 2) {
    Sphere away[3];
    for (int i = 0; i < count; ++i) away[i] = {{0.0f, 0.2f + 0.03f * i, 0.0f}, kTip};
    for (int frame = 0; frame < 15; ++frame) knob.Step(away, count, kR, kDt);
    assert(knob.collisionReady);
}

// Lowers one fingertip at (x, z) from above into the cap to `depth`, then lifts it.
Events Poke(Knob& knob, float x, float z, float depth) {
    Events total;
    const float top = kHalfHeight + kTip;
    for (int frame = 0; frame <= 40; ++frame) {
        const float t = frame <= 20 ? frame / 20.0f : (40 - frame) / 20.0f;
        const Sphere tip{{x, top + 0.01f - t * (0.01f + depth), z}, kTip};
        Accumulate(total, knob.Step(&tip, 1, kR, kDt));
    }
    Release(knob, 1);
    return total;
}

// Two fingertips approach the rim from the side at opposite angles `start`
// and start + 180 degrees, then move together.
struct Grip {
    float angle = 0.0f;
    float dx = 0.0f, dz = 0.0f;
    float inset = 0.001f; // how far the fingertips sink into the rim
    void Fill(Sphere tips[2]) const {
        for (int i = 0; i < 2; ++i) {
            const float a = angle + i * kPi;
            const float r = kR + kTip - inset;
            tips[i] = {{r * std::cos(a) + dx, 0.0f, r * std::sin(a) + dz}, kTip};
        }
    }
};

Events Grab(Knob& knob, Grip& grip) {
    Events total;
    const float inset = grip.inset;
    grip.inset = -0.003f;
    Sphere tips[2];
    grip.Fill(tips);
    Accumulate(total, knob.Step(tips, 2, kR, kDt));
    grip.inset = inset;
    grip.Fill(tips);
    Accumulate(total, knob.Step(tips, 2, kR, kDt));
    return total;
}

// Turns the grip by `degrees` in 2-degree frames; positive turns +x toward +z.
int Turn(Knob& knob, float degrees) {
    Grip grip;
    int steps = Grab(knob, grip).steps;
    const int frames = static_cast<int>(std::fabs(degrees) / 2.0f);
    for (int frame = 1; frame <= frames; ++frame) {
        grip.angle = (degrees > 0 ? 2.0f : -2.0f) * frame * kPi / 180.0f;
        Sphere tips[2];
        grip.Fill(tips);
        steps += knob.Step(tips, 2, kR, kDt).steps;
    }
    return steps;
}

// Drags the gripped dial by (x, z) metres over 20 frames.
Events Slide(Knob& knob, float x, float z, float gripAngle = kPi / 2) {
    Grip grip;
    grip.angle = gripAngle;
    Events total = Grab(knob, grip);
    for (int frame = 1; frame <= 20; ++frame) {
        grip.dx = x * frame / 20.0f;
        grip.dz = z * frame / 20.0f;
        Sphere tips[2];
        grip.Fill(tips);
        Accumulate(total, knob.Step(tips, 2, kR, kDt));
    }
    return total;
}
} // namespace

int main() {
    // Signed distance against the rendered profile and the hidden stalk.
    V3 n;
    assert(Near(SignedDistance({0, kHalfHeight + 0.01f, 0}, kR, &n), 0.01f, 1e-5f));
    assert(Near(n.y, 1.0f, 1e-4f));
    assert(Near(SignedDistance({kR + 0.005f, 0, 0}, kR, &n), 0.005f, 1e-4f));
    assert(Near(n.x, 1.0f, 1e-3f));
    assert(Near(SignedDistance({0, kHalfHeight - 0.003f, 0}, kR, &n), -0.003f, 1e-5f));
    assert(n.y > 0.99f);
    assert(SignedDistance({0, -0.02f, 0}, kR, &n) < 0 && n.y > 0.99f);
    assert(SignedDistance({0, -kStalkDepth - 0.01f, 0}, kR) > 0);

    // Penetrating spheres lift out along the dial axis.
    {
        const Body body;
        const V3 inside(0.01f, kHalfHeight - 0.004f, 0.0f);
        assert(Near(LiftOut(body, kR, inside, kTip), 0.004f + kTip, 2e-4f));
        assert(LiftOut(body, kR, {0.0f, 0.05f, 0.0f}, kTip) == 0.0f);
    }

    // Pressing from above clicks once anywhere on the flat cap; resting or
    // tracking jitter of a few millimetres does not.
    {
        Knob knob; Release(knob, 1);
        Events e = Poke(knob, 0.0f, 0.0f, 0.012f);
        assert(e.pressed && e.horizontal == 0 && e.vertical == 0 && e.steps == 0);
        assert(knob.body.press < Knob::kPressRelease && !knob.pressLatched);
        e = Poke(knob, 0.0f, -0.8f * kR, 0.012f);
        assert(e.pressed && e.vertical == 0);
        assert(!Poke(knob, 0.0f, 0.0f, 0.004f).pressed);
        // Fingers pushing into the bevel (gripping from above) never press.
        assert(!Poke(knob, 0.93f * kR, 0.0f, 0.015f).pressed);
        // Nor does a finger sliding in sideways over the rim, deep in the cap.
        bool pressed = false;
        for (int frame = 0; frame <= 20; ++frame) {
            const Sphere tip{{kR + kTip + 0.002f - frame * 0.0025f,
                              kHalfHeight + kTip - 0.010f, 0.0f}, kTip};
            pressed |= knob.Step(&tip, 1, kR, kDt).pressed;
        }
        assert(!pressed);
        Release(knob, 1);
        assert(Poke(knob, 0.0f, 0.0f, 0.012f).pressed);
    }

    // Dragging the gripped dial slides it on a "+" gate: forward is -z.
    {
        Knob knob; Release(knob);
        Events e = Slide(knob, 0.0f, -0.018f);
        assert(e.vertical == 1 && e.horizontal == 0 && !e.pressed && e.steps == 0);
        assert(Near(knob.body.offsetZ, -Knob::kSlideTravel, 1e-5f) && knob.body.offsetX == 0.0f);
        Release(knob);
        assert(knob.SlideDistance() < 1e-4f && !knob.slideLatched);
        assert(Slide(knob, 0.0f, 0.018f).vertical == -1);
        Release(knob);
        e = Slide(knob, 0.018f, 0.002f, 0.0f);
        assert(e.horizontal == 1 && e.vertical == 0 && knob.body.offsetZ == 0.0f);
        Release(knob);
        assert(Slide(knob, -0.018f, 0.0f, 0.0f).horizontal == -1);
        Release(knob);
        // Pulling the hand back past center after a slide does not bounce
        // into the opposite direction; the dial stays on its half-axis.
        {
            Grip grip;
            Events total = Grab(knob, grip);
            for (int frame = 1; frame <= 60; ++frame) {
                const float t = frame <= 20 ? frame / 20.0f : 1.0f - (frame - 20) / 20.0f;
                grip.dx = 0.018f * std::max(-1.0f, t);
                Sphere tips[2];
                grip.Fill(tips);
                Accumulate(total, knob.Step(tips, 2, kR, kDt));
                assert(knob.body.offsetX >= 0.0f);
            }
            assert(total.horizontal == 1 && knob.body.offsetX == 0.0f);
            Release(knob);
            assert(Slide(knob, -0.018f, 0.0f).horizontal == -1);
            Release(knob);
        }
        // Short drags spring back without an event.
        e = Slide(knob, 0.009f, 0.0f);
        assert(e.horizontal == 0);
        Release(knob);
    }

    // A single fingertip pushing radially slides; moving tangentially turns.
    {
        Knob knob; Release(knob, 1);
        Events total;
        for (int frame = 0; frame <= 20; ++frame) {
            const float x = kR + kTip + 0.003f - (frame ? 0.004f + frame * 0.001f : 0.0f);
            const Sphere tip{{x, 0.0f, 0.0f}, kTip};
            Accumulate(total, knob.Step(&tip, 1, kR, kDt));
        }
        assert(total.horizontal == -1 && total.steps == 0);
        Release(knob, 1);
        int steps = 0;
        for (int frame = 0; frame <= 8; ++frame) {
            const float a = frame * 2.0f * kPi / 180.0f;
            const float r = kR + kTip - (frame ? 0.001f : -0.003f);
            const Sphere tip{{r * std::cos(a), 0.0f, r * std::sin(a)}, kTip};
            const Events e = knob.Step(&tip, 1, kR, kDt);
            steps += e.steps;
            assert(e.horizontal == 0 && e.vertical == 0);
        }
        assert(steps == 1);
        Release(knob, 1);
    }

    // Turning: the first detent clicks after ~10.5 degrees, then every 18.
    {
        Knob knob; Release(knob);
        assert(Turn(knob, 12.0f) == 1);
        assert(knob.SlideDistance() < 0.001f);
        Release(knob);
        assert(knob.angle == 18.0f && Near(knob.displayAngle, 18.0f, 0.5f));
        assert(Turn(knob, 8.0f) == 0);
        Release(knob);
        assert(knob.angle == 18.0f);
        assert(Turn(knob, -30.0f) == -2);
        Release(knob);
    }

    // A turn latches out press until every finger lifts.
    {
        Knob knob; Release(knob, 3);
        Grip grip;
        Sphere spheres[3];
        Grab(knob, grip);
        int steps = 0;
        bool pressed = false;
        for (int frame = 0; frame <= 25; ++frame) {
            if (frame <= 10) grip.angle = frame * 2.0f * kPi / 180.0f;
            grip.Fill(spheres);
            const float depth = frame <= 10 ? -0.005f : 0.012f * (frame - 10) / 15.0f;
            spheres[2] = {{0.0f, kHalfHeight + kTip - depth, 0.0f}, kTip};
            const Events e = knob.Step(spheres, 3, kR, kDt);
            steps += e.steps;
            pressed |= e.pressed;
        }
        assert(steps == 1 && knob.turning && !pressed);
        Release(knob, 3);
        assert(Poke(knob, 0, 0, 0.012f).pressed);
    }

    // A hand that starts inside the dial is ignored until it clears it.
    {
        Knob knob;
        const Sphere inside{{0, 0, 0}, kTip};
        for (int frame = 0; frame < 5; ++frame)
            assert(!knob.Step(&inside, 1, kR, kDt).pressed);
        assert(!knob.collisionReady && knob.body.press == 0.0f);
        Release(knob, 1);
        assert(Poke(knob, 0, 0, 0.012f).pressed);
    }

    // Rendered hand: pressing from above lifts the whole hand onto the cap;
    // gripping fingers that came from the side are left alone.
    {
        V3 joints[kJointCount];
        float radii[kJointCount];
        for (int j = 0; j < kJointCount; ++j) {
            radii[j] = kTip;
            joints[j] = {0.0f, 0.06f, 0.05f - 0.004f * j};
        }
        joints[10] = {0.0f, kHalfHeight + kTip - 0.006f, 0.0f}; // index tip 6 mm in
        Approach approaches[kJointCount + kBoneCount];
        for (Approach& a : approaches) a = Approach::Top;
        const Body body;
        const V3 lift = LiftHand(joints, radii, kR, body, approaches);
        assert(lift.x == 0.0f && lift.z == 0.0f && Near(lift.y, 0.006f, 3e-4f));
        for (int j = 0; j < kJointCount; ++j)
            assert(body.Distance(joints[j] + lift, kR) >= radii[j] - 3e-4f);
        approaches[10] = Approach::Side;
        approaches[kJointCount + 6] = Approach::Side; // index distal-tip bone
        assert(LiftHand(joints, radii, kR, body, approaches).y == 0.0f);
    }

    std::puts("DialPhysicsTest passed");
    return 0;
}
