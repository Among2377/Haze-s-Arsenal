#pragma once
#include <cstdint>
#include <cstring>
#include <vector>
#include <Windows.h>
namespace hazeAimRelay {
// SmoothCam's optimized internal callers retain volatile registers across its
// private leaf function (notably R9 = actor). A normal C++ replacement cannot
// promise that private ABI. Preserve all volatile inputs, returning only RAX.
inline std::vector<std::uint8_t> code(std::uintptr_t target) {
    std::vector<std::uint8_t> b{0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53,
        0x48,0x81,0xEC,0x88,0,0,0};
    // Six pushes + 0x88 bytes align RSP to 16 at CALL; 0x20 shadow space.
    for(unsigned i=0;i<6;++i)
        b.insert(b.end(),{0xF3,0x0F,0x7F,static_cast<std::uint8_t>(0x44+8*i),0x24,static_cast<std::uint8_t>(0x20+16*i)});
    b.insert(b.end(),{0x48,0xB8});
    const auto at=b.size(); b.resize(at+8); std::memcpy(b.data()+at,&target,8);
    b.insert(b.end(),{0xFF,0xD0});
    for(unsigned i=0;i<6;++i)
        b.insert(b.end(),{0xF3,0x0F,0x6F,static_cast<std::uint8_t>(0x44+8*i),0x24,static_cast<std::uint8_t>(0x20+16*i)});
    b.insert(b.end(),{0x48,0x81,0xC4,0x88,0,0,0,0x41,0x5B,0x41,0x5A,0x41,0x59,0x41,0x58,0x5A,0x59,0xC3});
    return b;
}
// The relay is process-lived once its hook is active. Build writable, then
// publish executable/read-only code; never leave an RWX allocation behind.
inline void* allocate(std::uintptr_t target) {
    if(!target)return nullptr;
    const auto bytes=code(target);
    auto relay=VirtualAlloc(nullptr,bytes.size(),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!relay)return nullptr;
    std::memcpy(relay,bytes.data(),bytes.size());
    DWORD previous=0;
    if(!VirtualProtect(relay,bytes.size(),PAGE_EXECUTE_READ,&previous)||
       !FlushInstructionCache(GetCurrentProcess(),relay,bytes.size())){
        VirtualFree(relay,0,MEM_RELEASE);return nullptr;
    }
    return relay;
}
inline void release(void* relay){if(relay)VirtualFree(relay,0,MEM_RELEASE);}
}
