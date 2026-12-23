#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include "../../shared/MemoryAccess.h"
// Private addresses and signatures are tied to the official DLL/PDB pair.
// Select a profile by the exact DLL hash before reading or hooking private data.
namespace hazeSmoothRuntime {
struct Entry {
    std::uintptr_t rva;
    std::span<const unsigned char> signature;

    void* checked(std::uintptr_t base) const {
        if(!rva||signature.empty())return nullptr;
        auto address=reinterpret_cast<void*>(base+rva);
        return hazeMemory::readable(address,signature.size())&&hazeMemory::executable(address)&&
            std::memcmp(address,signature.data(),signature.size())==0?address:nullptr;
    }
};
struct Profile {
    std::string_view name,sha256;
    Entry flight,bowDrawn,aimOffsetQuery,offsetGroup,ordinaryZoom,ordinaryFOV,isRunning,setFOVOffset;
    std::uintptr_t engineTrampoline,offsetsGlobal,fovOffsetField;
    unsigned char customOffsetFlag;
    // In 1.8.1 SSE the offset group lookup is inlined. The six offsets are
    // independently verified against its OnUpdateCamera dispatch table.
    std::span<const std::uintptr_t> ordinaryGroups;
};

inline constexpr unsigned char flight171[]{0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8b,0xec};
inline constexpr unsigned char bow171[]{0x8B,0x81,0xC8,0x00,0x00,0x00,0x45,0x33,0xC0};
inline constexpr unsigned char query171[]{0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x68,0x18,0x56,0x57,0x41,0x56};
inline constexpr unsigned char query181[]{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xEC,0x78,0x0F,0x29,0x74,0x24,0x60};
inline constexpr unsigned char groupSignature[]{0x4C,0x8B,0x41,0x28,0x80,0xFA,0x13,0x75,0x08};
inline constexpr unsigned char scalar171[]{0x48,0x89,0x4C,0x24,0x08,0x53,0x48,0x83,0xEC,0x20};
inline constexpr unsigned char fovSignature[]{0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xEC,0x30};

#ifdef HAZE_BUILD_SE1597
inline constexpr unsigned char actorStateOffset=0xC0,actorState2Offset=0xC4;
inline constexpr unsigned char flight181[]{0x48,0x8B,0xC4,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x56,0x41,0x57};
inline constexpr unsigned char bow181[]{0x48,0x83,0x3D,0x78,0x1B,0x0E,0x00,0x00,0x8B,0x91,0xC0,0x00,0x00,0x00};
inline constexpr std::uintptr_t ordinaryGroups181[]{0x100,0x1FC,0x2F8,0x3F4,0x4F0,0x5EC};
inline constexpr std::uintptr_t findArrowNode=0x69C60,translateFirePosition=0x69F10;   // SSE PDB
#else
inline constexpr unsigned char actorStateOffset=0xC8,actorState2Offset=0xCC;
inline constexpr unsigned char flight181[]{0x48,0x8B,0xC4,0x48,0x89,0x58,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
#ifdef HAZE_BUILD_AE17104
// official SmoothCam 1.8.1 'AE' (Skyrim 1.7.99+) DLL, addresses from its PDB (GUID 03cb740e-f4f2-b05d-71e9-
// 01b395568d81). Every private function below is instruction-identical to the supported AE-Pre1799 build after
// relocation.
inline constexpr unsigned char bow181[]{0x48,0x83,0x3D,0xC8,0xD2,0x10,0x00,0x00,0x8B,0x91,0xC8,0x00,0x00,0x00};
#else
inline constexpr unsigned char bow181[]{0x48,0x83,0x3D,0x18,0xD2,0x10,0x00,0x00,0x8B,0x91,0xC8,0x00,0x00,0x00};
#endif
inline constexpr std::uintptr_t findArrowNode=0x69C50,translateFirePosition=0x69F00;
#endif
inline constexpr unsigned char running171[]{0x48,0x83,0xEC,0x28,0x8B,0x81,actorStateOffset,0,0,0,0x48,0x89,0x44,0x24,0x30};
inline constexpr unsigned char running181[]{0x48,0x83,0xEC,0x28,0x8B,0x81,actorStateOffset,0,0,0,0xA8,0x01};
inline constexpr unsigned char scalar181[]{0x40,0x53,0x48,0x83,0xEC,0x20,0xF6,0x82,actorState2Offset,0,0,0,0x40,0x49,0x8B,0xD8};

#ifdef HAZE_BUILD_AE17104
// Skyrim 1.7.104: only the official 1.8.1 'AE' (1.7.99+) DLL is admitted. SmoothCam 1.7.1 and the Pre1799/SSE builds
// cannot load on this runtime, so their profiles are not compiled in.
inline constexpr Profile profiles[]{
    {"1.8.1",
        "b20bf8a276bf76fbe35277dd9b25c64c57d17bfdcc20daa74a5f941c90f563da",
        {0x38D00,flight181},{0x76A90,bow181},{0xA8670,query181},{0xA82C0,groupSignature},
        {0xA83B0,scalar181},{0xA85C0,scalar181},{0x76A50,running181},{0xA8B70,fovSignature},
        0x18BD08,0x18B8F8,0x3F0,0x68,{}},
};
#else
inline constexpr Profile profiles[]{
    {"1.7.1",
#ifdef HAZE_BUILD_SE1597
        "629774d7e144c08f3098f541d3a3e4e375255b24574f83634e5306f3a4dc81d7",
#else
        "d0c8e81b39616c709f1b8eb760d6bdeb578814488e580e260bebcb4843fca9d2",
#endif
        {0x3F6A0,flight171},{0x7B490,bow171},{0xA0060,query171},{0x9FC30,groupSignature},
        {0x9FD20,scalar171},{0x9FF90,scalar171},{0x7B430,running171},{0xA05E0,fovSignature},
#ifdef HAZE_BUILD_SE1597
        0x14C0F8,
#else
        0x14C0E8,
#endif
        0x14BFE0,0x450,0x64,{}},
    {"1.8.1",
#ifdef HAZE_BUILD_SE1597
        "292ed2fd63aa5cc8e96c89627fc32ba03a7f452428c0e3dc338f09f0d9e75d0a",
        {0x2B9B0,flight181},{0x67200,bow181},{0x91DA0,query181},{0,{}},
        {0x91AE0,scalar181},{0x91CF0,scalar181},{0x671C0,running181},{0x922A0,fovSignature},
        0x150C40,0x150898,0x3F0,0x68,ordinaryGroups181},
#else
        "d9dde556c522f7803f2be53d5ba0d811201174ed8c034f37235cd5441d9c3304",
        {0x38B60,flight181},{0x76B40,bow181},{0xA8710,query181},{0xA8360,groupSignature},
        {0xA8450,scalar181},{0xA8660,scalar181},{0x76B00,running181},{0xA8C10,fovSignature},
        0x18BD08,0x18B8E8,0x3F0,0x68,{}},
#endif
};
#endif

inline constexpr const Profile* find(std::string_view sha256){
    for(const auto& profile:profiles)if(sha256==profile.sha256)return &profile;
    return nullptr;
}

// Constants used only by the retired precision helper headers.
inline constexpr std::uintptr_t render=0x26740,submit=0x3DDE0,setWorldPosition=0x25480;
}
