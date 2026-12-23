#pragma once
namespace hazeCrosshairBridge {
// Retain source/ABI-facing query names while retiring the old compatibility
// route. Do not consult older Smooth DLL exports that could re-enable it.
inline void init(){SKSE::log::info("Crosshair unified bridge: every Haze gun uses centered camera-ray aim; sniper3D retired");}
inline bool getBoltTarget(RE::TESObjectWEAP*,RE::NiPoint3&){return false;}
inline bool useBolt(RE::Actor*,RE::TESObjectWEAP*){return false;}
}
