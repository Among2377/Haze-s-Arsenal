#pragma once
#include <array>

namespace hazeMuzzle {
struct AnchorPoint { unsigned local; float x, y, z; };
// Approximate barrel exits in the original equipped WNAM model's frame.
// The source audit includes world models separately, and all root transforms are identity.
inline constexpr std::array points{
    AnchorPoint{0x0801, -1.596f, 24.706f, -0.020f}, // HK416
    AnchorPoint{0x1000, -2.175f, 33.998f, -0.055f}, // M4A1
    AnchorPoint{0x1003, 0.486f, 6.359f, 2.523f}, // P90
    AnchorPoint{0x1004, 0.221f, 27.924f, 1.915f}, // AK47
    AnchorPoint{0x1005, -3.586f, 56.700f, 0.208f}, // L118A2
    AnchorPoint{0x1007, 0.037f, 9.410f, 0.290f}, // Colt M1911
    AnchorPoint{0x1008, -0.231f, 8.625f, -0.539f}, // Beretta 92FS
    AnchorPoint{0x1009, 0.120f, 7.728f, 0.509f}, // Glock 19
    AnchorPoint{0x100A, -1.430f, 47.378f, -0.623f}, // Mk.14 EBR
    AnchorPoint{0x100B, -2.267f, 18.281f, 1.982f}, // MP5
    AnchorPoint{0x100C, 0.339f, 15.262f, 2.318f}, // MP7
    AnchorPoint{0x100D, -0.769f, 38.783f, -0.558f}, // M16A1
    AnchorPoint{0x100E, -2.631f, 41.718f, 0.027f}, // HK G28
    AnchorPoint{0x100F, -1.837f, 30.985f, 1.226f}, // VSS
    AnchorPoint{0x1010, -2.940f, 57.471f, 3.425f}, // SVD-63
    AnchorPoint{0x1011, -1.998f, 59.726f, -0.005f}, // Mosin Nagant
    AnchorPoint{0x1012, -1.263f, 48.915f, 0.976f}, // Hunting Rifle (Scoped)
    AnchorPoint{0x1013, -0.903f, 10.354f, 2.534f}, // Uzi
    AnchorPoint{0x1015, -0.622f, 37.402f, 1.018f}, // ACR
    AnchorPoint{0x1016, 0.238f, 38.115f, 1.831f}, // AK74
    AnchorPoint{0x1017, 0.000f, 53.697f, -1.757f}, // Barrett 50 Cal
    AnchorPoint{0x1019, -1.744f, 18.786f, -2.329f}, // Magnum Revolver
    AnchorPoint{0x101A, 0.269f, 32.956f, 1.414f}, // AA12
    AnchorPoint{0x101B, -2.426f, 47.259f, 1.315f}, // Remington 870
    AnchorPoint{0x101C, -1.842f, 33.698f, 0.366f}, // Double Barrel Sawed Off
    AnchorPoint{0x101D, -2.793f, 40.352f, 0.033f}, // M1014 JSCS
    AnchorPoint{0x101E, -3.001f, 47.056f, -1.937f}, // Winchester M1887 Shotgun
    AnchorPoint{0x101F, -0.219f, 26.411f, 0.617f}, // Mk.16 SCAR-L
    AnchorPoint{0x1020, -0.065f, 31.471f, 0.813f}, // Mk.17 SCAR-H
    AnchorPoint{0x1021, -0.030f, 16.370f, -1.272f}, // Golden Anaconda
    AnchorPoint{0x1022, -0.139f, 43.969f, -0.269f}, // G3SG1
    AnchorPoint{0x1023, 0.241f, 19.856f, 0.108f}, // AUG A3
    AnchorPoint{0x1024, 0.033f, 39.478f, 1.845f}, // Saiga-12
    AnchorPoint{0x1025, -2.526f, 54.075f, 0.980f}, // Double Barrel
    AnchorPoint{0x1026, 0.488f, 17.705f, 1.413f}, // KRISS Vector
    AnchorPoint{0x1027, -0.747f, 31.344f, 0.064f}, // G36A1
    AnchorPoint{0x1028, -0.269f, 11.707f, -1.217f}, // Desert Eagle
    AnchorPoint{0x1029, -0.151f, 24.654f, 3.108f}, // PPSh-41
    AnchorPoint{0x102B, -0.614f, 17.772f, 1.529f}, // UMP45
    AnchorPoint{0x102C, -5.054f, 65.263f, 2.331f}, // SSG-08
    AnchorPoint{0x102D, 0.133f, 48.249f, 0.063f}, // M16A4
    AnchorPoint{0x102E, -2.108f, 35.366f, -1.402f}, // M249 SAW
    AnchorPoint{0x102F, -2.470f, 39.319f, 1.804f}, // wz. 96C Beryl
    AnchorPoint{0x1030, -0.169f, 62.556f, -4.137f}, // Minigun
};
}
