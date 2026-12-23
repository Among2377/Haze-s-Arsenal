#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace hazePrices {
inline float multiplier(float v) {return std::isfinite(v)&&v>=.1f&&v<=10.f?v:1.f;}
inline std::int32_t scaled(std::int32_t base,float factor) {
 return static_cast<std::int32_t>(std::clamp(std::round(static_cast<double>(base)*multiplier(factor)),1.0,2147483647.0));
}
}
