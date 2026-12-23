#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <Windows.h>
#include <bcrypt.h>
#include <fstream>
#include "Policy.h"
#include "Display.h"
#include "MinHook.h"
#include "RuntimeProfile.h"
#include "../../shared/MemoryAccess.h"
#include "../../shared/SessionPolicy.h"
#include "BoltAim.h"
#include "AimOffsets.h"
#include "AdsFov.h"
namespace hazeCrosshair {
#ifdef HAZE_BUILD_SE1597
constexpr REL::Version supportedRuntime{1,5,97,0};
#elif defined(HAZE_BUILD_AE17104)
// Skyrim 1.7.104 with the official SmoothCam 1.8.1 'AE' (1.7.99+) DLL only; same SKSE floor as UFGNative.
constexpr REL::Version supportedRuntime{1,7,104,0};
constexpr REL::Version minimumSKSE{2,3,1,0};
#else
constexpr REL::Version supportedRuntime{1,6,1170,0};
#endif
using Flight=void(*)(RE::Projectile*);
Flight smoothFlight{},engineFlight{};
bool installQueued=false,bypassReported=false;
void flight(RE::Projectile* p){
    if(p){auto& data=p->GetProjectileRuntimeData();
        if(local(data.weaponSource))if(auto shooter=data.shooter.get();shooter&&shooter.get()==RE::PlayerCharacter::GetSingleton()){
            // Every Haze gun uses Main's current camera-ray launch solution.
            // SmoothCam must not apply a second flight rotation to snipers.
            if(!bypassReported){bypassReported=true;SKSE::log::info("Haze unified centered flight bypass active for all player guns; other weapons/preset unchanged");}
            return engineFlight(p);
        }
    }
    smoothFlight(p);
}
const hazeSmoothRuntime::Profile* fingerprint(HMODULE module) {
 wchar_t path[32768]{};
 auto length=GetModuleFileNameW(module,path,32768);
 if(!length || length>=32768)return nullptr;
 std::ifstream file(std::filesystem::path(path),std::ios::binary);
 if(!file)return nullptr;
 std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)),{});
 BCRYPT_ALG_HANDLE alg{};BCRYPT_HASH_HANDLE hash{};
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return nullptr;
 std::array<unsigned char,32> digest{};
 bool ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
 if(ok)ok=BCryptHashData(hash,data.data(),static_cast<ULONG>(data.size()),0)>=0 && BCryptFinishHash(hash,digest.data(),32,0)>=0;
 if(hash)BCryptDestroyHash(hash);
 BCryptCloseAlgorithmProvider(alg,0);
 std::string hex;for(auto b:digest)hex+=std::format("{:02x}",b);
 SKSE::log::info("SmoothCam SHA256 {}",hex);
 return ok?hazeSmoothRuntime::find(hex):nullptr;
}

