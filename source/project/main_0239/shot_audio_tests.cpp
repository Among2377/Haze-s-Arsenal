#include "../../marksmanship/src/ShotAudioBridge.h"
#include <Windows.h>
#include <iostream>
#include <cstdlib>
static unsigned calls=0;
static bool callback(void* a,void* b,void* c,unsigned d,void* actor,void* weapon){
    ++calls;
    return a==reinterpret_cast<void*>(1)&&b==reinterpret_cast<void*>(2)&&
        c==reinterpret_cast<void*>(3)&&d==4&&actor==reinterpret_cast<void*>(5)&&weapon==reinterpret_cast<void*>(6);
}
int main(){
    auto mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if(!mem)return 1;
    const auto relay=shotAudioBridge::relay(reinterpret_cast<std::uintptr_t>(&callback));
    std::memcpy(mem,relay.data(),relay.size());
    // Emulate the caller's preserved, and restore the host's values.
    unsigned char caller[]={0x41,0x56,0x41,0x54,0x48,0x83,0xEC,0x28,
        0x4C,0x8B,0x74,0x24,0x60,0x4C,0x8B,0x64,0x24,0x68,
        0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xD0,0x48,0x83,0xC4,0x28,0x41,0x5C,0x41,0x5E,0xC3};
    auto destination=reinterpret_cast<std::uintptr_t>(mem);std::memcpy(caller+20,&destination,8);
    std::memcpy(mem+64,caller,sizeof(caller));
    DWORD old=0;if(!VirtualProtect(mem,4096,PAGE_EXECUTE_READ,&old))return 2;
    FlushInstructionCache(GetCurrentProcess(),mem,4096);
    using Fn=bool(*)(void*,void*,void*,unsigned,void*,void*);
    auto fn=reinterpret_cast<Fn>(mem+64);
    auto p=[](unsigned n){return reinterpret_cast<void*>(static_cast<std::uintptr_t>(n));};
    const bool accepted=fn(p(1),p(2),p(3),4,p(5),p(6));
    const bool rejected=fn(p(1),p(2),p(3),4,p(99),p(6));
    VirtualFree(mem,0,MEM_RELEASE);
    if(!accepted||rejected||calls!=2){std::cerr<<"Win64 relay ABI failed";return 3;}
    std::cout<<"PASS: native Win64 relay forwards six arguments and boolean return; no game injection.\n";
}
