#pragma once
#include "CinemacamBridge.h"
#include "../../shared/HazeText.h"
namespace hazeCompat {
inline bool loaded(const char* name){
    auto d=RE::TESDataHandler::GetSingleton();
    if(!d)return false;
    auto f=d->LookupModByName(name);
    return f&&f->compileIndex!=0xFF;
}
inline bool module(const wchar_t* name){return GetModuleHandleW(name)!=nullptr;}
inline const char* yn(bool v){return v?HZT("불러옴"):HZT("불러오지 않음");}
// Requested by MCM only. Do not infer preset application or hook health from a DLL handle.
inline std::string status(RE::StaticFunctionTag*,std::int32_t kind){
    if(kind==0){
        if(!module(L"HazeSmoothCamCrosshair.dll"))return HZT("패치를 불러오지 않음");
        // SmoothCam is optional; without it the crosshair is display-only on the game camera / CINEMACAM.
        if(!module(L"SmoothCam.dll"))return hazeCinemacam::present?HZT("SmoothCam 없음 — CINEMACAM 연동"):HZT("SmoothCam 없음 — 게임 카메라 사용");
        return HZT("DLL 불러옴 — 상세 정보 참고");
    }
    if(kind==1){
        return hazeLocation::status();
    }
    if(kind==2){
        if(!loaded("Haze_Arsenal_IED.esp"))return HZT("패치를 불러오지 않음");
        return module(L"ImmersiveEquipmentDisplays.dll")?HZT("불러옴, 프리셋 적용은 미확인"):HZT("IED DLL 없음");
    }
    if(kind==3)return loaded("Haze_Arsenal_Ryn_SleepingGiantInn.esp")?HZT("플러그인 불러옴"):HZT("불러오지 않음 (선택 사항)");
    if(kind==4)return loaded("Haze_Arsenal_HazeRe.esp")?HZT("플러그인 불러옴"):HZT("불러오지 않음 (선택 사항)");
    if(kind==6)return hazePacks::present()||hazeCoreView::present()?"1":"0";   // MCM PackInstalled (the pack-only options)
    const auto ini=std::filesystem::absolute("Data/SKSE/Plugins/HazeSmoothCamCrosshair.ini");
    bool enabled=GetPrivateProfileIntW(L"General",L"Enabled",1,ini.c_str())!=0;
    std::string smoothDetails=HZT("이 패치 버전에서는 실행 중 후킹 상태를 확인할 수 없습니다.");
    if(auto dll=GetModuleHandleW(L"HazeSmoothCamCrosshair.dll")){
        using Query=unsigned(*)();
        if(auto query=reinterpret_cast<Query>(GetProcAddress(dll,"HazeCrosshairStatus"))){
            auto flags=query();
            smoothDetails=HZF("후킹: {} | 중앙 조준점 UI 준비: {}",(flags&1)?HZT("준비됨"):HZT("비활성"),(flags&2)?HZT("예"):HZT("아니요"));
        }
    }
    return HZF("자체 부위별 피해: {}\nCIF V2 부위 판정만 사용하며 Haze 피해에 한 번 적용합니다. ALD는 해제해야 합니다.\nSmoothCam: {} / Haze 패치: {}\n{}\nINI 설정 (재시작 시 적용): 사용={}\n모든 헤이즈 총기는 같은 중앙 조준점을 사용합니다.\n기존 ALD 잔존: {} / Haze ALD: {}\nIED: {} / Haze IED: {}\nIED 프리셋 적용 여부는 조회하지 않습니다.\n플러그인과 DLL의 존재만으로 규칙·프리셋·게임 내 동작을 확인할 수는 없습니다.",
        hazeLocation::status(),
        yn(module(L"SmoothCam.dll")),yn(module(L"HazeSmoothCamCrosshair.dll")),smoothDetails,enabled,
        yn(module(L"ArcheryLocationalDamage.dll")),yn(loaded("Haze_Arsenal_ALD.esp")),
        yn(module(L"ImmersiveEquipmentDisplays.dll")),yn(loaded("Haze_Arsenal_IED.esp")));
}
}
