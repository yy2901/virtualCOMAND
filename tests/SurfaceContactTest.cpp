#include "../src/SurfaceContact.h"

#include <cassert>

using SurfaceContact::For;
using SurfaceContact::Lifted;
using SurfaceContact::Touching;

int main() {
    constexpr float tip = 0.008f;
    const auto palm = For(true);
    const auto air = For(false);
    // On the palm, tracking that reports a resting fingertip 15 mm up still touches.
    assert(Touching(palm, false, tip + 0.015f, tip));
    assert(!Touching(palm, false, tip + 0.020f, tip));
    // In the air the same hover does not start contact.
    assert(!Touching(air, false, tip + 0.015f, tip));
    assert(Touching(air, false, tip + 0.009f, tip));
    // Once touching, jitter up to the release gap keeps the same contact.
    assert(Touching(palm, true, tip + 0.022f, tip));
    assert(!Touching(palm, true, tip + 0.026f, tip));
    assert(Touching(air, true, tip + 0.013f, tip));
    assert(!Touching(air, true, tip + 0.015f, tip));
    // Re-arming for the next tap needs a lift past release.
    assert(!Lifted(palm, tip + 0.022f, tip) && Lifted(palm, tip + 0.026f, tip));
    assert(!Lifted(air, tip + 0.013f, tip) && Lifted(air, tip + 0.015f, tip));
    return 0;
}
