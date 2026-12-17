#pragma once

// Fingertip-to-surface contact for Wheel/Pad. Tracking of a right fingertip
// resting on the left palm often reports it hovering a little above the
// surface, so palm contact starts generously. In the air there is nothing to
// stop the finger, and a wide window would count approach drift as sliding,
// so it stays tight. Both release only once the finger clearly lifts, which
// keeps jitter from splitting one touch in two.
namespace SurfaceContact {

struct Gaps {
    float enter;
    float release;
};

constexpr Gaps kPalm{0.018f, 0.024f};
constexpr Gaps kAir{0.010f, 0.014f};

inline Gaps For(bool onPalm) { return onPalm ? kPalm : kAir; }

// height: fingertip joint height above the surface plane (local +Y).
inline bool Touching(const Gaps& gaps, bool wasTouching, float height, float tipRadius) {
    return height <= tipRadius + (wasTouching ? gaps.release : gaps.enter);
}

// A new tap may start only after the finger has lifted past release.
inline bool Lifted(const Gaps& gaps, float height, float tipRadius) {
    return height > tipRadius + gaps.release;
}

}  // namespace SurfaceContact
