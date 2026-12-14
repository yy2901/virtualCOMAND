#include "../src/DialGesture.h"

#include <cassert>
#include <cmath>

int main() {
    DialGesture gesture;
    FingerRotation::Point points[5]{};

    // Opposite fingertips turning the dial produce turn steps and no swipe.
    const FingerRotation::Point opposite[2] = {{-0.03f, 0.0f}, {0.03f, 0.0f}};
    int steps = 0, swipes = 0;
    for (int frame = 0; frame <= 10; ++frame) {
        const float angle = frame * 3.0f * 0.0174532925f;
        const float c = std::cos(angle), s = std::sin(angle);
        for (int i = 0; i < 2; ++i)
            points[i] = {opposite[i].x * c - opposite[i].z * s,
                         opposite[i].x * s + opposite[i].z * c};
        const auto result = gesture.Update(0b00011, points);
        steps += result.steps;
        swipes += result.horizontal != 0 || result.vertical != 0;
    }
    assert(gesture.state == DialGesture::State::Rotate);
    assert(steps == 1 && swipes == 0);

    // Lifting every finger ends the gesture.
    assert(gesture.Update(0, points).steps == 0);
    assert(gesture.state == DialGesture::State::Idle);

    // Fingertips bunched on one side sliding forward are a swipe, even though
    // they also sweep an angle around the dial axis.
    const FingerRotation::Point side[3] = {
        {0.030f, -0.010f}, {0.035f, 0.0f}, {0.030f, 0.010f}};
    steps = 0;
    int vertical = 0, horizontal = 0;
    for (int frame = 0; frame <= 15; ++frame) {
        for (int i = 0; i < 3; ++i)
            points[i + 1] = {side[i].x, side[i].z - frame * 0.002f};
        const auto result = gesture.Update(0b01110, points);
        steps += result.steps;
        vertical += result.vertical;
        horizontal += result.horizontal;
    }
    assert(gesture.state == DialGesture::State::Swipe);
    assert(steps == 0 && horizontal == 0 && vertical == 1); // -z is forward

    // A completed swipe emits nothing more until the fingers lift.
    gesture.Reset();
    for (int frame = 0; frame <= 30; ++frame) {
        for (int i = 0; i < 2; ++i)
            points[i] = {opposite[i].x + frame * 0.002f, opposite[i].z};
        const auto result = gesture.Update(0b00011, points);
        horizontal += result.horizontal;
        steps += result.steps;
    }
    assert(horizontal == 1 && steps == 0);

    // A finger sliding off the dial mid-swipe does not restart the swipe.
    gesture.Reset();
    horizontal = 0;
    for (int frame = 0; frame <= 12; ++frame) {
        const uint32_t mask = frame < 4 ? 0b01110 : 0b00110;
        for (int i = 0; i < 3; ++i)
            points[i + 1] = {side[i].x - frame * 0.002f, side[i].z};
        horizontal += gesture.Update(mask, points).horizontal;
    }
    assert(horizontal == -1);

    // Fingertips clustered on one side turning around the dial axis are a turn,
    // even though their centroid travels far enough for a swipe.
    gesture.Reset();
    const FingerRotation::Point cluster[3] = {
        {-0.010f, -0.045f}, {0.0f, -0.050f}, {0.010f, -0.045f}};
    steps = 0;
    int swipesFromTurn = 0;
    for (int frame = 0; frame <= 15; ++frame) {
        const float angle = frame * 3.0f * 0.0174532925f;
        const float c = std::cos(angle), s = std::sin(angle);
        for (int i = 0; i < 3; ++i)
            points[i + 1] = {cluster[i].x * c - cluster[i].z * s,
                             cluster[i].x * s + cluster[i].z * c};
        const auto result = gesture.Update(0b01110, points);
        steps += result.steps;
        swipesFromTurn += result.horizontal != 0 || result.vertical != 0;
    }
    assert(gesture.state == DialGesture::State::Rotate);
    assert(swipesFromTurn == 0 && steps == 2);

    // A single fingertip never starts a turn or a swipe.
    gesture.Reset();
    for (int frame = 0; frame <= 20; ++frame) {
        points[1] = {0.03f + frame * 0.003f, 0.0f};
        const auto result = gesture.Update(0b00010, points);
        assert(result.steps == 0 && result.horizontal == 0 && result.vertical == 0);
    }
}
