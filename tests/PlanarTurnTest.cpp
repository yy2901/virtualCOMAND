#include "../src/PlanarTurn.h"

#include <cassert>
#include <cmath>

int main() {
    constexpr float pi = 3.14159265358979323846f;
    PlanarTurn turn;
    int positive = 0;
    for (int i = 0; i <= 144; ++i) {
        const float angle = 2.0f * pi * i / 144.0f;
        positive += turn.Update(1.2f + 0.05f * std::cos(angle),
                                -0.8f + 0.05f * std::sin(angle));
    }
    assert(positive >= 10 && positive <= 12);

    turn.Reset();
    int negative = 0;
    for (int i = 0; i <= 144; ++i) {
        const float angle = -2.0f * pi * i / 144.0f;
        negative += turn.Update(-1.0f + 0.05f * std::cos(angle),
                                 0.6f + 0.05f * std::sin(angle));
    }
    assert(negative <= -10 && negative >= -12);

    turn.Reset();
    int straight = 0;
    for (int i = 0; i < 100; ++i)
        straight += turn.Update(0.02f * i, 0.5f);
    assert(straight == 0);

    turn.Reset();
    int zigzag = 0;
    for (int i = 0; i < 80; ++i)
        zigzag += turn.Update(0.01f * i, i % 2 == 0 ? 0.0f : 0.004f);
    assert(zigzag == 0);
}
