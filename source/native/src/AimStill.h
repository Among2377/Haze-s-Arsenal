#pragma once
#include <algorithm>
#include <array>
#include <cmath>
// V6: a real standstill for the first-person eye offset - the rendered eye and the skeleton camera node both nearly
// at rest for a while. Header only, no engine types (tests/core_view.cpp).
namespace hazeAimStill {
using V3 = std::array<float, 3>;
struct Gate {
    static constexpr float speed = 12.f, hold = .12f;   // units / s (an idle sway is slower, a walk is about 80), seconds
    V3 eye{}, node{}; bool set = false; float quiet = 0.f;
    static float gap(const V3& a, const V3& b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
    bool still(const V3& e, const V3& n, float dt) {
        const float t = std::clamp(dt, 0.f, .1f), most = std::max(gap(e, eye), gap(n, node)); const bool rest = set && t > 0.f && most <= speed * t; eye = e; node = n; set = true;
        quiet = rest ? std::min(1.f, quiet + t) : 0.f; return quiet >= hold;
    }
};
}
