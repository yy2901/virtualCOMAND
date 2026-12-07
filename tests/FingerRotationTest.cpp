#include "../src/FingerRotation.h"

#include <cassert>
#include <cmath>

int main() {
    FingerRotation rotation;
    FingerRotation::Point points[5]{};
    points[0] = {-0.02f, 0.0f};
    points[1] = {0.02f, 0.0f};
    assert(rotation.Update(0b00011, points).steps == 0);

    // Translation of both fingertips must not rotate the UI.
    points[0] = {-0.005f, 0.01f};
    points[1] = {0.035f, 0.01f};
    const auto translated = rotation.Update(0b00011, points);
    assert(std::fabs(translated.degrees) < 0.001f && translated.steps == 0);

    // Two clockwise 9-degree increments form one 18-degree selection step.
    auto turn = [&](float degrees) {
        const float angle = degrees * 0.0174532925f;
        const float c = std::cos(angle), s = std::sin(angle);
        points[0] = {0.015f - 0.02f * c, 0.01f + 0.02f * s};
        points[1] = {0.015f + 0.02f * c, 0.01f - 0.02f * s};
        return rotation.Update(0b00011, points);
    };
    assert(turn(-9.0f).steps == 0);
    assert(turn(-18.0f).steps == 1);

    // Changing the set of contacting fingers starts a fresh baseline.
    points[2] = {0.0f, 0.025f};
    assert(rotation.Update(0b00111, points).steps == 0);
    assert(rotation.Update(0b00001, points).steps == 0);

    rotation.Reset();
    points[0] = {-0.02f, 0.0f};
    points[1] = {0.02f, 0.0f};
    rotation.Update(0b00011, points);
    points[0] = {-0.02f * std::cos(0.1570796f), 0.02f * std::sin(0.1570796f)};
    points[1] = {0.02f * std::cos(0.1570796f), -0.02f * std::sin(0.1570796f)};
    assert(rotation.Update(0b00011, points).degrees < 0.0f);
}
