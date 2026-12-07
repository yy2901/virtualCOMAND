#include "../src/DialContact.h"
#include "../src/FingerRotation.h"

#include <cassert>
#include <cmath>

int main() {
    constexpr float radius = 0.055f;
    constexpr float tipRadius = 0.006f;
    // A fingertip sphere touching the top, bevel, or side is contact.
    assert(FingertipTouchesDial(0.0f, 0.014f, 0.0f, radius, tipRadius));
    assert(FingertipTouchesDial(radius + 0.005f, 0.0f, 0.0f, radius, tipRadius));
    assert(FingertipTouchesDial(0.050f, 0.010f, 0.0f, radius, tipRadius));
    assert(!FingertipTouchesDial(0.0f, 0.030f, 0.0f, radius, tipRadius));
    assert(!FingertipTouchesDial(0.080f, 0.0f, 0.0f, radius, tipRadius));
    assert(!FingertipTouchesDial(0.065f, 0.020f, 0.0f, radius, tipRadius));

    FingerRotation rotation;
    FingerRotation::Point points[5]{};
    const FingerRotation::Point original[2] = {{-0.03f, 0.0f}, {0.03f, 0.0f}};
    points[0] = original[0]; points[1] = original[1];
    assert(rotation.Update(0b00011, points).steps == 0);
    points[0].z = points[1].z = 0.001f;
    const auto translated = rotation.Update(0b00011, points);
    assert(std::fabs(translated.degrees) < 0.01f && translated.steps == 0);

    rotation.Reset();
    points[0] = original[0]; points[1] = original[1];
    rotation.Update(0b00011, points);
    auto turn = [&](float degrees) {
        const float angle = degrees * 0.0174532925f;
        const float c = std::cos(angle), s = std::sin(angle);
        for (int i = 0; i < 2; ++i)
            points[i] = {original[i].x * c - original[i].z * s,
                         original[i].x * s + original[i].z * c};
        return rotation.Update(0b00011, points);
    };
    assert(turn(9.0f).steps == 0);
    assert(turn(18.0f).steps == 1); // clockwise advances focus

    rotation.Reset();
    points[0] = original[0]; points[1] = original[1];
    rotation.Update(0b00011, points);
    assert(turn(-9.0f).degrees < 0.0f);
    assert(turn(-18.0f).steps == -1); // counterclockwise goes back

    // Adding a finger preserves rotation of the two continuously tracked tips.
    rotation.Reset();
    points[0] = original[0]; points[1] = original[1];
    rotation.Update(0b00011, points);
    points[2] = {0.0f, 0.03f};
    assert(rotation.Update(0b00111, points).degrees == 0.0f);
    assert(turn(5.0f).degrees > 0.0f);
    assert(rotation.Update(0b00001, points).steps == 0);
}
