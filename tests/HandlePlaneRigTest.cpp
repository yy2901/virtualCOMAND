#include "../src/HandlePlaneRig.h"

#include <cassert>
#include <cmath>

using OVR::Matrix4f;
using OVR::Posef;
using OVR::Quatf;
using OVR::Vector3f;

namespace {

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

Vector3f Normal(const Posef& pose) { return pose.Rotation.Rotate(Vector3f(0, 1, 0)); }

// Surface lying flat, forward along -Z, as the palm hands it over on detach.
Posef FlatSurface() {
    return Posef(Quatf::LookRotation(Vector3f(0, 0, -1), Vector3f(0, 1, 0)),
                 Vector3f(0.1f, 1.0f, -0.3f));
}

void TestSlaveTiltsRightAfterPalmDetach() {
    constexpr float r = 0.05f;
    const Posef master = FlatSurface();
    Posef surface = master;
    float halfSize = r;
    HandlePlaneRig rig = HandlePlaneRig::FromPalm(r);
    rig.Fit(master, surface, halfSize);
    assert(Near(Normal(surface).y, 1.0f));

    // Raise the slave 3 cm without touching the size handle first.
    const Vector3f slave = Matrix4f(master).Transform(rig.SlaveLocal());
    rig.SetSlaveFromTip(master, slave + Vector3f(0, 0.03f, 0));
    rig.Fit(master, surface, halfSize);
    assert(rig.fitted);
    assert(Normal(surface).y < 0.9f);
    assert(Near(halfSize, r));
}

void TestSlaveStartsOnOutline() {
    constexpr float r = 0.05f;
    const HandlePlaneRig rig = HandlePlaneRig::FromPalm(r);
    const Vector3f slave = rig.SlaveLocal();
    assert(Near(slave.x, r) && Near(slave.y, 0.0f) && Near(slave.z, 0.0f));
}

void TestSnapKeepsSlaveOnOutlineAfterResize() {
    const Posef master = FlatSurface();
    Posef surface = master;
    float halfSize = 0.05f;
    HandlePlaneRig rig = HandlePlaneRig::FromPalm(0.05f);
    // Pull the size handle out: diameter grows from 10 cm to 14 cm.
    rig.SetSizeFromTip(master, Matrix4f(master).Transform(Vector3f(0, 0, 0.09f)));
    rig.Fit(master, surface, halfSize);
    assert(Near(halfSize, 0.07f));
    for (bool square : {false, true}) {
        rig.SnapSlaveToOutline(master, surface, halfSize, square);
        const Vector3f local = Matrix4f(surface).Inverted().Transform(
            Matrix4f(master).Transform(rig.SlaveLocal()));
        assert(Near(local.y, 0.0f));
        const float extent = square ? std::fmax(std::fabs(local.x), std::fabs(local.z))
                                    : std::hypot(local.x, local.z);
        assert(Near(extent, halfSize));
        assert(local.x > 0.0f);
    }
}

void TestSnapPreservesFittedTilt() {
    const Posef master = FlatSurface();
    Posef surface = master;
    float halfSize = 0.05f;
    HandlePlaneRig rig = HandlePlaneRig::FromPalm(0.05f);
    const Vector3f slave = Matrix4f(master).Transform(rig.SlaveLocal());
    rig.SetSlaveFromTip(master, slave + Vector3f(0.02f, 0.04f, 0.01f));
    rig.Fit(master, surface, halfSize);
    const Vector3f tilted = Normal(surface);
    rig.SnapSlaveToOutline(master, surface, halfSize, true);
    rig.Fit(master, surface, halfSize);
    assert(rig.fitted);
    assert(Normal(surface).Dot(tilted) > 0.9999f);
}

}  // namespace

int main() {
    TestSlaveTiltsRightAfterPalmDetach();
    TestSlaveStartsOnOutline();
    TestSnapKeepsSlaveOnOutlineAfterResize();
    TestSnapPreservesFittedTilt();
    return 0;
}
