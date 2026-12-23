#pragma once
#include <array>
#include <string_view>
#include <cstdint>
namespace hazeMagazineVisual {
struct PieceSpec { const char* shape; std::uint16_t vertices, triangles; const char* body; const char* mag; };
struct ModelSpec { std::uint32_t local; const char* model; const char* donor; const PieceSpec* pieces; std::size_t count; };
inline constexpr PieceSpec pieces0[] = {
    {"Magazine", 2022, 3698, "", "Mag0"},
};
inline constexpr PieceSpec pieces1[] = {
    {"Crossbow:0_6", 13519, 18326, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces2[] = {
    {"Crossbow:0_6", 13519, 18326, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces3[] = {
    {"001", 878, 1232, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces4[] = {
    {"001", 4521, 5559, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces5[] = {
    {"MAIN", 20157, 35792, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces6[] = {
    {"001", 4650, 5101, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces7[] = {
    {"001", 5481, 6460, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces8[] = {
    {"001", 3363, 3416, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces9[] = {
    {"Crossbow:0:0", 9774, 8491, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces10[] = {
    {"HazeEBR", 9644, 8375, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces11[] = {
    {"001", 14143, 19662, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces12[] = {
    {"Crossbow:0_1", 2502, 2511, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces13[] = {
    {"Crossbow:0:0", 1981, 1978, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces14[] = {
    {"Object_6", 3418, 1344, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces15[] = {
    {"Object_6", 3418, 1344, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces16[] = {
    {"vss_06_low_VSS_Vintorez_low_01", 16945, 18041, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces17[] = {
    {"001", 33780, 40183, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces18[] = {
    {"001", 6187, 7385, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces19[] = {
    {"1stPersonDwarvenDagger:0", 6187, 7385, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces20[] = {
    {"Crossbow:0:0", 8149, 6828, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces21[] = {
    {"OrcishSword:6", 783, 1038, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces22[] = {
    {"OrcishSword:6", 783, 1038, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces23[] = {
    {"001", 13268, 11574, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces24[] = {
    {"001", 8680, 10679, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces25[] = {
    {"001", 27317, 25875, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces26[] = {
    {"HazeSCARL", 22283, 20605, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces27[] = {
    {"001", 7592, 5846, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces28[] = {
    {"HazeSCARH", 4749, 3373, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces29[] = {
    {"001", 11824, 14035, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces30[] = {
    {"HazeG3SG1", 7530, 9093, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces31[] = {
    {"001", 10920, 10373, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces32[] = {
    {"001", 21257, 11894, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces33[] = {
    {"001", 11887, 12074, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces34[] = {
    {"001", 8160, 4315, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces35[] = {
    {"001", 11953, 5901, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces36[] = {
    {"001", 10974, 12410, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces37[] = {
    {"001", 10372, 11207, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces38[] = {
    {"001", 10027, 10005, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces39[] = {
    {"001", 8008, 5895, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces40[] = {
    {"HazeM16A4", 6494, 4389, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces41[] = {
    {"M249_Low", 13784, 13936, "Body0", "Mag0"},
};
inline constexpr PieceSpec pieces42[] = {
    {"ammo", 2880, 3840, "", "Mag0"},
    {"wz96C_transparent_magazine", 2358, 2436, "", "Mag1"},
};
inline constexpr PieceSpec pieces43[] = {
    {"ammo", 2880, 3840, "", "Mag0"},
    {"wz96C_transparent_magazine", 2358, 2436, "", "Mag1"},
};
inline constexpr ModelSpec modelSpecs[] = {
    {0x000801, "DRSA\\HK416.nif", "Haze\\MagazineVisuals\\000801_0.nif", pieces0, std::size(pieces0)},
    {0x001000, "DRSA\\Carbine_1_NoSup.nif", "Haze\\MagazineVisuals\\001000_0.nif", pieces1, std::size(pieces1)},
    {0x001000, "DRSA\\Carbine_1.nif", "Haze\\MagazineVisuals\\001000_1.nif", pieces2, std::size(pieces2)},
    {0x001003, "DRSA\\P90.nif", "Haze\\MagazineVisuals\\001003_0.nif", pieces3, std::size(pieces3)},
    {0x001004, "Rifles\\1stpersonAK47.nif", "Haze\\MagazineVisuals\\001004_0.nif", pieces4, std::size(pieces4)},
    {0x001005, "DRSA\\L118A2NoSup.nif", "Haze\\MagazineVisuals\\001005_0.nif", pieces5, std::size(pieces5)},
    {0x001007, "J3X\\crossbow\\heavy\\Colt.nif", "Haze\\MagazineVisuals\\001007_0.nif", pieces6, std::size(pieces6)},
    {0x001008, "J3X\\crossbow\\light\\Beretta 92fs.nif", "Haze\\MagazineVisuals\\001008_0.nif", pieces7, std::size(pieces7)},
    {0x001009, "J3X\\crossbow\\heavy\\glock.nif", "Haze\\MagazineVisuals\\001009_0.nif", pieces8, std::size(pieces8)},
    {0x00100A, "Rifles\\EBR.nif", "Haze\\MagazineVisuals\\00100A_0.nif", pieces9, std::size(pieces9)},
    {0x00100A, "Haze\\WeaponVisuals\\EBR_NoMuzzle.nif", "Haze\\MagazineVisuals\\00100A_1.nif", pieces10, std::size(pieces10)},
    {0x00100B, "Rifles\\1stpersonMP5.nif", "Haze\\MagazineVisuals\\00100B_0.nif", pieces11, std::size(pieces11)},
    {0x00100C, "Rifles\\1stpersonMP7.nif", "Haze\\MagazineVisuals\\00100C_0.nif", pieces12, std::size(pieces12)},
    {0x00100D, "Rifles\\M16.nif", "Haze\\MagazineVisuals\\00100D_0.nif", pieces13, std::size(pieces13)},
    {0x00100E, "DRSA\\G28.nif", "Haze\\MagazineVisuals\\00100E_0.nif", pieces14, std::size(pieces14)},
    {0x00100E, "DRSA\\G28sup.nif", "Haze\\MagazineVisuals\\00100E_1.nif", pieces15, std::size(pieces15)},
    {0x00100F, "DRSA\\VSS.nif", "Haze\\MagazineVisuals\\00100F_0.nif", pieces16, std::size(pieces16)},
    {0x001010, "Rifles\\SVD63.nif", "Haze\\MagazineVisuals\\001010_0.nif", pieces17, std::size(pieces17)},
    {0x001013, "Rifles\\1stPersonUzi.nif", "Haze\\MagazineVisuals\\001013_0.nif", pieces18, std::size(pieces18)},
    {0x001013, "Haze\\WeaponVisuals\\Uzi_SL.nif", "Haze\\MagazineVisuals\\001013_1.nif", pieces19, std::size(pieces19)},
    {0x001015, "Rifles\\ACR.nif", "Haze\\MagazineVisuals\\001015_0.nif", pieces20, std::size(pieces20)},
    {0x001016, "Haze\\BBMR\\ak74\\weapon.nif", "Haze\\MagazineVisuals\\001016_0.nif", pieces21, std::size(pieces21)},
    {0x001016, "Haze\\WeaponVisuals\\AK74_SL.nif", "Haze\\MagazineVisuals\\001016_1.nif", pieces22, std::size(pieces22)},
    {0x001017, "Haze\\BBMR\\barrett_50cal\\weapon.nif", "Haze\\MagazineVisuals\\001017_0.nif", pieces23, std::size(pieces23)},
    {0x00101A, "Haze\\Shotguns\\AA12.nif", "Haze\\MagazineVisuals\\00101A_0.nif", pieces24, std::size(pieces24)},
    {0x00101F, "Haze\\BBMR\\SCAR_L.nif", "Haze\\MagazineVisuals\\00101F_0.nif", pieces25, std::size(pieces25)},
    {0x00101F, "Haze\\WeaponVisuals\\SCAR_L_NoSight.nif", "Haze\\MagazineVisuals\\00101F_1.nif", pieces26, std::size(pieces26)},
    {0x001020, "Haze\\BBMR\\fn_scar_h_sc\\weapon.nif", "Haze\\MagazineVisuals\\001020_0.nif", pieces27, std::size(pieces27)},
    {0x001020, "Haze\\WeaponVisuals\\SCARH_NoScope.nif", "Haze\\MagazineVisuals\\001020_1.nif", pieces28, std::size(pieces28)},
    {0x001022, "Haze\\BBMR\\g3sg1_scoped_sc\\weapon.nif", "Haze\\MagazineVisuals\\001022_0.nif", pieces29, std::size(pieces29)},
    {0x001022, "Haze\\WeaponVisuals\\G3SG1_NoScope.nif", "Haze\\MagazineVisuals\\001022_1.nif", pieces30, std::size(pieces30)},
    {0x001023, "Haze\\BBMR\\aug_short_staff\\weapon.nif", "Haze\\MagazineVisuals\\001023_0.nif", pieces31, std::size(pieces31)},
    {0x001024, "Haze\\BBMR\\saiga_12_slug_staff\\weapon.nif", "Haze\\MagazineVisuals\\001024_0.nif", pieces32, std::size(pieces32)},
    {0x001026, "Haze\\BBMR\\kriss_vector_45_staff\\weapon.nif", "Haze\\MagazineVisuals\\001026_0.nif", pieces33, std::size(pieces33)},
    {0x001027, "Haze\\BBMR\\hk_g36_sc\\weapon.nif", "Haze\\MagazineVisuals\\001027_0.nif", pieces34, std::size(pieces34)},
    {0x001028, "Haze\\BBMR\\deserteagle_silver_sc\\weapon.nif", "Haze\\MagazineVisuals\\001028_0.nif", pieces35, std::size(pieces35)},
    {0x001029, "Haze\\BBMR\\ppsh_41_sc\\weapon.nif", "Haze\\MagazineVisuals\\001029_0.nif", pieces36, std::size(pieces36)},
    {0x00102B, "Haze\\BBMR\\hk_ump45_v2_plain_sc\\weapon.nif", "Haze\\MagazineVisuals\\00102B_0.nif", pieces37, std::size(pieces37)},
    {0x00102C, "Haze\\BBMR\\sniper_custom_v2_sc\\weapon.nif", "Haze\\MagazineVisuals\\00102C_0.nif", pieces38, std::size(pieces38)},
    {0x00102D, "Haze\\BBMR\\m16a4_v1_sc\\weapon.nif", "Haze\\MagazineVisuals\\00102D_0.nif", pieces39, std::size(pieces39)},
    {0x00102D, "Haze\\WeaponVisuals\\M16A4_NoScope.nif", "Haze\\MagazineVisuals\\00102D_1.nif", pieces40, std::size(pieces40)},
    {0x00102E, "DRSA\\m249.nif", "Haze\\MagazineVisuals\\00102E_0.nif", pieces41, std::size(pieces41)},
    {0x00102F, "DRSA\\Beryl.nif", "Haze\\MagazineVisuals\\00102F_0.nif", pieces42, std::size(pieces42)},
    {0x00102F, "DRSA\\Beryl_Supp.nif", "Haze\\MagazineVisuals\\00102F_1.nif", pieces43, std::size(pieces43)},
};
}