void install(){
    if(installed)return;
    const auto ini=std::filesystem::absolute("Data/SKSE/Plugins/HazeSmoothCamCrosshair.ini");
    if(!GetPrivateProfileIntW(L"General",L"Enabled",1,ini.c_str()))return;
    if(!prisma||!view){SKSE::log::warn("Magelight UI view missing; centered crosshair inactive");return;}
    // SmoothCam is optional. Without SmoothCam.dll the centered crosshair runs display-only
    // (no SmoothCam hooks); with it, the verified SmoothCam route below is unchanged.
    auto module=GetModuleHandleW(L"SmoothCam.dll");
    const auto profile=module?fingerprint(module):nullptr;
    if(module&&!smooth){SKSE::log::warn("SmoothCam loaded but its API is missing; patch inactive");return;}
    if(module&&!profile){SKSE::log::warn("Unsupported SmoothCam: no hooks installed");return;}
    if(profile)SKSE::log::info("Verified SmoothCam {} profile",profile->name);
    if(auto main=GetModuleHandleW(L"UFGNative.dll")){
        auto version=reinterpret_cast<unsigned(*)()>(GetProcAddress(main,"HazeAimBridgeVersion"));
        mainBridge=version&&version()==3;
        scopeActive=reinterpret_cast<bool(*)(std::uint32_t)>(GetProcAddress(main,"HazeScopeOverlayActive"));
        adsActive=reinterpret_cast<bool(*)(std::uint32_t)>(GetProcAddress(main,"HazeIsThirdPersonAiming"));
        aimPrediction=reinterpret_cast<bool(*)(std::uint32_t,float*,float*)>(GetProcAddress(main,"HazeAimPrediction"));   // (optional)
        foreignCamera=reinterpret_cast<bool(*)()>(GetProcAddress(main,"HazeForeignCameraOwner"));   // (optional)
        // Optional (older Main: originals only). Copied here, never queried from inside a hook.
        using List=std::uint32_t(*)(const RE::TESObjectWEAP**,std::uint32_t*,std::uint32_t);
        if(auto list=reinterpret_cast<List>(GetProcAddress(main,"HazeRegisteredWeapons")))
            extraCount=std::min<std::uint32_t>(list(extraForms.data(),extraLocals.data(),static_cast<std::uint32_t>(extraForms.size())),static_cast<std::uint32_t>(extraForms.size()));
        if(auto originals=reinterpret_cast<List>(GetProcAddress(main,"HazeOriginalWeapons")))
            formCount=std::min<std::uint32_t>(originals(forms.data(),formLocals.data(),static_cast<std::uint32_t>(forms.size())),static_cast<std::uint32_t>(forms.size()));
    }
    if(!mainBridge)SKSE::log::warn("Matching common ADS main bridge v3 absent; ready query unchanged, centered reticle retained");
    auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
    // r7: no all-or-nothing check. Main's list is used when available; otherwise the fixed list, skipping
    // absent records. Only a load order without any Haze gun leaves the patch inactive.
    const bool fromMain=formCount>0;
    if(!fromMain)for(auto id:allWeapons){
        if(auto gun=d->LookupForm<RE::TESObjectWEAP>(id,"Haze_Arsenal.esp");gun&&formCount<forms.size()){forms[formCount]=gun;formLocals[formCount]=id;++formCount;}
        else if(!gun)SKSE::log::info("Haze form {:X} absent; skipped",id);
    }
    if(!formCount){SKSE::log::warn("No Haze gun records; no hooks installed");return;}
    SKSE::log::info("Haze guns for the reticle/flight path: {} ({})",formCount,fromMain?"from UFGNative":"fixed list");
    if(!profile){
        installed=true;
        SKSE::log::info("0.2.30 ready: SmoothCam absent - display-only centered crosshair (game camera / CINEMACAM), mainBridge={}, extra weapons={}",mainBridge.load(),extraCount);
        return;
    }
    const auto base=reinterpret_cast<std::uintptr_t>(module);
    auto entry=profile->flight.checked(base);
    if(!entry){SKSE::log::warn("SmoothCam flight entry changed; no hooks installed");return;}
    std::uintptr_t object=0;Flight original{};
    if(!hazeMemory::read(reinterpret_cast<const void*>(base+profile->engineTrampoline),object)||
       !hazeMemory::read(reinterpret_cast<const void*>(object),original)||
       !hazeMemory::executable(reinterpret_cast<const void*>(original))){
        SKSE::log::warn("SmoothCam engine trampoline unavailable or unreadable; no hooks installed");return;
    }
    engineFlight=original;
    auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return;
    status=MH_CreateHook(entry,reinterpret_cast<void*>(flight),reinterpret_cast<void**>(&smoothFlight));
    if(status!=MH_OK){SKSE::log::warn("Flight hook create failed {}",int(status));return;}
    status=MH_EnableHook(entry);
    if(status!=MH_OK){MH_RemoveHook(entry);SKSE::log::warn("Flight hook enable failed {}",int(status));return;}
    installed=true;
    installADSReady(base,*profile);
    aimOffsets::install(base,*profile);
    adsFov::install(base,*profile);
    SKSE::log::info("Haze registered extra weapons: {}",extraCount);
    SKSE::log::info("0.2.30 ready: SmoothCam {}, mainBridge={}, commonADSReady={}, bowAimOffsetsBypassed={}, adsFov={}",
        profile->name,mainBridge.load(),adsReadyInstalled,aimOffsets::installed,adsFov::installed);

}
void queueInstall(){
    if(installed||installQueued)return;
    installQueued=true;
    SKSE::GetTaskInterface()->AddTask([]{installQueued=false;install();});
}
}
// Keep retired entrypoints harmless for old MCM/Main callers. No setting can
// restore the removed sniper-specific reticle or flight path in this DLL.
extern "C" __declspec(dllexport) void HazeSetBoltCrosshairAppearance(unsigned,float){}
extern "C" __declspec(dllexport) bool HazeBoltCrosshairAvailable(){return hazeCrosshair::retiredPrecisionEnabled();}
extern "C" __declspec(dllexport) void HazeSetCrosshairColor(unsigned value){hazeCrosshair::reticleColor=std::min(value,4u);}
extern "C" __declspec(dllexport) void HazeSetCrosshairGap(unsigned value){hazeCrosshair::reticleGap.store(std::min(value,300u),std::memory_order_relaxed);}
extern "C" __declspec(dllexport) void HazeSetBoltCrosshairColor(unsigned){}
extern "C" __declspec(dllexport) void HazeSetCrosshairStyle(unsigned value){hazeCrosshair::style=hazeReticleStyle::clean(value);}
extern "C" __declspec(dllexport) void HazeSetCrosshairAppearance(unsigned value,float scale){
    hazeCrosshair::style=hazeReticleStyle::clean(value);
    hazeCrosshair::reticleScale=hazeReticleStyle::cleanScale(scale);
}
extern "C" __declspec(dllexport) unsigned HazeCrosshairStatus(){
    return (hazeCrosshair::installed?1u:0u)|(hazeCrosshair::domReady?2u:0u);
}
extern "C" __declspec(dllexport) bool HazeUseBoltTrajectory(RE::TESObjectWEAP*){return hazeCrosshair::retiredPrecisionEnabled();}
extern "C" __declspec(dllexport) unsigned HazeBoltFlightBridgeVersion(){return hazeCrosshair::retiredFlightCapability();}
extern "C" __declspec(dllexport) unsigned HazeScopeBridgeVersion(){return 1;}
extern "C" __declspec(dllexport) unsigned HazeBoltTargetBridgeVersion(){return 0;}
extern "C" __declspec(dllexport) bool HazeGetBoltAimTarget(RE::TESObjectWEAP*,RE::NiPoint3*){return hazeCrosshair::retiredPrecisionEnabled();}
extern "C" __declspec(dllexport) constinit SKSE::PluginVersionData SKSEPlugin_Version=[] {
    SKSE::PluginVersionData v;v.PluginVersion({0,2,30,0});v.PluginName("HazeSmoothCamCrosshair");v.AuthorName("Haze's Arsenal");
    v.UsesAddressLibrary();v.UsesUpdatedStructs();v.CompatibleVersions({hazeCrosshair::supportedRuntime});
#ifdef HAZE_BUILD_AE17104
    v.MinimumRequiredXSEVersion(hazeCrosshair::minimumSKSE);
#endif
    return v;
}();
#ifdef HAZE_BUILD_SE1597
extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const SKSE::QueryInterface* skse,SKSE::PluginInfo* info){
    if(!skse||!info)return false;
    info->infoVersion=SKSE::PluginInfo::kVersion;
    info->name="HazeSmoothCamCrosshair";
    info->version=SKSEPlugin_Version.pluginVersion;
    return !skse->IsEditor()&&skse->RuntimeVersion()==hazeCrosshair::supportedRuntime;
}
#endif
extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* skse){
    if(skse->RuntimeVersion()!=hazeCrosshair::supportedRuntime)return false;
#ifdef HAZE_BUILD_AE17104
    if(skse->SKSEVersion()<hazeCrosshair::minimumSKSE.pack())return false;
#endif
    SKSE::Init(skse);auto path=SKSE::log::log_directory();if(!path)return false;*path/="HazeSmoothCamCrosshair.log";
    auto sink=std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(),true);
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("HazeSmoothCamCrosshair",sink));spdlog::flush_on(spdlog::level::info);
    return SKSE::GetMessagingInterface()->RegisterListener([](SKSE::MessagingInterface::Message* m){
        hazeCrosshair::apiMessage(m->type);
        if(m->type==SKSE::MessagingInterface::kDataLoaded)hazeCrosshair::initDisplay();
        if(m->type==SKSE::MessagingInterface::kPreLoadGame){hazeCrosshair::session=false;hazeCrosshair::release();}
        if(m->type==SKSE::MessagingInterface::kNewGame||m->type==SKSE::MessagingInterface::kPostLoadGame){
            if(!hazeSession::loadCompleted(m->type==SKSE::MessagingInterface::kPostLoadGame,reinterpret_cast<std::uintptr_t>(m->data))){
                hazeCrosshair::session=false;hazeCrosshair::release();
                SKSE::log::warn("Save load failed: crosshair session remains suspended");return;
            }
            hazeCrosshair::session=true;hazeCrosshair::queueInstall();
        }
    });
}

