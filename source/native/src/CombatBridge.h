#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "CombatPolicy.h"
#include <random>
#include <unordered_set>
#define SMOOTHCAM_API_COMMONLIB
#include "SmoothCamAPI.h"
#include "CinemacamBridge.h"
namespace combat {
inline std::unordered_set<RE::TESAmmo*> bullets;
inline std::unordered_set<RE::TESObjectWEAP*> firearms;
inline std::atomic_bool active=false;
inline std::atomic_uint64_t deniedQueries=0,deniedConsumption=0;
inline REL::Relocation<RE::TESAmmo*(*)(const RE::Actor*)> actorAmmo,playerAmmo;
inline REL::Relocation<std::uint32_t(*)(RE::Actor*,std::uint32_t)> actorUse,playerUse;
inline bool isPlayer(const RE::Actor* a){return a==RE::PlayerCharacter::GetSingleton();}
inline RE::TESAmmo* rawAmmo(const RE::Actor* a){return isPlayer(a)?playerAmmo(a):actorAmmo(a);}
inline bool blocked(const RE::Actor* a,RE::TESAmmo* round){
    if(!active.load(std::memory_order_acquire)||!a||!round||!bullets.contains(round))return false;
    auto form=a->GetEquippedObject(false);auto weapon=form?form->As<RE::TESObjectWEAP>():nullptr;
    return weapon&&ufg::blockedBullet(true,weapon->IsBow()||weapon->IsCrossbow(),firearms.contains(weapon));
}
inline RE::TESAmmo* filter(const RE::Actor* a,RE::TESAmmo* round){
    if(blocked(a,round)){++deniedQueries;return nullptr;}return round;
}
inline RE::TESAmmo* getActorAmmo(const RE::Actor* a){return filter(a,actorAmmo(a));}
inline RE::TESAmmo* getPlayerAmmo(const RE::Actor* a){return filter(a,playerAmmo(a));}
// N1: an NPC holding a Haze gun under the NPC gun AI spends ammunition only through the AI's own count
// (vanilla crossbow releases and the AI's launches would otherwise remove rounds too - seen in the test).
inline bool(*npcAmmoOwned)(const RE::Actor*)=nullptr;
inline std::uint32_t useActorAmmo(RE::Actor* a,std::uint32_t count){
    if(blocked(a,actorAmmo(a))||(npcAmmoOwned&&npcAmmoOwned(a))){++deniedConsumption;return 0;}return actorUse(a,count);
}
inline std::uint32_t usePlayerAmmo(RE::Actor* a,std::uint32_t count){
    if(blocked(a,playerAmmo(a))){++deniedConsumption;return 0;}return playerUse(a,count);
}
inline void install(){
    // SE/AE slots checked per runtime profile; chain original vfuncs.
    REL::Relocation<std::uintptr_t> a{RE::VTABLE_Actor[0]},p{RE::VTABLE_PlayerCharacter[0]};
    actorAmmo=a.write_vfunc(hazeRuntime::slot::currentAmmo,getActorAmmo);playerAmmo=p.write_vfunc(hazeRuntime::slot::currentAmmo,getPlayerAmmo);
    actorUse=a.write_vfunc(hazeRuntime::slot::useAmmo,useActorAmmo);playerUse=p.write_vfunc(hazeRuntime::slot::useAmmo,usePlayerAmmo);
}
inline void readRegistry(){
    auto data=RE::TESDataHandler::GetSingleton();std::ifstream in("Data/SKSE/Plugins/UFGBulletRegistry.txt");std::string line;
    while(std::getline(in,line)){
        if(line.empty()||line[0]=='#')continue;
        auto a=line.find('|'),b=line.find('|',a+1);if(a==std::string::npos||b==std::string::npos)continue;
        try{
            auto id=static_cast<RE::FormID>(std::stoul(line.substr(b+1),nullptr,16));
            auto name=line.substr(a+1,b-a-1);
            if(line.substr(0,a)=="AMMO"){if(auto f=data->LookupForm<RE::TESAmmo>(id,name))bullets.insert(f);}
            else if(line.substr(0,a)=="WEAP"){if(auto f=data->LookupForm<RE::TESObjectWEAP>(id,name))firearms.insert(f);}
        }catch(const std::exception&){SKSE::log::warn("Invalid bullet registry row");}
    }
    active.store(true,std::memory_order_release);
    SKSE::log::info("Bullet guard: {} ammunition forms, {} firearm forms",bullets.size(),firearms.size());
}
inline void enforcePlayer(){
    auto p=RE::PlayerCharacter::GetSingleton();if(!p||!active)return;
    auto round=playerAmmo(p);if(!blocked(p,round))return;
    static bool busy=false;if(busy)return;busy=true;
    // Use the original query, since the public virtual query already hides incompatible bullets.
    p->NotifyAnimationGraph("attackStop");
    RE::ActorEquipManager::GetSingleton()->UnequipObject(p,round,nullptr,1,nullptr,false,false,false,true);
    busy=false;
}
inline SmoothCamAPI::IVSmoothCam2* smooth=nullptr;
// SmoothCam is optional. Its rules apply only when SmoothCam.dll itself is loaded;
// an interface sent under the "SmoothCam" name by another plugin (CINEMACAM's SmoothCam API Bridge) is ignored.
inline std::atomic_bool smoothLoaded=false;
// Another mod drives the camera (SmoothCam owner, or a non-Haze CINEMACAM borrower): Haze ADS / recoil stand aside.
inline bool foreignCamera(){
    return (smooth&&smooth->GetCameraOwner()!=static_cast<SKSE::PluginHandle>(-1))||hazeCinemacam::foreignBorrow();
}
inline ufg::Recoil recoil;
inline float kickDegrees=.45f;
inline bool recoilEnabled=true;
inline int recoilCamera=-1;
inline std::uint64_t recoilShots=0,recoilSteps=0;
inline std::uint64_t queued=0,taskRuns=0,taskRejected=0,attempts=0,pitchUnchanged=0;
inline std::array<std::uint64_t,6> blockedGates{};
inline std::array<std::uint64_t,2> viewSteps{};
inline unsigned long taskThread=0,updateThread=0;
inline const char* lastReject="none";
inline float lastBefore=0,lastAfter=0,nextObserved=0;
inline bool probePending=false;
inline constexpr const char* gateNames[]={"ready","config-disabled","api-missing","smoothcam-disabled","camera-owned","unsupported-camera"};
inline ufg::RecoilGate gate(int camera){
    // SmoothCam captures its API thread ID at interface construction. It is not
    // an execution requirement for these read-only state/atomic owner queries.
    // All aim changes still run from the game's player-update hook, never from Papyrus.
    return ufg::recoilGate(recoilEnabled,smoothLoaded.load(std::memory_order_acquire),smooth!=nullptr,smooth&&smooth->IsCameraEnabled(),
        !foreignCamera(),camera);
}
inline void rejectTask(const char* why){++taskRejected;lastReject=why;}
inline bool acceptGate(int camera){
    auto reason=gate(camera);if(reason==ufg::RecoilGate::ready)return true;
    auto i=static_cast<unsigned>(reason);
    if(++blockedGates[i]==1)SKSE::log::warn("Recoil blocked: {} camera={} thread={} apiThread={} owner={}",gateNames[i],camera,GetCurrentThreadId(),smooth?smooth->GetSmoothCamThreadId():0,smooth?smooth->GetCameraOwner():0);
    recoil.clear();lastReject=gateNames[i];return false;
}
inline void report(int camera){
    SKSE::log::info("Recoil pipeline: queued={} taskRuns={} rejected={} lastReject={} attempts={} accepted={} steps={} first={} third={}",queued,taskRuns,taskRejected,lastReject,attempts,recoilShots,recoilSteps,viewSteps[0],viewSteps[1]);
    SKSE::log::info("Recoil gate: current={} disabled={} apiMissing={} smoothDisabled={} cameraOwned={} cameraUnsupported={} taskThread={} updateThread={} apiThread={} owner={}",gateNames[static_cast<unsigned>(gate(camera))],blockedGates[1],blockedGates[2],blockedGates[3],blockedGates[4],blockedGates[5],taskThread,updateThread,smooth?smooth->GetSmoothCamThreadId():0,smooth?smooth->GetCameraOwner():0);
    SKSE::log::info("Recoil pitch radians: before={:.6f} after={:.6f} nextObserved={:.6f} unchanged={} pendingDegrees={:.4f}",lastBefore,lastAfter,nextObserved,pitchUnchanged,recoil.pending);
    hazeCinemacam::report();
}
inline void smoothMessage(std::uint32_t type){
    auto messaging=SKSE::GetMessagingInterface();
    if(type==SKSE::MessagingInterface::kPostLoad){
        smoothLoaded=GetModuleHandleW(L"SmoothCam.dll")!=nullptr;
        if(!smoothLoaded){SKSE::log::info("SmoothCam.dll not loaded: Haze recoil/ADS run on the game camera (SmoothCam optional)");return;}
        bool registered=SmoothCamAPI::RegisterInterfaceLoaderCallback(messaging,[](void* ptr,SmoothCamAPI::InterfaceVersion version){
            if(version==SmoothCamAPI::InterfaceVersion::V2){smooth=static_cast<SmoothCamAPI::IVSmoothCam2*>(ptr);SKSE::log::info("SmoothCam V2 API connected");}
        });
        if(!registered)SKSE::log::warn("SmoothCam loaded but its API listener is unavailable: recoil stays off under SmoothCam");
    }
    if(type==SKSE::MessagingInterface::kPostPostLoad){
        hazeCinemacam::connect();
        if(smoothLoaded&&!SmoothCamAPI::RequestInterface(messaging,SmoothCamAPI::InterfaceVersion::V2))SKSE::log::warn("SmoothCam loaded but its API request is unavailable: recoil stays off under SmoothCam");
    }
}
// recoil recovery - what the recoil (and the recoil-type kicks) moved the aim during a burst, and
// after 0.12 s without a shot the share mcm::recoilRecovery of it going back (pitch / yaw radians, aim angles).
inline float burstPitch=0,burstYaw=0,returnPitch=0,returnYaw=0,sinceShot=10;inline bool returning=false;
inline void burstMoved(float dPitch,float dYaw){if(std::isfinite(dPitch)&&std::isfinite(dYaw)){burstPitch+=dPitch;burstYaw+=dYaw;}}
// review L12: the player's own aim moves during the burst - the
// change between the end of one update (after recoil / recovery wrote) and the start of the next (look input in between).
inline float userPitch=0,userYaw=0,lastPitch=0,lastYaw=0;inline bool haveLast=false,burstOpen=false;
inline void clearRecovery(){burstPitch=burstYaw=returnPitch=returnYaw=userPitch=userYaw=0;returning=burstOpen=haveLast=false;}
inline void observeUser(){
    auto p=RE::PlayerCharacter::GetSingleton();if(!p){haveLast=false;return;}
    if(haveLast&&burstOpen&&!returning){
        float dy=p->GetAngleZ()-lastYaw;if(dy>3.14159265f)dy-=6.2831853f;else if(dy<-3.14159265f)dy+=6.2831853f;
        const float dp=p->GetAngleX()-lastPitch;if(std::isfinite(dp)&&std::isfinite(dy)){userPitch+=dp;userYaw+=dy;}
    }
}
inline void noteAngles(){auto p=RE::PlayerCharacter::GetSingleton();if(!p){haveLast=false;return;}lastPitch=p->GetAngleX();lastYaw=p->GetAngleZ();haveLast=true;}
inline std::minstd_rand recoilRandom{0x5A17u};   // horizontal kick direction (render-thread free, main thread only)
inline void confirmedShot(int camera,float perGunKick,float stanceScale=1.f,float horizontal=0.f,float bias=0.f){
    if(returning){returning=false;returnPitch=returnYaw=0;}   // a new shot ends the return
    if(sinceShot>.3f)burstPitch=burstYaw=userPitch=userYaw=0;  // a new burst starts from the aim it is fired from
    burstOpen=true;                                             // the player's moves count from here
    sinceShot=0;
    ++attempts;taskThread=GetCurrentThreadId();
    if(!acceptGate(camera))return;
    if(recoilCamera!=camera)recoil.clear();recoilCamera=camera;
    const float r=std::uniform_real_distribution<float>(-1.f,1.f)(recoilRandom);
    recoil.shot(perGunKick*mcm::recoilScale.load(),stanceScale,ufg::horizontalKick(horizontal,bias,r)*mcm::recoilScale.load());++recoilShots;
}
// the recovery step (main thread, after updateRecoil). Starts 0.12 s after the last shot, eases back over ~0.15 s.
inline void recoveryStep(float dt,bool allowed);
inline void updateRecovery(float dt,bool allowed){recoveryStep(dt,allowed);noteAngles();}   // the angles after this update
inline void recoveryStep(float dt,bool allowed){
    if(!allowed){clearRecovery();return;}
    if(std::isfinite(dt)&&dt>0)sinceShot=std::min(sinceShot+dt,10.f);
    const float share=std::clamp(mcm::recoilRecovery.load(),0.f,1.f);
    if(!returning&&recoil.idle()&&sinceShot>=.12f&&share>0&&(std::fabs(burstPitch)>1e-5f||std::fabs(burstYaw)>1e-5f)){
        // what the player already pulled back is not returned again
        returnPitch=-ufg::recoveryRemainder(burstPitch,userPitch)*share;returnYaw=-ufg::recoveryRemainder(burstYaw,userYaw)*share;
        burstPitch=burstYaw=userPitch=userYaw=0;burstOpen=false;returning=true;
    }
    if(!returning)return;
    auto p=RE::PlayerCharacter::GetSingleton();if(!p||!(dt>0)){return;}
    const float k=1.f-std::exp(-std::min(dt,.1f)/.15f);const float dp=returnPitch*k,dy=returnYaw*k;
    p->SetLooking(std::clamp(p->GetAngleX()+dp,-1.45f,1.45f));p->SetHeading(p->GetAngleZ()+dy);
    returnPitch-=dp;returnYaw-=dy;
    if(std::fabs(returnPitch)<1e-5f&&std::fabs(returnYaw)<1e-5f){returning=false;returnPitch=returnYaw=0;}
}
inline void updateRecoil(float dt,int camera,bool allowed,float recovery=1){
    updateThread=GetCurrentThreadId();
    observeUser();   // before this update writes the aim
    if(!allowed||camera!=recoilCamera){recoil.clear();probePending=false;return;}
    if(recoil.idle()){recoil.step(dt,recovery);return;}
    if(!acceptGate(camera)){probePending=false;return;}
    float degrees=recoil.step(dt,recovery);const float yawDegrees=recoil.stepYaw;if(degrees<=0&&yawDegrees==0)return;
    auto p=RE::PlayerCharacter::GetSingleton();if(!p)return;
    // Change aim pitch, not camera nodes, position, FOV, or SmoothCam settings.
    // SmoothCam's normal camera update follows this aim; user look input remains additive.
    if(probePending)nextObserved=p->GetAngleX();
    lastBefore=p->GetAngleX();
    p->SetLooking(std::clamp(lastBefore-degrees*.01745329252f,-1.45f,1.45f));++recoilSteps;
    if(yawDegrees!=0)p->SetHeading(p->GetAngleZ()+yawDegrees*.01745329252f);   // horizontal recoil (+ = right)
    lastAfter=p->GetAngleX();probePending=true;burstMoved(lastAfter-lastBefore,yawDegrees*.01745329252f);   // recovery bookkeeping
    if(std::abs(lastAfter-lastBefore)<.0000001f)++pitchUnchanged;
    auto& n=viewSteps[camera==0?0:1];
    if(++n<=3)HAZE_DIAG_INFO("Recoil applied: camera={} degrees={:.5f} before={:.6f} after={:.6f} nextObserved={:.6f}",camera,degrees,lastBefore,lastAfter,nextObserved);
}
}
