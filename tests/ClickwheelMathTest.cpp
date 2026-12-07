#include "../src/ClickwheelMath.h"

#include <cassert>

int main() {
    constexpr float radius = 0.07f;
    assert(WheelZoneAt(0, 0, radius) == WheelZone::Center);
    assert(WheelZoneAt(0, 0.045f, radius) == WheelZone::Down);
    assert(WheelZoneAt(0, -0.045f, radius) == WheelZone::Up);
    assert(WheelZoneAt(-0.045f, 0, radius) == WheelZone::Left);
    assert(WheelZoneAt(0.045f, 0, radius) == WheelZone::Right);
    assert(WheelZoneAt(0.065f, 0, radius) == WheelZone::None);
}
