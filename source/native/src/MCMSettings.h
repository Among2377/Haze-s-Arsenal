#pragma once
#include "../../shared/HazeText.h"
#include "KeyPolicy.h"
#include "HardwareInput.h"
namespace mcm {
inline std::atomic_uint reloadKey=ufg::defaultReloadKey,statusKey=0;
inline std::atomic_bool swapped=false;
inline bool autoAmmo=true,allowSilverFallback=true;
inline std::atomic_uint originalDraw=19;   // the game's Ready Weapon key the swap routes from (never written to the map)
inline std::atomic_uint swappedDraw=47;
// static initialization precedes HazeText.txt (kDataLoaded); keep the key, translate at output.
inline std::string keyStatus=HZK("기본 키 배치");
inline std::atomic<float> recoilScale=1,spreadScale=1;
inline bool adsEnabled=true,adsToggle=false;
inline std::atomic_bool fixedAdsReticle1P=false;
inline std::atomic_bool akimboCanted=true;             // V6: [Akimbo] bCantedFire - both pistols on their sides while firing
inline std::atomic_bool adsEyeRelief=true;             // default on. MCM [AdsEyeRelief] bEnabled - the sight's rear point fixed in front of the eye
inline std::atomic<float> adsEyeDistance=12.f;          // [AdsEyeRelief] fDistance (3-40 units) - the gun's own sight line
inline std::atomic<float> adsSightDistance=12.f;        // [AdsEyeRelief] fSightDistance - sight looks (the lens)
inline std::atomic<float> recoilRecovery=0.f;           // [Recoil] fRecovery / 100 - the share of a burst's recoil that returns
inline std::atomic_bool sightCalibration=false;   // (trial): MCM [SightCalibration] - first-person sight-line calibration keys
inline std::atomic_int sightCalibrationKey=37;      // [SightCalibration] iModeKey (K) - enters / leaves the mode
inline std::atomic_bool sightCalibrationMode=false; // the calibration mode is on (the key, a pack gun in first person)
inline std::atomic_bool sightCalibrationTilt=false; // Tab - arrows tilt instead of move (sticky, reset when the mode starts)
inline std::atomic_bool autoPressMotion=false;   // [AutoPressOwned] bShotMotion - the release clip per owned shot; default 0 (every gun), SHOTMOTION per gun
inline std::atomic_bool autoPressOwned=true;   // MCM [AutoPressOwned] (default on) - Haze owns the AR / SMG press like a DMR
inline bool shoulderMix=false;   // MCM [ShoulderAds] bEnabled (견착/ADS 혼용), read from the ini on MCM close
inline float adsTimeout=5.f,adsStaminaPerSecond=10.f;
inline unsigned meleeKey=0,dodgeKey=0;
inline RE::ControlMap::UserEventMapping* drawMapping(){
 auto map=RE::ControlMap::GetSingleton();if(!map)return nullptr;
 auto context=map->controlMap[RE::UserEvents::INPUT_CONTEXT_ID::kGameplay];if(!context)return nullptr;
 for(auto& row:context->deviceMappings[0])if(row.eventID=="Ready Weapon")return &row;
 return nullptr;
}
inline bool reserved(unsigned key,bool allowDraw=false){
 auto map=RE::ControlMap::GetSingleton();if(!map)return true;
 auto context=map->controlMap[RE::UserEvents::INPUT_CONTEXT_ID::kGameplay];if(!context)return true;
 if(!ufg::bindableKey(key))return true;
 const bool pad=hazeHardware::gamepadKey(key);
 const auto raw=pad?SKSE::InputMap::GamepadKeycodeToMask(key):key;
 for(auto& row:context->deviceMappings[pad?2:0])if(row.inputKey==raw&&(!allowDraw||row.eventID!="Ready Weapon"))return true;
 return false;
}
// the swap never edits the control map (input events only, DrawInput). UFG_KeySwap.ini is the backup the old builds
// (0.99.8 ..) wrote while they had changed the mapping; it is only read here, to put a saved swapped key back.
inline void recoverSwap(){
 swapped=false;
 auto file=std::filesystem::absolute("Data/MCM/Settings/UFG_KeySwap.ini");auto row=drawMapping();if(!row)return;
 if(!GetPrivateProfileIntW(L"Keys",L"Active",0,file.c_str()))return;
 const auto prior=GetPrivateProfileIntW(L"Keys",L"OriginalDraw",0,file.c_str());
 const auto expected=GetPrivateProfileIntW(L"Keys",L"SwappedDraw",0,file.c_str());
 // A controls-save may have persisted the old build's temporary mapping. Restore only that exact value, at every launch
 // while it is still loaded (the file keeps it until the game saves controls again); a key the user chose stays.
 if(ufg::keyboardKey(prior)&&ufg::keyboardKey(expected)&&prior!=expected&&row->inputKey==expected){
  row->inputKey=static_cast<std::uint16_t>(prior);
  SKSE::log::info("Key swap legacy cleanup: Ready Weapon {} -> {} (a swapped mapping saved by an older build)",expected,prior);
  return;
 }
 try{WritePrivateProfileStringW(L"Keys",L"Active",L"0",file.c_str());}catch(...){}
 SKSE::log::info("Key swap legacy backup closed: Ready Weapon={} (no saved swapped key)",row->inputKey);
}
inline bool keys(bool wantSwap,unsigned reload,unsigned status){
 auto row=drawMapping();
 swapped=false;
 static std::string announced;
 auto announce=[&](const std::string& text){if(wantSwap&&text!=announced){announced=text;RE::SendHUDMessage::ShowHUDMessage(text.c_str());}if(!wantSwap)announced.clear();};
 const unsigned draw=row&&ufg::keyboardKey(row->inputKey)?row->inputKey:0;
 if(!ufg::validKeys(draw,reload,status,reserved(reload,hazeHardware::gamepadKey(reload)),reserved(status))){
  reloadKey=ufg::fallbackReloadKey(reserved(ufg::defaultReloadKey));
  statusKey=0;
  keyStatus=reloadKey?HZT("장전 키를 적용하지 못해 기본 키 X를 사용합니다."):HZT("기본 장전 키 X도 사용할 수 없습니다. 사용하지 않는 키를 선택하세요.");
  if(wantSwap)keyStatus+=HZT(" 키 교환은 적용되지 않았습니다. 장전 키가 게임의 무기 꺼내기 키와 같거나 다른 조작에 쓰이는 키입니다.");
  announce(keyStatus);
  SKSE::log::info("Key layout refused: draw={} reload={} wantSwap={}",draw,reload,wantSwap);
  return false;
 }
 const bool canSwap=wantSwap&&ufg::keyboardKey(reload)&&draw&&!reserved(draw,true);
 const auto layout=ufg::keyLayout(canSwap,draw,reload,status);
 if(canSwap){originalDraw=draw;swappedDraw=layout.draw;swapped=true;}   // the mapping itself stays as the game has it
 reloadKey=layout.reload;statusKey=status;
 if(canSwap)keyStatus=HZT("키 교환 사용 중 (키보드, 게임 조작 설정은 바꾸지 않음)");
 else if(wantSwap)keyStatus=HZT("무기 꺼내기 키를 교환할 수 없어 장전 키만 적용했습니다. 게임의 무기 꺼내기 키가 다른 조작에도 쓰이거나 장전 키가 키보드 키가 아닙니다.");
 else keyStatus=HZT("키 교환 꺼짐");
 if(wantSwap&&!canSwap)announce(keyStatus);else if(!wantSwap)announced.clear();
 SKSE::log::info("Key layout: gameDraw={} hazeReload={} swap={} (routed: draw key={} reload key={})",draw,reload,canSwap,swappedDraw.load(),reloadKey.load());
 return !wantSwap||canSwap;
}
}
