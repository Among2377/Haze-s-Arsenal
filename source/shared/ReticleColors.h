#pragma once
#include <array>
#include <algorithm>
namespace hazeReticle {
struct RGB {float r,g,b;};
// White remains zero so old settings/packets retain their appearance.
inline constexpr std::array<RGB,5> palette{{{1,1,1},{1,.2f,.2f},{.2f,1,.2f},{0,1,1},{1,1,0}}};
constexpr unsigned clean(unsigned v){return std::min(v,4u);}
constexpr RGB color(unsigned v){return palette[clean(v)];}
}
