#pragma once
namespace hazeAmmo {
inline constexpr unsigned count=6;
inline constexpr unsigned standard(unsigned c){return 0x2800+c*2;}
inline constexpr unsigned silver(unsigned c){return standard(c)+1;}
inline constexpr unsigned keyword(unsigned c){return 0x2820+c;}
}
