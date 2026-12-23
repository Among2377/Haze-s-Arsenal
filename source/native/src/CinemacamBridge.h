#pragma once
#include <Windows.h>
#include <atomic>
// CINEMACAM camera hand-off. Haze borrows the camera only while a Haze gun is aimed
// (first or third person) and gives it back afterwards; CINEMACAM's own bow/crossbow kick stays untouched.
// The five C exports were read from Cinemacam.dll 3.0.2 (MO, = Nexus latest); its README describes the hand-off:
// while borrowed CINEMACAM changes nothing about the camera. No CINEMACAM code or header is used.
namespace hazeCinemacam {
using Version=int(*)();
using Query=bool(*)();
using Named=bool(*)(const char*);
inline constexpr const char* modName="Haze's Arsenal";
inline Query borrowedFn=nullptr;
inline Named yoursFn=nullptr,requestFn=nullptr,releaseFn=nullptr;
inline std::atomic_bool present=false,held=false;
inline std::uint64_t requests=0,refused=0,releases=0;
// Called once at kPostPostLoad (every plugin loaded).
inline void connect(){
 auto module=GetModuleHandleW(L"Cinemacam.dll");
 if(!module){SKSE::log::info("CINEMACAM absent: no camera hand-off");return;}
 auto version=reinterpret_cast<Version>(GetProcAddress(module,"Cinemacam_GetApiVersion"));
 borrowedFn=reinterpret_cast<Query>(GetProcAddress(module,"Cinemacam_IsCameraBorrowed"));
 yoursFn=reinterpret_cast<Named>(GetProcAddress(module,"Cinemacam_IsCameraYours"));
 requestFn=reinterpret_cast<Named>(GetProcAddress(module,"Cinemacam_RequestCamera"));
 releaseFn=reinterpret_cast<Named>(GetProcAddress(module,"Cinemacam_ReleaseCamera"));
 const int v=version?version():0;
 if(v<1||!borrowedFn||!yoursFn||!requestFn||!releaseFn){
  borrowedFn=nullptr;yoursFn=requestFn=releaseFn=nullptr;
  SKSE::log::warn("CINEMACAM loaded but its camera hand-off API is missing (version {}): no hand-off",v);return;
 }
 present=true;SKSE::log::info("CINEMACAM camera hand-off API {} connected",v);
}
// Another mod (not Haze) currently has the camera from CINEMACAM: Haze must not take it.
// M2 fix (HazeTest: every ADS ended one frame after the borrow): IsCameraYours turns true only on the frame
// CINEMACAM lets go (README 2.2.3), so right after RequestCamera it read "borrowed, not yours" and Haze cancelled its own
// ADS as if another mod had the camera. While Haze holds its request the borrow is Haze's.
inline bool foreignBorrow(){
 if(!present.load(std::memory_order_acquire)||held.load(std::memory_order_acquire))return false;
 return borrowedFn()&&!yoursFn(modName);
}
inline bool yours(){return present.load(std::memory_order_acquire)&&yoursFn(modName);}
// Main thread only. Returns true when Haze holds the camera after the call.
inline bool borrow(){
 if(!present.load(std::memory_order_acquire))return false;
 if(held.load(std::memory_order_acquire))return true;
 if(foreignBorrow()){++refused;return false;}
 ++requests;
 if(!requestFn(modName)){++refused;SKSE::log::warn("CINEMACAM refused the ADS camera request");return false;}
 held=true;return true;
}
inline void giveBack(){
 if(!held.exchange(false))return;
 ++releases;
 if(present.load(std::memory_order_acquire)&&!releaseFn(modName))SKSE::log::warn("CINEMACAM release returned false");
}
inline void report(){
 if(present)SKSE::log::info("CINEMACAM hand-off: requests={} refused={} releases={} held={}",requests,refused,releases,held.load());
}
}
