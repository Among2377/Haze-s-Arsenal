#pragma once
#include <algorithm>
#include <cmath>
// Existing common styles0..7 retain their IDs. Former nonduplicate sniper
// symbols are ordinary centered2D choices8..12 for every Haze gun.
namespace hazeReticleStyle {
inline constexpr unsigned maximum=13;   // N2: 13 = T crosshair of the slanted-panel HUD preset
inline constexpr unsigned count=maximum+1;
inline constexpr float minimumScale=.5f,maximumScale=10.f;
constexpr unsigned clean(unsigned value){return value>maximum?maximum:value;}
inline float cleanScale(float value){return std::isfinite(value)?std::clamp(value,minimumScale,maximumScale):1.f;}
}
