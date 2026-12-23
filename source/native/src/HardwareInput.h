#pragma once
#include "HardwareInputPolicy.h"
#include <RE/Skyrim.h>
#include <SKSE/InputMap.h>
#include <Windows.h>
#include <array>
namespace hazeHardware {
inline unsigned macro(RE::INPUT_DEVICE device,unsigned code){
 if(device==RE::INPUT_DEVICE::kKeyboard)return code<256?code:0;
 if(device==RE::INPUT_DEVICE::kMouse)return code<8?256+code:0;
 if(device==RE::INPUT_DEVICE::kGamepad&&RE::ControlMap::GetSingleton()){
  const auto key=SKSE::InputMap::GamepadMaskToKeycode(code);return gamepadKey(key)?key:0;
 }
 return 0;
}
inline unsigned macro(const RE::ButtonEvent* button){return macro(button->GetDevice(),button->GetIDCode());}
inline Snapshot read(std::uint64_t hardwareKey){
 const auto main=RE::Main::GetSingleton();
 if(!main||!main->GetRuntimeData().gameActive||::GetForegroundWindow()!=reinterpret_cast<HWND>(main->wnd))return {};
 const auto device=static_cast<RE::INPUT_DEVICE>(hardwareKey>>32);
 const auto code=static_cast<unsigned>(hardwareKey);
 auto manager=RE::BSInputDeviceManager::GetSingleton();if(!manager)return {};
 if(device==RE::INPUT_DEVICE::kMouse&&code<8){if(auto mouse=manager->GetMouse()){
  if(!mouse->IsEnabled())return {};
  const auto& raw=mouse->GetRuntimeData();return {!raw.notInitialized,(raw.dInputNextState.rgbButtons[code]&0x80)!=0,{reinterpret_cast<std::uintptr_t>(mouse),-1,1}};
 }}else if(device==RE::INPUT_DEVICE::kKeyboard&&code<256){if(auto keyboard=manager->GetKeyboard()){
  if(!keyboard->IsEnabled())return {};
  return {true,(keyboard->GetRuntimeData().curState[code]&0x80)!=0,{reinterpret_cast<std::uintptr_t>(keyboard),-1,2}};
 }}else if(device==RE::INPUT_DEVICE::kGamepad&&gamepadKey(macro(device,code))){
  auto pad=manager->GetGamepad();if(!pad||!pad->IsEnabled())return {};
  Owner owner{reinterpret_cast<std::uintptr_t>(pad),static_cast<RE::BSGamepadDevice*>(pad)->GetRuntimeData().userIndex,static_cast<unsigned>(RE::ControlMap::GetSingleton()->GetGamePadType())<<8};
  // RTTI must identify the concrete delegate before its public runtime accessor
  // is used. Never reinterpret an Orbis/third-party device as an XInput object.
  if(auto xbox=skyrim_cast<RE::BSWin32GamepadDevice*>(pad)){
   owner.kind|=3;
   const auto& raw=xbox->GetRuntimeData();
   auto result=gamepadState(code,raw.currentState.gamepad.buttons,raw.currentLT,raw.currentRT);result.owner=owner;return result;
  }
  if(auto orbis=skyrim_cast<RE::BSPCOrbisGamepadDevice*>(pad)){
   owner.kind|=4;
   const auto& raw=orbis->GetRuntimeData();if(!raw.currentPadState.padConnected)return {};
   auto result=gamepadState(code,raw.currentPadState.buttonState,raw.currentLT,raw.currentRT);result.owner=owner;return result;
  }
 }
 return {}; // Disabled, absent or unsupported device: retire a hold safely.
}
inline Owner primaryOwner;
inline Owner bashOwner;
inline std::array<Owner,282> adsOwners{}; // Fixed key-space table, no frame allocations.
inline void capturePrimary(std::uint64_t key){primaryOwner=read(key).owner;}
inline bool samePrimary(const Snapshot& sample){return sample.owner==primaryOwner;}
inline void captureBash(std::uint64_t key){bashOwner=read(key).owner;}
inline bool sameBash(const Snapshot& sample){return sample.owner==bashOwner;}
inline void captureAds(std::uint64_t key){const auto index=macro(static_cast<RE::INPUT_DEVICE>(key>>32),static_cast<unsigned>(key));if(index<adsOwners.size())adsOwners[index]=read(key).owner;}
inline bool sameAds(std::uint64_t key,const Snapshot& sample){const auto index=macro(static_cast<RE::INPUT_DEVICE>(key>>32),static_cast<unsigned>(key));return index<adsOwners.size()&&sample.owner==adsOwners[index];}
}
